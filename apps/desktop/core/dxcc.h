// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · core/dxcc.h — 呼号→DXCC 实体（内嵌 ARRL 2026-01 现行进表）
//
// 表来自 tools/gen_dxcc_table.py 生成的 dxcc_table.inc（数据源 k0swe/dxcc-json，
// 与 ARRL Current/Deleted 2026-01 核对；prefixRegex 为锚定大写全呼号匹配）。
// 口径：正则匹配是**候选判定**——共享分配（3D2=斐济+罗图马、VP6=皮特凯恩+迪西）
// 会多义，此时返回全部候选且 definite=false。官方裁决永远以 LoTW/俱乐部为准，
// 这里只给「已通≈N」的工作计数。
#pragma once

#include <QVector>
#include <QString>

namespace radio::core {

struct DxccMatch {
  int code = 0;        // ADIF DXCC entity code；0=未名
  QString name;        // 实体名（ARRL 大写惯写）
};

struct DxccResult {
  QVector<DxccMatch> candidates;  // 全部正则命中（可能为空）
  bool definite = false;          // 恰一个命中
  DxccMatch best() const { return candidates.size() == 1 ? candidates.first() : DxccMatch{}; }
};

// 全呼号（含 / portable 形态）匹配内嵌表。call 会先转大写。
DxccResult dxccForCall(const QString& call);

}  // namespace radio::core
