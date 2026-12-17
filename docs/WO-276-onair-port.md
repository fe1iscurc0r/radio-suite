# WO-276 · 接入 OnAir 清单（移植优先版，2026-11-27 起）

> 前提：师傅判定「自己重写的效果不如 OnAir 原版」。本单因此**以移植为主、重写为例外**，
> 但只移植**自包含的算法与渲染件**，不搬它的 ImGui/GLFW 应用栈。
> 目标仓：radio-suite（AGPL-3.0-or-later）。上游：adswill/OnAir（GPL-3.0-or-later）。

## §0 许可口径（每批 PR 的硬门槛）

- **GPLv3 §13 单向兼容**：GPLv3 作品可以与 AGPLv3 作品链接/合并，合并整体按 AGPLv3 走；
  反向不允许。我们本就是 AGPL，因此**可以合法移植**。
- 每个移植件必须同时具备：
  1. 源文件保留 `SPDX-License-Identifier: GPL-3.0-or-later` 与原作者版权行；
  2. `NOTICE.md` 增条目：上游仓库 + 文件路径 + 取用时的 commit；
  3. About/许可页保留 OnAir 的 §7(b) 署名行
     `Based on OnAir by Kristijonas Adomaitis - https://on-air.dev` 并致谢贡献者；
  4. `docs/licensing-onair.md` 登记「文件 → 上游 commit → 改动摘要」。
- **不拿**：OnAir 名称与 logo（商标不在 GPL 内）；语音编解码（AMBE/HDC 专利，且上游也不随包）；
  `THIRD_PARTY.md` 中任何非 GPL 兼容部件。
- 上游有 ARGUS 代码溯源扫描：保留声明与署名不是道义，是硬要求。

## §1 移植原则

- **只拿自包含件**：一个文件（或一小簇）+ 明确输入输出 + 能写同源回归，才允许 vendor。
- **不搬应用栈**：ImGui、GLFW、他们的 `gfx.h` 抽象一律不引进；渲染在我们 Qt 的
  `WaterfallWidget` 里做，只搬算法与参数。
- **同源回归**：每件都要有可复跑对照（他们的生成信号或 `files.on-air.dev` 公开 IQ 样本），
  不许「看起来一样」。

## §2 批次

### P1 频谱 / 瀑布（师傅点名，先做）

| 项 | 内容 |
|---|---|
| 拿什么 | `core/src/dsp/` 里频谱相关：FFT 窗与尺寸、多 bin→像素抽稀策略、峰值保持/衰减；颜色映射表（LUT） |
| 怎么拿 | 抽稀与峰保逻辑按原样移植进 `libs/dsp`；LUT 若为第三方色表按色表自身许可；渲染用 QtGL 重画（不搬 heatmap 绘制栈） |
| 验收 | ① 同源 IQ 同一参数下：dB→色查表逐点一致；抽稀结果逐 bin 一致；② 帧率不低于现版；③ 峰值保持衰减曲线数值对照 |
| 先做 | **基准对比实验**：拿样本库一段 IQ，记录两边参数（FFT 尺寸/重叠/窗/动态范围/抽稀），把差距量化成表，再决定移植哪几件 |

**P1 落地状态（2026-11-30）**

| 件 | 状态 |
|---|---|
| 可读性层（P1-b） | 已合（#85）：dB 网格/标尺、RBW、色标、时间轴、频率口径、hover 读数 |
| 同源基准（P1-a） | 已做（`evidence/2026-11-30-onair-baseline/`、`evidence/2026-11-30-iq-ui/`）；差距主要是配色/色标，不是抽稀算法 |
| 色标（P1-c） | 本批：`apps/desktop/app/waterfall_colormap.h` 移植 OnAir 9 张 stop 表 + Turbo 多项式（§13 并入，NOTICE/licensing-onair.md 登记）；GL 侧改 256×1 LUT 纹理，色标条同源；设置键 `ui/waterfall_map`（默认 classic） |
| 抽稀/峰保 | 窗归一已对齐（2026-12-17）：`libs/dsp/dsp/specwin.h` 移植 OnAir specwin（5 窗 unit-RMS + ENBW 表，§13 并入已登记），`IqSpectrumAnalyzer::setWindowType` 接入；本仓 dBFS 读数口径不变（相干增益归一），344 用例全绿。bin→列抽稀（MainWindow 按列区间取 max）与峰保衰减语义与 OnAir 一致，判定**不再欠逐 bin 移植**；残余：窗型默认 Hann、UI 未开切换入口（按需再加）。OnAir 的 zoomfft/CIC 抽取流水线属大件，仍按 §1 不并 |

