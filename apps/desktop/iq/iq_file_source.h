// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · iq/iq_file_source.h — IQ 文件回放（WO-276 P2）
//
// 支持扩展名：.cu8/.cs8/.ci16/.cu16/.cf32、.sigmf-data（配套 .sigmf-meta
// 取 core:datatype / core:sample_rate / 中心频率）、.wav（双声道当 IQ）。
// 无扩展名/未知扩展名时按文件头嗅探（RIFF→WAV），其余按 cu8。
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "iq/iq_source.h"
#include "dsp/iq_format.h"

namespace radio::iq {

class IqFileSource : public IIqSource {
 public:
  // block_samples：每次 readBlock 交付的复样本数（默认 16384，约 8k FFT 的 2 帧）
  explicit IqFileSource(std::string path, size_t block_samples = 16384);

  bool open(std::string* error) override;
  void close() override;
  bool isOpen() const override { return open_; }

  double sampleRate() const override { return sample_rate_; }
  uint64_t centerFrequency() const override { return center_freq_; }

  bool readBlock(IqBlock& out) override;

  // 缺省回放参数（.sigmf-meta / WAV 头会覆盖；都没有时用 rtl_tcp 缺省量级）
  void setSampleRate(double hz) { sample_rate_ = hz; }
  void setCenterFrequency(uint64_t hz) { center_freq_ = hz; }
  void setLoop(bool on) { loop_ = on; }
  bool rewind();

  dsp::IqFormatSpec format() const { return spec_; }
  size_t totalComplexSamples() const;  // 仅供诊断/测试
  size_t consumedSamples() const { return pos_; }

 private:
  bool parseSigMfMeta(std::string* error);

  std::string path_;
  size_t block_samples_;
  std::vector<uint8_t> bytes_;
  size_t data_offset_ = 0;
  size_t data_bytes_ = 0;
  size_t pos_ = 0;  // 已交付的复样本数
  dsp::IqFormatSpec spec_;
  double sample_rate_ = 2'048'000.0;
  uint64_t center_freq_ = 100'000'000;
  bool loop_ = false;
  bool open_ = false;
  uint64_t seq_ = 0;
};

}  // namespace radio::iq
