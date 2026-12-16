// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · iq/iq_source.h — 复数 IQ 块流抽象（WO-276 P2）
//
// 与 ICivTransport（控制）/ IAudioLink（音频）同构：链路只负责交付块，
// 消费侧（频谱、解码）由 app 编排。实现：
//   IqFileSource — 文件回放（cu8/cs8/ci16/cu16/cf32/SigMF/双声道 WAV）
//   RtlTcpSource — rtl_tcp 零驱动电视棒（apps/desktop/iq）
// 样本统一为满幅 ±1 的 cf32；时间戳为块首样本的流内单调毫秒。
#pragma once

#include <complex>
#include <cstdint>
#include <string>
#include <vector>

namespace radio::iq {

struct IqBlock {
  std::vector<std::complex<float>> samples;  // cf32
  uint64_t timestamp_ms = 0;                 // 流内时间轴（文件源按样本数合成）
  uint64_t seq = 0;                          // 源内递增；跳号即丢块
};

class IIqSource {
 public:
  virtual ~IIqSource() = default;

  virtual bool open(std::string* error) = 0;
  virtual void close() = 0;
  virtual bool isOpen() const = 0;

  virtual double sampleRate() const = 0;         // Hz
  virtual uint64_t centerFrequency() const = 0;  // Hz

  // 取下一块；暂无数据返回 false（网络源轮询语义，文件源到尾部返回 false）。
  virtual bool readBlock(IqBlock& out) = 0;

  // 运行中重调中心频率（P5 自动跳频用）。默认不支持并返回 false——
  // 调用方必须据此显示"未跳频"，不许假装调过了。
  virtual bool tuneTo(uint64_t center_hz) {
    (void)center_hz;
    return false;
  }
};

}  // namespace radio::iq
