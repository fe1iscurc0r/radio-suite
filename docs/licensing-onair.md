# OnAir 代码并入登记（GPL-3.0-or-later → 本仓 AGPL-3.0-or-later）

上游：https://github.com/adswill/OnAir （OnAir by Kristijonas Adomaitis，© 2026 及
OnAir contributors）。许可：**GPL-3.0-or-later**。

## 法律口径（一次性）

- GPLv3 §13 允许把 GPLv3 代码与 AGPLv3 代码组合成一个整体，组合结果按 AGPLv3
  分发（单向兼容）。本仓 LICENSE 保持 AGPL-3.0-or-later。
- 每一件并入物都带：① 源文件 SPDX 与「port 自 …」出处行；② 本文件与 NOTICE.md
  的登记；③ §7(b) 附加署名：**Based on OnAir by Kristijonas Adomaitis -
  https://on-air.dev**。
- 不使用 OnAir 的名称与 logo 作为本产品标识。
- 纯协议事实（如 rtl_tcp 的线格式）按事实引用，不复制代码；出处写在对应头文件。

## 并入清单

| 件 | 上游文件 | 本仓落点 | 形态 |
|---|---|---|---|
| 瀑布色标 stop 表 + Turbo 多项式 | `app/gfx/colormap.h` | `apps/desktop/app/waterfall_colormap.h` | 表/公式移植；只取 9 张表，去掉自定义渐变与亮度对比度结构 |
| rtl_tcp 线协议事实（12B RTL0 头 / 5B 大端命令 / 裸 cu8） | （第三方 osmocom rtl-sdr `src/rtl_tcp.c`，非 OnAir） | `apps/desktop/iq/rtl_tcp_proto.h` | 仅协议事实，无代码复制 |
| specwin 显示窗（5 窗 unit-RMS + ENBW 表） | `core/src/dsp/zoom_spectrum.cpp` L18–62（上游 `d751df2`，2026-12-16） | `libs/dsp/dsp/specwin.h` | 纯函数移植；Hann 改走同一周期余弦和路径（上游走其 spectrum.cpp 助手），去对 `dsp_compat.h` 依赖；`IqSpectrumAnalyzer::setWindowType` 消费，读数口径（相干增益 dBFS）保持本仓不变 |

## 未并入（明示）

- ImGui/GLFW/自绘 gfx 应用栈、392 个模式解码器、SoapySDR 绑定、插件 SDK、
  Rust 协议层、专利语音编解码（AMBE/HDC）。
