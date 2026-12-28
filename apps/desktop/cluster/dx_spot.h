// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · cluster/dx_spot.h — DX Cluster spot 数据 + 纯解析器（可无网络单测）
//
// 解析遵循 DX spec 点行格式：`DX de <SPOTTER>: <FREQ> <SPOTTED> [info] [comment] <hhmm>Z`。
// 频率既可能是 kHz（14074.0）也可能是 MHz（21.080949），取决于是否含小数点且量级；
// 见 parseSpot。反向公告/Announcement/skip 行返回 std::nullopt，交上层丢弃。
#pragma once

#include <QJsonArray>
#include <QList>
#include <QString>
#include <optional>

namespace radio::cluster {

struct DxSpot {
  double freq_khz = 0.0;   // 归一化到 kHz
  QString spotted;         // 被点呼号
  QString spotter;         // 报告者呼号（可能为空：匿名/未登录）
  QString comment;         // 自由文本（模式/信号比/网格等，原样保留）
  QString mode;            // 若能从 comment 抽出的模式（FT8/SSB/CW...），否则空
  int hour = -1, minute = -1;  // 点报时间（UTC，来自行尾 hhmmZ）；-1=缺
  bool was_wanted = false;     // DX spec 的 wanted 标记（< > 包裹被点号）
  qint64 received_epoch_ms = 0;  // 客户端收到时刻（算 age_s 用；0=未知）
};

// 归一化点频：给定原始 token（如 "14074.0" 或 "21.080949"）返回 kHz。
// 规则（与主流集群一致）：无小数点→视为 kHz；有小数点且整数部分 < 1000→视为
// MHz（×1000）；否则整数部分已是 kHz 量级（如 14074.0→kHz）。
double normalizeSpotFreqKhz(const QString& token);

// 解析一条集群行。成功返回 spot，非点报行/公告/垃圾行返回 nullopt。
std::optional<DxSpot> parseSpot(const QString& line);

// 序列化为总线 JSON（最新在前，附 age_s=距 now_epoch_ms 秒）。bus /api/spots 用。
QJsonArray spotsToJson(const QList<DxSpot>& spots, qint64 now_epoch_ms);

}  // namespace radio::cluster
