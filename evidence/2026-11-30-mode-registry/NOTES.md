# WO-276 P3：表驱动模式注册表（2026-11-30）

## 交付内容

- `apps/desktop/modes/mode_registry.*`：纯 C++ 注册表（线程安全、稳定 id、注册顺序快照、
  重复/空 id 拒绝、运行时 register/unregister）。结构参考 OnAir 的 ModeTuning/registry
  思路，**实现原创，不复制上游代码**。
- 内置 11 项：6 个 CI-V 电台模式（LSB/USB/AM/CW/FM/WFM）+ 5 个工作流
  （FT8/APRS/SSTV/DTMF/CW Keyer）。电台模式有 `civ::Mode` 投影；工作流/dummy
  明确没有，绝不会被 cast 成 CI-V 命令。
- `MainWindow::buildModeRow()` 从注册表生成电台模式按钮；`mode_vals_` 也来自表，
  回读同步逻辑不变（仍按按钮自己的制式值比，不拿下标当枚举）。
- `app/mode_buttons.*` 从同一注册表生成五个工作流大按键；MainWindow 只保留薄适配层
  （FT8/APRS 原有 toggled 面板逻辑、SSTV/DTMF/CW 原有对话框）。
- `MainWindow::activateMode(id)` 统一分发；`ModeAction::None` 是 dummy/插件的安全空动作。

## 验收

- **全量 ctest 304/304**（本机 MSVC Release）。
- 新增 `[modes][registry]` 3 例：内置覆盖/CI-V 投影、dummy 注册可见可删、重复/空 id 拒绝。
- 新增 `[ui][modes]` 1 例：运行时只登记 `test.ui-dummy`，同一个
  `makeWorkflowModeButtons()` 工厂就生成 Dummy 按钮（数量 +1、文字/tooltip 正确），
  证明选择器不是硬编码。
- 桌面实窗 `main-window.png`：六个电台模式按钮与五个工作流大按键外观/顺序保持；
  Computer Use 点 FM → LCD 立即变 `FM/0` 且 FM 单选保持；点 FT8 大按键 → 独立
  `FT8 本机解码 — radio-suite` 窗口出现。

## 未验

- 手机端实机帧（设备不在线）；同一 buildModeRow/buildBigButtons 代码会编入安卓，但未截帧。
- 新注册模式的“解调实现”不在 P3 范围（P3 只证明表驱动入口成立）。
