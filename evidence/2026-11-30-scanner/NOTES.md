# WO-276 P5：IQ 预设信道扫描（2026-11-30）

## 交付内容

- `dsp/iq_scanner.*`：对一段 cf32 IQ 做一次 FFT，按预设信道的中心/带宽积分平均功率、
  相对全带宽噪声底估 SNR、找信道内峰值偏移；带外信道明确 `in_band=false`。
- `app/scanner_workbench.*`：选 IQ 文件（cu8/cs8/ci16/cu16/cf32/sigmf-data/wav）、
  设采样率/捕获中心、编辑预设信道，表格显示功率/SNR/峰值；主窗状态栏「扫描器」入口。
- 样本 `scanner-demo.cs8`：8,192 字节，2.4 MS/s，双音 −300 kHz/+500 kHz，
  md5 `d434fcab7e46cfd3176eaf9e8544b234`。

## 验收

- `[dsp][scanner]` 2 例 / 15 断言：双音信道检测、空信道不检测、带外不检测、
  峰值偏移、重复扫描逐值确定。
- `[ui][scanner]` 1 例：文件→扫描→表格 A/B 打勾、empty 不打勾、outside 显示 —。
- 全量 ctest **314/314**（本机 MSVC Release）。
- 实窗 `scanner-dialog.png`：A ✓（SNR 14.5 dB，峰值 −300.0 kHz）、
  B ✓（SNR 21.2 dB，峰值 +499.8 kHz）、empty 2.2 dB 不检测、outside —。

## 未做

- APRS 地理地图复用（本批只做频率信道扫描表；地图不承担频谱检测）。
- 实时 rtl_tcp 扫描、自动跳频/驻留时间、盲信道列表。
