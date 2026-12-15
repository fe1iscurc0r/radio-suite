// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apps/spike/scope_wire.h"

#include <cstring>

namespace radio::spike {
namespace {

constexpr const char* kSourceKinds[] = {"radio", "audio_fft", "iq_fft"};
constexpr int kSourceKindCount = 3;
constexpr int kReceiverUnset = 0xFFFF;
constexpr int kFlagsMask = 0x03;  // bit0 = out_of_range, bit1 = 带 pixels

inline uint16_t rd16(const uint8_t* p) {
  return uint16_t(p[0]) | (uint16_t(p[1]) << 8);
}

inline uint32_t rd32(const uint8_t* p) {
  return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) |
         (uint32_t(p[3]) << 24);
}

inline int64_t rd64(const uint8_t* p) {
  uint64_t v = 0;
  for (int i = 7; i >= 0; --i) v = (v << 8) | p[i];
  return int64_t(v);
}

inline double rdF64(const uint8_t* p) {
  const uint64_t bits = uint64_t(rd64(p));
  double out = 0.0;
  std::memcpy(&out, &bits, sizeof(out));
  return out;
}

}  // namespace

bool decodeScopeFrame(const QByteArray& binary, ScopeWireFrame* out) {
  if (out == nullptr) return false;
  if (binary.size() < kScopeV2HeaderSize) return false;
  const auto* d = reinterpret_cast<const uint8_t*>(binary.constData());

  if (d[0] != kScopeV2MsgType) return false;
  if (d[1] >= kSourceKindCount) return false;
  if ((d[2] & ~kFlagsMask) != 0) return false;

  const int id_len = d[3];
  const uint16_t width = rd16(d + 6);
  const bool has_pixels = (d[2] & 0x02) != 0;

  // 上游判据：总长必须精确等于 56 + id_len + (带像素时 width)
  const int expected = kScopeV2HeaderSize + id_len + (has_pixels ? width : 0);
  if (binary.size() != expected) return false;

  // source_id 是 ASCII；越界字节一律拒（与上游 decode 的 UnicodeDecodeError 同语义）
  for (int i = 0; i < id_len; ++i) {
    if (d[kScopeV2HeaderSize + i] > 0x7F) return false;
  }

  ScopeWireFrame f;
  f.source = QString::fromLatin1(kSourceKinds[d[1]]);
  f.source_id =
      QString::fromLatin1(reinterpret_cast<const char*>(d + kScopeV2HeaderSize), id_len);
  const uint16_t receiver = rd16(d + 4);
  f.receiver = (receiver == kReceiverUnset) ? -1 : int(receiver);
  f.width = width;
  f.epoch = rd32(d + 8);
  f.seq = rd32(d + 12);
  f.sent_at_ms = rd64(d + 16);
  f.view_start_hz = rdF64(d + 24);
  f.view_end_hz = rdF64(d + 32);
  f.coverage_start_hz = rdF64(d + 40);
  f.coverage_end_hz = rdF64(d + 48);
  f.out_of_range = (d[2] & 0x01) != 0;
  f.has_pixels = has_pixels;
  if (has_pixels) {
    const int off = kScopeV2HeaderSize + id_len;
    f.pixels.assign(d + off, d + off + width);
  }
  *out = f;
  return true;
}

QByteArray makeCommandEnvelope(const QString& id, const QString& name,
                               const QByteArray& params_json) {
  return QByteArray("{\"type\":\"cmd\",\"id\":\"") + id.toUtf8() +
         "\",\"name\":\"" + name.toUtf8() +
         "\",\"params\":" + params_json + "}";
}

}  // namespace radio::spike