### P2 IQ 源与录制格式（接电视棒的前提）

| 项 | 内容 |
|---|---|
| 拿什么 | 文件源解析：cs8 / cu8 / cf32 / ci16 / cu16 / SigMF / 双声道 WAV |
| 自己写 | `IIqSource` 抽象（块流 + 中心频率/采样率/格式/时间戳），与现有 `IAudioLink`/`ICivTransport` 同构；`rtl_tcp` 源（TCP、零驱动） |
| 验收 | ① 样本库文件回放，频谱与 OnAir 截图同参数对照；② rtl_tcp 空口 30 分钟无丢块、无重排错误；③ 回放结果幂等（连跑 3 次逐 bin 一致） |

**P2 落地状态（2026-11-30）**

| 项 | 状态 |
|---|---|
| 文件源 | 已实现：cu8/cs8/ci16/cu16/cf32（大小端）、`.sigmf-data`+`.sigmf-meta`、双声道 WAV（PCM16/float32）。`apps/desktop/iq/iq_file_source.*` |
| IIqSource | 已实现：`apps/desktop/iq/iq_source.h`（块流 + 时间戳/序号 + 采样率/中心频率），与 `IAudioLink`/`ICivTransport` 同构 |
| rtl_tcp 源 | 已实现：`apps/desktop/iq/rtl_tcp_source.*`（异步 open → RTL0 握手 → 0x01/0x02/0x03；协议常量见 `rtl_tcp_proto.*`）。主窗接线见 P2-b |
| 主窗接线（P2-b） | 已实现：`MainWindow_iq.cpp`（读 iq/source 或 `--iq-file/--iq-rtl/--iq-rate/--iq-center/--iq-off`）、`IqSpectrumAnalyzer` 双边谱、`WaterfallWidget::setRfCenter` 横轴改 RF（列 0 = 中心−fs/2）。点击谱区只报频率，**不联动调谐**（IQ 源不是当前受控电台） |
| 验收 ③ | 已验：`tests/test_iq.cpp` 合成 cs8 文件连跑 3 次，逐 bin 浮点全等 |
| 验收 ② | 未验：无电视棒硬件；命令/数据通路用同线程假服务器做了往返用例 |
| 验收 ① | **已做（P2-b）**：同文件、同 2.4 MS/s @ 422.082 MHz，两侧截图对照见 `evidence/2026-11-30-iq-ui/`（突发位置一致；dB 绝对口径不同，只比形状） |

### P3 模式注册表

| 项 | 内容 |
|---|---|
| 拿什么 | `core/src/engine/modes.*` 的表结构（一行一种模式：名称/族/带宽/解调入口/测试信号） |
| 怎么拿 | 移植**表结构与注册 API**，不搬 392 个解码器；现有 FT8/APRS/SSTV/DTMF/CW 先迁表 |
| 验收 | ① 迁移后全量 ctest 绿；② 新增一个 dummy 模式仅靠表登记就出现在选择器（证明表驱动成立） |

**P3 落地状态（2026-11-30）**

