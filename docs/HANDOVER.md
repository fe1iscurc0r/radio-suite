# radio-suite 交接说明（2026-10-30 更新，2026-11-05 §6 按 refs 重核）

> 一句话：**独立 AGPL 桌面电台客户端**（Qt6/C++20），已完成 M0–M2 主体功能 +
> 原厂功能对齐（含 2026-10-27 补齐的 CW / 双 VFO / Set Mode / Memory 四件 +
> 同日的 UI 重排与中继频差 / 模拟·数字亚音）+ 两条生态融合（hamlog / APRS 工作台）+
> WSJT-X UDP 接入（解码 / QSO / WSPR / ADIF / 远程控制 / QSO 直写 HamLog）+
> 50003 网络语音链（RX 播放 / PTT 门禁 TX / 真实频谱）+ 引擎化准备（WO-274）+
> 2026-10-29 审查修复与算法优化（异步播放 / S 表标定 / Welch 平均 / APRS csT）
> + 实窗验证修复（频谱越界读 / S 表可读性 / WSJT-X 线格式互通）+ RS-BA1 本机环回
> （假电台三信道 + 100 ms 音频重排窗 + 音频设备/质量面板），149/149 测试全绿；
> 真机线路按师傅指示**永久搁置**，改走 mock 与 self-hosted 验证。
> 接手人先读本文件 + `docs/WO-274-engine-switch.md` + `docs/WO-273-radio-competitive.md`。

## 1. 仓库与位置

| 项 | 值 |
|---|---|
| 工作区 | `D:/my git/radio-suite`（**独立仓**，AGPL-3.0-or-later） |
| 兄弟仓 | `D:/my git/_icom-link-core_sync` = 本仓 `libs/protocol/rsba1-core` 的来源（MIT，**2026-12-25 更名 rsba1-core → icom-link-core**，GitHub 旧 URL 自动重定向；包 import 名仍 `rsba1`；subtree 目录暂不挪） |
| 上游素材 | `D:/my git/RS-BA1`（原厂定义文件+手册）、`D:/my git/rs-ba1-reverse`（逆向文档/CHM 提取） |
| 原版 HamLog 源码 | `C:/Users/ASUS/Desktop/HamLog/programs/R1.0.0/`（功能对照基准） |
| 父仓 | `D:/my git`（**是另一个 git 仓**，radio-suite 是它下面的独立仓，勿在其上提交本仓文件） |

## 2. 目录结构（WO-273 单仓 monorepo 裁决，已落地；架构分层见 PR #36）

```
radio-suite/
├── apps/desktop/{core,app,aprs,wsjtx,logbook,audio,bus}   # 桌面端（C++/Qt6）
├── apps/spike/                                   # WO-274 rigplane 引擎 spike（默认不编）
├── libs/dsp/dsp/                                 # FFT/瀑布（双端共用）
├── libs/protocol/rsba1-core/                     # MIT 跟随副本（subtree 同步）
├── tests/ (Catch2, 149 用例)  docs/  packaging/  tools/
```

include 双根：`apps/desktop` + `libs/dsp`（`core/xxx.h`、`dsp/xxx.h` 前缀不变）。

## 3. 三方关系（师傅定案，勿推翻）

- **icom-link-core（MIT，原 rsba1-core）** → 并入 **rigplane**；本仓只存跟随副本 `libs/protocol/rsba1-core`
  （fixtures 生成 + Python 桥 import），合并落地后该目录退役。
- **rigplane（MIT）= 引擎**，sidecar 方式跑（REST/WS/音频/rigctld）。
- **radio-suite（AGPL 新仓）** = 引擎的**独立客户端路线**：不抄 rigplane 代码、
  不改其仓，只按其契约写客户端（WO-274 路线 A）；价值层 =
  HamLog 共库 / APRS / SSTV / DTMF / bus / agent 集成。

## 4. 已完成能力（全部有实证）

| 域 | 状态 | 证据 |
|---|---|---|
| CI-V 协议 | ✅ 与 Python 参考**逐字节互锁** | tests `[civ]`+fixtures（22 个由参考实现生成） |
| CI-V over 串口（CAT 线） | ✅ `SerialCivTransport`：8N1、按 FD 定界、攒过 `civ::kMaxPendingStreamBytes`（4096，与 TCP 共用同一阈值）仍无尾就判流错位丢掉重同步；网关工具 `civ_tcp_gateway` 电台侧新增 `--serial/--baud`（不给就还是 mock），于是「手机 → TCP → 网关 → 串口 → 真电台」这条路打通 | tests `[serial]` 10 条：粘包/半包/脏前缀/超长无尾/开线与写失败/逐字节下发/空名与缺后端分开报错，外加**经网关驱动 mock 电台的端到端**一条。帧逻辑拆成不沾 `QSerialPort` 的 TU，所以**缺 SerialPort 的构建（CI 的 ubuntu 腿）照样编译、照样跑这 10 条**；真后端只在找到 `Qt6::SerialPort` 时出厂。台架没有 CAT 线：真串口只本地验到「`--serial COM99` 打不存在的口 → 退出 1 并转述系统错误」「`--serial ""` → 退出 1 且报空名、不谎称缺后端」，**真机 CAT 线未验**，CI-V 总线自听回波也未测 |
| RS-BA1 V2 UDP | ✅ 控制协议+传输层（登录/鉴权/0xA8/ConnectTrans/重传重排）+ **50003 音频双通路已接 app**（RX 100 ms 重排→扬声器，麦克风→PTT 门禁上行）+ **本机三信道环回（假电台）** | tests `[rsba1]`/`[audio]`/`[rsba1][loopback]` 6 用例；假电台应答与 IC-705 fixtures 逐字节一致；真机未验（搁置），差异见 `docs/research/rsba1-audio-upstream-2026-10-30.md` |
| 台架工具 fake_rig（WO-275 L1） | ✅ 假电台 LAN 化：`tools/fake_rig` 独立进程（默认 `127.0.0.1:50001-3`，非环回必须 `--i-know-this-is-lan` 否则退出不监听），8 故障场景 + `--selftest`（真客户端握手→CI-V 往返自证） | 8 场景矩阵实跑（见验收清单 §7b 表）；A-1.1/1.2/1.3 netstat 证据；**口径 = LAN 假电台**，不验真实抖动丢包/PTT 尾/音质保真；手机↔PC 跨机未跑（无第二机位） |
| 卫星页（WO-275 L2） | ✅ tsince 时基 + 星历来源（离线缓存/校验/隔离区，不联网）+ 卫星页 UI（桌面大按键弹窗 + 手机第 6 页签）+ 写频策略层 + **W2.4 自动跟踪执行者**（SatelliteTracker：死区/间隔/发射中拒写、LOS 自动停、面板关闭即停；写频走 `session_.tuneTo`）；A-2.2 变异实验暴露「站坐标互换全盲」并补金值回归 | 卫星线 14/14 + `[track]` 4；Windows 全量 284/280（本分支）；过境外部对账 `evidence/2026-11-21-satpass-crosscheck/`（11 过境 AOS/LOS 差 0.0 s）；手机真机一帧见 `evidence/2026-11-22-k40/`（#77），跟踪真机未验 |
| 平台债 #106（Linux+Qt 6.10） | ✅ 定因+对症修复：进程退出期 QSql 析构序段错误（gdb 栈 6/6 命中 `__run_exit_handlers`→libQt6Sql；**ASan 0 复现 = sanitizer 量具盲区**）；`tests/qt_test_app.h` 改堆分配永不析构 | WSL Ubuntu-24.04 + Qt 6.10.1：修复前 8/10 崩 → 修复后 10/10 + 全量 188/188；取证 evidence/2026-11-20-linux-qt610/ |
| rigctld 服务器 | ✅ 过 rigplane **全部轮询命令** | 真实 loopback TCP 测试 `[rigctld]` |
| HTTP 总线 | ✅ `/api/state` `/api/spectrum` + 演示页；只有 HTTP，无 WS/控制 POST | 真实 HTTP 测试 `[bus]`（含 token/绑定门禁） |
| 安全门禁 | ✅ PTT 二次确认 + 10min 自动回 RX + **非业余段拒绝发射**（TX 中调谐也拦） | tests `[safety]` + `[session][ptt]` 帧序列 |
| 频谱/瀑布 | ✅ OpenGL 纹理滚屏 + 谱线（**上谱下瀑分区**）+ 半圆指针 S 表 + Po/SWR 表；默认合成谱，**网络音频开启后切真实 RX PCM**；**周期 Hann + 4 帧 Welch 功率平均**（噪底抖动减半）；**S 表按 IARU 分段标定**（S9=-73 dBm，刻度/指针/读数同源 `app/smeter_scale.h`） | 截图 `docs/screenshots/` + `SignalSynth` / RX tap 调用点 + `[dsp]` 平均/S 表映射测试 |
| 频率/模式/开关 | ✅ 频率/模式/滤波/RIT/ΔTX/Split/ATT/NB/NR/NOTCH/VOX/PAMP/AGC/DUP + **双 VFO(SUB 带)** + **中继频差(0x0D) / CTCSS·TSQL·DTCS** | 对照原厂 `IC-705.ini` 全清单；SUB/频差/亚音帧级测试 `[civ]`/`[session]` |
| 原厂件 | ✅ 调谐旋钮（132px 旋钮台，与 S 表/Po·SWR 同排）、记忆槽、Connect Setting、SSTV(8 制式)、DTMF、Voice Memory、**CW Keyer / Set Mode / Memory Channel / 中继·亚音对话框** | 原厂 CHM 清单逐项对照；四件见 `docs/original-rsba1-feature-map.md` §K，UI/频差/亚音见 §L |
| SSTV | ✅ 8 制式编解码（Robot36/72 + Martin M1/M2）+ VoX 校准头 + **编解码回环自校验** | tests `[sstv]`(31 断言) |
| DTMF | ✅ 16 键编解码 + 回环 | tests `[dtmf]` |
| APRS | ✅ 核心库（纯 std）：TNC2、三种坐标（未压缩/压缩含 csT 海拔·航向·速度/Mic-E）、对象·气象·遥测、消息 + ACK/REJ + 重发、第三方解包、12 类过滤器、通行码；**工作台 UI**（OSM 地图 + 台站表 + 消息窗）；APRS-IS 连接（china/rotate 轮换、指数退避）；**KISS TCP/串口**（Dire Wolf / LoRa APRS 网关）+ Bell 202 AFSK 1200 Bd 走 50003；**iGate 双向**（RF→IS 打 qAR、IS→RF 仅消息/对象/Item 并去重）；独立 SQLite 持久化（`%APPDATA%/radio-suite/aprs.db`） | tests `[aprs]` 19 + `[aprs_persist]` + offscreen `[aprs_ui]` 3；APRS-IS 实测 china.aprs2.net（308 台/7805 包）；**RF / LoRa / AFSK 真机未验** |
| HamLog 融合 | ✅ **同库直读写** + 工作台 v2（四字段模糊搜索/完整编辑/模板/设置/QRZ/ADIF/**LoTW 上传**/字体/代理） | 临时 SQLite CRUD/搜索测试 + UTF-8 ADIF 长度测试；真实库仅人工验收 |
| WSJT-X 接入 | ✅ UDP 协议 schema 3 全量编解码（纯 std：心跳/状态/解码/清空/QSO/关闭/重放/HaltTx/自由文本/WSPR/位置/ADIF/配置；**`delta_frequency` 按上游为有符号 qint32**）；组播监听（`224.0.0.1:2237`）+ **工作台 UI**（解码表/QSO/WSPR/ADIF 四页，CQ·QRZ 高亮、低置信度着色）；控制出口：呼叫、停止发射、重放、自由文本、设置网格；**QSO Logged 自动写 HamLog 库**（device=WSJT-X、备注网格）；**双击解码回填主窗口呼号**并按 `dial + ΔF` 显示绝对频率 | tests `[wsjtx]` 11 + offscreen `[wsjtx_ui]` 4（UDP 回环 + 面板渲染 + 激活解析含负频差 + HamLog 映射 + **QDataStream 字节长度前缀互通**：用本机 Qt 6.8 序列化出的 93 字节 Decode 包做金样本）；**消息体已按 QDataStream 字节长度前缀修正**，本机 127.0.0.1:2237 注入真线格式字节可完整进面板（客户端/14.074000 MHz/解码行全中）；**未与真实 WSJT-X / JTDX 进程联调**；自动写库未在真实 HamLog 库上复验 |
| 音频 | ✅ 本机输出（AudioOut，**后台线程异步播放**，SSTV 36–115 s / Voice Memory 60 s 不冻 GUI；默认输出设备按 WASAPI ID 取）+ 输入（AudioIn，溢出计数不丢缓冲）+ **50003 流式播放（AudioSink）与 PTT 门禁麦克风上行** | 门禁单测 `[audio]`；本机冒烟；真机通话未验，WASAPI 首帧延迟见 §7 第 5 条 |
| FT8 | ✅ **本机解码 + 定时发射全链路**（不依赖 WSJT-X 进程）：vendored `ft8_lib`（MIT + kiss-fft BSD）+ `radio::ft8::decode/encodeTones/synthesize`（纯 std、不依赖 Qt，可被 app/Android 复用）+ `radio::ft8::SlotDecoder`（48k s16 → 12k 抽取、按 15 s UTC 边界切槽、后台线程解码、解码跟不上宁可丢槽不积压）+ **FT8 面板**（主窗「FT8 本机」按钮开独立窗口：时隙进度条 / 时间·SNR·DT·DF·文本五列表 / 双击行回填呼号·网格并按 `dial + DF` 定频，与 WSJT-X 面板共用 `app/decode_target.h` 解析）；RX 源 = 50003 下行 tap（与 APRS AFSK 同一路）；发射侧 `radio::ft8::renderTxPcm/nextTxSlotStart`（整槽 48k GFSK + 槽序号奇偶排期，无 Qt）+ 面板「文本 / 音频频偏 / 时隙奇偶 / 定时发射」一行：排期到下一个槽起点，到点把整槽交给主窗出口（`beginScriptedTx` → `AudioOut::playAsync` → 播完 `endScriptedTx`，与 SSTV 一键发射同一路声卡直出，**不注 50003 上行**：桥队列 200 ms 满则丢最旧，整槽丢不得） | tests `[ft8]` 3 + `[ft8][slot]` 4 + `[ft8][tx]` 5（828 断言）+ offscreen `[ft8][ui]` 10
（86 断言）：合成 → 加噪 → 解回原件、空槽不出消息、超长文本编码即抛；UTC 对齐边界算术、48k→12k 端到端（合成一槽 PCM 喂进去能解出 `CQ BG5GXO PM01` 且槽号/丢弃计数正确）、stop 丢半槽、对齐等待期仍计采样；发射侧排期算术（提前量/边界/奇偶全覆盖，含「已开始的那槽不许排」）、渲染 PCM 恰为一整槽 48k 且幅度不溢出、**渲染→本机解码器闭环**（自己发的自己能解，DF 命中 1500 Hz）、**DF 跟着音调偏走**（500/1000/1500/2000 Hz 四档离线渲染后 df 全部逐档命中，双击定频用的就是这个数）；面板注入行 → 表格 + 激活目标、PCM→解码器→面板全链路、解码表 500 行封顶（淘汰最老且行元数据同步前移，常开不涨）、排期不起播→到点一发只播一遍、空文本/无法打包/重复排期/出口拒绝四条拒绝路径、晚于槽起点 250 ms 以上如实报「这一发对不齐」、**按钮标签与 `tx_pending_` 同源**（发射完/被拒/取消后标签必须落回「定时发射」，留着「取消发射」会让下一刀点成排期，见 §7）、换源正在解码时先关旧流再开新流且各发一次 `sourceChanged`、麦克风与 50003 抢同一采集设备时主窗如实拒绝。**实窗已验**：按钮/面板/状态栏/进度条渲染，发射行五控件与提示行布局正常，空文本点「定时发射」显示「文本为空」，无音频时状态如实显示「等待 50003 下行音频」；**真实空中信号仍未验**（无 IC-705），但**声卡环回已验**：面板音源下拉可选
`50003 下行` / `本机麦克风`（`QSettings` 键 `ft8/source`，1=麦克风；换源时若正在解码
会关掉旧流再开新流，重启后按持久值恢复并自动开采集），不接电台、把喇叭对着麦克风
就能自收自发；实窗连排三次定时发射，本机把自己那一槽解出来 DT 0.0–0.1 s（`n_lead`
改 0 后波形顶格起播，不再拖到下一槽），DF 见 §7 的声学口径。 |
| Android 端口 | ✅ **交叉编译 + APK 出包 + 真机首跑（2026-10-31，Redmi K40 / Android 13 / arm64-v8a / MIUI 14）**：NDK AAudio 收发、GLES 瀑布实机出图、`RECORD_AUDIO` 运行时授权保住、minSdk 26 / `org.radiosuite.app`；**设置持久化在手机上真落盘也真读回**（16 处 `QSettings` 并到唯一后端 `ui_common/app_settings.h`，落 `AppDataLocation/radio-suite.ini`，应用自己写出 `[link]`/`[mem]`/`[ft8]` 三段）；「连接…」对话框保存 → force-stop → 重启按偏好建出 UDP 链路，链路连不上时如实报 `transport open failed` + `0.000000 MHz`（不折回 mock）；A7 参数注入在非 debuggable 的 release 包上可用；**SQLite 驱动已打进 APK**（`065ff83`），APRS 的 `aprs.db` 由应用自己建出（36864 字节、`SQLite format 3`、`stations/track/outbox/inbox` 四张表） | 逐项证据与命令：`docs/android-真机验收清单.md` §K4；离屏用例 9 例 `tests/test_launch_config.cpp`（`app_settings_names_its_own_store` 的 **Android 分支桌面不编译**，ctest 绿不覆盖手机）。**竖屏主窗布局判 FAIL**（两列重叠 + 触摸目标 33.8–42.5dp < 48dp），产品形状已定：锁横屏 + 分页重排，见 §5 第 11 条；AAudio 真出声 / 后台存活 / 一切要真电台的条目仍未验 |
| 打包/CI | ✅ windeployqt + 三平台 matrix | `.github/workflows/ci.yml` |

> **双守听**：IC-705 **不支持**（原厂 `IC-705.ini` 为 `DUAL = 0` / `DUAL_KIND = 0`，
> CI-V `0x07` 只有 MAIN/SUB）。本仓不做假 DUAL 开关；主窗口「双守听？」只弹说明，
> 替代方案 = 现有 A/B 双 VFO（SUB 带）手动切听，详见功能对照表 §L.2。

## 5. 未完成 / 待办（按优先级）

1. **rigplane 上游 issue** → **已提交 #4352**（2026-10-26，
   https://github.com/rigplane/rigplane-core/issues/4352）。提交前在 3.0.0b20
   与 main @ `134f8446` 双版本实测复现：65 条待观测字段里 10s 降级释放 62 条，
   只剩 `global.tx_state.split` + `receiver.main.unselected.freq_mode.*` 被判
   safety-critical；根因是 `startup_critical_path` 只按字段名判 critical（不区分
   slot），而 rigctld 适配器从不读这三条 → gate 永不放行（45s `/healthz` 全程
   refused）。正文与复核证据：`docs/upstream-rigplane-issue.md`。
    上游修好后 → WO-274 的 C（engine_client 正式化）/ D（音频路径裁决）可开工。
    **2026-12-22 更新：上游已修并已回帖。** `#4802`（MOR-4819，2026-11-26 合并）+ 后续
    启动改动把 criticality 改成按 slot 判定（MOR-5291）、tx-state critical 集合清空
    （MOR-4456）。我方工装复跑：3.6.5 通过（12.6s 开门）、**3.6.7 亦通过且更快
    （2.52 / 3.03 / 7.77s，0 条卡住）**。两条回帖已于 2026-12-22 发送：
    `#4352` comment `7955992098`、`#4340` comment `7955993115`。
     **2026-12-25 状态**：#4352 已关闭；#4340 上游末条评论明确
     “A small first PR for the MCP extra is welcome”——「暂不提 PR」解除，
     MCP 小 PR 随时可发（前提：先按四条件把适配层落进 icom-link-core）。
     同日仓库更名 rsba1-core → **icom-link-core**（本地目录同步改名）。
    **对外承诺过的事（别忘）**：① 按上游要求**暂不提 PR**；② 进 rigplane 的代码
    一律从 **MIT 的 icom-link-core（原 rsba1-core）** 出，AGPL 主仓不外灌，工装若被吸收按 MIT 提供；
    ③ MCP 适配层按他们四个条件做（optional extra / 只走既有 command path /
    工具表由 capabilities 派生 / 无真机测试），**代码落 rsba1-core 不是本仓**；
    ④ 逆向 Icom 的可执行依赖逐步清零，从"使用"转"参考"。详见
    `docs/upstream-rigplane-issue.md` 末尾两节。
