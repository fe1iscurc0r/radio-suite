// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · cluster/band_map.h — band-map 聚合（DX Cluster + POTA 合并去重）
//
// 纯函数，无网络无 GUI，供面板与单测共用。合并多源点报为一份按新→旧排序、
// 去重的列表；可按波段/最低信号过滤（band 名来自 core::bandFor 口径）。
#pragma once

#include <QList>
#include <QString>

#include "cluster/dx_spot.h"

namespace radio::cluster {

// 合并任意数量来源列表 → 去重（按 spotted+freq+spotter 视为同一条，保留更新
// 的 received 时刻）→ 最新在前。
QList<DxSpot> mergeSpots(const QList<QList<DxSpot>>& sources);

// 取点报的 ADIF 波段名（14074kHz→"20m"；无对应火腿段返回空）。
QString spotBand(const DxSpot& spot);

// 过滤：band 为空=不过滤；max_age_s>=0 时丢弃比这更旧的点（按 now_epoch_ms）。
QList<DxSpot> filterSpots(const QList<DxSpot>& spots, const QString& band,
                          qint64 now_epoch_ms, int max_age_s);

}  // namespace radio::cluster
