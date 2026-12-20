// SPDX-License-Identifier: AGPL-3.0-or-later
// scope v2 线格式，出处 rigplane 3.6.5 web/protocol.py:138-214
// （SCOPE_V2_HEADER = struct("<BBBBHHIIqdddd")，实测 size = 56）。
// 3.6.5 已删除 b20 时代的 16 字节 v1 头，本仓不再有 v1 解码路径。
#pragma once

#include <QByteArray>
#include <QString>
#include <cstdint>
#include <vector>

namespace radio::spike {

// 一帧 v2 scope：56 字节定长头 + 每帧自带的 ASCII source_id + 可选像素。
struct ScopeWireFrame {
  QString source;       // "radio" | "audio_fft" | "iq_fft"
  QString source_id;    // 每帧自带，无外部源注册表
  int receiver = -1;    // -1 = 未指定（线上哨兵 65535）
  double view_start_hz = 0.0;
  double view_end_hz = 0.0;
  double coverage_start_hz = 0.0;
  double coverage_end_hz = 0.0;
  uint16_t width = 0;   // = 像素字节数
  bool has_pixels = false;
  std::vector<uint8_t> pixels;
  bool out_of_range = false;
  uint32_t epoch = 0;
  uint32_t seq = 0;     // v1 是 uint16（会回绕），v2 加宽到 uint32
  int64_t sent_at_ms = -1;  // -1 = 未带时间戳
};

inline constexpr int kScopeV2HeaderSize = 56;
inline constexpr uint8_t kScopeV2MsgType = 0x02;

// 解析一帧完整 v2 消息。以下情形返回 false（与上游 decode 同判据）：
// 长度不足 56、msg_type 非 0x02、source_kind 越界、flags 有保留位、
// 总长与 56 + id_len + (flags&2 ? width : 0) 不等、source_id 非 ASCII。
bool decodeScopeFrame(const QByteArray& binary, ScopeWireFrame* out);

QByteArray makeCommandEnvelope(const QString& id, const QString& name,
                               const QByteArray& params_json);

}  // namespace radio::spike
