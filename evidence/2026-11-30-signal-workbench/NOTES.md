# WO-276 P4：数字信号工作台（2026-11-30）

## 交付内容

- `libs/dsp/dsp/digital_signal.*`：可复现的 BPSK/QPSK 矩形符号合成（AWGN、载频频偏、
  初相位、seed 固定）。
- `libs/dsp/dsp/signal_quality.*`：
  - 二阶/四阶相位增量估计载频频偏（避免周期符号的最高 FFT 谱线骗人）；
  - 二相/四相矩相位恢复 + 45° 网格候选旋转消除 QPSK 坐标轴/对角模糊；
  - EVM、EVM 推导 SNR、相位误差 RMS、锁是否、0..100 质量分、归一化星座点。
- `app/constellation_widget.*`：QPainter 星座画布（I/Q 轴、网格、理想点、实测点、
  LOCK/SEARCH），DSP 不在 paintEvent 内跑。
- `app/signal_workbench.*`：QPSK/BPSK、采样率、每符号采样数、输入 SNR、载频频偏可调；
  实时显示质量分/SNR/频偏/EVM/相位误差。主窗状态栏新增「信号工作台」入口。

## 验收

- `[dsp][quality]` 5 例 / 28 断言：QPSK 四相+频偏、BPSK、SNR 阶梯单调、
  非法输入、噪声-only 不锁。
- `[ui][quality]` 2 例 / 270 断言：QPSK 四簇与 SNR 降低质量分下降、BPSK 两簇。
- 全量 ctest **311/311**（本机 MSVC Release，含 P3 模式注册表）。
- 实窗 `workbench-dialog.png` / `workbench-overlay.png`：QPSK 四簇清晰可分；
  30 dB 合成输入实测 LOCK、质量分 91.7、SNR 27.6 dB、频偏 999.6 Hz、
  EVM 4.2%、相位误差 RMS 2.0°。

## 明确未做

- 实时 `IIqSource`/麦克风/50003 输入、盲定时恢复、自适应载波环；
- 手机端入口/真机帧；
- 与 OnAir 工作台的逐项 UI 对齐（本批只取“质量分+星座+读数”最小闭环）。