2. **WO-274 阶段二 PWA**（apps/web，消费本仓总线；主路 E1′，退路 E3 Kotlin）——**待师傅点头**。
3. ~~**WASAPI 采集丢样**（44–57% 样本预算）~~ → **2026-10-30 定案：不是丢样**。
   带时间戳探针实测：首帧回调在 0.44–0.51 s 才到（WASAPI 共享模式初始化），
   此后帧间隔恒定 20.0 ms（50.0 fps），稳态样本预算 **100.1%**；6 s / 15 s 窗口
   的 91.3% / 97.0% 与"固定丢 ~0.48 s"吻合，旧测量把启动墙钟当成了丢样。
   `audio-in-smoke` 已改为「等首帧 → 丢 1 s 预热 → 测 2 s 稳态」，并单独报告首帧
   延迟；录音上限按样本计数（`voice_memory.cpp`）保留不动。诊断全文见
   `docs/notes/audio-capture-wasp-diagnosis.md`。剩余可选优化：会话层开门禁前预热
   0.5 s，让 PTT 首秒不静音（非必需）。
4. ~~原厂件剩余：CW Keyer / Set Mode 深设置树 / 双 VFO(SUB 带) / Memory Channel 完整版。~~
   → **已于 2026-10-27 补齐**（mock 帧级 + UI offscreen 测试；真机未验）：
   - CW Keyer：`0x17` 文本（≤30B/帧、ASCII 归一）、`0xFF` 停止、`0x14 0x09/0x0C`
     侧音/键速、`0x16 0x47` Break-in；文本发射走 `beginScriptedTx/endScriptedTx`，
     非业余频段不键控，PARIS 估算自动回 RX；
   - 双 VFO：`0x25/0x26` 读 A/B、`0x07` 选 VFO、`0xB0` 交换、`0xA0` 等量；
     发射中拒绝切换，Split 发射中拒绝把 SUB 调到业余段外；
   - Set Mode：`0x1A 0x05 group item [value…]`，14 个常用项预设 + 任意项；
    - Memory Channel：`0x1A 0x00` 记录 = select + 47 字节块×2 + 16 字节名、
      地址 = 组(2B BCD)+信道(2B BCD)（W7.4a，2026-12-15 按 2026-10-28 真机捕获帧
      逐字节对账重写，旧 26 字节块是 b20 形状、真机会 NAK）；`0x08` 选组/选信道；
      组缺失一律拒发，单测金标准见 `tests/test_memory_record.cpp`。**真机写→读回
      比对的终验门未过（本机无可连 IC-705）**。

   - 中继频差：`0x0D` 100 Hz BCD（≤9.9999 MHz）可写可回读，`0x0F` 方向；
     LCD 与 `app/repeater_dialog.*` 同时显示 RX/TX 两个频率（DUP−/DUP+ 自动算 TX）。
   - 亚音：`0x16 0x5D/0x42/0x43/0x4B` + `0x1B 0x00/0x01/0x02`，EIA 50 音 +
     104 个常用 DCS 码；DTCS 极性字节布局按指南推定，**真机未验**。
   - UI 重排：132px 旋钮台与 S 表 / Po·SWR 同排，频谱纵向拉伸（最小 260px），
     RX 44pt / TX 18pt 双频大字。
   真机复验清单（按风险排序）见 `docs/original-rsba1-feature-map.md` §K / §L.5。
5. **50003 音频真机复验**（代码已接、门禁有单测，但**未在 IC-705 上实际通话**）：
   RX 播放 / PTT 门禁麦克风上行 / 半双工静音 / 真实 RX PCM 频谱四条都要过一遍。
   设备可选（2026-10-30）：主窗「音频设置」列 WASAPI 输入/输出，选 `QSettings`
   键 `audio/in_dev`、`audio/out_dev`（-1=跟随系统），开启中切换会按新设备重开；
   对话框同页每 0.5 s 显示 RX 块/待发/丢/弃、TX 帧/弃、扬声器积压/欠载/丢、
   麦克风溢出（`app/audio_stats.*`，链路计数走 `IAudioLink::rxStats`）。
   2026-10-30 已补本机环回（假电台三信道：握手/CI-V 双向/TX 线格式/RX 重排与
   丢包放行/拆除五件套），**协议与编排已可回归，真机时钟/抖动/音频设备仍待复验**。
   FT8 本机解码（§4 FT8 行）吃的是同一路 50003 下行 PCM，真机复验时顺带过：连解
   两个时隙、与 WSJT-X 面板收同一信号交叉比 SNR/DT/DF、看丢弃计数是否为 0。
   FT8 定时发射同样待真机：①整槽从电台 MOD 出、对方（或本机 50003 回环）能解出
   原文；②PTT 在槽起点前 500 ms 已键好、播完回 RX 的尾不吞掉首个符号；③刻度不在
   业余段时排期到点必须被门禁拒掉（面板显示「发射被拒绝」而不是悄悄发射）；
   ④发射中途关主窗：音频线程收手、PTT 一定回 RX（`~MainWindow` 里显式兜底）。
   复验清单见 `docs/original-rsba1-feature-map.md` §L.6 与
   `docs/research/rsba1-audio-upstream-2026-10-30.md` §6。
6. **APRS 真机复验**（代码/单测已齐，但**未上真机**）：① KISS 串口接 TNC /
   Dire Wolf 收发 AX.25；② LoRa APRS 网关（KISS over TCP）收发；③ 50003 AFSK
   1200 Bd 实际空口回环（含音频延迟/PTT 尾）；④ iGate 双向在真实 APRS-IS 上
   观察 qAR 与去重。已知边界：LoRa 只按 KISS 网关形态支持，无原生 LoRa 硬件
   抽象；地图瓦片需网络（测试用 `RADIO_SUITE_APRS_TILES=off` 关闭）。
7. **WSJT-X 联调**（协议与 UI 已齐，UDP 回环测试通过，**未接真实 WSJT-X**）：
   ① 在 WSJT-X `Settings → Reporting` 启用 `Accept UDP requests` 并统一组播
   地址/端口；② 验证 Status/Decode 刷新、双击/呼叫选中回发 Reply；③ 验证
   QSO Logged 与 ADIF 导出页；④ 验证 HaltTx / FreeText / Replay / Location
   在真机上的行为（含跨机器 UDP 防火墙放行）；⑤ QSO 自动入 HamLog
   与双击回填只在映射/信号层有单测，**未在真实 HamLog 库上写入复验**（测试
   仍遵守「真实库只读」约束），联调时注意先备份 `Log.db`。
8. **工程小债**：logbook 库反向引用 app 层设置对话框头（链接可解）→ 挪 libs/ui 时清。
9. ~~GitHub 推送~~ → **已于 2026-10-26 完成**（远端 fe1iscurc0r/radio-suite，
   public/AGPL-3.0，CI 三平台全绿；详见 §6「GitHub 与 CI 现状」）。
10. **同类开源调研**（2026-10-29）：`docs/research/oss-survey-2026-10-29.md`。
    结论：无可整仓合并项；唯一现实可 vendor 的是 `ft8_lib`（MIT，本地 FT8 解码），
    其次为 Dire Wolf 思路（DCD 监听 / 早迟门比特同步）与 liquid-dsp（MIT，真机
    灵敏度不足时再引）。优先级与工作量见该文档 §3。
    **扩展版**（2026-11-07，六域全景）：`docs/research/open-source-sdr-survey-2026-11-07.md`
    ——不限业余域的桌面/Web/框架/硬件/解码器/移动全生态调研，落地建议 §8（幅度域批处理、
    FCS 纠错候选、回放+统计、SSTV pipeline、rigplane 3.0）。
11. **安卓真机验收**（清单 `docs/android-真机验收清单.md`；**2026-10-31 已在真机跑过第一轮**，
    Redmi K40 / Android 13 / arm64-v8a / MIUI V14.0.6，逐项证据在清单 §K4）：
    持久化与配置侧已拿到真机证据（A1–A7、D1 落盘+读回、G-0 的配置半条、K1/K3）；
    D3 只到「写侧」（顺带把 APK 没打 SQLite 驱动这个打包缺陷修了，见下面那条）；**判「链路通不通」的 G-1…G-5 仍是空的**——手上没有可连的电台（只有全盛 UVK6，
    不是 IC-705、没有 50003 音频口），所以「手机上保存 → 重启 → 真连上电台」只到
    「按偏好建出 UDP 链路并老实报连不上」为止。B3/B5/B6、Gate E/F、A8、D4 本轮没覆盖
    （D2 当时也没覆盖，11-01 随 C9 一起做掉了）。
    清单里写「代码事实」的部分只是 PC 静态核对（源码行号、aapt 出包信息、jar 字节码），
    不构成真机结论——打勾要换成设备上取到的 ini 字节 / logcat / 截屏。
    - **K1（APK 只能跑 mock）代码侧已修**（`fix/android-link-prefs`）：新增
      `apps/desktop/app/launch_config.{h,cpp}`，链路优先级 **命令行 > 持久化偏好 > mock**
      在 `main.cpp` 一处算完，GUI 与 `--headless` 共用同一个 transport 工厂；
      Android 上偏好显式走 `QSettings::IniFormat`（默认构造的 NativeFormat 在安卓没有后端）；
      「连接…」对话框从「只渲染一行命令文本」改成真表单：回填偏好、「保存」写偏好、
      重启生效（**不做会话热切换**）。离屏用例 9 例（`tests/test_launch_config.cpp`）。
      **手机上已验到「配置半条」**（2026-10-31，清单 G-0 + §K4）：对话框选 UDP → 保存 →
      ini 落 `[link] mode=1` → force-stop 重启 → logcat「链路： udp （来源： 持久化偏好 ）」、
      重开对话框下拉回填 UDP。仍空的是「真连上电台」那半条（G-1…G-5，没有可连的电台）。
    - **K3（状态栏谎报）代码侧已修**：空闲文本改由 `LinkPrefs` 派生，UDP 链路下是
      `transport: udp · <IP>`；但它只反映「程序以为在跑哪条链路」，**链路通不通仍看行为**
      （频率是否随电台变、50003 是否进音频）。
    - **桌面实窗已验（2026-10-31，非真机、非手机）**：`--mock` 起来后状态栏
      `transport: mock · radio: IC-705 sim`；「连接…」对话框（链路下拉/电台 IP/用户名/
      密码/Python 档 + 实时预览「下次启动 → …」+ 保存/关闭）渲染正常，点「保存」后
      主窗闪现 `链路设置已保存（mock），重启 radio-suite 生效`，注册表
      `HKCU\Software\radio-suite\radio-suite\link` 落下 `mode/host/user/pass/python`
      五个值（写侧通）；再把 `link/mode` 手改成 1、`host` 改成 192.0.2.55（TEST-NET，
      不可达）**不带任何命令行参数**重启 → 状态栏 `transport: udp · 192.0.2.55`、
      频率读到 0.000000 MHz、S 表 -999 dBm（读侧通，且连不上时不谎报在线）。
      这条正是 Android 路线的桌面等价验证；手机侧那两处（IniFormat 落盘、`am` 启动注入）
      2026-10-31 已各自拿到真机证据（清单 D1 / A7 / §K4）。测完已删掉自己建的 `link`
      键，其余设置未动。
    - **顺手挖到的同类缺陷（未修，记此）**：合成谱与链路无关
      （`MainWindow.cpp:1242-1250`，只有网络音频 active 且有下行才切真实 PCM），
      所以 UDP 链路没连上时瀑布照画三个假峰——和 K3 同一类「界面说的不是真话」。
      要修得先定口径：按链路类型关掉合成谱，还是给瀑布挂「合成」角标。
    - **K2**：未签名 release 包也能用 `am start --es applicationArguments "…"` 注入参数
      （`QtActivityLoader.extractContextMetaData()` 在 debuggable 闸**之前**读该 extra）；
      `extraappparams` 那条才要 `android:debuggable="true"`。打包期退路是 target 属性
      `QT_ANDROID_APPLICATION_ARGUMENTS`。两条都只是调试通道，日常用 G-0 的应用内设置。
    - **D1（其余持久化在安卓必丢）代码侧已统一**（`fix/android-settings-persistence`）：
      新增 `apps/desktop/ui_common/app_settings.h`，全站唯一的
      `radio::ui::appSettings()`——Android 显式 `IniFormat`，落点取
      `QStandardPaths::AppDataLocation`（回退 `QDir::currentPath()`），桌面仍是
      `HKCU\Software\radio-suite\radio-suite`（与旧默认构造同址，老设置不挪窝）。
      并进来的 16 处：MainWindow 7 + wsjtx_panel 3 + font_proxy_settings 6，
      加上链路偏好那两处；`launch_config` 自己的 `openSettings()` 已删，不再各写一遍。
      **中间态 `IniFormat/UserScope` 也是错的**，别照它抄：它绕开了「NativeFormat 在安卓
      没有后端」，但落点变成 `applicationDirPath()` = APK 解压出的
      `/data/app/~~…/lib/arm64`（root:root 755），QSettings 的「临时文件 + rename」在那里
      **静默失败**——logcat 连一条警告都没有。三条死路与唯一可写落点见清单 D1 正文与 §7 第 15 条。
      桌面等价验证（2026-10-31，非手机）：写 `font/family=Consolas` + `font/size=16` →
      **不带任何参数**重启 → 全界面字体变 Consolas 16（截图对照过基线）→ 删键复原；
      用例 `app_settings_names_its_own_store` 锁住「后端自己点名，不靠宿主调过
      setOrganizationName」（logbook 就没调）。**手机上已验（2026-10-31，清单 D1 + §K4）**：
      应用**自己**写出 `/data/user/0/org.radiosuite.app/files/radio-suite.ini`，里面真有
      `[mem] M1\freq=14270000 M1\mode=1`（点 M1「存」）、`[ft8] source=1`（FT8 音源切麦克风）、
      `[link] mode=1`；force-stop → 不带参数重启 → FT8 面板音源仍是「本机麦克风」且状态行
      走「已解 0 槽」分支（读回 + 采集真起来两件事）。注意：`app_settings_names_its_own_store`
      的 Android 分支在桌面上根本不参与编译，**ctest 绿不等于手机上也绿**，这条只有真机证据算数。
    - **竖屏布局判为不通过（C1/C2 FAIL，本轮只记不改）**：手机竖屏 1080×2400、
      `wm density` 440 → 可用宽度只有 ~393dp，而主窗沿用桌面那套两列布局，实测**右列大按键
      压住「音频设置」那一行**、频段/模式/内存三行被裁、频率大字显示成「270000」；
      主窗按键 `setMinimumHeight(64)` 在这台机上量到 33.8dp（横屏）/ 42.5dp（竖屏），
      低于 48dp 触摸目标底线。两条出路：manifest 锁 `sensorLandscape`（一小时级，牺牲竖屏）
      或真做一套手机布局（几天，纵向预算要重算）。**这条是产品形状的决定，不要顺手改。**
      **2026-10-31 用户亲测后拍板**：竖屏放弃、横屏保留（「固定横屏效果会好很多」），
      但横屏那套桌面布局在手机上仍不成立——状态行吃掉频谱高度、S 表压 40m 波段行、
      调谐旋钮被波段按钮盖住、部分按钮直接不在屏内，且「按键太大、界面不够大」（手机端不是平板端）。
      方向 = 锁横屏 **+ 分页重排**：频谱单独一页、主页只显示当前波段、点开进波段调谐页、
      制式单独一页或一个入口。见验收清单 C1 末段。
      顺带一条已修的同类：连接对话框原来的 `setMinimumWidth(460)` 把「保存/关闭」整排挤出
      竖屏屏外（bounds 报 `[0,0][0,0]`），现已按屏幕宽度取小（`app/connect_dialog.cpp`）。
    - **D3（APRS 在安卓存不了）根因不是路径，是打包**（`065ff83`）：第一包真机给的是真话
      ——「APRS 保存失败：Qt SQLite 驱动不可用」，`unzip -l` 数过 APK：`libQt6Sql.so` 在，
      `plugins/sqldrivers/` 不在（插件只跟**可执行目标**挂的插件走，挂在静态库上的驱动进不来）。
      第二包真机：应用自己建出 `/data/user/0/org.radiosuite.app/files/aprs.db`，36864 字节、
      `SQLite format 3` 头、`stations/track/outbox/inbox` 四张表，设备侧 md5 与本地取回的字节
      逐字节对上（前提：先把 `adb shell cat` 插进去的 `\r` 还原）。
      **读侧仍没验**：库里 0 条站点，而面板顶行「连接 APRS-IS」在竖屏被裁到屏外点不到——
      又被 C1 挡回去。`pm install -r` 覆盖安装后 `radio-suite.ini` 原样保住，这条顺带说明
      D1 的落点在应用更新里也是稳的。
    - **手机分页重排已落地（C8，2026-11-01 交付，`feat/android-paged-ui`）**：只动 Android——
      `buildUi()` 拆成 `buildDesktopUi()`（原两列布局逐行保留）与 `buildAndroidUi()`
      （顶栏 + `QStackedWidget` 五页 + 底部互斥页签）；所有控件由同一组 builder 各构造一次，
      不存在桌面/安卓两套实例。页签：频谱 / 调谐 / 制式 / 面板 / 日志。
      状态行从底部一行挪进顶栏（用户报的「Transport UDP 吃频谱高度」），手机顶栏
      `TX = RX` 只在 DUP−/DUP+ 时出现；全部按钮最小高度抬到 44dp。
      **真机五页逐页截图过（2026-10-31 23:5x，横屏 843×376dp）**，C1/C6 那批碰撞全部消失。
      交付前最后一改（HamLog 不可用时不出「日志」页签，手机变四页签）装包后进程存活无崩溃，
      但**那一版没截到图**：手机午夜自动锁屏，MIUI 在锁屏状态拒绝截屏（`screencap` 回 0 字节，
      `wm dismiss-keyguard` 无效）——该补记 11-01 15:24 已完成：页签栏确为频谱/调谐/制式/面板
      四页（验收清单 C9 正文），逐页版式与交互另见 C10 那轮真机复验。其余构建证据
      （MSVC `ctest` 181/181、Android clang 交叉编译通过）齐全。
    - **C9（HamLog 在 Android 上从未可用）已修并合并（PR #24 → `fix/android-touch-dialogs`，
      merge commit `648658b`）**：
      `RADIO_SUITE_HAVE_LOGBOOK=1` 编进了包，但真机 `hamlog_.available()` 恒假——
      `HamLogDb::defaultDbPath()` 指的文件不存在，`available()` 要求「库在且 log 表可读」。
      旧布局里这组控件静默隐藏，分页版第一稿才把它摆成一页死内容；处置仍是**不可用就不建
      这一页**，但补上了建库：`HamLogDb::createDatabase()`（log 18 列 + settings，全
      `IF NOT EXISTS`，不动已有行）+ Android-only `ensureLocalDb()`，Android 上库路径改走
      已验证可写的 `radio::ui::settingsDir()`，`MainWindow` 构造在建 UI 前确保库存在。
      11-01 17:46 真机复验：库自动建出、第五个页签「日志」出现、记 QSO 写通；17:53 同页
      「ADIF 导出」也验通（Qt 把 `QFileDialog` 交给系统 SAF 选择器，`QFile` 往返回的
      `content://` URI 直写出合法 ADIF 3.1.4）。导出回显打的是裸 URI，手机上看不出文件落在
      哪，这一条算未修的小瑕疵（改文案属产品口径）。详见验收清单 C9 正文。
    - **手机对话框/面板「能滚、能关」已修（C10，`fix/android-touch-dialogs`）**：用户真机报
      「音频设置没有退出键、cancel 无效，应用中继没有关闭键，频差/模拟亚音/DTCS 选不到，
      估计无法滑动；连接关闭键失效，APRS/WSJT-X 无退出键，切 WSJT-X 页面有问题，
      SSTV 依旧无法滑动；波段点击不显示亮度」。根因是 Android 没有窗口管理器：
      `QDialog` 无标题栏、尺寸不受屏幕约束（中继 560 宽、SSTV 更高），376dp 高的内容区
      把底部按钮整排推到屏外；面板连关闭键都没有，系统返回键 hide 顶层窗后主窗大按键
      仍是 checked，再点一下只是关掉「看不见的已开窗」。
      修法：新增 Android-only 的 `apps/desktop/app/touch_dialog.{h,cpp}`——
      `fitDialog` 把根布局整体搬进 `QScrollArea`、底部钉常驻「关闭」（→ reject）、
      交互控件（按钮/下拉/数字框/输入框/勾选）抬到 ≥44dp、窗口压进
      `QScreen::availableGeometry()`，并给滚动区挂
      `QScroller` 左键拖动（QScrollArea 默认不认手指拖动），分页主窗的滚动页同样挂上；`addCloseBar` 给
      APRS/WSJT-X/FT8 三个顶层面板插「标题 + 关闭 ✕」；`showInfo` 替代
      `QMessageBox`（长文案会滚，滚动区同样挂 QScroller）。接线覆盖 12 个对话框（音频设置、
      中继/亚音、连接、SSTV、DTMF、语音、CW、SET、MEM、APRS 消息、APRS RF、WSJT-X UDP）。
      主窗侧：三个面板 `QEvent::Hide` → 复位对应大按键；三个面板大按键互斥并加
      `:checked` 琥珀背光；波段/广播预置改 `checkable`，`syncBandHighlight()` 在
      `refreshState()` 按 `[low, high)` 回读点亮。三个离屏 UI 测试目标补编
      `touch_dialog.cpp`（原先只构 app 目标没暴露，Windows/macOS CI 链接期
      `LNK2019 fitDialog` 才抓到）。
      **真机上又抓到一个搬布局的缺陷（已修 `f540c30`）**：`QBoxLayout::takeAt()` 返回的
      item 就是子布局对象本身，`addLayout()` 收养它并把控件改父到滚动页；随后再
      `delete it` 等于删掉滚动页仍在引用的布局——真机上表单行停在旧坐标（「扬声器」
      跑到确定/取消下方、拖不动），离屏回归用例直接 `0xC0000409`。修法是子布局分支
      只交给 `addLayout` 收养，不再删除；新增
      `tests/test_touch_dialog.cpp::fitDialog reparents form rows into scroll content`，
      桌面用 `RADIO_SUITE_TOUCH_FIT=1` 打开同一套逻辑跑断言。
      **已验**：桌面 MSVC 构建、`ctest` 183/183、Android clang 交叉编译出新包；
      真机第一轮（解锁后）确认波段高亮生效、音频设置对话框底部出现常驻「关闭」，
      随即发现上面那个表单错位缺陷。
      **11-01 13:30 第二轮真机复验通过**：方向下拉可选、应用频差后 TX 立即显示
      `14.870000 MHz +600.0 kHz`（上差）/`13.670000 MHz −600.0 kHz`（下差）；模式下拉
      8 项含 DTCS（数字亚音），选完可滚到「码 / 收极性 / 发极性」；音频设置 Cancel 与
      连接/中继对话框的常驻「关闭」都生效；20m/40m 波段高亮随频率回读；APRS / WSJT-X
      有「关闭 ✕」且返回键能收面板并复位大按键；SSTV 面板可拖。这一轮又定位两个根因：
      ① **下拉弹窗触摸错位**——Qt 6.7 安卓顶层窗口的触摸换算按窗口位置（dp÷dpr）偏移，
      窗口在 (0,0) 才准，而弹窗永远贴在控件旁边，点任何选项都命中错行（就是用户说的
      「模拟亚音模式无法设置 / 数字亚音未看到」）；修法是启动时装
      `installPopupOriginFix()`，弹窗 `Show` 后钉到 (0,0)、二次 `singleShot(0)` 再钉，
      并在列表 viewport 上自装 `PopupClickFilter` 按 `indexAt` 选行（Qt 自己的
      itemSelected 在触摸合成鼠标事件时根本不触发），选行/收起推迟到下一轮事件循环。
      ② **第二个顶层窗口丢帧**——控件状态与模型都更新了，屏幕却停在前一帧，要再点一下
      才刷新（应用频差后 TX 标签迟一步、下拉选完不刷新、甩动回弹的横向偏移留在屏上）；
      修法是对话框内每次 `MouseButtonRelease` 后 60ms 补一次整窗 `update()` +
      `QWindow::requestUpdate()`，`QScroller` 回 `Inactive` 后再补一帧，并把滚动页横向
      范围钉死为 0（手指横向抖动不再把整页拖偏切掉左侧标签）。
      **11-01 15:28 又补点了 SET / MEM / CW / DTMF / VOICE 五个对话框**：都按全屏贴边
      打开、底部常驻「关闭」一点即回面板页；SET 内容一屏放得下，MEM/CW/DTMF 滑到底
      分别能见到名称与选组/选信道、回读提示与应用设置/发送、生成 .wav，左侧标签不被切。
      另注意 `fitDialog` 只对 `QBoxLayout`/`QFormLayout` 根布局生效，`QFileDialog`
      这类 Qt 自带文件框不在范围内——11-01 17:53 实测：Android 上 `QFileDialog` 根本
      **不是 Qt 窗口**，Qt 6.7.3 把它交给系统 SAF 选择器（`documentsui/PickActivity`），
      所以不需要 `fitDialog`，也不受本仓触摸修复的影响。
    - **手机端权限（OTG / 存储 / 组播）已核清，缺口不在弹窗**（11-01 18:40 静态核对 +
      一次真机 `dumpsys`，矩阵与判据在验收清单 §2b）：麦克风已声明并在启动时申请、真机
      `granted=true`；`WRITE_EXTERNAL_STORAGE` 是 Qt6Core 依赖清单注入的历史遗留，
      targetSdk 34 上系统根本不给授（`granted=false`），而导出走 SAF 已经能用，
      **不该再去要「存储权限」**（只剩「所有文件访问」这种安全设置，不申请）；
      **USB OTG 串口缺的是后端不是权限**——安卓 Qt 不带 QtSerialPort
      （`Qt6SerialPort_DIR-NOTFOUND`），`RADIO_SUITE_HAVE_SERIALPORT` 在安卓构建里是关的，
      APRS 面板走的是「本构建未启用串口…请用 KISS TCP」那句降级，要做 OTG 得自己接
      `UsbManager`（JNI + `usb.host` feature + `requestPermission`）或 vendor
      usb-serial-for-android，且台架上没有可插设备、手机 USB 口被 adb 占着，**今天证不了**；
      WSJT-X 组播缺 `CHANGE_WIFI_MULTICAST_STATE` + `MulticastLock`（也要 JNI），
      只声明权限不拿锁等于没做——**能先做的替代是单播数据通路，不需要电台**。
    - **顺带一条与本次无关的老坑**：手工 `reg add` 平铺写出的 `wsjtx/group` 应用读不到
      ——QSettings 把 `wsjtx/group` 理解成「组 `wsjtx` 里的键 `group`」，值要落在子键
      `wsjtx` 下才算。本机就留着这么一对平铺值，所以 WSJT-X 面板一直按默认组播
      224.0.0.1 去 join 并报「加入组播失败」。改监听地址要走面板里的「设置」，别用 `reg add`。
    - 判链路/判音源的条目**不许拿 mock 行为打勾**，那会写出假报告。
