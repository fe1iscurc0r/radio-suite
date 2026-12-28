// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · app/MainWindow_iq.cpp — IQ 宽带源接线（WO-276 P2-b）
//
// 开启条件：设置里 iq/source 非空（"file:<路径>" 或 "rtl:<host>:<port>"），
// 可选 iq/sample_rate / iq/center_hz 覆盖。开启后 onBenchTick 改走 iqTick()：
// 30 fps 拉块 → 复数 FFT（IqSpectrumAnalyzer，双边谱）→ 1024 显示列 → 同一条
// 瀑布管线；横轴由 WaterfallWidget 的 setRfCenter() 改标 RF。
// 未接线：点击谱区不联动（IQ 源不是当前受控电台）；电视棒重调中心未做。
#include <QDateTime>
#include <QSettings>

#include <algorithm>
#include <complex>
#include <memory>

#include "app/MainWindow.h"
#include "iq/iq_file_source.h"
#include "iq/rtl_tcp_source.h"
#include "ui_common/app_settings.h"

void MainWindow::initIqFromSettings() {
  const QSettings st = radio::ui::appSettings();
  const QString src = st.value("iq/source").toString().trimmed();
  if (src.isEmpty()) return;
  const double fs_override = st.value("iq/sample_rate", 0.0).toDouble();
  const uint64_t center_override = st.value("iq/center_hz", 0).toULongLong();

  std::string err;
  if (src.startsWith("rtl:")) {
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
    const double fs = fs_override > 0.0 ? fs_override : 2'048'000.0;
    const uint64_t center = center_override > 0 ? center_override : 100'000'000ULL;
    s->setTuning(static_cast<uint32_t>(center), static_cast<uint32_t>(fs));
    connect(s.get(), &radio::iq::RtlTcpSource::linkError, this,
            [this](const QString& why) { flashStatus(why, true); });
    if (!s->open(&err)) {
      flashStatus(QStringLiteral("IQ 源打不开：%1").arg(QString::fromStdString(err)),
                  true);
      return;
    }
    iq_source_ = std::move(s);
  } else {
    const QString path = src.startsWith("file:") ? src.mid(5) : src;
    auto s = std::make_unique<radio::iq::IqFileSource>(path.toStdString());
    if (fs_override > 0.0) s->setSampleRate(fs_override);
    if (center_override > 0) s->setCenterFrequency(center_override);
    s->setLoop(true);  // 回放源循环，验收截图/长时间看谱都靠它
    if (!s->open(&err)) {
      flashStatus(QStringLiteral("IQ 文件打不开：%1").arg(QString::fromStdString(err)),
                  true);
      return;
    }
    iq_source_ = std::move(s);
  }

  iq_fs_ = iq_source_->sampleRate();
  iq_center_hz_ = iq_source_->centerFrequency();
  iq_analyzer_ = std::make_unique<radio::dsp::IqSpectrumAnalyzer>(kFftSize, iq_fs_);
  iq_analyzer_->setAveragingFrames(2);
  iq_frame_.clear();
  iq_frame_.reserve(kFftSize * 4);
  iq_last_tick_ms_ = 0;

  waterfall_->setSampleRate(iq_fs_);
  waterfall_->setFftSize(static_cast<int>(kFftSize));
  waterfall_->setRfCenter(static_cast<double>(iq_center_hz_));
  // IQ 谱的 dB 口径是「满幅复指数 = 0 dB」，典型噪声底 −50…−20 dB；
  // 音频谱的 −110…−20 窗会把整屏压在顶端，这里换 IQ 窗（纯显示层）
  waterfall_->setDbRange(-80.0f, -10.0f);
  flashStatus(QStringLiteral("IQ 源已接：%1 @ %2 MS/s，中心 %3 MHz")
                  .arg(src)
                  .arg(iq_fs_ / 1e6, 0, 'f', 3)
                  .arg(iq_center_hz_ / 1e6, 0, 'f', 3),
              false);
}

void MainWindow::iqTick() {
  if (!iq_source_ || !iq_analyzer_) return;
  if (!iq_source_->isOpen()) return;  // 网络源握手中/断链：保留上一帧，诚实冻屏

  const qint64 now = QDateTime::currentMSecsSinceEpoch();
  const qint64 dt = iq_last_tick_ms_ > 0
                        ? std::clamp<qint64>(now - iq_last_tick_ms_, 5, 100)
                        : 33;
  iq_last_tick_ms_ = now;

  // 按墙钟预算消费（文件回放≈实时）；一拍只保留最新一块用于显示
  const auto budget = static_cast<size_t>(iq_fs_ * static_cast<double>(dt) / 1000.0);
  radio::iq::IqBlock blk;
  bool have = false;
  size_t got = 0;
  while (got < budget && iq_source_->readBlock(blk)) {
    got += blk.samples.size();
    have = true;
  }
  if (!have) return;  // 无新数据：保留上一帧（诚实冻屏，不造假谱）
  iq_frame_.insert(iq_frame_.end(), blk.samples.begin(), blk.samples.end());
  if (iq_frame_.size() < kFftSize) return;
  if (iq_frame_.size() > kFftSize * 4)  // 掉帧时只留最新窗，别让内存涨
    iq_frame_.erase(iq_frame_.begin(),
                    iq_frame_.end() - static_cast<long>(kFftSize * 2));

  // 一拍只更新一帧显示（与音频谱 30 fps 同口径）；尾部 kFftSize 为最新
  iq_analyzer_->process(iq_frame_.data() + (iq_frame_.size() - kFftSize), kFftSize);
  iq_frame_.erase(iq_frame_.begin(),
                  iq_frame_.begin() + static_cast<long>(iq_frame_.size() - kFftSize));

  // 2048 bin（双边）→ 1024 显示列：瀑布行取 max（保尖峰），谱线取功率均值
  // （噪声底更平滑）。两路分开，与音频谱同口径。
  const auto& db = iq_analyzer_->powerDb();
  const size_t bins = db.size();
  if (col_line_.size() != col_db_.size())
    col_line_.assign(col_db_.size(), -120.0f);
  radio::dsp::downsampleDb(db.data(), bins, col_db_.size(), col_db_.data(),
                           /*average=*/false);  // 行：max
  radio::dsp::downsampleDb(db.data(), bins, col_line_.size(), col_line_.data(),
                           /*average=*/true);   // 谱线：avg
  wf_proc_.process(col_db_.data(), col_db_.size(), row_bytes_.data());
  waterfall_->pushRow(row_bytes_.data(), static_cast<int>(row_bytes_.size()));
  waterfall_->pushSpectrum(col_line_.data(), static_cast<int>(col_line_.size()));
}
