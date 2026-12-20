// SPDX-License-Identifier: AGPL-3.0-or-later
// WO-275 §17 W7.5/W7.5a：sidecar 版本哨兵（纯函数，可单测）。
//
// 原落点在 apps/spike（当时唯一消费者是 spike）。W7.5a 起 sidecar 生命周期
// 也在 engine 层，主程序对话框同样要做版本判定，故上移到这里统一持有。
// spike 与本仓 UI 共用同一份基线常量——基线只有一处真相。
#pragma once

#include <QString>

namespace radio::engine {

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

}  // namespace radio::engine