| 项 | 状态 |
|---|---|
| 注册表 | 已实现：`apps/desktop/modes/mode_registry.*`（稳定 id、族/动作/带宽/采样率/默认频率/测试信号；运行时 register/unregister；重复/空 id 拒绝） |
| 电台模式行 | `buildModeRow()` 与 `mode_vals_` 改从注册表生成（6 个 CI-V 模式）；`RadioState.mode` 回读同步保持原口径 |
| 工作流入口 | FT8/APRS/SSTV/DTMF/CW 五个大按键改由 `app/mode_buttons.*` 从同一表生成；`MainWindow::activateMode(id)` 薄适配到原有面板/对话框 |
| dummy 验收 | `[ui][modes]`：只 `registerMode("test.ui-dummy")`，同一按钮工厂即生成 Dummy（+1、文字/tooltip 正确） |
| 全量回归 | 本机 **304/304**；实窗点 FM→`FM/0`、点 FT8→独立面板出现（`evidence/2026-11-30-mode-registry/`） |
| 许可 | 结构参考 OnAir `ModeTuning/registry` 思路，实现原创、无代码复制；不新增许可依赖 |

### P4 信号工作台最小版

- 质量分（lock/SNR/频偏）、BPSK/QPSK 星座图、测量读数；从 `analysis_tabs.cpp`/`plot.cpp` 取思路，自己实现。
- 验收：合成信号下星座图肉眼可分四相、质量分随 SNR 单调。

**P4 落地状态（2026-11-30）**

| 件 | 状态 |
|---|---|
| 合成信号 | `dsp/digital_signal.*`：BPSK/QPSK 矩形符号 + AWGN + 频偏/初相，seed 可复现 |
| 质量分析 | `dsp/signal_quality.*`：二阶/四相相位增量测频偏、矩估计+45° 候选旋转恢复相位、EVM/SNR/相位误差/锁/0..100 质量分/星座点 |
| 星座 UI | `app/constellation_widget.*`：QPainter 网格/理想点/实测点/LOCK；DSP 不在 paintEvent |
| 工作台 | `app/signal_workbench.*`：调制/采样率/sps/SNR/频偏可调，实时读数；主窗状态栏入口 |
| 验收 | 全量 **311/311**；实窗 QPSK 四簇、质量分 91.7、SNR 27.6 dB、频偏 999.6 Hz、EVM 4.2%（`evidence/2026-11-30-signal-workbench/`） |
| 未做 | ~~实时 IIqSource/麦克风/50003 输入~~ **已接实时 IQ 源**（2026-12-16，见下）；仍未做：盲定时恢复、自适应载波环、手机端帧 |
| 实时化（P4/P5 共用，2026-12-16） | 新增取数核 `app/iq_live_feed.{h,cpp}`：把主窗 `iqTick` 的语义（按墙钟预算取块、只保留最新窗、断链冻屏不造假谱、**如实计数丢块/丢样本**）抽成 `dt` 入参的确定性 `pump(dt_ms)`，于是实时链路第一次可离线复跑断言。工厂 `createIqSourceFromSpec()` 与主窗同口径（`rtl:host:port` / `file:路径`）。判据：`[iq][live]` 6 用例 31 断言，其中 **合成 QPSK → 切块灌实时核 → 取实时窗 → 分析器仍判 LOCK 且质量分 > 50**；UI 侧 2 用例钉「默认文件/合成档、不悄悄挂实时定时器」。 |

### P5 扫描器

- 频道扫描（scan tab 思路）+ 现有 APRS 地图复用；验收：样本 IQ 上扫出预设频道列表。

**P5 落地状态（2026-11-30）**

