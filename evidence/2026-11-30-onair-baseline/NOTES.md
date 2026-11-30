# 2026-11-30 · WO-276 P1 第一轮：OnAir vs radio-suite 频谱/瀑布基线

## 装置

- OnAir 4.6.0 windows-x64（官方发布件），信号源 = 内置 `Synthetic test signal (DJI drones)`，
  522.000 MHz，8 symbols / 20 MHz，采样 20 Msp/s，运行中（`onair-baseline.png`）。
- radio-suite：main `873adbf` 桌面构建，`--mock` 链路（合成谱），`radio-suite-baseline.png`。
- 两图均按窗口截图原尺寸保存；**本轮没有同源 IQ**，所以只比"可读性层"，
  抽稀/峰保持/动态范围等算法差异留到拿到 files.on-air.dev 的样本再比。

## 可量化差异（与信号无关的 UI 层）

| 项 | OnAir | radio-suite 现版 | 判定 |
|---|---|---|---|
| dB 刻度/网格 | 有：左侧 -60…-110、10 dB 一格、横竖网格线 | **无**（只有波形） | 缺 |
| 分辨率标注 | 有：`RBW 2.44 kHz/point`、`11.9 kHz/px` | 无 | 缺 |
| 色标 colorbar | 有：右侧 -66…-121，标 min/max | 无 | 缺 |
| 时间轴 | 有：瀑布左侧"秒前 4…16" | 无 | 缺 |
| 频率轴 | 有：每 2 MHz 主刻度 | 有（PR #64 口径） | 平 |
| 峰值标记 | 有：`★ 518.7560 MHz (20 MHz)` 光标读数 | 无 | 缺 |
| 信号渲染 | 平顶块 + 细噪底纹理 | 平滑峰（合成源不同，本轮不可比） | 待同源 IQ |

## 第一轮结论

1. 肉眼上的"他们的更好看"，**大头在可读性层**（刻度/网格/RBW/色标/时间轴/光标），
   这些是绘制参数，不依赖他们的算法，也不涉许可——自己补即可，预计 `WaterfallWidget`
   与 `dsp::SpectrumAnalyzer` 各加几十行。
2. 算法层（多 bin→像素抽稀、峰保持衰减、dB→色 LUT、GPU 上传节奏）在**同源 IQ** 下才谈得上比较；
   下一步：从样本库取一段 cu8（短波/SSB 优先），OnAir 用 `IQ recording file` 源，
   我们这边等 `IIqSource`（WO-276 P2）落地后同参出图。
3. 他们的 GPU LDPC/ImGui 栈与本仓无关，按 WO-276 §1 不引入。

## 复现

- OnAir：解压发布件 → 起 `OnAir.exe` → 信号源选 Synthetic test signal → 按开始 → 窗口截图。
- 本仓：`PATH=<Qt bin> radio-suite.exe --mock` → 窗口截图。