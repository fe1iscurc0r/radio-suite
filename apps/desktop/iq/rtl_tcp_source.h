// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · iq/rtl_tcp_source.h — rtl_tcp 零驱动电视棒（WO-276 P2）
//
// 线程模型：QTcpSocket 事件驱动。open() 只发起连接、立即返回；12 字节
// dongle info 解析成功后才发 opened()，失败发 linkError()。样本经
// readyRead 追加到缓冲，消费侧轮询 readBlock()（与 IAudioLink::poll 同构，
// 不在信号里做重活）。
#pragma once

#include <QByteArray>
#include <QObject>
#include <QTcpSocket>
#include <chrono>
#include <cstdint>
#include <vector>

#include "iq/iq_source.h"

namespace radio::iq {

class RtlTcpSource : public QObject, public IIqSource {
  Q_OBJECT
 public:
  explicit RtlTcpSource(QObject* parent = nullptr);

  void setEndpoint(QString host, quint16 port);
  // 打开前设置；握手完成后按此下发 0x01/0x02/0x03（自动增益）
  void setTuning(uint32_t center_hz, uint32_t sample_rate);

  // 异步打开：发起 TCP 连接即返回 true；握手结果看 opened()/linkError()。
  bool open(std::string* error) override;
  void close() override;
  bool isOpen() const override;  // = 已连上且 RTL0 握手完成

  double sampleRate() const override { return sample_rate_; }
  uint64_t centerFrequency() const override { return center_freq_; }

  // 取下一块；无新数据返回 false
  bool readBlock(IqBlock& out) override;

  // 运行中重调：流态下发 0x01 并更新 centerFrequency()；未流式或写失败返回 false
  bool tuneTo(uint64_t center_hz) override;

  uint32_t tunerType() const { return tuner_type_; }
  uint32_t tunerGainCount() const { return tuner_gain_count_; }
  uint64_t bytesReceived() const { return bytes_rx_; }
  QString peerDescription() const;

 signals:
  void opened();  // RTL0 解析成功、调谐命令已下发
  void samplesReady();
  void linkError(const QString& reason);

 private:
  enum class Phase { Idle, Connecting, Handshake, Streaming };

  void onConnected();
  void onReadyRead();
  void fail(const QString& why);
  bool sendCommand(uint8_t cmd, uint32_t param);

  QTcpSocket socket_;
  QString host_ = QStringLiteral("127.0.0.1");
  quint16 port_ = 1234;
  uint32_t center_freq_ = 100'000'000;
  uint32_t sample_rate_ = 2'048'000;
  uint32_t tuner_type_ = 0;
  uint32_t tuner_gain_count_ = 0;
  QByteArray info_buf_;
  std::vector<uint8_t> raw_;  // 未交付的 cu8 字节
  uint64_t bytes_rx_ = 0;
  uint64_t seq_ = 0;
  uint64_t last_rx_ms_ = 0;
  Phase phase_ = Phase::Idle;
};

}  // namespace radio::iq
