# WO-276 P2-b：IQ 宽带源接进主窗（同源对照，验收 ①）

日期：2026-11-30。同一输入：`evidence/2026-11-30-onair-samples/` 的 dmr.cs8
（cs8、2.4 MS/s、422.082 MHz，md5 `bac29c41119c62b77057504b6017419c`）。

## 两侧怎么跑

| 侧 | 命令/设置 |
|---|---|
| radio-suite | `radio-suite.exe --mock --iq-file <dmr.cs8> --iq-rate 2400000 --iq-center 422082000`（`--iq-*` 写入 iq/* 设置，`--iq-off` 清除） |
| OnAir 4.7.0 | `OnAir.exe --no-first-run --file <dmr.cs8 的副本> --rate 2.4 --freq 422.082 --dvb --shot <png> --shotdelay 10`（`--rate/--freq` 必须是 raw 头文件的参数来源，文件名不带 token 时它是唯一通道） |

## 截图

- `radio-suite-iq-dmr.png`：首版（默认 dB 窗 −110…−20），底部横轴
  420.882 / 421.482 / 422.082 / 422.682 / 423.282 MHz，RBW 1.17 kHz/点
  （= 2.4 MS/s ÷ 2048 复数点），DMR 突发竖条清晰。
- `radio-suite-iq-dmr-contrast.png`：IQ dB 窗改 −80…−10 后（initIqFromSettings
  里设的显示层参数），突发呈橙红、噪声底居中。
- `onair-iq-dmr-small.png`：OnAir 同文件 2.4 Msps @ 422.082 MHz 的截图
  （原图 12 MB 未入库，可由上面的命令再生）。

## 对照结论

| 项 | radio-suite | OnAir | 判定 |
|---|---|---|---|
| 突发位置 | 421.9 / 422.15 / 422.55 / 422.75 MHz 附近 | 同位置 | 一致 |
| 横轴口径 | 全带 中心±fs/2（420.882–423.282） | 421.0–423.0（内部收边 ~1.7/2.4） | 口径差，非错误 |
| RBW | 1.17 kHz/点（2048 点 @2.4M） | 2.02 kHz/px | 数量级一致（列宽不同） |
| dB 绝对刻度 | 噪声底 ≈ −41 dB（满幅复指数 = 0 dB 的幅度谱） | ≈ −100 dB（其显示口径） | **口径不同，只比形状不比绝对值** |
| 瀑布配色/对比 | 可调（dB 窗） | 白-蓝-红三段色标 | 观感差距主要在配色/色标，已列 P1-b/后续 |

## 未验（显式）

- 悬停光标读数在 IQ 口径下的实测帧（代码同一条 drawOverlay 路径，未截帧）。
- rtl_tcp 真电视棒（无硬件）。
- OnAir 侧截图是 4K 原图缩到 1240 宽，文本细节可能失真。