| 件 | 状态 |
|---|---|
| 扫描核心 | `dsp/iq_scanner.*`：一次 FFT 后按预设中心/带宽积分功率、噪声底 SNR、信道内峰值；带外显式标注 |
| 文件工作台 | `app/scanner_workbench.*`：IQ 文件/采样率/中心频率/预设信道可编辑，表格出功率/SNR/峰值；主窗状态栏入口 |
| 验收 | 全量 **314/314**；实窗 A/B 双音打勾、empty 不检测、outside —（`evidence/2026-11-30-scanner/`） |
| 未做 | ~~APRS 地理地图复用~~ **已接**（2026-12-17）；~~实时 rtl_tcp 扫描~~ **已接**（2026-12-16 连续扫描档，复用 `IqLiveFeed`）；~~自动跳频/驻留时间~~ **已接**（同日，见下） |
| APRS 地图复用（2026-12-17） | 预设信道行支持可选尾部「纬度 经度」（十进制度，越界整行不收——不编造坐标）；扫描器加「在地图上标注带位置的信道」按钮，把带位置的信道推到主窗 APRS 地图标注层（`AprsMapWidget::ScanMarker`：命中=橙色环、未命中=灰虚线环，与台站层独立）。无地图面板时按钮禁用并说明，不假装能标。判据：`[ui][scanner]` 4 新用例（解析越界拒收、无图禁用、只推带位置信道、离屏渲染冒烟），全量 **348/348**。OnAir 的 `pos_predict`/`derived_kin`/`rangeplot` 等地图件绑飞机栈（TrackHub/ADS-B/ImGui），按 §1 不并入 |
| 自动跳频/驻留（2026-12-16） | 纯策略 `app/scan_hop_policy.{h,cpp}`：时间注入、不碰 socket。规则 = 带内检出取 SNR 最高者驻留；**驻留期内不抖**（别处冒出更强信号也不换，到期才重判）；无占用则按预设顺序轮询前进并回绕；全带外明说「跳了也看不到」而不给假目标。`IIqSource::tuneTo()` 新增（默认 false），`RtlTcpSource` 仅在流态下发 `0x01` 且**成功才改 center 口径**；UI 在源不支持时标题写「未跳频」，不假装调过。判据：`[hop]` **7 用例 37 断言**；全量 **340/340**。 |

## §2b 与其它 lane 的交叉点（开工前先登记，别在同一段代码上打架）

| 交叉对象 | 争的是什么 | 现状与约束 |
|---|---|---|
| WO-275 **L7 引擎线**（rigplane sidecar） | `WaterfallWidget` 的显示管线 | P1-c 改了 GL 侧 256×1 LUT 纹理；L7 改的是 **spike 的 scope 帧解码**（`apps/spike/scope_wire.*`，v2 56B 头）。两者不共用解码路径，**当前不冲突**。若后续把主窗瀑布也改成吃 sidecar scope 帧，必须先回本表登记，再动 `WaterfallWidget` |
| **P4/P5 实时化**（本次）与主窗 `MainWindow_iq.cpp` | 取数与背压语义 | 语义**同源但代码未合并**：主窗 `iqTick()` 仍是自己一份实现。本次只新写 `IqLiveFeed` 供两台工作台用；把主窗也迁过来属重构，另开单，别顺手改（主窗那条有 30fps 显示预算与 `col_db_` 抽稀耦合） |
| `IIqSource` 消费侧 | 采样率与中心频率口径 | 实时档下采样率由**源**决定，UI 的采样率框在实时档必须禁用（已实现），否则用户会以为改了实际没改 |

### 明确不接

Docker headless / OnAir Web（我们 bus、rigctld、MCP、PWA 已覆盖）· 插件 SDK · Rust 协议层 ·
ImGui/GLFW/gfx 整栈 · 专利语音编解码 · 他们的遥测/上传服务。

## §3 风险登记

| 风险 | 影响 | 缓解 |
|---|---|---|
| 仓 1.1 GB，目录耦合深 | 抽取单件成本高 | 只按文件清单取，不 clone 全量；以 commit 定位 |
| 他们的「生成信号验证」≠ 空口 | 移植来的是纸面正确 | 每件附同源 IQ 回归；空口结论单独标 |
| 色表/LUT 许可 | 可能不是 GPL | 查色表来源；非兼容则换等价开源色表 |
| 驱动依赖（Zadig/WinUSB、Soapy） | 用户装不上 | rtl_tcp 优先，Soapy 后置且默认关 |
| ARGUS 溯源 | 漏署名会被追 | §0 四条作为 PR 模板 checklist |

## §4 顺序

`P1 基准对比 → P1 移植 → P2（并行备料）→ P3 → P4/P5 视收益`。
每批一个分支一个 PR，PR 正文必须贴 §0 的四项许可动作与同源回归输出。