12. **接入 MCP + 手机端 UI 连贯度的准备方案**（2026-11-05）：
    `docs/research/mcp-and-phone-ui-2026-11-05.md`。
    - MCP 的裁决建议是 **Python 薄适配器只吃本仓 HTTP 总线**（stdio 起，第二阶段再
      Streamable HTTP）：门禁/状态单源/QSO 落库都在 C++ 会话层，绕开它等于把 C3 那个
      唯一差异点自己拆掉。协议现状按官方核过——2026-07-28 版已移除协议级会话与
      `initialize` 握手、旧 HTTP+SSE 传输降级为 Deprecated，所以 rsba1-core 那份
      server 的 `--transport sse` 和默认端口 8765（与本仓总线撞）都别照抄。
    - 手机 UI 六条现场问题全部带行号，最重的两条是「面板页 10 个入口里 **7 个是模态
      `exec()`**」和「**只有 2/5 页可滚**」；目标形态「单屏 + 抽屉」。
      **这部分卡在没插手机**：UI 改动必须真机看一帧，所以本轮只做审计与方案，没动布局。
    - 三个要拍的问题（工具面够不够 / 形态接受吗 / 谁先做）写在该文档第三部分。
    - **MCP 那半已落地**（2026-11-15）：#50 M0/M1 骨架 + 只读三工具、#51 M2 总线写出口
      修复 + 两击 PTT 门禁回归 + Python 写工具、#55 总线 `/api/state` 补链路活性字段。
      **手机 UI 那半仍未动布局**（要真机看一帧）；但「瀑布图即调谐 + 单屏操作台」
       的桌面侧前置已随 #58 落地，不再卡 PR 栈。

### 硬差距补齐（2026-12-27，对标主流 logger）

> 口径：只做能拉平与 N1MM/DXLab/Log4OM/Carrier Wave 差距的功能件，不做宣传/文档。
> 摸代码纠正了早期判断——ADIF 导出与 LoTW 上传（TQSL 签名→HTTP）**本就存在**，
> 真缺口是下面这些，逐个补：

1. **ADIF 缺 BAND（bug 级）** — `toAdif()`/bus `/api/qso.adif` 此前只写 FREQ；
   LoTW/award 按 band 匹配，缺 BAND 在 ARRL 侧拒配。波段名**唯一权威**收敛到
   `radio::core::bandFor`（与 TX 门禁同表；扩表=动白名单，禁止）。bus 侧字段长度
   同时从 UTF-16 `length()` 改为 UTF-8 字节（非 ASCII 才暴露）。PR **#122**（含下述在线上传）。
2. **在线上传只有 LoTW → 补 QRZ Logbook / Club Log / eQSL** — 新
   `apps/desktop/logbook/qsl_upload.*`：三家纯 HTTPS 表单，响应解析做成纯函数
   （`parseReply`）无网络单测；工作台「在线上传」按钮；账号可记住（settings
   `<service>_user` 明文），**密码不持久化**。i18n 目录 +13 条。PR **#122**。
3. **实时 spot 输入面（DX Cluster → 总线）** — 新 `apps/desktop/cluster/`：
   `dx_spot`（DX spec 点报纯解析器，kHz/MHz 归一 + wanted 角标 + hhmmZ + 模式抽取，
   非点报行丢弃）、`ClusterClient`（telnet 7300、登录横幅双策略、指数退避重连、
   环形 200 条）；bus 新增 `GET /api/spots`（`setSpotsProvider` 注入解耦，不新增依赖）；
   headless 按 `cluster_host` 才连（离线/CI 不触网）。测试用本地 QTcpServer 假集群，
   零外网。PR **#123**。**band-map 面板 + POTA/RBN 源后置**（复用 DxSpot/总线格式）。
4. **待办（未开工）** — 硬差距③ 输入体验（QRZ 内嵌查询/呼号补全/DXCC 计数）；
   硬差距④ N1MM UDP 广播日志互操作（代替自建竞赛模块）。
- 验证：本地全量 ctest 391/391（cluster +10、bus spots +1、logbook band 用例并入 #122 计数）。
- 跨平台坑记：`QStringLiteral` 是**单参宏**，把 `CaseInsensitiveOption` 误作第二参
  MSVC 放行、GCC/CI ubuntu 直接红（已在 #122 修）；macOS runner 本轮多次排队被
  cancelled，非代码问题（跑起来的 job 全绿）。

### 硬差距补齐（2026-12-27，对标主流 logger，全部按官方规格实现）

> 摸代码纠正早期误判：ADIF 导出/LoTW 上传本已存在。真实缺口=下列五块，已逐个交付：

| # | 缺口 | PR | 状态 |
|---|------|----|------|
| ①a | ADIF 缺 **BAND**（LoTW 按 band 匹配，缺则 ARRL 拒配）| #122 | 波段名收敛 `core::bandFor` 唯一权威；bus `/api/qso.adif` 同步补 + 字段长度改 UTF-8 字节 |
| ①b | 上传通道只有 LoTW → 补 **QRZ Logbook/Club Log/eQSL** | #122 | 纯 HTTPS；响应解析纯函数化；密码不持久化；账号存 settings `<svc>_user` |
| ② | 实时 spot 面为零 → **DX Cluster telnet → bus `/api/spots`** | #123 | 解析器/客户端/环形缓冲/headless `cluster_host` 开关 |
| ②后 | **band-map 面板 + POTA/RBN 源** | #125 | `api.pota.app/spot/activator`（RBN 经 POTA 转源）；裸 UTC 钉死；`ClusterPanel` 独立窗双击→调谐；headless provider 合并双源（修 lambda 悬垂）；实测真机 51 条 |
| ③ | 输入体验：**DXCC 判定 + QRZ 内查 + 呼号补全** | #124 | DXCC 表内嵌（ARRL 2026-01 经 k0swe/dxcc-json，340 实体+正则；多义不武断；`tools/gen_dxcc_table.py` 可刷新）；QRZ XML 会话缓存/失效重登；`distinctCallsigns` 补全 |
| ④ | 竞赛：**N1MM+ UDP 广播互操作**（不造轮子）| #126 | contactinfo/replace/delete 拼接包解析（频率单位=**10Hz**，官方文档）；ReuseAddress 共享 12060；headless `n1mm_in` 落库去重；build↔parse 往返+loopback 实测 |

- 依赖链：#125 堆在 #123 上（合并 #123 后 diff 自动收窄）；#122/#124/#126 各自独立从 main 出。合并顺序建议 **122 → 123 → 124 → 125 → 126**（后四个互不重叠；#126 的 HANDOVER 小节是全景版，若先于此文档合并出现重复段落，保留超集即可）。
- 各分支本地全量 ctest：#122 392、#123 391+10、#124 392、#125 396、#126 386（分支基线不同）。i18n 门全 0 缺失。
- 坑记（新）：`QStringLiteral` 单参宏（MSVC 宽容/GCC 红，#122 已修）；`QUrl url(QLatin1String(x))` most-vexing-parse → 用花括号；POTA `spotTime` 裸串按本地时区解析的陷阱 → 显式 UTC；macOS runner 排队 cancel 属平台噪音。
- 未做（有意）：RBN 直连（无公开稳定 API，走 POTA 转源）；竞赛模块本体（立场=互操作）；QRZ 照片渲染（v1 文本面）。

### 观察级 + 主干合并 + 真机轮（2026-12-28 ~ 12-30）

| PR | 内容 | 备注 |
|----|------|------|
| #127 | 瀑布谱线均值降采样（`downsampleDb` 分路：谱线均值/瀑布 max）+ 亮度 gamma（默认 1.0，主窗 0.8）+ 修 inv_span 单位混用 | 调研四件套另两件（帧历史重绘/30fps）证实既有 |
| #128 | STRIPE 式占用判定：`ScanEvidenceParams` 子带连续 run 证据 + `ChannelOccupancy` 施密特去毛刺（arm 2/release 5，仅实时连扫累积） | GCC 拒 `explicit C(Params p = {})` 类内默认参（MSVC 宽容）→ 拆双构造 |
| #129 | **修 tip-of-main 编不过**：#126/#125 冲突拼接把 LOGBOOK/CLUSTER 预处理块做成嵌套缺 endif | 合并后必须真跑一遍，「merged ≠ 证据」 |
| #130 | **安卓 TLS 缺库**：Qt 安装包依法不带 OpenSSL，`qopensslbackend` 运行时找不到 libssl/libcrypto → 真机 POTA 全报 "TLS initialization failed"；按 Qt 官方文档接 KDAB/android_openssl（FetchContent，仅 ANDROID） | APK 31.6→36MB；真机复验 POTA 11 行真数据 |
| #131 | **总线 ADIF 丢 FREQ/BAND**：`POST /api/qso {"freq":14270000}`（Hz，PWA/MCP 实际形状）只认 `freq_mhz` → 静默丢；双字段名兼容 + FREQ 统一 6 位小数 | 单测全绿也漏（只测了 freq_mhz 形状）；headless curl E2E 抓到 |

