// SPDX-License-Identifier: AGPL-3.0-or-later
// WO-275 §17 W7.5：sidecar 版本哨兵（纯函数，可单测）。
//
// 本仓当前**没有**启动 rigplane 的代码——apps/spike 只连一个已在 :8490 跑着的
// 外部 sidecar（transport_pybridge 起的是 rsba1-core Python 桥，不是 rigplane）。
// 所以哨兵落在"连上后从 hello 帧读到的版本"上；真正的 sidecar 生命周期管理
// 另立新工项，见 docs/WO-275-roadmap.md §17.3 注。
#pragma once

#include <QString>

namespace radio::spike {

// 本仓已核对过的 rigplane 基线（2026-12-15 按 #4352 复测 + /api/v1/ws、
// scope v2 契约核对确定）。文档出处：docs/engine/rigplane-api-notes.md
inline constexpr int kSidecarBaselineMajor = 3;
inline constexpr int kSidecarBaselineMinor = 6;
inline constexpr int kSidecarBaselinePatch = 5;

// hello 帧里的版本是否达到已核对基线。
// 解析不出版本号也返回 false —— 宁可报错，不要静默假设兼容。
bool sidecarVersionSupported(const QString& version);

// 给状态栏用的一句话：兼容则空串，否则说明差异。
QString sidecarVersionWarning(const QString& version);

}  // namespace radio::spike
