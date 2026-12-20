// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · iq/rtl_tcp_source.cpp
#include "iq/rtl_tcp_source.h"

#include <array>
#include <cstring>

#include "dsp/iq_format.h"
#include "iq/rtl_tcp_proto.h"

namespace radio::iq {
namespace {

uint64_t monoMs() {
  static const auto t0 = std::chrono::steady_clock::now();
  return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
      std::chrono::steady_clock::now() - t0).count()) + 1;  // 0 保留给「从未收到」
}

}  // namespace

RtlTcpSource::RtlTcpSource(QObject* parent) : QObject(parent) {
  connect(&socket_, &QTcpSocket::connected, this, &RtlTcpSource::onConnected);
  connect(&socket_, &QTcpSocket::readyRead, this, &RtlTcpSource::onReadyRead);
  connect(&socket_, &QTcpSocket::disconnected, this, [this] {
    if (phase_ != Phase::Idle) {
      phase_ = Phase::Idle;
      emit linkError(QStringLiteral("rtl_tcp: 服务端断开"));
    }
  });
  connect(&socket_, &QTcpSocket::errorOccurred, this,
          [this](QAbstractSocket::SocketError) {
            if (phase_ == Phase::Connecting || phase_ == Phase::Handshake) {
              fail(QStringLiteral("rtl_tcp: %1").arg(socket_.errorString()));
            }
          });
}

void RtlTcpSource::setEndpoint(QString host, quint16 port) {
  host_ = std::move(host);
  port_ = port;
}

void RtlTcpSource::setTuning(uint32_t center_hz, uint32_t sample_rate) {
  center_freq_ = center_hz;
  sample_rate_ = sample_rate;
}

bool RtlTcpSource::open(std::string* error) {
  close();
  if (host_.isEmpty()) {
    if (error) *error = "rtl_tcp: 主机为空";
    return false;
  }
  phase_ = Phase::Connecting;
  socket_.connectToHost(host_, port_);
  return true;
}

void RtlTcpSource::close() {
  phase_ = Phase::Idle;
  socket_.abort();
  raw_.clear();
  info_buf_.clear();
}

bool RtlTcpSource::isOpen() const {
  return phase_ == Phase::Streaming &&
         socket_.state() == QAbstractSocket::ConnectedState;
}

void RtlTcpSource::onConnected() {
  phase_ = Phase::Handshake;
  info_buf_.clear();
}

void RtlTcpSource::onReadyRead() {
  if (phase_ == Phase::Handshake) {
    info_buf_ += socket_.readAll();
    if (info_buf_.size() < 12) return;
    std::array<uint8_t, 12> head{};
    std::memcpy(head.data(), info_buf_.constData(), 12);
    const QByteArray extra = info_buf_.mid(12);
    info_buf_.clear();
    const auto info = rtltcp::parseDongleInfo(head);
    if (!info.ok) {
      fail(QStringLiteral("rtl_tcp: dongle info 魔数不是 RTL0"));
      return;
    }
    tuner_type_ = info.tuner_type;
    tuner_gain_count_ = info.tuner_gain_count;
    phase_ = Phase::Streaming;
    if (!sendCommand(rtltcp::kSetFrequency, center_freq_) ||
        !sendCommand(rtltcp::kSetSampleRate, sample_rate_) ||
        !sendCommand(rtltcp::kSetGainMode, 0)) {  // 0 = 自动增益
      fail(QStringLiteral("rtl_tcp: 调谐命令发送失败（%1）").arg(socket_.errorString()));
      return;
    }
    if (!extra.isEmpty()) {
      raw_.insert(raw_.end(), extra.constData(), extra.constData() + extra.size());
      bytes_rx_ += static_cast<uint64_t>(extra.size());
      last_rx_ms_ = monoMs();
    }
    emit opened();
    if (!extra.isEmpty()) emit samplesReady();
    return;
  }

  if (phase_ != Phase::Streaming) return;
  const QByteArray chunk = socket_.readAll();
  if (chunk.isEmpty()) return;
  raw_.insert(raw_.end(), chunk.constData(), chunk.constData() + chunk.size());
  bytes_rx_ += static_cast<uint64_t>(chunk.size());
  last_rx_ms_ = monoMs();
  emit samplesReady();
}

void RtlTcpSource::fail(const QString& why) {
  phase_ = Phase::Idle;
  socket_.abort();
  emit linkError(why);
}

bool RtlTcpSource::tuneTo(uint64_t center_hz) {
  // 只有流态下重调才有意义：握手前发命令会被 dongle 丢，断链后写了也不生效
  if (phase_ != Phase::Streaming) return false;
  if (socket_.state() != QAbstractSocket::ConnectedState) return false;
  const auto next = static_cast<uint32_t>(center_hz);
  if (!sendCommand(rtltcp::kSetFrequency, next)) return false;
  center_freq_ = next;  // 成功后才改口径，失败保持原值（调用方据此显示"未跳频"）
  return true;
}

bool RtlTcpSource::sendCommand(uint8_t cmd, uint32_t param) {
  const auto pkt = rtltcp::command(cmd, param);
  return socket_.write(reinterpret_cast<const char*>(pkt.data()),
                       static_cast<qint64>(pkt.size())) ==
         static_cast<qint64>(pkt.size());
}

bool RtlTcpSource::readBlock(IqBlock& out) {
  const size_t n = raw_.size() / 2;  // cu8 → 一个复样本两字节
  if (n == 0) return false;
  out.samples.clear();
  radio::dsp::iqConvertToCf32(radio::dsp::IqFormatSpec{radio::dsp::IqFormat::Cu8, false},
                              raw_.data(), n, out.samples);
  out.timestamp_ms = last_rx_ms_;
  out.seq = seq_++;
  raw_.erase(raw_.begin(), raw_.begin() + static_cast<std::ptrdiff_t>(n * 2));
  return true;
}

QString RtlTcpSource::peerDescription() const {
  return QStringLiteral("%1:%2 (tuner %3, %4 gains)")
      .arg(host_)
      .arg(port_)
      .arg(tuner_type_)
      .arg(tuner_gain_count_);
}

}  // namespace radio::iq
