# OnAir 样本库对照用素材（WO-276 P2 验收 ①）

下载日期：2026-11-30。来源：OnAir 官方样本站 https://files.on-air.dev/ （站内
声明为 OnAir 的信号样本库，样本页标注采样率/中心频率/格式）。

## dmr.cs8

| 项 | 值 |
|---|---|
| 样本页 | https://files.on-air.dev/sample/ddcb5f3bd624c65346b37e5250274042 （标题 DMR，备注 CSBK） |
| 直链 | https://files.on-air.dev/download/9fc1ddfd56e9420d67c6faf88cacc899 |
| 文件名（服务端 Content-Disposition） | dmr.cs8 |
| 大小 | 93,929,472 字节（= 服务端 Content-Length，完整） |
| md5 | `bac29c41119c62b77057504b6017419c` |
| 格式 | cs8（raw，2 字节/复样本，有符号） |
| 采样率 | 2.4 MS/s（样本页标注） |
| 中心频率 | 422.082 MHz（样本页标注） |
| 时长 | 93,929,472 / 2 / 2.4e6 ≈ 19.57 s |

未入库（94 MB 二进制不进 git）。复核方法：重下后比 md5；IqFileSource 按
`.cs8` 扩展名识别格式，采样率/中心频率通过 `setSampleRate/setCenterFrequency`
摆到样本页标注值。

## 用途

WO-276 P2 验收 ①：「样本库文件回放，频谱与 OnAir 截图同参数对照」。
本文件是同一输入源的素材；本仓库已完成文件解析与幂等回放（见 test_iq.cpp），
与 OnAir GUI 的同参截图对照在 P2-b（IQ 接线进主窗）后做，届时两侧都读这份
dmr.cs8、都设 2.4 MS/s @ 422.082 MHz。

## 其它候选（未下载，按需）

| 名称 | 格式 | 大小 | 采样率 | 中心频率 |
|---|---|---|---|---|
| SSB | cs8 | 200,937,744 | 样本页未记（下载前需再看） | 未记 |
| NFM | cs8 | 205,341,696 | 未记 | 未记 |
| Analog TV | cs8 | 196,975,296 | 未记 | 未记 |
| HFDL Reference | SigMF（cf32_le） | data 176,302,224 + meta 420 | 384 kHz | 13.310 MHz |

HFDL 的 `.sigmf-meta` 已核（core:datatype=cf32_le、core:sample_rate=384000、
captures[0].core:frequency=13310000），可直接检验 `.sigmf-data` 解析路径。
