// SPDX-License-Identifier: AGPL-3.0-or-later
#include "app/iq_live_feed.h"

#include <QDateTime>
#include <QSettings>
#include <QString>
#include <QTimer>

#include <algorithm>
#include <memory>

#include "iq/iq_file_source.h"
#include "iq/rtl_tcp_source.h"
#include "ui_common/app_settings.h"

namespace radio::app {
namespace {
constexpr qint64 kMinTickMs = 5;
constexpr qint64 kMaxTickMs = 100;
// 缓冲上限 = 4 个窗口，超了只留最新 2 窗（与主窗同口径，防内存涨）
constexpr size_t kBacklogFactor = 4;
constexpr size_t kKeepFactor = 2;
}  // namespace

std::unique_ptr<radio::iq::IIqSource> createIqSourceFromSpec(const QString& spec,
                                                             double sample_rate_override,
                                                             uint64_t center_hz_override,
                                                             std::string* error) {
  const QString src = spec.trimmed();
  if (src.isEmpty()) {
    if (error) *error = "iq/source 未设置";
    return nullptr;
  }
  std::string err;
  if (src.startsWith(QStringLiteral("rtl:"))) {
    QString ep = src.mid(4);
    QString host = ep;
    quint16 port = 1234;
    const int colon = ep.lastIndexOf(':');
    if (colon > 0) {
      host = ep.left(colon);
      port = static_cast<quint16>(ep.mid(colon + 1).toUShort());
    }
    auto s = std::make_unique<radio::iq::RtlTcpSource>();
    s->setEndpoint(host, port);
    const double fs = sample_rate_override > 0.0 ? sample_rate_override : 2'048'000.0;
    const uint64_t center = center_hz_override > 0 ? center_hz_override : 100'000'000ULL;
    s->setTuning(static_cast<uint32_t>(center), static_cast<uint32_t>(fs));
    if (!s->open(&err)) {
      if (error) *error = err;
      return nullptr;
    }
    return s;
  }
  const QString path = src.startsWith(QStringLiteral("file:")) ? src.mid(5) : src;
  auto s = std::make_unique<radio::iq::IqFileSource>(path.toStdString());
  if (sample_rate_override > 0.0) s->setSampleRate(sample_rate_override);
  if (center_hz_override > 0) s->setCenterFrequency(center_hz_override);
  s->setLoop(true);  // 回放源循环，长时间看不干涸
  if (!s->open(&err)) {
    if (error) *error = err;
    return nullptr;
  }
  return s;
}

IqLiveFeed::IqLiveFeed(QObject* parent) : QObject(parent), timer_(new QTimer(this)) {
  connect(timer_, &QTimer::timeout, this, &IqLiveFeed::onTick);
}

IqLiveFeed::~IqLiveFeed() {
  timer_->stop();
  if (source_) source_->close();
}

void IqLiveFeed::setSource(std::unique_ptr<radio::iq::IIqSource> source) {
  timer_->stop();
  if (source_) source_->close();
  source_ = std::move(source);
  buf_.clear();
  view_.clear();
  has_last_seq_ = false;
  resetCounters();
}

bool IqLiveFeed::start(std::string* error, size_t window_samples, int interval_ms) {
  if (!source_) {
    if (error) *error = "未设置 IQ 源";
    return false;
  }
  if (!source_->isOpen() && !source_->open(error)) return false;
  if (window_samples == 0) {
    if (error) *error = "窗口长度必须大于 0";
    return false;
  }
  window_samples_ = window_samples;
  buf_.clear();
  view_.clear();
  has_last_seq_ = false;
  resetCounters();
  last_tick_ms_ = 0;
  timer_->start(interval_ms);
  return true;
}

void IqLiveFeed::stop() { timer_->stop(); }

bool IqLiveFeed::running() const { return timer_ && timer_->isActive(); }

void IqLiveFeed::resetCounters() {
  blocks_ = 0;
  consumed_ = 0;
  dropped_ = 0;
  gaps_ = 0;
}

double IqLiveFeed::sampleRate() const {
  return source_ && source_->isOpen() ? source_->sampleRate() : 0.0;
}

uint64_t IqLiveFeed::centerFrequency() const {
  return source_ && source_->isOpen() ? source_->centerFrequency() : 0;
}

IqLiveFeed::Pump IqLiveFeed::pump(qint64 dt_ms) {
  if (!source_ || window_samples_ == 0) return Pump::Idle;
  if (!source_->isOpen()) return Pump::Idle;  // 握手中/断链：不造假数据

  const double fs = source_->sampleRate();
  if (fs <= 0.0) return Pump::Idle;
  const auto budget = static_cast<size_t>(
      fs * static_cast<double>(std::clamp<qint64>(dt_ms, kMinTickMs, kMaxTickMs)) / 1000.0);

  radio::iq::IqBlock blk;
  size_t got = 0;
  bool have = false;
  while (got < budget && source_->readBlock(blk)) {
    if (has_last_seq_ && blk.seq != last_seq_ + 1) {
      gaps_ += blk.seq > last_seq_ + 1 ? blk.seq - last_seq_ - 1 : 1;
    }
    last_seq_ = blk.seq;
    has_last_seq_ = true;
    got += blk.samples.size();
    consumed_ += blk.samples.size();
    blocks_ += 1;
    buf_.insert(buf_.end(), blk.samples.begin(), blk.samples.end());
    have = true;
  }
  if (!have) return Pump::Waiting;

  const size_t cap = window_samples_ * kBacklogFactor;
  if (buf_.size() > cap) {
    const size_t keep = window_samples_ * kKeepFactor;
    const size_t cut = buf_.size() - keep;
    dropped_ += cut;
    buf_.erase(buf_.begin(), buf_.begin() + static_cast<long>(cut));
  }
  if (buf_.size() < window_samples_) return Pump::Waiting;

  view_.assign(buf_.end() - static_cast<long>(window_samples_), buf_.end());
  // 重叠滑窗：只推进半个窗口，下一拍仍能从旧样本拼出新窗（连续扫描不空转）。
  // 这是有意保留，不计入 samplesDropped()——那个只统计背压丢弃。
  const size_t advance = buf_.size() - window_samples_ / 2;
  buf_.erase(buf_.begin(), buf_.begin() + static_cast<long>(advance));
  emit windowReady();
  return Pump::Ready;
}

void IqLiveFeed::onTick() {
  const qint64 now = QDateTime::currentMSecsSinceEpoch();
  const qint64 dt = last_tick_ms_ > 0 ? now - last_tick_ms_ : 33;
  last_tick_ms_ = now;
  pump(dt);
}

}  // namespace radio::app
