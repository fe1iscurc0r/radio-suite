// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · iq/iq_file_source.cpp
#include "iq/iq_file_source.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "dsp/iq_wav.h"

namespace radio::iq {
namespace {

std::string lower(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(),
                 [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return s;
}

std::string extensionOf(const std::string& path) {
  const auto slash = path.find_last_of("/\\");
  const auto dot = path.find_last_of('.');
  if (dot == std::string::npos || (slash != std::string::npos && dot < slash)) return {};
  return lower(path.substr(dot));
}

bool readFile(const std::string& path, std::vector<uint8_t>& out, std::string* error) {
  std::FILE* f = std::fopen(path.c_str(), "rb");
  if (!f) {
    if (error) *error = "打不开文件: " + path;
    return false;
  }
  std::fseek(f, 0, SEEK_END);
  const long size = std::ftell(f);
  std::fseek(f, 0, SEEK_SET);
  if (size <= 0) {
    std::fclose(f);
    if (error) *error = "文件为空: " + path;
    return false;
  }
  out.resize(static_cast<size_t>(size));
  const size_t got = std::fread(out.data(), 1, out.size(), f);
  std::fclose(f);
  if (got != out.size()) {
    if (error) *error = "读取不完整: " + path;
    return false;
  }
  return true;
}

// SigMF meta 只取三个键：core:datatype / core:sample_rate / core:frequency。
// 不做完整 JSON——元数据是外部输入，找不到/格式不认识就回默认值。
bool jsonValue(const std::string& s, const char* key, std::string& out) {
  const size_t k = s.find(key);
  if (k == std::string::npos) return false;
  const size_t colon = s.find(':', k + std::strlen(key));
  if (colon == std::string::npos) return false;
  size_t i = colon + 1;
  while (i < s.size() && std::isspace(static_cast<unsigned char>(s[i]))) ++i;
  if (i < s.size() && s[i] == '"') {
    const size_t e = s.find('"', i + 1);
    if (e == std::string::npos) return false;
    out = s.substr(i + 1, e - i - 1);
    return true;
  }
  size_t e = i;
  while (e < s.size() && (std::isdigit(static_cast<unsigned char>(s[e])) || s[e] == '.' ||
                          s[e] == '-' || s[e] == '+' || s[e] == 'e' || s[e] == 'E'))
    ++e;
  if (e == i) return false;
  out = s.substr(i, e - i);
  return true;
}

}  // namespace

IqFileSource::IqFileSource(std::string path, size_t block_samples)
    : path_(std::move(path)), block_samples_(block_samples) {}

bool IqFileSource::open(std::string* error) {
  close();
  if (!readFile(path_, bytes_, error)) return false;

  const std::string ext = extensionOf(path_);
  const bool riff = bytes_.size() >= 12 && std::memcmp(bytes_.data(), "RIFF", 4) == 0;

  if (ext == ".wav" || riff) {
    const auto wav = dsp::iqParseWav(bytes_.data(), bytes_.size());
    if (!wav) {
      if (error) *error = "WAV 不是双声道 16/32 位 PCM，不能当 IQ: " + path_;
      return false;
    }
    spec_ = wav->spec;
    data_offset_ = wav->data_offset;
    data_bytes_ = wav->data_bytes;
    if (wav->sample_rate > 0) sample_rate_ = wav->sample_rate;
  } else if (ext == ".sigmf-data") {
    if (!parseSigMfMeta(error)) return false;
    data_offset_ = 0;
    data_bytes_ = bytes_.size();
  } else {
    const auto byExt = dsp::iqFormatFromString(ext.substr(1));  // 去掉 '.'
    spec_ = byExt.value_or(dsp::IqFormatSpec{dsp::IqFormat::Cu8, false});
    data_offset_ = 0;
    data_bytes_ = bytes_.size();
  }

  // 丢弃尾部不足一个复样本的残字节（截断的文件也照常回放）
  data_bytes_ -= data_bytes_ % dsp::iqBytesPerComplex(spec_);
  if (data_bytes_ == 0) {
    if (error) *error = "没有可回放的 IQ 样本: " + path_;
    return false;
  }
  pos_ = 0;
  seq_ = 0;
  open_ = true;
  return true;
}

void IqFileSource::close() {
  open_ = false;
  bytes_.clear();
  bytes_.shrink_to_fit();
  data_offset_ = data_bytes_ = pos_ = 0;
  seq_ = 0;
}

bool IqFileSource::readBlock(IqBlock& out) {
  if (!open_) return false;
  const size_t bpc = dsp::iqBytesPerComplex(spec_);
  const size_t total = data_bytes_ / bpc;
  if (pos_ >= total) {
    if (!loop_) return false;
    pos_ = 0;
  }
  const size_t n = std::min(block_samples_, total - pos_);
  out.samples.clear();
  dsp::iqConvertToCf32(spec_, bytes_.data() + data_offset_ + pos_ * bpc, n, out.samples);
  out.timestamp_ms = static_cast<uint64_t>(static_cast<double>(pos_) * 1000.0 / sample_rate_);
  out.seq = seq_++;
  pos_ += n;
  return true;
}

bool IqFileSource::rewind() {
  if (!open_) return false;
  pos_ = 0;
  seq_ = 0;
  return true;
}

size_t IqFileSource::totalComplexSamples() const {
  return data_bytes_ / dsp::iqBytesPerComplex(spec_);
}

bool IqFileSource::parseSigMfMeta(std::string* error) {
  std::string meta_path = path_;
  const std::string suffix = ".sigmf-data";
  if (meta_path.size() > suffix.size() &&
      lower(meta_path.substr(meta_path.size() - suffix.size())) == suffix) {
    meta_path.replace(meta_path.size() - suffix.size(), suffix.size(), ".sigmf-meta");
  } else {
    meta_path += ".meta";
  }
  std::vector<uint8_t> meta;
  if (!readFile(meta_path, meta, nullptr)) {
    if (error) *error = "SigMF 数据集缺少 .sigmf-meta: " + meta_path;
    return false;
  }
  const std::string text(meta.begin(), meta.end());
  std::string dt;
  if (!jsonValue(text, "\"core:datatype\"", dt)) {
    if (error) *error = "SigMF meta 没有 core:datatype: " + meta_path;
    return false;
  }
  const auto spec = dsp::iqFormatFromString(dt);
  if (!spec) {
    if (error) *error = "SigMF core:datatype 不认识: " + dt;
    return false;
  }
  spec_ = *spec;
  std::string v;
  if (jsonValue(text, "\"core:sample_rate\"", v)) {
    const double rate = std::strtod(v.c_str(), nullptr);
    if (rate > 0) sample_rate_ = rate;
  }
  if (jsonValue(text, "\"core:frequency\"", v)) {
    const auto hz = std::strtoull(v.c_str(), nullptr, 10);
    if (hz > 0) center_freq_ = hz;
  }
  return true;
}

}  // namespace radio::iq