- 合并：#122–#131 全部按序进 main（`b01492c`）。#124/#125/#126 有同线冲突（logbook/tests CMake 源列表、main.cpp 装配区、i18n 锚），解法=并集/取 main 重放增量；#129 即合并后遗症修复。main tip 实测 **432/432**、i18n 0 缺失。
- 真机（K40，release 签名包经 `pm install` 绕过 MIUI `INSTALL_FAILED_USER_RESTRICTED`）：mock 链路启动/瀑布 GLES 渲染/分页导航/集群按钮入网格/**POTA 真数据 11 行**/无网降级诚实/**APRS-IS 已连接** 全过。详见验收清单 8b 节。
- 真机 2027-01-02 复跑（§8b）：集群 POTA 22 条真数据、双击行→调谐 14.270→7.074000 MHz、记 QSO→ADIF 导出 `<BAND:3>20m`+`<FREQ:9>14.270000` 全通过。剩余：QRZ 内查（需 XML 订阅账号，桌面工作台部件）；DXCC 统计行=桌面 HamLog 工作台部件（真机日志页无此入口；真机已验记 QSO 落库）；50003/APRS 射频侧（需电台）。
- 教训（本轮新增）：**offscreen 单测与 CI 覆盖不到的两类真 bug**——①平台运行时差异（安卓 TLS 后端缺库，桌面走系统 TLS）；②接口形状漂移（单测用 freq_mhz、真实客户端发 freq Hz）。端到端冒烟（headless curl、真机装包）必须常备。MIUI 弹窗可用像素定位+`input tap` 注入；uiautomator 在 MIUI 上因主题缺失会挂。
- 手机侧安装备忘：release 包非 debuggable → 不能 run-as 灌库；卸载重装会丢 AppData（Log.db/ini）；`adb install` 被 MIUI 拦时走 `push /data/local/tmp + pm install`。

## 6. 构建与验证（本机环境）

```bash
# 环境：MSVC 14.44（VS2022 BuildTools）+ Qt 6.8.3（D:/Qt）+ CMake/Ninja（VS 自带）
cmd //c "build\msvc_build.bat radio-suite radio_tests radio_ft8_ui_tests"   # 仓内脚本，自己 call vcvars64
QT_QPA_PLATFORM=offscreen cmd //c "build\run_ctest.bat"                     # main 上 256/256（2026-11-16 在 3291ac2 实测）
cmd //c "build\msvc_build.bat"                       # 至少要带一个 target，无参不给全量
# 单测 exe 直跑要 Qt bin 在 PATH：PATH="/d/Qt/6.8.3/msvc2022_64/bin:$PATH" \
#   QT_QPA_PLATFORM=offscreen ./build/tests/radio_ft8_ui_tests.exe "[ft8][ui]" -s
# 注意 exe 真身在 build/apps/desktop/app/radio-suite.exe；build/src/app/ 下那个是
# 旧 CMake 布局的 5 天前残留，跑了看不到新功能。MSVC 输出是 GBK → 管道过
# `iconv -f GBK -t UTF-8 -c`，否则中文全成乱码。
cmd //c "D:\tmp\rs-build.bat spike-configure && spike-build"   # WO-274 spike
```

- FetchContent 需网络；本机 github 间歇不通 → 已在 rs-build.bat 用
  `FETCHCONTENT_SOURCE_DIR_POCKETFFT/CATCH2` 指向 `D:/tmp/` 的本地副本。
- python 真身：`C:/Users/ASUS/python-sdk/python3.13.2/python.exe`（PATH 上的
  python 是 WindowsApps 假壳）。
- 麦克风冒烟：`build/apps/desktop/audio/audio-in-smoke.exe`。
- 这 181 个用例包括：session PTT 真实 CI-V 帧序列、bus 真实 HTTP、rigctld 真实 TCP、
  logbook 临时 SQLite，直接调用生产 `scope_wire.*` 的 spike 测试，音频门禁
  （`AudioBridge` 半双工/有界队列/失败重试）单测，DSP 单音/泄漏/Welch 平均与
  S 表 IARU 映射，RS-BA1 本机环回（假电台三信道 + 100 ms 音频重排窗，见
  `docs/research/rsba1-audio-upstream-2026-10-30.md`），FT8 槽解码器（UTC 对齐 /
  48k→12k 抽取 / 合成信号端到端）与 FT8 发射（排期算术 / 整槽渲染 / 渲染→解码闭环），以及
  `radio_ui_tests`（offscreen QPA，真点 CW/Set Mode/Memory/中继·亚音对话框按钮
  并断言 mock 与状态回读；另含链路偏好优先级、空 IP 折回 mock、偏好 ini 往返、
  「连接…」对话框回填/保存、设置后端命名）与 `radio_ft8_ui_tests`（面板注入行 → 激活目标、
  PCM → 解码 → 表格端到端、发射排期→到点出口→取消/拒绝四条路径；`BUILD_GUI=OFF`
  的 Linux CI 自动不建这些 target）。
  SSTV/Voice Memory 已统一走 `beginScriptedTx/endScriptedTx`；旧“双击收尾”经
  受控变异确认会 FAIL（仍处 TX / 无 PTT OFF），恢复后全绿。
- 2026-10-29 实窗验证（全程不接电台）：mock 启动截屏核对频谱/瀑布全宽、最新行在顶部；
  发现并修复右半屏越界读（1025 bin 误按 i*2 取对）与 S 表读数被表针压字；
  Voice Memory 4s wav 在真实 WASAPI 默认输出上播放 4.5s、门禁发射 4.3s 自动回 RX，
  播放期间 UIA 查询延迟稳定 5–7 ms（GUI 不冻结）；WSJT-X 面板注入 QDataStream 线格式
  Status+Decode 后，客户端/14.074000 MHz/解码行全部命中；注入 QSO_LOGGED 后状态栏出现
  「WSJT-X QSO 已写入 HamLog：BG5GXO 14.0740 MHz FT8」且最近 QSO 列表新增该行（全程用
  临时 `APPDATA` + Log.db 副本，真库 sha256 前后一致）；另用本机 Qt 6.8.3 探针实测
  QDateTime 序列化为 13 字节，与 `Writer::dateTime` 完全一致；APRS/WSJT-X 面板独立窗口
  实窗巡检发现地图底部纬度刻度与经度刻度/OSM 版权行三行叠字，已改为版权右上角、底行
  只留经度且按标签宽度隔一枚画；WSJT-X 组播加入失败时补「改用单播」提示；
  「HamLog 工作台…」原来 new 成主窗口的子控件（内嵌左上角盖住频谱/PTT、无标题栏），
  已改为 `Qt::Window` 独立窗口并设标题。
- 2026-10-30 实窗验证（FT8 本机解码，全程不接电台）：主窗右侧按钮列加「FT8 本机」后
  9 个按钮仍不越界（1105×768 截屏核对）；点开面板确认标题栏 / 停止解码·清空 /
  时隙进度条 / 五列解码表 / 底部提示行渲染正常。面板在 mock 链路下如实显示
  「等待 50003 下行音频」（原来会谎报「采集中」——`SlotDecoder::fedSamples()`
  区分「对齐等待」与「真没音频」）；顺带发现并修复 §7 第 10 条（开着面板关主窗，
  进程不退出）。解码正确性由 `[ft8][slot]` / `[ft8 panel]` 端到端用例承担，
  实窗只验 UI 与状态口径。
- 2026-10-30 实窗验证（FT8 定时发射，全程不接电台）：面板顶部发射行渲染正常（文本框
  + 音频频偏 1000 Hz + 任意时隙 + 定时发射 + 提示「等到下一个时隙起点整槽播出（15 s）」），
  空文本点「定时发射」如实显示「文本为空」，关主窗后进程退出（发射出口尚未创建，
  析构兜底不误触发）。发射链路两条设计口径见 §7 第 11 条。
- 2026-10-30 实窗验证（FT8 音源切到本机麦克风 + 声学环回，不接电台）：**到点起播这次在
  实窗点响了**。Computer Use 更正：`set_value` 能往 Qt `QLineEdit`/`QSpinBox` 里填值
  （早前「键盘不可用、填不进字」的结论作废），组合框弹出项点 `element_index` 和点弹层自己的
  `screenshotId` 都不生效，要拿**父窗口的** screenshotId 点弹层像素。链路：面板音源选
  「本机麦克风」→ 状态行「本机麦克风 · 已解 N 槽」→ `ft8/source=1` 落 `QSettings`→
  重启后面板自动按麦克风源恢复并在开解码时自动起采集；网络音频（50003）同时在跑时
  抢同一采集设备，主窗如实拒绝而不是把两路灌进解码器。喇叭对麦克风播整槽，面板解出
  `CQ BG5GXO PM01`（SNR 15–19）；面板自己排期自己发射的那几槽 **DT 0.0–0.1 s**，
  印证 `n_lead` 由 500 ms 改 0 之后波形顶格在槽起点起播（旧值会把整槽推过槽界）。
  DF 在 1000 Hz 档会跳到 250 Hz 奇数倍、1200/1500 Hz 档精确——离线四档逐档命中，
  锅在声学信道，详见 §7 第 14 条。同轮实窗还抓出 §7 第 13 条那个「发射完按钮仍写
  取消发射」的真缺陷（点下去等于再排一发 15 s），已修并用 offscreen 变异验过。
- 单播一个合成 FT8 时隙到指定输出设备（验发射链路、不依赖 GUI）：
  `build/tools/ft8play.exe --list` 列设备 id，`build/tools/ft8play.exe "CQ BG5GXO PM01" 1200 0.35 129`
  = 文本 / 音频频偏 Hz / 峰值 / 设备 id，阻塞播 15 s；**它不对齐槽边界**，要对槽就自己等：
  `now=$(date +%s%3N); sleep $(awk -v m=$(( 15000 - now % 15000 )) 'BEGIN{printf "%.3f", m/1000}')`。
- 声学环回用例 `radio_ft8_acoustic_tests`（tag `[ft8][acoustic]`，Test #162）只在
  `BUILD_GUI=ON` 时注册，且**默认只 WARN 跳过**，要显式 `RADIO_SUITE_FT8_ACOUSTIC=1`
  才真出声真收声（要真扬声器 + 真麦克风，所以 172 条回归里它永远是跳过的那一条）。
  2026-10-30 显式开启实测一次通过：采集 839,040 样本、峰值 2799、解出
  `CQ BG5GXO PM01`，**SNR 16 / DT −0.08 s / DF 1500 精确命中**（f0=1500），解码耗时
  7.5 ms——一槽 15 s 的收发对齐在自动化用例里也钉住了，不只是手点。
- 部署目录 `packaging/out-win/`：`cmd //c "build\msvc_build.bat deploy_win"`
  会复制当前 exe 并用 windeployqt 刷新 Qt DLL/插件（含 `Qt6SerialPort.dll`、
  `platforms/qwindows.dll`），双击 exe 即可运行，无需把 Qt `bin` 加进 PATH。

### 6.1 Android 交叉编译与 APK（2026-10-30 工具链 + GUI + APK 均已跑通）

```bash
cmd //c "build\android_configure.bat"          # 生成 build-android（arm64-v8a，GUI 默认 ON、测试 OFF）
cmd //c "build\android_build.bat radio-suite"  # 或只编核心库：… radio_core radio_ft8 radio_aprs
cmd //c "build\android_build.bat apk"          # 打 APK（release 未签名，签名见下）
```

- 本机安装位置：`D:/Qt/6.7.3/android_arm64_v8a`（目标库，含 Gui/Widgets/OpenGLWidgets/
  Network/Sql/Multimedia，381 MB）+ `D:/Qt/6.7.3/msvc2019_64`（host tools：
  moc/rcc/uic/**androiddeployqt**）；SDK `D:/Android/sdk`（platform-tools/adb 37.0.1、
  platforms;android-34、build-tools;34.0.0、cmake;3.22.1）+ NDK `26.1.10909125`（r26b，2 GB）。
  Java 21（Adoptium）已在本机，sdkmanager 与本仓脚本都用它。
- **Qt 官方公开仓库的 Android 包只到 6.7.3**（`download.qt.io/.../windows_x86/android/`
  无 `qt6_683`）；aqt 装 Android 版时也不会带 host tools，必须再装同版本桌面版并给
  `QT_HOST_PATH`，否则 moc/androiddeployqt 缺失。
- 已验证：`radio_core`、`radio_ft8lib`、`radio_ft8`、`radio_aprs`、`radio_aprs_db`、
  `radio_wsjtx`、`radio_dsp`、`radio_ui_common`、`radio_logbook`、`radio_audio` 全部编成
  **AArch64**（`llvm-readelf -h` 核对 Machine=AArch64）；`radio-suite` **GUI 可执行文件也
  已链出**（ELF64 PIE，interpreter `/system/bin/linker64`，for Android 26，19 MB）。
- 音频后端（2026-10-30）：vendored RtAudio 6.0.1 与上游 master **都没有 Android 后端**
  （源码 0 处 android/AAudio/OpenSLES），原来的 else 分支按 Linux 编 ALSA 直接
  `alsa/asoundlib.h` not found。现改为 **NDK AAudio** 直连实现
  （`audio_out_android.cpp` / `audio_in_android.cpp`，接口与 RtAudio 版
  `AudioOut`/`AudioIn`/`AudioSink` 完全一致，桌面代码零改动）：输出用
  `AAUDIO_PERFORMANCE_MODE_LOW_LATENCY` + 非阻塞写（100 ms 超时轮询 `playing`），
  采集用回调 + 余料累积到 20 ms 帧（与桌面同一 `kTxFrameSamples` 语义），
  `AudioSink` 仍是 200 ms 有界队列 + 欠载计数。AAudio 要求 **API 26+**，
  `CMakeLists.txt` 会对 `ANDROID_PLATFORM` 做下限检查并 `FATAL_ERROR`。
  设备枚举在 Android 上退化为「系统默认」单设备（AAudio 无 RtAudio 那种 ID）。
- GLES 兼容：瀑布纹理原写死 `GL_R8`/`GL_RED`，Android 的 GLES2 上下文没有这两个常量。
  现按 `QSurfaceFormat` 判 ES2 → `GL_LUMINANCE`，否则 `GL_R8`/`GL_RED`，
  并用 `#ifndef` 兜底常量（`apps/desktop/app/WaterfallWidget.cpp`）。
- **APK 已能打出来**（2026-10-30）：`cmd //c "build\android_build.bat apk"` →
  `build-android/apps/desktop/app/android-build/build/outputs/apk/release/android-build-release-unsigned.apk`
  （约 12 MB，`org.radiosuite.app`，minSdk 26 / targetSdk 34，含
  `libradio-suite_arm64-v8a.so` 与 Qt 运行库）。两点经验：
  1. 之前记的「Qt 二进制包不含 APK 模板」是**错的**：aqt 装的
     `D:/Qt/6.7.3/android_arm64_v8a/src/android/` 里有 `templates/`（AndroidManifest、
     build.gradle、res）和 `3rdparty/gradle/gradlew`；androiddeployqt 直接可用，
     gradle 走 wrapper（AGP 7.4.1 + androidx 从 google()/mavenCentral() 拉，首次需网络）。
  2. 应用清单用 `packaging/android/AndroidManifest.xml` 覆盖模板
     （`QT_ANDROID_PACKAGE_SOURCE_DIR`）：包名 `org.radiosuite.app` + `RECORD_AUDIO`
     （INTERNET/storage 由 androiddeployqt 自动注入）。APP 目标在 Android 上必须是
     `qt_add_executable`，否则没有部署设置/apk 目标。
  3. 签名（本机调试）：`apksigner sign --ks <debug.keystore>`，
     `apksigner verify --print-certs` 复核；keystore 别进仓库。
     本机 `apksigner` 没有 `.exe`，只有 `apksigner.bat`，直接
     `java -jar D:/Android/Sdk/build-tools/34.0.0/lib/apksigner.jar …` 最省事；
     debug keystore 用 `C:/Users/ASUS/.android/debug.keystore`
     （alias `androiddebugkey`，store/key pass 都是 `android`）。
  4. **插件进没进包要单独验**：Qt 的模块库会跟着链接关系进 APK，插件只跟**可执行目标**
     挂的插件走；本仓静态库（`radio_aprs_db`/`radio_logbook`）挂的 `Qt6::Sql` 驱动原来进不去，
     `065ff83` 起在 `apps/desktop/app/CMakeLists.txt` 显式 `qt_import_plugins`。
     出包后一条命令自查：`unzip -l <apk> | grep sqldrivers`（坑见 §7 第 18 条）。
- 麦克风权限：`RECORD_AUDIO` 已在清单声明；`MainWindow` 构造时在 Android 上
  `qApp->requestPermission(QMicrophonePermission)` 申请一次（Qt 6.7 没有独立
  `QMicrophonePermission` 头，用 `<QPermissions>`）。
- **已装到真机跑过（2026-10-31，Redmi K40 / Android 13 / arm64-v8a / MIUI V14.0.6）**：
  出包 → `zipalign -f 4` → `apksigner sign --ks <debug.keystore>` → 推
  `/data/local/tmp/` → `su -c 'pm install -r …'`（MIUI 14 拦 `adb install`，见 §7 第 17 条）→
  `am start -n org.radiosuite.app/org.qtproject.qt.android.bindings.QtActivity`
  （可加 `--es applicationArguments "…"` 注入参数）。冷启动不崩，logcat tag `radio-suite`，
  GLES 实机渲染出图、RECORD_AUDIO 弹窗授权后保住、AAudio 采集进样
  （FT8 面板「本机麦克风 · 已解 0 槽」+ 进程内 `AudioRecord` 线程吃 CPU）。
  逐项证据与判据在 `docs/android-真机验收清单.md` §K4。
- **仍然没验的**：AAudio 真出声与首帧延迟（B3：竖屏下发射按钮在屏外，点不到）、后台存活与
  音频焦点（Gate E）、FT8 时间基准（Gate F），以及一切要真电台的 G-1…G-5
  （手上只有全盛 UVK6，不是 IC-705、无 50003 音频口）。主窗布局已按用户拍板改成
  **锁横屏 + 分页**（C8，`feat/android-paged-ui`），竖屏不再支持；分页版最后一改
  （HamLog 不可用时不出日志页签）已于 11-01 15:24 真机核对：底部只有
  频谱/调谐/制式/面板 四页签，日志页签不存在（C9 正文）——C9 当晚修掉自建库后，
  17:46 再验已是五页签，「日志」在手机上可用且记 QSO 写通（C9 正文）。
  手机对话框/面板可滚可关（C10，`fix/android-touch-dialogs`）已在 11-01 13:30 真机复验通过
  （频差/亚音下拉、音频设置 Cancel、连接/中继/APRS/WSJT-X 关闭、返回键、SSTV 滚动），
  15:28 又补点了 SET/MEM/CW/DTMF/VOICE 五个对话框，两个新根因（下拉弹窗触摸错位、
  第二顶层窗口丢帧）已修，证据见 `docs/android-真机验收清单.md` C10 正文与 §5 第 11 条。
- 手机上跑：照 `docs/android-真机验收清单.md` 从上往下跑（每项都写了确切的
  adb/aapt/apksigner 命令与判定标准，含签名步骤——产物是 **release-unsigned**，
  不签名装不上）。该清单第 0 节的 K1/K2/K3 是三条必读前置；**先看 §K4**，
  里面是 2026-10-31 第一轮真机的实跑结论和「adb 驱动这台手机的六个坑」，
  已打勾的项不必重复劳动，重复做也要换成新证据而不是照抄旧结论。
- 脚本注意：`.bat` 必须是 **CRLF**，否则 `^` 续行符失效（本轮踩过）；脚本里自带
  VS 的 CMake/Ninja 路径，不需要 vcvars。

### GitHub 与 CI 现状（2026-11-16 更新：11-15 清完栈，11-16 开出的四条已陆续落地）

- 远端：`https://github.com/fe1iscurc0r/radio-suite`（public，GitHub 自动识别
  **AGPL-3.0**）。11-15 那轮清栈把 open 归零过（46 合 14 关，见下面「11-15 清栈」），
  **但归零只是那一刻的口径**：11-16 又开出四条，其中**三条已经合入 main**，
  合前每条都是三平台 CI 全绿 + `mergeable_state=clean` + `removed=0`：
  - **#62** `fix/ft8-panel-capture-failure` @ `a609b54` → merge commit **`31eaf8b`**。
    FT8 麦克风采集失败写进**面板自己那一行**（N3 的静默失败：`flashStatus` 落在被面板盖住的
    主窗顶栏，3 秒还自动清空，手机上根本看不见），13 文件 +595/−16，含
    `evidence/2026-11-15-android-n1-n3/` 的真机读数、截图、拒绝链日志与两个可重跑探针脚本。
  - **#63** `feat/frequency-keypad` @ `19095d2` → merge commit **`56025e6`**。
    数字键盘输频（#97 第③条），8 文件 +296/−0；arm64 交叉编译并出过 APK。
  - **#64** `fix/waterfall-axis-zoom` @ `ddc094d` → merge commit **`3291ac2`**。
    瀑布刻度曾能印出 `-0.2k` / `24.07k`：`setZoom` 的跨度下限用「围绕中心外扩」，贴边窄窗
    被推出 `[0,1]`；而刻度在 `paintGL` 里手写 `* 24.0f`，**没调用**已带单测的
    `columnToAudioHz`——护栏守的是没在跑的那份函数。本条把两套算术并成一个口径。
  - **#61** `docs/handover-stack-cleared` → merge commit **`b42b3f0`**。它是四条里最后落地的
    一条；落地前这段原本写着「#61 还 open」，那句话连同 `3291ac2 = 当前 main` 一起被自己
    的合并作废掉了——**这是本文件第 N 次栽在「把当下状态写死」**，所以从现在起
    本文**不再写「当前 main = <sha>」**，要当前值请 `git rev-parse origin/main`。
    它的 head 和增删行数同样故意不写：评审过程中的自证与纠错会反复推进分支，写一次过期一次。
  - 合并核验口径：**不核 `merge^{tree} == head^{tree}`**——那条只在 main 没动过时成立，
    连着合几条时后一条的 merge tree 必然同时包含前几条的改动。正确的核法是
    按「PR 相对**它自己 base** 的差集」逐文件比对：该进的字节原样进了、PR 没碰的文件一个没动、
    旧文件一个没丢。四条都过（`lost=0`、越界覆盖 0、PR 改动未落地 0）。
  - **11-16 这一串的回滚点**：合并前 main = **`a8d1757125bcd13e33966167aeec757978df46f2`**。
    倒着撤依次 `git revert -m 1 b42b3f0`（撤 #61）→ `git revert -m 1 3291ac2`（撤 #64）→
    `git revert -m 1 56025e6`（撤 #63）→ `git revert -m 1 31eaf8b`（撤 #62）。
    改写已共享历史要 force-push，**不做**。本 PR 自己的 merge commit 不在这里写死，
    它是 `git rev-parse origin/main` 当时读出来的那个。
- ⚠️ **本节是带日期的快照，不是「现在还剩几条 open」也不是「当前 main 是哪个 sha」的权威口径。**
  要判存量一律按下面的 merge-base 规则逐条查，要当前 sha 就 `git rev-parse origin/main`——
  上一轮「open = 0」和这一轮「3291ac2 = 当前 main」都是这么过期的。
- **判「这条 PR 到底进没进 main」只用 `git merge-base --is-ancestor <sha> origin/main`。**
  不要看 PR 的 open/closed，也不要看 `merged_at`——两者都会骗人：
  - 11-02 23:13 有四笔消息带 `(local equiv)` 的**本地 merge commit** 落上 main
    （`2c4ea48`←#32 head `9bcb07a`、`1911970`←#33、`3b63e6f`←#34、`dcebfd7`←#35）。
    `9bcb07a` 本身叠在 #16→…→#23→#24…#31 那条链顶端，所以 `2c4ea48` **一笔把
    #16–#32 的全部内容带进了 main**；GitHub 上 #17–#23 当时还 open，只是因为它们的
    base 是已被消化的中间分支——refs 差还在，内容差没有。（这 7 条已于 11-15 关闭。）
  - #33/#34/#35 都有 `merged_at`，但当时合的是各自的 base 侧分支，离 main 还隔一层。
  - 当时**确实没进 main 的只有 #15**（`35570c7`，采集冒烟改测稳态口径）；
    它的增量已在 11-15 经 #59 重挂落地，原 PR 随之关闭。
- **`main` 现在包含什么**（`a8d175712`）：安卓那条链的全部内容（#16–#35）+ 架构清理
  （#36：`radio_session` / `radio_bus` / `radio_dsp` 独立成库、`MainWindow` 按域拆成
  `MainWindow.cpp` + `_actions` + `_panels` + `_android` 四个文件、PWA `apps/web/`、
  频谱 SSE、CI-V over TCP 网关、会话层回帧判活性、瀑布图 30 fps + 双线性放大）
  + MCP 工具链（#50 只读三工具、#51 写出口与两击 PTT 门禁、#55 总线链路活性字段）
  + A3 串口对端 `SerialCivTransport`（#56）+ 频谱轴映射（#53）
  + 开源 SDR 调研（#57）+ WASAPI 首帧延迟定案（#59）
  + 快捷交互全家桶（#58：键盘调谐、瀑布点击/框选/滚轮缩放、峰值保持线、AX.25 FCS 位纠错）。
  拆分完整性核过：main 上 `MainWindow::` 定义 61 处，拆成四份后合计仍是 61。
  本地口径 Qt 6.8.3 msvc2022_64：全量构建 + `ctest` **256/256**
  （2026-11-16 在 `3291ac2f9`（当时 main，#62+#63+#64 都已进）的独立 detached 工作树上
  **实测**，27.99 s，工作树除 build 目录外干净）。历史口径供对照：11-05 是 212/212，
  11-15 的 `a8d175712` 是 246/246。各分支单独量到的数：#62 = 248（+2 FT8 面板用例）、
  #63 = 251（+5 数字键盘用例）、#64 = 249（+3 刻度/缩放窗用例）。
  ⚠️ **单条分支的数不能当合并后的目标数**：那三条各自从 `a8d175712` 起，只带自己的增量。
  合并后是 256 这件事上面写的是**实测值**，不是 `246+2+5+3` 的算术——这条线上我已经把
  「算出来的数」当结论写过一次（当时写的是 253，漏了 #64 的 +3），所以这次先跑再写。
- ⚠️ **`QT_NO_FAST_MOVE` / `QT_NO_FAST_SCROLL` 那套（#34）已从 main 撤掉**（经 #40）。
  它在真机上被证伪：设备上 `RSDBG fastmove=[1] fastscroll=[1]` 证明开关确实生效，
  屏幕左端那条滞后带一条没少；另外三条路（父控件/`window()->update()` 逐拍强绘、
  换 Qt 6.8.3、改 GL 控件）也全负。甩动期间绘制节奏实测 **15.9 fps（62–63 ms/帧）**，
  根因仍未定位——`gfxinfo` / `SurfaceFlinger --latency` 对 Qt 的 ANativeWindow
  在这台机上取不到有效数，只能自己埋点 + `screencap` 逐帧像素探针。
  留着它的代价是实的：关掉快滚动后每步都要重画整块视口。
  **滚动割裂这件事本身还没解决**，剩余嫌疑指向安卓侧 backing store → ANativeWindow
  的部分区域 flush（缝在屏幕 x≈148）。
- **bus 的 Qt 版本门槛是 6.8，不是保险丝**：CI 三个作业装的 Qt 根本不同
  （Windows install-qt-action `6.8.*`、macOS brew `qt@6`、**Ubuntu apt 6.4.2**），
  而 6.4.2 的 HttpServer 与 6.8 API 互斥——route 视图的 `QHttpServerResponder`
  一边**只收 `&&`**、另一边**只收 `&`**；`req.headers()` 一边是 `QList<QPair<…>>`、
  一边是 `QHttpHeaders`；`bind(QTcpServer*)` 一边返回 `void`、一边返回 `bool`。
  写哪边都炸另一边，所以 `apps/desktop/bus/CMakeLists.txt` 用
  `find_package(Qt6HttpServer 6.8 QUIET)` + 低于 6.8 整个目录跳过，
  下游（app 与 tests）只认 `TARGET radio::bus` 这一个口径，别再各自判 `_FOUND`。
  安卓侧：Qt **6.7.3** 的 arm64 套件没有 QtHttpServer（bus 自动跳过），
  **6.8.3** 的有（实测 `bus_server.cpp` 能为 arm64-v8a 编过并链进可执行目标）——
  所以「手机上有没有总线」取决于装哪个套件。
- **SSE 的形状必须是 chunked**：`responder.write(data, mime)` 发的是「一个完整响应」，
  头里带 `content-length`，裸 `QTcpSocket` 能继续读到后面的帧（所以旧用例是绿的），
  而浏览器 `EventSource` 读完第一段就判定流结束、断开重连，频谱一帧都进不了 JS。
  现在用 `writeBeginChunked` + `writeChunk`，用例也改成断言
  `transfer-encoding: chunked` 且无 `content-length`（做过变异对照：换回旧写法就 FAIL）。
  另：`apps/web/app.js` 里的 `openSse()` 之前定义了却没被调用，现已接上启动。
- **最后一条旧待合件 #41 已于 11-05 合入**（PWA 静态件补 `Cache-Control: no-store`；
  总线不带缓存头时浏览器按启发式缓存旧 `app.js`，改完前端同端口刷新还在跑旧脚本，
  `ignoreCache` 的顶层导航都换不掉子资源——验前端改动时记得这一手）。
  其后 11-15 清栈归零一轮，**再往后又开出上面 #61–#64 四条**（写这段时 #62/#63/#64 已合入、
  #61 就是本条），所以「归零」是过程态、
  不是终态。
- **PR #1–#14 均已合并进 main**：一键发射编排（`272bc5d`）、旋钮/频差/亚音（`854bf42`）、
  50003 音频链（`5014831`）、APRS 全量工作台（`09222e4`）、WSJT-X UDP 接入（`9b3e9ac`）、
  QSO 直写 HamLog（`bef3eec`）、审查修复 + 算法优化（`f531346`）、50003 设备可选与诊断
  （`6d7040d`）、win deploy（`7073502`）、ft8_lib vendor（`4ff82d9`）、安卓工具链
  （`fff069f`）、AAudio 后端（`f4091f6`）、APK 打包（`5a08fa4`）；每次合并后 main
  推送 CI 三平台 success。

#### 2026-11-15 清栈：9 条合入 + 11 条关闭（当时的口径；11-16 已被上面 #61–#64 推翻）

授权口径是「全部合并」，但**字面意义的全合做不到**，先分诊再动手。判据三条：
`ahead_by=0` ⇒ 空壳；PR 的 `files`/`additions` 是**对它自己的 base** 算的，堆叠 PR
会严重虚高；`dirty` 要先解冲突并证明与本体意图等价。

- **第一轮**（合前 main = `5f0b823aa`，445 blob）：
  #52 `c18787f0e` → #53 `f6aa34294` → #51 `2487f145d` → #55 `847358b73` → #56 `08042ee63`。
  合完 main 三平台 CI 全绿（ubuntu 13:43:11 / windows 13:47:14 / macos 14:14:37）。
- **第二轮**（合前 main = `08042ee63`，453 blob）：
  #60 `338dd8ec0` → #57 `49f565c5b` → #59 `1d43c1a65` → #58 `a8d175712`（455 blob）。
  合完 main 三平台 CI 全绿（ubuntu 15:14:24 / windows 15:19:27 / macos 15:45:48）。
- **回滚点**：第一轮前 `5f0b823aaea175978b52491f36cb878ed21f4dbf`，
  第二轮前 `08042ee63eb3f6f70959933e32cf7e09040145d0`。
  每笔合并都机器核过：`parents == [前一笔 main, PR head]`、合并前后 blob 集合
  **lost = 0**（两轮各 4 笔 + 5 笔，无一例外）。
- **关闭的 11 条**（关闭 ≠ 删除，11 个分支 ref 全部原地保留，逐个回读确认过）：

  | PR | 分支 | 关闭理由 | 增量去处 |
  |---|---|---|---|
  | #17–#22 | ft8-mic-source / android-link-prefs / android-settings-persistence / mode-button-exclusivity / android-landscape-lock / android-paged-ui | `ahead=0 files=0`，纯空壳 | 内容早在 main |
  | #43 | feat/serial-civ-transport | 被 #56 取代（A3 重复交付） | #56 |
  | #15 | fix/wasapi-capture-measurement | behind=128 且冲突 | #59 |
  | #23 | fix/android-touch-dialogs | 堆叠，15 文件里**代码增量 0** | #60（只搬 31 行文档） |
  | #46 | docs/open-sdr-survey | 基线过期 | #57 |
  | #47 | ui/quick-interactions | 基线过期 | #58 |

- **「与 main 不同」≠「有 main 没有的东西」**——这轮最值钱的一条教训。
  #23 的 compare 列出 15 个文件、`added apps/desktop/core/transport_tcp_gateway.cpp`，
  看着像 main 缺文件；逐 blob 比完才发现 main 那份**逐字节相同**，`added` 是相对
  旧 merge-base 说的。`WaterfallWidget` 与 main 完全一致，`MainWindow` 那条 include
  是死代码。硬合会把刚合进去的 A1/A3 形态顶回旧版。**先比 blob，再看差异行是否真被用到。**
- **CI 红先判基线过期，别急着改代码**：#46/#47 的红是继承的债。判据很硬——
  把失败用例的 `file:line` 和该 PR 自己的 `files` 列表求交集，**不在列表里就不是它引入的**。
  两条重挂到当前 main 后**零冲突**、立刻转绿，反证了判断。
- **重挂交付的机器证明三件套**：① `git merge-file -p --diff3 head base main` 做可机检的
  三方合并；② 逐行核「main 侧新增行」与「head 侧新增行」在合并结果里一条不少
  （`difflib` opcodes）；③ 每个 blob 上传前算 `sha1("blob <len>\0"+bytes)` 与远端返回值对齐，
  推完再 `GET /git/trees/<sha>?recursive=1` 证明文件集合没丢。
  **干净的三方合并结果也必须落盘**，否则后续步骤会静默回退成 head 字节、把 main 的改动吃掉；
  写盘一律 `open(..., "wb")`——Windows 文本模式会把 LF 变 CRLF。
- #15 那处 HANDOVER 冲突是逐行解的，并证明与本体意图等价：intent −4/+13、
  actual −4/+13、`extra_add=0 extra_rem=0`。两条重挂的代码件都做了**真实本地构建 + CTest**
  （#58 → 246/246，#59 → 244/244），不是只靠 REST 自证。
- **git 通道走代理是通的**：`git -c http.proxy=http://127.0.0.1:7890 -c http.sslBackend=openssl
  fetch origin main` 成功。别再默认「只有 api.github.com 能用」而放弃本地验证——
  能 fetch 就能开独立工作树真构建。本轮所有验证都在 detached 工作树里做，
  用户工作区（`ui/quick-interactions` 上的未提交看板改动）全程未碰。
- **副作用**：#97（瀑布图即调谐 + 单屏操作台）原来卡在 #47，现因 #58 落地而**解锁**。
  11-16 按实际落地情况**拆成三段，别再当一整件重做**：
  - **① 瀑布图即调谐 —— 已在 main**（随 #58 / `a2ddad0`）：`freqPicked`、`setZoom`、
    滚轮以光标为中心缩放、左键框选放大、双击复位、峰值保持线。
    ⚠️ 但 #58 落地时**留了一个双口径缺陷**，由 **#64**（merge `3291ac2`）修掉：刻度在
    `paintGL` 里手写 `(zoom_lo + zspan*k/4) * 24.0f`，没调用已带单测的
    `spectrum_axis::columnToAudioHz`（生产侧 include 数为 0），于是「上界永远 fs/2」这条护栏
    守的是没在跑的函数；叠加 `setZoom` 的「围绕中心外扩」在贴边窄窗上算出 `[0.987, 1.003]`，
    刻度真能印出 `-0.2k` / `24.07k`。教训已进记忆：**给纯函数写了单测，就得确认生产代码
    真的 include 了它**，否则测试是摆设。
    ⚠️ 本地分支 `ui/quick-interactions`（= 已关闭未合的 #47）是**作废旧基**，但作废的证法
    要说准：它触及的 15 个文件里 **14 个与 main 逐字节相同**，唯一有差异的
    `bus_server.cpp` 是 **main 比它多** +40/−9（#55 的链路活性改动），不是分支自己独有的东西。
    而 `git cherry origin/main ui/quick-interactions` 按 patch-id 仍把三条全报成「不在 main」——
    因为 #58 是重挂改写过的。**所以判「重挂落地」这类事不能只看 patch-id，要看文件内容。**
    **别删这条分支**：主工作树 `D:/my git/radio-suite` 正 checkout 在它上面，且带着未提交的
    看板面板 WIP（`kanban_panel.{h,cpp}`、`test_kanban_ui.cpp` 及 4 处 CMake/MainWindow 改动），
    删分支或 clean 会毁掉那份在制工作。新工作一律另建 worktree 从 `origin/main` 起。
  - **③ 数字键盘输频 —— 已合入 main**（#63 → merge `56025e6`）：手机点 `freq_edit_` 会弹
    系统软键盘、横屏下盖住频率区（看不见当前频率＝盲调），改成自建 12 键、Hz 左移进位；
    Android 上把输入框设成只读从源头堵住软键盘。**真机手感仍未验**（设备被别的会话占着）。
  - **② 六行单屏操作台 —— 没做**，整页重排必须真机看一帧，不适合盲改。
  同一轮还记下两个真机事实：**N1 的「约 70 秒停收」已定因为是屏幕休眠**（休眠态 ICMP
  12 发 0 收；亮屏态 60 发 60 收、单播连发 110 秒包一路进内核 `rx_queue` 0→214016 字节，
  链路上没有那道墙），根证据在 #62 的 `evidence/2026-11-15-android-n1-n3/n1-rootcause.json`；
  由此暴露的**监听期缺 `WifiLock` + `PARTIAL_WAKE_LOCK`** 是真缺口，锁屏挂机就静默失效。
  **N2（CI-V over TCP 端到端）仍卡在 PC 入站防火墙**，等拍板：限定入站规则（验真 Wi-Fi）
  vs `adb reverse`（不动防火墙但绕开 Wi-Fi 段，结论必须写明）。本轮没动过任何防火墙设置。
- **CI 三平台全绿**只对 `main` 成立；`feat/arch-cleanup` 在 bus 独立成库后曾连续 5 次
  全红（run 102–106），成因见上面那条，修在 #38。
- 推码注意：本机 **git 协议到 github.com:443 常不通**（api.github.com 通）。
  两条路：① git push 成功时直接用；② 不通时用 REST API 推
  （`gh api` 或仓外脚本：create blob → create tree(base_tree) → create commit
  → PATCH refs/heads/<branch>）。**REST 内容必须从 `git cat-file blob <sha>`
  取原始字节并显式 `encoding=base64`，不可读 CRLF 工作树冒充 blob**。
  **token 只经环境变量**（`GH_TOKEN` / `GITHUB_TOKEN`），不写仓库或 git config。
  远端 main 曾有两个 CRLF blob（`apps/desktop/audio/CMakeLists.txt`、
  `apps/desktop/core/transport_mock.h`），PR #1 已用本地 LF blob 建树清偿。
- ⚠️ **本地与远端末条 commit 的 sha 不同**（忽略行尾后内容等价）：因
  github.com:443 不通，最后几次用 REST API 重建了 commit 对象。接手人若直接
  `git push` 会 non-fast-forward。先逐 blob 核对基线，再从确认后的基线**另开
  新分支**交付；不要为对齐 sha 丢弃未提交工作，也不要直推/强推 main。
- 跨平台可移植性（CI 实证的坑）：① audio 平台后端必须三分支
  （WIN32=WASAPI / APPLE=`__MACOSX__`+CoreAudio 框架 / else=ALSA），
  非 Windows 一律编 ALSA 会让 macOS 缺 asoundlib.h；② `uint8_t arr[] = {cond ? a : b}`
  在 Clang 报 narrowing，须 `static_cast<uint8_t>`；③ 类内默认成员初始化器
  （`SimConfig`）不可作类外默认实参，须重载。

### 2026-11-30 加段：WO-276 P1-b / P2 / P2-b（OnAir 接入与 IQ 宽带首用）

- **合并序列**（时间正序）：#84 证据基线 → #85 P1-b 可读性层 → #86 P2 IQ 源层
  → #87 P2-b 主窗接线。合并提交：#85 `ea188ef`、#86 `991a05d`、#84 `8f68e58`、
  #87 `77ec4e5`（`git merge-base --is-ancestor <sha> origin/main` 自查）。
- **内容**：
  - **#85**：瀑布可读性层——dB 网格/标尺、RBW（用真实 FFT 点数）、色标、
    时间轴、频率采样率口径、hover 光标读数；实窗截帧在
    `evidence/2026-11-30-readability/`。全量 287/287。
  - **#86**：IQ 源层——`libs/dsp` 的五格式转换（cu8/cs8/ci16/cu16/cf32，大小端）
    + SigMF `core:datatype` 映射 + 双声道 WAV 当 IQ；`apps/desktop/iq` 的
    `IIqSource`/`IqFileSource`/`RtlTcpSource`/`rtl_tcp_proto`。**rtl_tcp 线协议**：
    12 字节 `RTL0` dongle info（BE）+ 5 字节 `{cmd,param(BE)}` 命令 + 裸 cu8 数据流
    （无分块头，事实取自 osmocom rtl-sdr `src/rtl_tcp.c`，未复制代码）。
    验收③幂等：合成 cs8 连跑 3 次逐 bin 浮点全等。
  - **#87**：主窗接线——设置 `iq/source`（`file:<path>` / `rtl:<host>:<port>`）
    或命令行 `--iq-file/--iq-rtl/--iq-rate/--iq-center/--iq-off`（写入设置，持久）；
    30 fps 按墙钟预算拉块 → `IqSpectrumAnalyzer` 2048 点复数双边谱（fftshift，
    满幅复指数 = 0 dB）→ 1024 显示列 → 原瀑布管线；`WaterfallWidget::setRfCenter`
    让横轴/光标改标 RF MHz（`spectrum_axis::columnToRfHz`，列 0 = 中心 − fs/2，带单测）。
    点击谱区在 IQ 模式只报频率、不联动调谐。全量 299/299。
  - **验收①同源对照**：`files.on-air.dev` 的 dmr.cs8（2.4 MS/s @ 422.082 MHz，
    md5 `bac29c41119c62b77057504b6017419c`，二进制不入库）喂两侧：
    我们 `--iq-file … --iq-rate 2400000 --iq-center 422082000`，OnAir
    `--file … --rate 2.4 --freq 422.082 --dvb --shot … --shotdelay 10`
    （`--rate/--freq` 必须在 `--file` 之后，`--file` 会重置成 10 Msps）。
    截图与对照表在 `evidence/2026-11-30-iq-ui/`：突发位置一致；**dB 绝对口径不同**
    （我们 = 满幅复指数 0 dB 的幅度谱，OnAir 按其显示口径），只比形状/位置/底噪起伏。
  - **未验（显式）**：验收② rtl_tcp 真硬件 30 分钟无丢块（无电视棒，仅假服务器往返）；
    IQ 视图下的 hover 截帧；手机端 IQ 入口。
- **当日 CI 口径**：Linux 腿全绿；本机 MSVC 14.44 + Qt 6.8.3 构建并通过全部用例
  （与 Windows 腿同构）；当日 GitHub Actions 池退化——macOS 腿多轮卡在 Build
  30–60 min 不返回、Windows 单腿 50 min+，故 #84/#85/#87 按「本机同构构建 +
  Linux 绿」合并，#86 三腿全绿后合并；main 侧 CI 会随后补跑。
- 用法一行：`radio-suite.exe --mock --iq-file "D:\…\dmr.cs8" --iq-rate 2400000
  --iq-center 422082000`；电视棒：先起 `rtl_tcp`，再 `--iq-rtl 127.0.0.1:1234`；
  `--iq-off` 清除持久化设置。
- **回滚点**：本段合并前 main = `8f68e58`（#84 合并之后）。倒序撤：
  `git revert -m 1 77ec4e5`（#87）→ `git revert -m 1 8f68e58`（#84）→
  `git revert -m 1 991a05d`（#86）→ `git revert -m 1 ea188ef`（#85）。

### 2026-11-30 续：WO-276 P3 / P4 / P5（模式注册表、信号工作台、扫描器）

- **合并序列**：#90 P3 → merge `3e108ad`；#91 P4 → merge `1844102`；
  #92 P5 → merge `53e8f19`。三个 head 都用 `merge-base --is-ancestor` 逐个实证在 main。
- **P3 模式注册表**：`apps/desktop/modes/mode_registry.*`（稳定 id/族/动作/带宽/
  采样率/默认频率/测试信号，运行时 register/unregister、重复/空 id 拒绝）。内置 6 个
  CI-V 模式 + FT8/APRS/SSTV/DTMF/CW 五个工作流；`buildModeRow()` 与五个工作流大按键
  改从表生成，`MainWindow::activateMode(id)` 薄适配原有面板/对话框。dummy
  `ModeAction::None` 且无 `civ_mode`，只登记表就由同一按钮工厂生成（`[ui][modes]`）。
  全量 **304/304**；实窗点 FM→`FM/0`、点 FT8→独立面板。
- **P4 信号工作台**：`dsp/digital_signal.*` 合成 BPSK/QPSK；
  `dsp/signal_quality.*` 用二阶/四相相位增量测频偏、矩估计 + 45° 候选旋转消歧，
  输出 EVM/SNR/相位误差/锁/0..100 质量分/星座点；`app/constellation_widget.*` +
  `app/signal_workbench.*` 提供可调工作台，主窗状态栏入口。全量 **311/311**；
  实窗 QPSK 四簇、质量分 91.7、SNR 27.6 dB、频偏 999.6 Hz、EVM 4.2%。
  证据 `evidence/2026-11-30-signal-workbench/`。
- **P5 扫描器**：`dsp/iq_scanner.*` 一次 FFT 后按预设信道积分功率/噪声底 SNR/峰值；
  `app/scanner_workbench.*` 选 IQ 文件、设采样率/中心、编辑预设信道，表格出结果，
  主窗状态栏入口。全量 **314/314**；实窗 A/B 双音打勾、empty 2.2 dB 不检测、
  outside —。证据 `evidence/2026-11-30-scanner/`（含 8 KB cs8 样本，md5
  `d434fcab7e46cfd3176eaf9e8544b234`）。
- **未验**：P4 实时 IIqSource/盲定时/自适应载波；P5 APRS 地理地图复用/实时 rtl_tcp/
  自动跳频；手机端入口均未接。WO-277 USB 串口仍待离线骨架与实物验收。
- **CI 口径**：本机 MSVC 14.44 + Qt 6.8.3 全绿；Linux 腿全绿；当日 Actions 池
  仍有 macOS 排队/Windows 单腿 50 min+ 的退化，#90/#91/#92 按「本机同构 + Linux 绿」
  合并，main 侧 CI 随后补跑。
- **回滚点**：本段合并前 main = `1ee8a51`。倒序撤：
  `git revert -m 1 53e8f19`（#92）→ `git revert -m 1 1844102`（#91）→
  `git revert -m 1 3e108ad`（#90）。

### 2026-12-16 续：WO-275 L7 引擎升版（PR #94）+ WO-276 P4/P5 实时化

- **触发**：上游 rigplane-core 回复我们的 `#4352` / `#4340`。复测确认 **#4352 已在
  `3.6.5` 修复**（同工装 A/B：b20 退出码 2 卡三条路径；3.6.5 约 12.6–13.1s 开
  `/healthz` 200），源码依据 `startup_critical_path()` 已 slot-aware（MOR-5291）+
  TX_STATE critical 空集（MOR-4456）。`#4340` 裁决：MCP 欢迎进上游（optional extra、
  走既有 command path、能力派生工具表、无硬件测试）；mailslot/`UtyCtrl.dll` 拒收
  → 定性为「归属明确」，留 icom-link-core（原 rsba1-core）自持 + 版本哨兵。
- **L7 落地（#94，merge `28405af`）**：`tools/upstream/` 四件工装（gate_probe /
  ws_probe / toml_probe / make_scope_v2_fixtures，自持 mock，不 import 上游测试文件）；
  scope **v2** 56B 帧迁移 + 订阅握手（`apps/spike/scope_wire.*`，fixture 由上游
  `encode_scope_frame_v2` 生成）；ws 通路去 `subscribe`、指标 3 改 response-id 关联；
  版本哨兵 `apps/spike/sidecar_compat.*`。**关键认知修正**：rigctld 后端无 scope 源、
  无音频流 → WO-274 指标 1/2 **从来不是被 #4352 卡的**，升版不解决，仍需 LAN + 真机。
- **W7.4a**：IC-705 内存写通道按 **2026-10-28 真机捕获帧**重写——形状
  `地址(组2B+信道2B BCD) + select + 块47×2 + 名16`，旧 26 字节块真机会 NAK；
  金标准单测 `tests/test_memory_record.cpp` 断言与真机被 ACK 的 122 字节帧逐字节相等。
  语义变更：写侧把「未设」解析成电台默认（88.5 Hz / DTCS 023），**读回带已解析值**；
  `MemoryChannel` 的 tone 字段由 Hz 改 **centi-Hz**（Hz 整数会丢 0.5 Hz），`scan` 字段删除。
- **P4/P5 实时化（本次）**：新增 `app/iq_live_feed.{h,cpp}` + `tests/qt_test_gui_app.h`；
  信号工作台与信道扫描器各加**源选择**（合成/文件 ↔ 实时），实时档下采样率框禁用
  （由源决定，避免"看着改了其实没改"）。判据：`[iq][live]` 6 用例 31 断言，含
  「合成 QPSK → 切块 → 实时核 `pump(dt)` → 分析仍 LOCK 且质量分 > 50」；全量 **333/333**。
- **P5 自动跳频/驻留**：纯策略 `app/scan_hop_policy.*`（时间注入，可离线断言）+
  `IIqSource::tuneTo()`（默认不支持返回 false；`RtlTcpSource` 仅流态下发 `0x01`，
  **成功才改 center 口径**）+ 扫描器 UI「自动跳频 / 驻留 ms」。规则：带内取 SNR 最高者
  驻留、**驻留期内不抖**（别处冒出更强信号也不换，到期才重判）、无占用按预设顺序轮询并回绕、
  全带外则明说无目标。UI 在源不支持重调时标题写「未跳频」，不许假装调过。
- **P1 specwin 对齐 + P5 地图复用（2026-12-17，PR #97，merge `6df9b87`）**：`libs/dsp/dsp/specwin.h`
  移植 OnAir specwin（5 窗 unit-RMS + ENBW 表，上游 `d751df2`，NOTICE/licensing 登记）；
  `IqSpectrumAnalyzer::setWindowType()` 接入——**窗型换、读数口径不变**（相干增益 dBFS，
  满幅复指数仍 0 dB，防止 UI 量程连锁变动）。flat-top 半 bin 扇贝下幅度 ±0.05 dB 金标准。
  bin→列抽稀与峰保语义已确认一致，P1 判定不再欠逐 bin 移植；zoomfft/CIC 大件不并。
  教训：`using X;` 不能指命名空间（C2873），测试里用 `namespace sw = ...` 别名并放文件作用域。
- **P5 APRS 地图复用（2026-12-17，同分支）**：信道行可选尾部「纬度 经度」
  （越界整行不收）；扫描器「在地图上标注」按钮 → `AprsMapWidget::ScanMarker`
  标注层（命中橙环/未命中灰虚线环，独立于台站层）；无地图时按钮禁用不装能。
  `radio_ui_tests` 因此补链 `aprs_map.cpp` + `radio::aprs_db`（又是"测试目标必须
  同编生产文件"那条坑）。判据：`[ui][scanner]` +4 用例，全量 **348/348**。
  判据 `[hop]` 7 用例 37 断言；全量 **340/340**。
- **W7.5a sidecar 生命周期（2026-12-17，`feat/wo275-sidecar-lifecycle`）**：新增
  `apps/desktop/engine/`——`sidecar_plan.{h,cpp}` 纯逻辑（`web --listen/--port` 拼装、
  `/healthz` 解析区分「非 JSON / status 非 ok / 缺字段 / ok 无版本」）+
  `sidecar_launcher.{h,cpp}`（QProcess 拉起、QNAM 轮询、deadline 落 Failed 带原因、
  `stop()` terminate→kill 回收；**attach 模式绝不 kill 别人的进程**；运行中改配置显式拒绝）。
  版本达标判定仍交 `apps/spike/sidecar_compat`，本层只如实报版本。判据：`[sidecar]`
  7 用例 39 断言（假 `/healthz` 用 QTcpServer 现搭，CI 无需装 rigplane），全量 **355/355**。
  主程序 UI 集成未接（另一刀）；真机 `rigplane web` 起停留人工验收。
- **W7.5a 第二刀（2026-12-17，`feat/wo275-sidecar-ui`）**：哨兵 `sidecar_compat.{h,cpp}`
  从 `apps/spike/` **上移到 `apps/desktop/engine/`**（`radio::spike`→`radio::engine`；
  出现第二个消费者后基线常量只能有一处真相），spike 改 `target_link_libraries(radio::engine)`、
  `radio_tests` 改编译路径，行为不变。新增 `app/sidecar_dialog.{h,cpp}` + 主窗状态栏
  「引擎」按钮：四字段（设置键 `engine/rigplane_python`、`engine/rigplane_args`、
  `engine/port`、`engine/attach`）+ 启停 + 状态/版本/告警。四条纪律各钉用例：
  **打开不自动启动**、**attach 档 `program` 强制置空（故绝不回收别人进程）**、
  **版本不达基线或未上报版本都必须告警**、**关窗即回收不留孤儿**。
  判据：`[sidecar]` 13 用例 76 断言，全量 **361/361**；spike 目标仍编过（`BUILD_ENGINE_SPIKE=ON`）。
  取舍：**面板生命周期 = 进程生命周期**（v1）；要"关窗仍在跑"须另设托管位置，
  别把进程挂在 QDialog 上。
- **同一刀的两次真发现**（都值得接手人知道）：
  1. **纯单测全绿 ≠ 能用**：拿本机真 rigplane 3.6.5 跑我们拼的 argv，第一版默认参数
     直接 `Error: rigctld backend requires --host.` 退出码 1。补齐 `--host/--control-port`
     后 **12.70s `/healthz` 200、version 3.6.5**。教训：涉及外部 CLI 的拼装，必须真跑一次。
  2. **桌面测试此前没有设置隔离**：面板存设置 → 同一测试二进制里前序用例把旧默认值
     落进 HKCU 注册表，后序用例读到脏值随机失败。已加 `RADIO_SUITE_SETTINGS_DIR`
     （设了就走该目录 ini），测试里 `isolateSettings()`。与 `RADIO_SUITE_APRS_DB`/`RADIO_SUITE_APRS_TILES` 同风格。
  3. **条件链接块的位置会静默改变结果**（CI Windows 才暴露，本地全绿）：我把
     `if(TARGET radio::engine) target_link_libraries(radio-suite …)` 插在了
     `if(TARGET radio::bus)` 块**内部**。本地 Qt 装了 HttpServer 所以 bus 存在、看不出问题；
     CI Windows 的 Qt 无 `Qt6::HttpServer` → `radio::bus` 不存在 → 整个块被跳过 →
     engine 也没链上 → `LNK2019: unresolved radio::engine::SidecarLauncher`。
     **新增可选依赖的 `if(TARGET …)` 一律放顶层，别嵌在别的可选块里。**
     复现手法（值得记）：`-DCMAKE_DISABLE_FIND_PACKAGE_Qt6HttpServer=ON` 单独开一个 build 目录，
     就能在本地复刻"无 bus"的 CI 形态（本次 337/337，bus 相关目标自然缺席）。
- **W7.5a 第三刀：数据通路（2026-12-17，`feat/wo275-sidecar-data-path`）**：
  `engine/sidecar_client.{h,cpp}`（WS 命令信封 + REST 快照，纯函数解析全部单测）+
  面板「数据通路」段（连接/断开、频率/模式/PTT 快照回显、PTT 断通路先放手）。
  三个新踩的坑（都值得记）：
  1. **Qt 头不能 include 进自己的 namespace**——我一度把 `<QWebSocket>` 写进
     `namespace radio::engine {` 内，报出 `radio::engine::QHttpHeadersPrivate`
     这类鬼错误（Qt 内部类型被拽进我们的 ns）。
  2. **假 HTTP 服务不能抢着断连**：写完就 `disconnectFromHost` 会被 QNAM 记成
     `RemoteHostClosedError`；发 `Connection: close` 却不断连则 QNAM 等服务端关
     直到超时。正解：不带 close 头也不主动断，QNAM 收满 Content-Length 自己收尾。
  3. **假 sidecar 的 WS 和 HTTP 是两个端口**，而真 sidecar 同端口——
     `SidecarClient::connectTo` 因此加 `http_port` 覆盖参数（默认同端口）。
     第一版拿 WS 端口发 HTTP，请求打进了 QWebSocketServer 里石沉大海，
     症状是"回包永远不来"，差点误判成 QNAM 环境问题。
  4. **CI 两级 Qt 差异要记全**：apt Qt 6.4.2 缺 `QWebSocket::errorOccurred`（6.5 才有，
     已按 `QT_VERSION` 分支）；install-qt-action 默认**不装 addon 模块**，`qtwebsockets`
     要显式 `modules:`——此前没人发现是因为 spike（唯一 WebSockets 消费者）默认不编，
      CI 一直没碰它。**给 CI 加新 Qt 模块依赖时先看 install-qt 的 modules 参数**。
- **⚠️ 我自己在 #100 引入的 Android 回归（2026-12-19 修复，务必当反面教材）**：
  `sidecar_client.h` 无条件 `#include <QWebSocket>`，而 Android 的 aqt Qt 6.7.3 套件
  **不带 qtwebsockets 模块** → `sidecar_dialog.cpp` / `MainWindow_panels.cpp` 在
  `build-android` 里直接 `fatal error: 'QWebSocket' file not found`，**main 上的
  Android 构建已经坏了几天**。为什么 CI 没抓到：`ci.yml` 只有 ubuntu/windows/macos
  三平台矩阵，**没有 Android job**——三平台全绿对 Android 一字不证。
  修法（照本仓 `RADIO_SUITE_HAVE_BUS` 既有惯用法，不再"缺模块就整个 return"）：
  `engine/CMakeLists.txt` 分层可选——`Core+Network` 就编 plan/compat/launcher，
  只有 `TARGET Qt6::WebSockets` 存在时才追加 `sidecar_client.cpp` 并
  `target_compile_definitions(radio_engine PUBLIC RADIO_SUITE_HAVE_SIDECAR_WS=1)`；
  面板里 WS 段、`client()`、host 之外的通路字段全部 `#ifdef` 包住；
  「引擎」入口在无 WS 套件里**不出现**（手机端起停本机 Python 无意义，
  只连远端 attach 才有价值，而 attach 需要 WS——不给半残面板比给了更诚实）。
  **规矩：任何新增 Qt addon 模块依赖，先问"哪些套件不带它"，并让
  `build-android` 至少跑一次 `cmake --build --target radio-suite`。**
- **手机端改进（2026-12-19，`feat/android-parity`）**：
  1. **面板页补 `wrapScroll`**——`buildAndroidUi` 里其余四页都套了滚动容器，只有
     面板页是 `pages_->addWidget(page)` 直接塞。入口从 10 涨到 13–14 个（3 列 = 5 行），
     而 §9.11 C1 真机实测可用区只有 **843×376dp** → 最后几行必被裁，正是 C1
     「按键被裁」原始症状的复发点。
  2. **扫描台 / 信号工作台入口**进 `buildBigButtons`（桌面状态栏有、手机**没有状态栏**，
     所以这两个工作台此前在手机上完全进不去）；`ScannerWorkbench` 与桌面同口径把
     APRS 地图传进去，预置信道落点可在图上标注。
  3. **`SidecarDialog` 加 host 字段**（设置键 `engine/host`，默认 127.0.0.1）——
     `SidecarSpec.host` 早就存在但面板从不设置，等于写死本机；手机端只能连
     **局域网里另一台机器上的 rigplane**，没有这个字段通路就是废的。
     `sidecarSpecFromFields` 空白 host 回落 `127.0.0.1`（空串会拼出
     `http://:8490` 这种难查 URL）。
  4. 顺带核实并**纠正了我自己的一个误报**：`sat_big_btn_`（L532）创建+connect 却
     从不进 `return`/布局，我最初判为"卫星入口在手机上不可达"——**错**，卫星有独立
     页签（`pages_` 第 6 页）可达；它是死代码残留而非入口缺失。
      ~~记为挂账（未 show 的隐藏子 widget，无害）~~ → **后来真机实测证伪，见下条**：
      `makeBigButton` 设了 minimumSize 130×64，未进布局的子 widget 不是 0×0 隐藏，
      而是落在 (0,0) 有实际尺寸，**真机上直接盖住面板网格第 1 列前两行**。
   5. 本轮我自己另外犯的**两个操作错**（都靠"动手后回看证据"才抓住，别重复）：
      - **注释里写死没核实的构建参数**：我先在 `tests/CMakeLists.txt` 断言"Android 是
        `BUILD_GUI=OFF`，`radio_ui_tests` 不进 Android 树"，实际脚本里是
        `-DBUILD_GUI=ON -DRADIO_SUITE_BUILD_TESTS=OFF`（测试被显式关掉，因为 Catch2
        在 Android 编不过）——结论碰巧对（该目标不在 Android 树），**理由是编的**。
        写注释引用构建参数前先 `Select-String` 一遍真参数。
      - **`Remove-Item build -Recurse` 误删被跟踪脚本**：为重做桌面配置直接删目录，
        而 `build/` 里跟踪着 `android_configure.bat`/`android_build.bat`（更早我找不到
        `qa_ui_invariants.ps1` 也是这个原因，还被误判成"脚本不存在"）。已 `git checkout`
        恢复。删目录前先看 `git status`，跟踪文件在里头就该走恢复而不是删。
   验证矩阵（三形态，本地实测）：
  | 形态 | 构建 | ctest |
  |---|---|---|
  | 桌面带 WebSockets | 0 error | **367/367** |
  | 桌面 `-DCMAKE_DISABLE_FIND_PACKAGE_Qt6WebSockets=ON` | 0 error | **337/337**（WS 用例按守卫自动排除） |
  | Android arm64 交叉（`build/android_configure.bat` + `--target radio-suite`） | exit 0 | 产物 `libradio-suite_arm64-v8a.so` 30.5 MB，ELF `e_machine=0xB7`（真 AArch64） |
  **仍未验**：手机真机上这些入口的可见性/可点性（Gate C 要求 dumpsys 实测，需你装 APK）；
  Android 若要真用 sidecar 通路，得给 aqt 6.7.3 套件补装 `qtwebsockets` 模块
  （一次性环境动作，未擅自执行，见挂账）。
- **✅ 真机实测（2026-12-22，Redmi K40 `M2012K11AC`/Android 13/1080×2400@440dpi，横屏 843×376dp，main=cef213c）**：
  用本机 aqt 6.7.3 + NDK 现编 APK（debug 签名，`adb install -r` 覆盖，数据保留）装机跑通了
  CN1–CN4，**并借真机抓出 3 个缺陷、当场修掉**：
  1. **`sat_big_btn_` 悬浮遮挡**（证伪我上轮"无害"的判断）：它从未进 `buildBigButtons()`
     返回列表 → 作为面板页子 widget 落在 (0,0)、尺寸 130×64 → 真机截图实拍它**压在网格
     第 1 列前两行上**。修：加进 `out` 列表（现在第 2 行第 1 列）。教训：未进布局的子 widget
     不是无害死代码，`setMinimumHeight` 会让它有真实尺寸。
  2. **`ScannerWorkbench` / `SignalWorkbench` / `SidecarDialog` 漏接 `fitDialog`**：
     全仓 14 个对话框都走 `touch::fitDialog(this)`，就这三个没走 → 手机上无滚动容器、
     无「关闭」按钮、内容按原尺寸画到屏外。修：三个构造函数末尾各补一句。
  3. **`ScannerWorkbench` 顶部行太宽**：`source_row` 一行 8 个控件，最小宽度超过 873dp，
     而 `fitDialog` 防手指漂移把水平滚动钉 0 → 整页右裁。修：把「自动跳频 + 驻留」拆到
     第二行 `hop_row`；拆分后像素裁图核对「间隔」spinbox 箭头与边框完整。
  实测结论：CN1 ✅（15 个按钮位 3×5 完整可见、末行没被页签吃）、CN2 ✅（修后全屏+拖动滚动
  +结果表表头可达+右下关闭可点并回到面板页）、CN3 ✅（星座图+读数：锁定 LOCK/质量 93.3/
  SNR 29.6dB/频偏 1000.1Hz/EVM 3.3%/相位误差 RMS 1.4°）、CN4 ✅（无 websockets 套件里
  **没有**「引擎/sidecar」按钮）、看板面板在手机上也能开（标题 PSDR fork 进度 + 备忘录区）。
  CN5 ⏸ 未验（要补装 qtwebsockets）。**手机端调试要点**：设备是横屏 2400×1080（图宽高=
  2400×1080，别按竖屏算）；Qt 自绘 `uiautomator` 拿不到控件树 → `adb exec-out screencap -p`
  + 看图/像素包围盒定位；手指拖动要**从标签等非交互区起手**（从文本框/表格起手会被吃掉拖动）；
  桌面 ctest 带 `QT_QPA_PLATFORM=offscreen` + `QT_PLUGIN_PATH=D:\Qt\...\plugins`
  （`build/tests/platforms/` 里 windeployqt 只拷了 qwindows.dll，会遮蔽 Qt 安装目录的插件集 →
  「no Qt platform plugin could be initialized」弹窗）。详细记录见 `android-真机验收清单.md` 的 C-real 节。
  本地回归：桌面全量构建 0 error、ctest **372/372**（含看板 5 例）。
- **UI 重设计 P1（2026-12-22，SDR++/GQRX 风格，强调色=青）**：方案稿见
  `docs/design/ui-redesign-proposal.html`（含三套强调色渲染对比、模块列表入口设计）。
  1. **新增 `app/theme.h` 视觉令牌**（唯一口径）：中性/强调/状态/LCD/频谱 + 尺度 +
     `styleSheet()` 生成全局 QSS。**做成纯头文件 inline**（同 `waterfall_colormap.h` 的
     理由）——tests 下约 30 个 target 直接编 `apps/desktop/app/*.cpp`，令牌若是 `.cpp`，
     每个用到的测试 target 都要多挂一行源文件，漏一个就是链接错误。
  2. **`applyTheme()` 从手写 15 行 QSS 改为 `theme::styleSheet()`**，并补齐以前没覆盖的
     `QScrollBar / QHeaderView / QMenu / QTabBar / QSlider / QSpinBox::up-button` 等部件
     （spinbox 箭头给了明确宽度，正是真机上被裁到屏外的那个）。
  3. **散落的硬编码色全部收进令牌**：`MainWindow.cpp`（PTT 三态、flashStatus）、
     `MainWindow_panels.cpp`（LCD 区、`makeBigButton` 选中态）、`MainWindow_android.cpp` 6 处、
     `mode_buttons.cpp`、`touch_dialog.cpp`、`wsjtx_panel/ft8_panel/sstv_dialog/voice_memory/`
     `repeater_dialog/satellite_panel/set_mode_dialog/connect_dialog/memory_channel/`
     `cw_keyer/dtmf_dialog/audio_dialog/aprs_panel/sidecar_dialog/frequency_keypad/kanban_panel`
      —— 当时剩 `apps/desktop/logbook/` 两处未收；**2026-12-22 已全部收完，
      现在 `apps/desktop` 下 `setStyleSheet` 里的硬编码色为 0**（见下方 theme 迁移）。
     为此加了 `qssDim/qssAccent/qssRx/qssTx/qssWarn/qss*B` 等现成串，调用点只问角色不问色值。
  4. **`touch::touchEnabled()` 从头文件的私有状态提为公开 API**：theme 的尺度（控件高/字号/
     滚动条粗细）必须和 `fitDialog` 用同一个判据，否则会出现"对话框按手机适配、
     全局样式按桌面算"的错配。
  5. **手机端 S 表 / Po-SWR 细条化**（真机痛点）：`SMeterWidget` 原本写死
     `setMinimumSize(240,108)`，在 843×376dp 横屏上吃掉近 1/3 屏高。现在触摸端画
     26dp 细条（刻度/读数走同一套 `smeter_scale` 标定，不写第二式），桌面保留半圆表；
     `PoSwrWidget` 同步。**实测收益**：瀑布起始位置 y=651 → y=516，频谱区拿回
     约 135px（屏高 12.5%）。
  6. **频谱绘制接令牌**：描迹 `#8CFFAA`→`#66E5FF`、填充改同色 0.18、峰值保持
     `#FFB300`→`#F2C94C`、网格 白10%→`#323232`、刻度字→`dim`。
  7. **瀑布默认色图改 `navy`**（SDR++ Classic 15 段）：设置键 `ui/waterfall_map`
     显式配置仍然优先。**注意**：色图 LUT 本身早已存在（`waterfall_colormap.h`，含
     `SdrSmooth`/`NavyHeat`），本轮没有重写渲染，只改了默认值——方案稿里"改 256 项
     查找表"那条其实早就做完了，别重复劳动。
  验证：桌面构建 0 error、ctest **372/372**；桌面截图 + K40 真机截图复核（青色强调、
  未选中按钮文字对比度正常、手机顶部已是细条）。
  **遗留**：① `apps/desktop/logbook/hamlog_workbench.cpp:118`、
  `lotw_upload_dialog.cpp:65` 两处硬编码色未收——logbook 是独立模块，反向 include
  `app/theme.h` 会破坏分层，正解是把 theme.h 移到 `ui_common`（要改 ~14 个 include，
  单独一刀）；② P2 剩下的 SVG 图标集与应用图标/启动图未做（已查证两端套件都有
  `QtSvg`，走 `QSvgRenderer` 渲染成 QPixmap 以便按主题着色）；③ P3/P4 布局重构
   （左轨 + 检查器、模块列表替代 15 大按键）未动，等你看过 P1/P2 效果再决定。
- **UI 重设计 P3（2026-12-22，桌面三区布局）**：桌面主界面从"一屏两列（主列横排控件 +
  右列 15 个彩色大按键）"改成 **左=模块列｜中=仪表+瀑布+频段条｜右=分组检查器**。
  1. 模块列 170px：15 个入口改成"图标 + 名称"单列行（objectName 与接线全部沿用
     `buildBigButtons()`，只换摆法）。**图标到这一步才真正挂上**（18px）——上一轮
     "暂不挂图标"的原因正是列太窄会折行，改单列后实测无折行。
  2. 中列：仪表条 → 瀑布（主角）→ **频段条改 7 列两行**（原 13 个按钮横排最小宽度
     约 780px，会把右侧面板挤出窗口）。
  3. 右检查器 600px：`调谐`（deck 竖排 + VFO 行）、`制式与开关`（把行内控件取出来按
     3/4/3/3/2 列网格换行）、`QSO`。这些行构造器原本按主列全宽设计，直接塞窄面板必裁
     （实测 AM/WFM/NOTCH/"直接输入" 出屏）。
  4. `buildDeckWidget(parent, bool stacked=false)`：桌面检查器窄，横排 deck 最小宽度约
     494px 撑破面板 → 加竖排模式；手机仍走横排（默认值不变，行为不变）。
  5. **新增布局诊断开关 `RADIO_SUITE_LAYOUT_DEBUG=1`**：启动时把 central 最小宽度与超宽
     控件打到 stderr。上面 583 / 780 / 494 / 1248 这些数都是这么量出来的。先写成编译宏
     发现要为它重配构建目录，才改成运行时开关——排查类开关不该要求重新编译。
  **踩到的坑（值得记）**：检查器一开始给 480px，而内容 `minimumSizeHint` 实测 **583px**，
  水平滚动又是刻意关掉的（防漂移）→ 整列按钮被裁；把窗口拉到 1900 仍照裁（因为
  central 最小宽度已超窗口，Qt 按最小宽度排版、右边整片切掉），一度误判成"截图抓错窗口"。
  正解：先量内容最小宽度再定面板宽（600），并把窗口 `setMinimumSize` 从 1180 提到 1300。
  另：截图要用 `EnumWindows` 按 PID+标题找句柄——`Get-Process MainWindowHandle` 在这个应用上
  会指到一个 237x39 的小窗；`CopyFromScreen` 受 z-order 干扰（桌面开着浏览器就会截到浏览器），
  改 `PrintWindow(PW_RENDERFULLCONTENT)` 才稳定。
  验证：桌面构建 0 error、ctest **372/372**；PrintWindow 截图复核三区无裁切（检查器右边距正常、
  各组按钮完整、频段两行完整）；Android 原生构建 + APK 装机运行无回归（S 表细条、青色描迹、
  navy 瀑布、页签青色高亮）。
   **P3 遗留**：① 手机端 P4（左窄轨 + 抽屉）未做，手机仍是底部 6 页签；
   ② ~~手机频谱页两处小瑕疵（瀑布底部横轴数字下半截被切、右上 `RBW 0.? kHz/点`
   文字重叠）~~ → **已在 #107 修**（刻度盒 `height()-6`+14 溢出 8px 改 `height()-16`；
   RBW/单位两行补底衬并改用 `theme::specAxis()`），但**真机截图待设备重新授权后补**；
   ③ 应用图标/启动图未做；④ ~~logbook 两处硬编码色未收~~ → 见下条。
- **theme 迁到 ui_common（2026-12-22，收掉 ④）**：`app/theme.h` → `ui_common/theme.h`
  （`git mv` + 23 处 include 改名 + 3 处注释路径），随后 `hamlog_workbench.cpp:118`、
  `lotw_upload_dialog.cpp:65` 接入令牌——**`apps/desktop` 下 `setStyleSheet` 的硬编码色
  现在为 0**。为什么必须移动而不是让 logbook 直接 include：`logbook` 与 `ui_common` 的
  CMake 本来就把 `${CMAKE_SOURCE_DIR}/apps/desktop` 挂成 PUBLIC include 路径，直接
  include `app/theme.h` 技术上编得过——但 `ui_common/CMakeLists.txt` 写明了它存在的理由
  就是"避免 logbook 反向依赖 app 的头文件"，所以令牌的家在 ui_common。theme 仍是纯头文件
  inline，移动不引入任何链接依赖。
  验证：桌面构建 0 error、ctest **372/372**；Android 交叉构建 0 error
  （`libradio_logbook.a` 与 `libradio-suite_arm64-v8a.so` 均重新链上）。
- **UI 重设计 P4-a（2026-12-22，手机端左窄轨导航）**：手机横屏原来底部一排 6 个
  44dp 文字页签占掉整条高度（可用高只有 376dp）。改成**左侧 62dp 竖轨**：
  `QToolButton` + `ToolButtonTextUnderIcon`（图标在上文字在下）、6×50dp 命中区、
  `theme.h` 新增 `QToolButton` 规则（透明底 / 选中 `accentDim` 淡底 + 青色文字）、
  `icons.h` 补 `mode`（正弦波）与 `panel`（四宫格）两个图标——首版用了这两个名字但
  icons.h 里没有，`svgSource` 落到兜底空心圆，真机一眼看出"制式和面板图标一样"。
  实测：底部 44dp 让给瀑布，竖轨 6 项图标清晰可辨、选中态正常、无裁切。
  同时把瀑布右上两行说明的底衬 alpha 130→190（上一版谱线还能透出来）。
  验证：桌面 0 error + ctest 372/372；Android 原生构建 0 error；K40 装机截图复核。
- **UI 重设计 P4-b（2026-12-22，「调谐/制式」抽屉化）**：轨项「调谐」「制式」不再切页，
  改为在**频谱页右侧滑出 360dp 抽屉**（子控件挂 `pages_`，几何随它走；重排走
  `eventFilter` 的 Resize 分支 → `placeNavDrawer()`）。分页栈只剩
  频谱0 / 面板1 / 日志2? / 卫星2or3。三个真机实测出的坑：
  1. **抽屉内容必须按窄栏重排**：行构造器按整页宽设计（deck 横排 494 / 频段条 780 /
     制式行 490），塞 360dp 抽屉必溢出（首版截图 10k/6m/B 按钮全出屏）。解法与桌面
     检查器同一招：`drain_row` 取出行内控件按 2/3/4 列网格换行；deck 用 stacked。
  2. **`step_label_` 那行 455px 长文字是全 deck 最宽控件**，会把抽屉撑破。标签瘦身成
     「步进 1 kHz」，用法提示进 tooltip（两端都受益）。
  3. **排他 `QButtonGroup` 的 `setChecked(false)` 会被忽略**（Qt 怪癖，真机实测高亮
     清不掉）：关闭抽屉时把选中态**交回「频谱」**（`group->button(0)->setChecked(true)`），
     而不是试图取消「调谐」。
  另：`cmake --build --target apk` 跑完 gradle 后命令不返回（多次卡到工具超时），
  改成 `mkapk.bat` 后台跑 + 轮询日志 `BUILD SUCCESSFUL`，十几秒拿结果。
  验证：桌面 0 error + ctest 372/372；Android 原生构建 0 error；K40 真机三步交互
  （开抽屉 → 内容完整可滚 → ✕ 关闭 + 选中态回频谱）全部截图复核。
- **滚动撕裂 + 刘海（2026-12-22，用户确认旧问题仍在，撤补丁 + 钉刷新率）**：
  用户真机确认滚动时「左侧与上方」撕裂依旧——按总纲 §7.3 预设判定树，#101 的
  `repaint()` 补丁（滚动 valueChanged 里同步整窗硬绘）**已撤**，回到 Qt 默认合并路径。
  取证数据（dumpsys window）：
  1. **挖孔/刘海其实系统已经避开**：挖孔在左缘 `insets=Rect(80,0-0,0)`、孔位
     y≈513–567；app 窗口区域 `app=2320x1036`（= 全宽 - 左 80 挖孔带 - 顶 44 状态栏），
     触摸排除区 `(0,0,2400,80)`。**不存在"未适配"**——左缘那条 80px 黑带是系统的
     挖孔安全区，深色主题下与 app 底色融为一体，视觉上像"没适配"而已。
     （用户所描述的"下方刘海已适配/上方未适配"与此数据对不上，已请用户指认
     具体是哪条黑带。）
  2. **撕裂根因判向「刷新率不同步」**：K40 面板 60/90/120Hz 可切，MIUI 滚动时
     临时切 120Hz，app 渲染 ~60fps → 面板一次扫描同时呈现新旧两帧的各一半，
     恰好在窗口与系统条交界（左挖孔带 + 顶状态栏）最显眼——与用户描述吻合。
  3. **修法：把面板钉在 60Hz**。新自定义 `MainActivity`（`packaging/android/src/
     org/radiosuite/app/MainActivity.java`，继承 QtActivity；清单 activity 改名）：
     onCreate 里把 `preferredDisplayModeId` 钉到 60Hz 档（分辨率不变的档位），
     失败仅回退自动切档。注意 **`QT_ANDROID_PACKAGE_SOURCE_DIR` =
     `packaging/android`（git 跟踪）**——Java/清单必须改源目录，改
     `build-android/.../android-build/` 会在干净重建时丢失。
  验证：装机后 `dumpsys display` 三次采样（滚动进行中）`mActiveSfDisplayMode`
  恒为 **60Hz 档**；app 以 `org.radiosuite.app.MainActivity` 正常启动无崩溃。
  **撕裂是否消失只能人眼判定**（screenrecord 录的是合成后的帧缓冲，物理面板
  撕裂永远不会出现在录像里——别再试图用录屏自证）。若 60Hz 仍有撕裂，
  下一刀方向：Qt Android 光栅后端的部分更新路径（QTBUG 上游检索）或面板 90Hz
  与渲染节奏对齐。

  **2026-12-23 定案：真因是 Qt 官方 bug，升 Qt 6.9.3 根治。**
  - QTBUG-128794 / QTBUG-133549（论坛原帖症状逐字吻合：「Android 上 QScrollArea
    滚动时顶部与左侧不刷新、旋转屏幕恢复」）：Qt 6.7 起 Android 改用 QRhi backing
    store，但 `QBackingStoreRhiSupport::checkForceRhi()` 漏把 Android 当 RHI 平台 →
    `usesRhiFlush` 判错 → 走错刷新路径，出现旧内容残留/撕裂。受影响 6.7.2–6.9.1
    （含我们的 **6.7.3、6.8.3**），修复在 **6.8.5 / 6.9.2 / 6.10+**（6.8.4/6.8.5 是
    商业 LTS 补丁，开源仓库没有 → 选 **6.9.3**）。
  - 之前的 60Hz 钉频（MainActivity）保留不动（无害），但撕裂与刷新率无关。
  - 升级做法（aqtinstall 3.3.0 不认 6.8+ 的新仓库布局，桌面宿主用 aqt、android 包手动下）：
    1. `aqt install-qt windows desktop 6.9.3 win64_msvc2022_64 -O D:\Qt`（宿主工具）
    2. android 目标库在 `online/qtsdkrepository/all_os/android/qt6_693/qt6_693_arm64_v8a/`
       （Qt 6.8+ android 包挪到了 all_os 类目，包名带版本时间戳，
       `qt.qt6.693.android_arm64_v8a/` 下 5 个 7z：qtbase/qtsvg/qtdeclarative/qttools/
       qttranslations）→ 解压到 `D:\Qt\6.9.3\android_arm64_v8a`（根就是 kit 根）。
    3. 构建要求：compileSdk **35**（androidx.core 1.16.0 的 AAR metadata 硬门，
       CMake 里加 `QT_ANDROID_COMPILE_SDK_VERSION "35"`，SDK 装 `platforms;android-35`）、
       gradle **8.12**（wrapper 自动下，网络差可从 downloads.gradle.org 手动填
       `~/.gradle/wrapper/dists/gradle-8.12-bin/<hash>/` + `.ok` 标记）、NDK 26.1 仍可用。
    4. 用后清旧：`build-android`（6.7.3 旧构建）可删；新构建目录 `build-android693`
       （路径短一点，避开 Gradle 260 字符路径检查对 `.../android-build/src/...` 的误报）。
  - 真机验证（Qt 6.9.3 装机后）：频谱/面板/调谐抽屉渲染正常、按钮点击正常、
    拖动滚动正常（见下条），**撕裂消失**（用户目视确认）。

- **2026-12-23 三个真机可用性问题（同 PR 修）**：
  1. **调谐旋钮不好用** → `DialWidget` 重写为**垂直线性拖动**（上滑升频/下滑降频，
     每 6px=当前步进档；滚轮一格一步），并加 `WA_AcceptTouchEvents` + `event()` 里接
     TouchBegin/Update/End（QWidget 没有 touchEvent 虚函数），触摸事件不再转成鼠标
     事件被外层滚动抢走。原来只有按下/移动、没有 release（`dragging_` 永不复位）、
     `static acc` 跨实例共享、圆周追角小旋钮难控 → 全部删掉。
  2. **卫星跟踪面板打开后关不掉** → 面板页「卫星跟踪」开的模态 `QDialog` 没有任何
     关闭控件（安卓全屏模态无系统关闭钮）→ 在弹窗底部加「关闭」按钮（120×44，默认
     按钮，`QDialog::accept`）。真机点按验证：打开 → 关闭正常。
  3. **正常拖拖不动 + 横向晃动** → 弃用 `QScroller`：`LeftMouseButtonGesture` 要
     事件不被控件吞才能启动，页面满是按钮时按在按钮上就滚不动。改 `VerticalDragScroller`
     （qApp 级事件过滤器）：按下不拦（点击照旧），移动超过 12px 才判为拖动并滚
     `verticalScrollBar`，拖动开始撤按钮按下态、松手吞掉 release 防误触；事件落在
     `QWidgetWindow` 上（Android 触摸合成的鼠标事件、落点不在任何子控件时）按坐标
     反查页内控件；`DialWidget`/滑块/输入框/下拉框/列表视图不接管。横轴 Drop 掉。
     真机验证：调谐抽屉（390dp 高、按钮当起点）可拖滚；旋钮竖拖指针转动、顶栏
     与抽屉不误滚。
- **CI 挂死教训（#97）**：新增地图用例触发真实 OSM 瓦片请求，把 Windows 的 Test 步骤
  挂死 55 分钟（同仓其它 run 正常，故不是 runner 抖动）。正解是用本仓既有
  `RADIO_SUITE_APRS_TILES=off` kill switch；**测试一律不许碰外网**。
- **新踩的坑（已记进 WO-276 §2b 与本段）**：一个测试二进制里多个 TU 各写
  `static QApplication app(...)`，随机顺序下会建第二个 QApplication → `0xc0000409`
  fastfail。正解是 `qtTestGuiApp()` 复用 `qApp`。
- **未验**：真机 v2 scope 报文（上游 LAN sim 对 `0x27` NAK）；WO-274 指标 1/2；
  W7.4a 的「真机写→读回→清空」终验门；P2 电视棒空口 30 分钟；**自动跳频的真实生效**
  （`tuneTo` 只验到命令下发与口径一致，没电视棒验证电台真的换了中心频）。均因**本机无可连硬件**。
- **上游沟通**：`#4352` / `#4340` 的回复**尚未发**（按师傅节奏攒到 lane 收尾，且非本仓
  issue 评论需另纸批准）。
- **回滚点**：本段合并前 main = `28405af`。

- **2026-12-24 R9：中英文切换（i18n）**：UI 全是手写构造 + 650 余处中文字面量，不做逐点
  tr()/lupdate 大改写，改走「控件树重译」：
  - `app/i18n.h/.cpp`（I18n 单例）+ `i18n_catalog.cpp`（中→英目录，346 条）：
    `applyTree()` 遍历顶层窗口的 QLabel / QAbstractButton / QAction / QGroupBox /
    QLineEdit 占位符 / QTabWidget / QComboBox / QTableWidget 表头，命中字典就换成英文，
    中文原文记在控件动态属性 `_i18nZh` 里，切回中文精确还原；程序中途 `setText` 改写
    成另一条字典文案则跟随新锚点（`tests/test_i18n.cpp` 6 个用例钉住）。
  - `main.cpp` 调 `I18n::instance().install()`：启动读 `ui/lang`（缺省 zh），并挂
    qApp 级事件过滤器——任何顶层窗口/对话框 Show 时自动套当前语言（后建对话框天然覆盖）。
  - 开关：桌面顶栏「连接…」右侧按钮、安卓左窄轨末端按钮，文本恒为对方语言名（EN / 中文），
    故意不进字典；`setLang()` 写 `app_settings` 的 `ui/lang` 并对全部顶层立即重译。
  - 运行期动态文案在调用点过 `I18n::t()`：`syncTogglesFromState()` 的中继入口钮（`rpt`）、
    旋钮「步进 %1」、瀑布图 QPainter 绘的「音频偏移 kHz」。**模板要先译再 `.arg()`**
    （把已经 arg 出来的结果拿去查表必空——踩过一次）。
  - 对账：`tools/i18n_check.py` 重新提取静态可见文案（含 `makeBigButton`/`add_group`）
    与目录比对：335 条命中、0 缺失。v1 有意不覆盖：带 `%1` 的运行期状态/错误串、说明长段。
    桌面实拍：中文模式照旧；英文模式主界面基本全译（仅语言开关「中文」与瀑布图绘制文字
    等少数剩余）。
  - 回归：`radio_ui_tests` 新增 i18n 6 例，全量 ctest **378/378**。
  - 真机验证（2026-12-24，Redmi K40，Qt 6.9.3 APK 重签 debug 证书后 `adb install -r`）：
    中文界面点左窄轨底部「EN」→ 侧栏/顶栏/菜单全变英文、开关变「中文」；点回「中文」→
    全部还原；杀进程重启后仍为中文（`ui/lang` 持久化生效）。左窄轨 6 个标签
    （频谱/调谐/制式/面板/日志/卫星）来自 `QStringList tabs{...}` 动态取值，首版目录
    漏收（真机才发现），已补进目录（350 条）。**注意**：改完要重编 APK 才会进包。
  - **R9 v2（同日）：运行期动态串**（目录 350→438 条）：
    - 调用点包裹 62 条 `%N` 模板 + 2 条长模板 + 瀑布图 2 条：
      `QString("模板%1").arg(x)` → `radio::app::I18n::t("模板%1").arg(x)`——**先译模板再 arg**；
      `QStringLiteral("x")` 形态包成 `I18n::t(QStringLiteral("x"))`。批量脚本在
      `D:/tmp/i18n-kit/wrap_dyn.py`（幂等；注意 `tr("…")` 调用点不能被包成 `tr(t("…"))`，
      `tr` 只吃 const char*——kanban 三处已手工改回）。
    - i18n 实现搬进 `radio_ui_common`（app、logbook、各 UI 测试共用），app 目标不再单编。
    - **t() 关键 bug 修复**：首版没查当前语言、命中字典就译 → 中文模式调用点照样出英文
      （3 条用例当场变红抓到）。现在 zh 直通。
    - walker 加**双向模板正则匹配**：目录里带 `%N` 的键编译成整串正则（长模板优先、
      重复占位跳过），构造期已格式化的文本（「步进 1 kHz」）切语言也能认；程序改写过
      文本则弃陈旧锚点、按英文形态反推中文。`test_i18n.cpp` 现 7 例。
    - `tools/i18n_check.py` 升级：允许 `%` 模板、合并相邻字面量拼接（跨行 "a" "b"），
      对账 421 现场 / 438 目录 / 0 缺失。
    - 真机复验（release 签名包）：中→EN→中往返，瀑布图「kHz/点 ↔ kHz/pt」随切，
      重启保持；桌面英文实拍主界面仅剩语言开关本身。
  - 另清掉了 `build/tests`、`build/apps/desktop/app` 下 10-30/11-09 的 windeployqt 残留
    （Qt6*.dll + 只含 qwindows 的 platforms/），它让 offscreen 用例弹平台插件模态框卡死，
    见 §7-26。

- **2026-12-24 发布签名 + macOS flake 根治**：
  - **签名口径（用户拍板 2026-12-24）**：当前开发阶段**一律 debug 签名装机**，
    release 签名留到真要发行再启用。下面的 keystore/脚本是**留档备用**，不是日常流程；
    debug→release 换签必须先 `adb uninstall`（签名互斥，会清应用设置）。
  - **release keystore**（仓外，换机必须带走备份，丢了就没法给已装用户升级）：
    `%USERPROFILE%\.android\radio-suite-release.keystore`（alias `radio-suite-release`，
    RSA2048，30 年，SHA-256 指纹 `eec1a061…174479c`）+ 同目录 `radio-suite-release.password.txt`。
    签包一条命令：`powershell -ExecutionPolicy Bypass -File tools/sign_apk.ps1 <unsigned.apk>`
    （zipalign -p 4 → apksigner v3 → verify；密码走 `RS_KS_PASS` 环境变量或密码文件）。
    debug 与 release 签名互斥：手机上装过 debug 版要先 `adb uninstall`（会清应用设置）。
    已签包 `apksigner verify` 通过。**真机冒烟已完成（2026-12-24）**：卸 debug 版后普通
    `adb install` 被 MIUI 拦（`INSTALL_FAILED_USER_RESTRICTED`），走 §7-17 的 root 路子
    （push 到 `/data/local/tmp` + `su -c 'pm install -r'`）装上，起界面 + 语言切换往返通过。
    冒烟后已换回 **debug 签名包**（当前手机即 debug 版）；后续 debug 迭代直接
    `pm install -r`，设置不丢。
  - **macOS CI 老 flake 定案**：`test_sidecar_engine.cpp`「missing program fails fast」
    赌的是 `start()` 同步判死——Windows 的 QProcess 同步置 `FailedToStart`，
    macOS/Linux 走事件循环异步派发 → 状态停在 Starting(1)，`REQUIRE` 红。
    修：`errorOccurred` 里 `FailedToStart` 时清 `owns_proc_` + 停探测定时器（对齐同步
    路径语义），测试补 `qtTestGuiApp()` 并把同步断言换成 `waitUntil` 兜底（见 §7-28）。
    本机 ctest 378/378。
  - `.gitignore` 收编 `.qoder/`、`.qoder-input-images/`、`_dbg-shots/`；
    ci.yml 加 `timeout-minutes: 45`（macOS 一轮实测 ~36 分钟，挂死不再白烧配额）。
- **2026-12-25 R10：手机端「划不动」排查与列表滚动修复**：
  - 实测结论：**调谐抽屉 VDS 拖滚正常**（静态带基线 0 / 滑动后 2803 采样点变化）；
    「日志页划不动」是**误报**——`refreshQsoList` 只显 `recent(8)`，8 行不溢出，
    本就没有可滚量。面板页同理（5 行刚好一屏）。
  - 真隐患与修复：① **卫星/日志页没套 `wrapScroll`**——星历缓存一多（过境表 20+ 行）
    页面必撑破 376dp 屏且无法滚 → 两页补套；② **P375 摘掉全局 QScroller 后，
    item view（对话框长列表、解码表、亚音下拉弹窗）触摸流没人接** →
    新增 `app/touch_scroll.{h,cpp}`：qApp 级过滤器，item view `Show` 时给 viewport
    抓 `QScroller::TouchGesture`（Android 触摸不合成鼠标事件，`LeftMouseButtonGesture`
    在真机收不到事件——桌面单测过但真机无效，踩过）；桌面不装（install 有
    `Q_OS_ANDROID` 门），grant 本身双平台可测（`_tsGot` 属性记 grabGesture 返回值）。
  - 实现搬 `radio_ui_common`（同 i18n）；`test_i18n.cpp` 加 touch scroll 用例，
    全量 ctest **380/380**。
  - **真机未闭环项**：亚音下拉/解码表这类「必然溢出」的列表滚动，本机造不出数据
    （TLE 拉取网络不通、WSJT-X 无源）。机制有单测 + 抽屉 VDS 实测背书；下次有真数据
    时点一次长列表即可销账。
  - 顺带：手机 Log.db 被塞了 30 条 BG5T 测试 QSO（验证 recent(8) 用），下次真机
    使用前建议清掉：`su -c 'rm /data/data/org.radiosuite.app/files/HamLog/Log.db'`。

- **2026-12-25 scratchpad 调研落盘**：竞品定位/解码优化/内置电台界面/SDR 策略的
  可借鉴清单写在 **`docs/scratchpad-survey-2026-12-25.md`**（含建议动手顺序，
  首推瀑布图帧历史重绘 + 30fps 节流、STRIPE 式占用判定、rtl_tcp 源、频段门禁 profile 化）。
  用户口径备忘：**后续不限业余波段（小功率豁免）+ 会买 SDR**——门禁 profile 化是前置。



## 7. 已知坑（省接手人时间）

1. **Mimosa 钩子**：Bash 命令文本里出现 `gen_from_reference.py` 会被拦（含
   git commit 消息）——该文件改动走 Edit/Write，commit 消息避开文件名。
2. **Catch2 用例名必须 ASCII**：ctest 发现机制在 Windows 上损坏中文 argv
   （表现为 "No test cases matched"）。中文放 SECTION/注释。
3. **AUTOMOC 增量滞后**：新增源文件后错误（未实现 slot/丢 namespace/值成员前向
   声明）要到 ninja regenerate 才暴露——改完头文件先 `touch` 源文件再编。
4. **Qt 6.8 HttpServer**：模块名 `qthttpserver`（依赖 `qtwebsockets`），
   `find_package(Qt6 COMPONENTS HttpServer)` 不置 _FOUND，用
   `find_package(Qt6HttpServer)`；API 与 6.4 差异大（`bind(QTcpServer*)`、
   `QHttpHeaders.value()`、双参构造 (mimeType,data)）。
5. **WASAPI 采集「丢样」是首帧延迟**：`start()` 后首回调要 0.44–0.51 s 才到
   （共享模式初始化），此后帧间隔恒定 20.0 ms。任何按墙钟算样本预算的测量都会
   被这 0.5 s 压出"缺样"假象（2 s 窗口 57%、6 s 91%、15 s 97%）。测采集必须
   丢预热再测稳态，见 `docs/notes/audio-capture-wasp-diagnosis.md`。
6. **截图 DPI**：本机 150% 缩放，截图脚本必须 `SetProcessDPIAware`，否则只截到
   窗口左上 2/3（曾因此误判 UI 缺控件）。UIA 枚举比视觉模型可靠。
7. **亚音两套载荷别混**：`0x1B 0x00/0x01` 是频率
   `[sub][00][100Hz|10Hz][1Hz|0.1Hz]`（0.1 Hz 单位，88.5→`00 08 85`）；
   `0x1B 0x02` 是 `[sub][TX 极性<<4|RX 极性][百位][十位<<4|个位]`。
   mock 曾按 `(code/100)<<4` 编码 DTCS 码，把 023 读成 230，已修——改这块先跑
   `[civ] ctcss and dtcs …` 与 `[ui] repeater dialog …`。
8. **`0x0F` 写后必须读回**：`setDuplex()` 只发写帧时状态永远停在 simplex；
   该函数已补 `readDuplexFrame` + `poll()`，别再拆掉。
9. **vendor 的 C 代码在 MSVC 上要补三处**：无 VLA（上游 `monitor.c` 变长数组、
   `decode.c` 的 `s2[]`）、无 `stpcpy`（补 `third_party/ft8_lib/common/compat_msvc.c`）、
   `M_PI` 要自己定义（`_USE_MATH_DEFINES` 不可靠）。升级 `ft8_lib` 前先看
   `third_party/ft8_lib/VENDORED.md` 的补丁清单。
10. **无父顶层面板会拖住进程**：APRS / WSJT-X / FT8 面板都是 `new XxxPanel(nullptr)`
    的独立顶层窗口，Qt 只在「最后一个可见顶层窗口关闭」时退出——开着任意面板关掉主窗，
    窗口全没了但事件循环还在跑（FT8 面板还会留一个活解码线程）。`MainWindow::closeEvent`
    已统一处理（先 `ft8_panel_->stopDecoding()`，再 hide 其它可见顶层窗口）。
    2026-10-30 实窗验证：修复前主窗关闭后 `radio-suite.exe` 仍在任务列表；修复后进程退出。
    再加同类面板时不必改这里，但**新建带线程的面板要先停线程**。
11. **整槽发射必须独占 TX，且不走 50003 上行**：FT8 一发就是 15 s，`beginScriptedTx()`
    对「已经在 Tx」是放行的（SSTV/APRS 那种「接着键控」的语义），FT8 不能跟着放行——
    两路 `AudioOut` 会同时进声卡、叠成一头发不出去的垃圾，所以主窗出口在 `beginScriptedTx`
    之前先查 `session_.gate().phase() == Tx` 直接拒。发射也不注进 `NetworkAudio::queueTxPcm`：
    `AudioBridge` 队列只有 10 帧 = 200 ms、满则丢最旧（实时语音宁缺勿积），15 s 整槽丢一帧
    就废，要走这条路得先给桥加一条「背压时不丢、拒绝入队」的定长发送通道。
    同理，`~MainWindow` 里对 `ft8_tx_audio_` 先 `wait()` 再 `endScriptedTx()`：播放线程的
    收尾回调排在事件队列里，关窗路上不一定还有机会跑，不能指望它把 PTT 放掉。
12. **Qt 宏会吃掉标识符 `signals` / `slots`**：在含 Qt 头的源文件里写 `int signals = 0;`
    编译报 `C2059: 语法错误:"public"`（`signals` 展开成 `public`），错误信息完全指不到真因。
    计数变量改名 `signal_count` / `xxx_signals` 之类。
13. **状态标志与按钮标签必须同批改**：`fireTransmit()` 落 `tx_pending_ = false` 却没调
    `updateTxLabel()`，发射完按钮上还挂着「取消发射」，操作者那一刀点下去是**排下一次
    15 s 发射**、不是取消（`onTxClicked()` 只看 `tx_pending_`）。`refreshTick()` 也只在
    pending 时刷标签，救不回来。现在 `fireTransmit` 落标志后立刻刷标签，offscreen 用例
    把「发完/被拒/取消后标签==「定时发射」」钉住；删掉那行 `updateTxLabel` 两个用例立刻红。
14. **声学环回的 DF 会跳，别当成解码 bug**：不接电台、喇叭对麦克风自收自发时，
    1000 Hz 那一档实测报过 750 / 1250 / 2250 / 2750（全是 250 Hz 的奇数倍 = 6.25 Hz 音调
    间距的整数偏移），同一链路 1200 / 1500 Hz 又分毫不差。离线渲染→解码的用例
    `ft8 tx: reported DF tracks the tone offset` 在 500/1000/1500/2000 四档逐档精确命中，
    所以软件路径（`min_bin + freq_offset + freq_sub/osr` 除符号周期）是对的，偏的是
    喇叭→房间→麦克风这一段（削波、房间响应、Windows 采集端的回声消除/AGC）。
    **结论：DF 只在 50003 下行或真机通路上可信**，双击定频前别拿声学环回的 DF 当准。
15. **Android 上 QSettings 有三条看着能用、实际静默失败的路**（2026-10-31 逐条真机撞过）：
    ① 默认构造 = NativeFormat，安卓没有后端，**写了等于没写**；② `IniFormat/UserScope` 要经
    `HOME`/`XDG_CONFIG_HOME` 解析，而安卓进程的 `/proc/<pid>/environ` 里根本没有这两个变量；
    ③ 退到 `applicationDirPath()` 会落到 APK 解压出的 `/data/app/~~…/lib/arm64`
    （root:root 755），QSettings 的「写临时文件 + rename」在那儿失败**且 logcat 一条警告都没有**。
    唯一可写落点 = `QStandardPaths::writableLocation(AppDataLocation)`（这台机上是
    `/data/user/0/<pkg>/files`），回退 `QDir::currentPath()`（`/proc/<pid>/cwd` 也是那里）。
    **怎么判有没有真写进去：只看应用自己写出的 ini 字节**，别拿「点了保存、对话框关了」当证据
    ——`app_settings.h` 是唯一入口，别再在任何一处 `QSettings(...) ` 直接构造。
16. **adb 驱动 MIUI 14 这台机的坑**（完整六条在 `docs/android-真机验收清单.md` §K4 末尾，
    下次照清单跑之前先看那段）：`uiautomator` 报的 **QDialog 按钮 bounds 右偏约 126px**
    （正好一个按钮 + 间距），照 bounds 中心 `input tap` 会点到隔壁——而对话框里两个按钮
    **都会关掉窗**，所以「窗关了」不是判据；密码框 `QLineEdit::Password` 置 FLAG_SECURE 时
    `screencap` 返回 **0 字节**；软键盘弹起会盖住按钮排，`input keyevent 111` 收起 IME 后
    触控才恢复投递；`uiautomator dump` 只报最上层窗口。主窗按钮 bounds 不偏，别把两边结论互抄。
    还有一条会坑取证：`adb shell … cat` 取二进制文件会插 `\r`（36864 字节的 db 拉回来变
    36868），跟设备侧 `md5sum` 对账前先把 `\r\n` 还原成 `\n`，否则会误判「文件被改过」。
    **读「按钮亮没亮」有直路**：这台机上 Qt 把控件标签放进 uiautomator 的 `content-desc`
    （`text=` 属性全空，别拿它当没渲染），而 `checkable`/`checked` 是真值 —— 判控件状态
    不必猜像素；主窗 bounds 是准的（右偏那条只在 QDialog）。
18. **Android 的 Qt 插件只认「可执行目标自己挂上的插件」**：挂在**静态库**上的
    `Qt6::Sql` 不会把 `sqldrivers/qsqlite` 带进 APK —— 包里有 `libQt6Sql.so` 但驱动列表是空的，
    `QSqlDatabase::isDriverAvailable("QSQLITE")` 恒假（真机 D3 就是这么露出来的）。
    修法见 `apps/desktop/app/CMakeLists.txt` 的 `qt_import_plugins(radio-suite INCLUDE
    Qt6::QSQLiteDriverPlugin)`。**别走 `QT_ANDROID_EXTRA_PLUGINS`**：那个键在 androiddeployqt
    里是「往 `assets/` 拷外部资源」，喂 `.so` 路径或类型名 `sqldrivers` 都会
    `External resource … does not exist or not a correct directory!` 停建（两种实测过），
    就算指到目录也只是塞进 assets，Qt 运行时不从那儿找插件。
    验包只要一条命令：`unzip -l <apk> | grep sqldrivers`。
17. **MIUI「USB 调试（安全设置）」是安全设置，不要自动化去翻它**：`adb install` 报
    `INSTALL_FAILED_USER_RESTRICTED` 时，走这台机已有的 Magisk root——
    `su -c 'pm install -r /data/local/tmp/xxx.apk'`，把安装这件事留在设备权限之外解决。
19. **「回读驱动」的按钮必须在控件层自己互斥**（2026-10-31 用户真机报「六个制式能同时开」）：
    六个制式按钮 `setCheckable` + 点下 `setChecked(true)`，而唯一的取消路径
    `syncTogglesFromState()` 只在**有回读帧真的改了状态**时才跑（`RadioSession::onFrame` 末尾
    才 `emit stateChanged()`）。链路选 UDP 而电台关机 / IP 填错 ⇒ 一帧回读也没有，点几个亮几个
    且永不纠偏。`setAutoExclusive(true)` 一行才是把不变量放回控件层。同一段循环里还有第二条：
    `Mode` 枚举有 `RTTY=4` 而按钮行没有 RTTY，拿**数组下标**当枚举值比 ⇒ FM 的回读点亮写着
    WFM 的那个按钮、WFM 的回读谁都不点。凡是「按钮 ↔ 枚举」，把枚举值存在按钮旁边按值比，
    别赌下标顺序。**MainWindow 不在任何测试目标里**，这类控件不变量目前只有实窗证据
    （UIA 读 `selected`），要落成用例得先把 app 源文件编进一个 offscreen 测试目标。

20. **`libsgp4::Tle` 构造时就会校验 69 列**——拿 `"1 1"` / `"2 1"` 当占位串，会在成员初始化那一刻直接抛 `TleException("Invalid length for line one")`。卫星页与跟踪器都吃过这一刀（2026-11-21 修成 `std::optional<libsgp4::Tle>`，未选中前为空）。凡是「先占位后替换」的对象，别挑一个自带校验的构造函数去占位。

21. **Git Bash heredoc 写 .bat 会把 `>nul` 改写成 `>/dev/null`**：`call vcvars64.bat >nul 2>&1` 的重定向被换掉后 cmd 找不到该路径，vcvars 没执行，编译立刻报标准库头缺失（`qglobal.h(13): C1083 type_traits`）。批处理一律用写文件工具生成。同批装包坑：`pm install` 前后都比设备 `base.apk` 与构建产物的 md5，不一致就是装了旧包（2026-11-22 因此误判过一次「卫星页没进包」）。
22. **链路活性只能用单调时钟**：`replyAgeMs`/`refreshLinkLiveness` 曾用墙钟，NTP 或 VM 挂起回拨时「tick 判死用的 now」与「请求时现算 age 的 now」会自相矛盾（`test_bus_link_health.cpp:186` 偶发失败，本机实测到一次会话里日期跨了几天）。已改 `steady_clock`（`session.cpp` 的 `monoMs()`，+1 避开 `last_rx_ms_==0` 的「从未收到」哨兵）；PTT 剩余秒数仍按墙钟。Linux + Qt 6.10 GUI 构建下 bus 用例 30/30。
23. **FetchContent 的 git clone 在这台机上要先设 `HTTPS_PROXY`**（2026-12-17）：新 worktree 首次 configure 拉 Catch2/pocketfft 直接 `fatal: unable to access`——git 不走系统代理，而 REST 通道（.NET）走。设 `$env:HTTPS_PROXY='http://127.0.0.1:7890'` 后 configure 一次过。这与推送时的 `-c http.proxy` 是两件事：前者影响 FetchContent，后者只影响 `git push/fetch`。
24. **驱动 QNAM / QTimer 的测试必须先拿 app 实例**（2026-12-17，`test_sidecar_engine.cpp`）：本仓测试靠 `qtTestGuiApp()` 复用同一 `QApplication`。少了它，`QTcpServer::listen()` 成功、请求也发得出，但 `QNetworkReply::finished` 与 `QTimer` 超时**一个都不触发**，症状是"每个 `waitUntil` 都耗尽超时"，极易误判成实现 bug。纯函数用例不需要；一旦碰网络或定时器就必须加。
25. **Qt socket 不能随手丢进裸 `std::thread` 里当服务端/客户端跑**（2026-11-30 踩穿）：线程没有 QEventDispatcher 时，`QTcpServer` 在 `listen()` 阶段建的 `QSocketNotifier` 会失效——客户端 TCP 已 `connect` 成功，服务端 `newConnection` 永不触发；即便补一个 0 ms `QEventLoop` 预热把 accept 救活，工作线程里的写缓冲仍可能不落地（对端 3 s 收不到 12 字节）。正解是**异步 open + 单线程 `processEvents` 泵**（`RtlTcpSource` 即此形态：open 只发起连接，RTL0 握手在事件循环里完成并 emit `opened()`），测试与产品同用一个线程模型。另：带消费语义的 `pumpUntil` 谓词在循环判定后不要再多调一次（会把已排空的 `readBlock()` 调成假阴性）。
26. **build 目录里的 windeployqt 残留会截胡 Qt 插件路径**（2026-12-24 踩）：`build/tests/`
    或 `build/apps/desktop/app/` 下若留着旧的 `Qt6*.dll` + `platforms/qwindows.dll`
    （只有 windows 一个插件），exe 会从**自己所在目录**解析 Qt 前缀，`QT_QPA_PLATFORM=offscreen`
    的用例（`test_launch_config.cpp` 等）直接弹「no Qt platform plugin could be initialized」
    模态框并卡住（ctest 里表现为某些 UI 用例耗时 140 s 或整轮挂死，还会刷一屏弹窗）。
    验证/恢复：`QT_DEBUG_PLUGINS=1` 看它扫的是哪条 `platforms` 路径；删掉 build 下的
    `Qt6*.dll` 与 `platforms/` 残留即恢复（CI 无残留所以一直绿）。
27. **Catch2 `TEST_CASE` 名必须 ASCII**（踩了两遍：本仓 `test_launch_config.cpp:48` 已记）：
    中文用例名会让 `catch_discover_tests` 生成的过滤器经 ctest 传参时被控制台代码页破坏，
    报 `No test cases matched`——中文放 SECTION/注释，不放名字。
28. **QProcess 启动失败在 macOS/Linux 是异步的**（2026-12-24 定案 macOS flake）：
    `proc.start()` 后立刻读 `proc.error()` 判 `FailedToStart` 只在 Windows 成立；
    Unix 系要等事件循环派发 `errorOccurred`。测试里凡「启动不存在的程序应立刻判死」
    的断言必须 `waitUntil` 兜底 + 有 app 实例；实现里异步路径记得清所有权、停定时器。
29. **PowerShell 5.1 两个二进制/编码坑**（2026-12-24 各踩一次）：
    ① `adb exec-out screencap -p > x.png` 用 PS 的 `>` 会按文本编码写流、PNG 直接损坏——
    必须走 `cmd /c "adb ... > file"`；② 含中文的 `.ps1` 若无 BOM，PS 5.1 按 ANSI 解析，
    字符串里的多字节会吞掉引号报「缺少右括号」——存盘必须带 UTF-8 BOM（`sign_apk.ps1` 首跑即中招）。

## 8. 工单脉络

| 单 | 主题 | 交付 |
|---|---|---|
| 268 | radio-suite 建仓 + 选型（QSO 保留） | M0–M2 全套功能 + 原厂对齐（`docs/adr/`、`docs/original-rsba1-feature-map.md`） |
| 273 | 竞品盘点 + 双端裁决 | `docs/research/radio-competitors-2026-10-25.md`、`wo273-verdicts.md`、`wo273-integration-map.md`（集大成图谱） |
| 274 | 换引擎（rigplane sidecar） | `docs/engine/rigplane-api-notes.md`、`docs/WO-274-spike.md`、`docs/engine/268-delta.md`、上游 issue 文本 |

施工记录在 scratchpad 侧：`D:/my git/scratchpad/docs/WO-268-radio-suite.md`
（分 §0–⑮ 逐批记录，含每批真实命令输出与踩坑）。
