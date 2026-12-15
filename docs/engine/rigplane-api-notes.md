# rigplane API 落图（WO-274 · A 节）

- 依据：逐份实读 `rigplane-core/docs/api/{web,scope,audio,public-api-surface,rigctld}.md`
  + `docs/api/command-catalog.md` + `src/rigplane/web/protocol.py`（wire 格式源码），非 README 转述
- 版本背景：v3.0.0b20（2026-10-25 实查），MIT
- 本仓 v3.0.0b20 克隆快照：`D:/tmp/rigplane`（spike 用 `pip install rigplane`，见硬边界）

## 0. 重大契约事实（影响客户端设计，全部有出处）

1. **应用层认证已废除**：web.md:27-49「Bearer headers and query tokens no longer
   authenticate requests」——`--auth-token` 已在参数解析期报错，`RIGPLANE_AUTH_TOKEN`
   被忽略。**边界 = 监听器本身 + Host allowlist**（MOR-2880/2881）：Host 头须为
   IP 字面量/单标签名/.localhost/.local/.home.arpa/.internal，否则 HTTP 421、WS
   升级前 421。→ C++ 客户端**不需要 token 逻辑**，只需要保证 Host 头合法（QWebSocket
   默认发目标主机名，IP 直连即合法）。
2. **无 token ≠ 无会话**：多客户端走 subprotocol `rigplane-controller-v1.<key>`
   （web.md:189）；首条 `/api/v1/ws` 为 primary，其余 auxiliary。HTTP 可带
   `X-RigPlane-Controller: <key>` 代表会话。
3. **WS 高频 set_* 命令合并**（web.md:1369+，MOR-1427）：50ms 窗内同名命令
   last-value-wins，被替换帧立即回 `{"superseded":true}`；**入队 ACK `ok:true`
   不代表电台接受**，真实结果走 `command_lifecycle` 事件帧（`failed` 时 NAK）。
   → C++ 客户端对 set_* 必须等 lifecycle 才算落定。
4. **可管理发射**（managed-transmit）：`GET /api/v1/managed-transmit` +
   `POST /managed-transmit/command`（latched transmit / force-off）+ `PUT /tot`。
   这是 rigplane 侧的 TX 安全视图（工单 §A 问的 tx_safety 语义）；**本仓 SafetyGate
   保留在客户端侧双保险**（见 §4 与 268 硬约束 2 不冲突——门禁在客户端，引擎另有闸）。

## 1. radio-suite 最小接口集合

稳定性分级：**稳定**（`/api/v1` stable 面，web.md:9-25 契约保证）/
**实验**（文档标注 diagnostic/experimental 或 Pro 面）/**未文档化**（仅源码）。

| # | 接口 | 用途（radio-suite） | 稳定性 | 出处 |
|---|---|---|---|---|
| 1 | `GET /healthz`、`GET /readyz` | sidecar 存活/就绪探测（重连状态机依据） | 稳定 | docs/api/web.md:264-304 |
| 2 | `GET /api/v1/state` | 状态单源快照（freqHz/mode/filter/PTT/radioHealth，ETag+revision） | 稳定 | docs/api/web.md:1148-1204 |
| 3 | `WS /api/v1/ws` | ① 命令通道（cmd envelope）② 状态更新流 ③ command_lifecycle | 稳定 | docs/api/web.md:1289-1400 |
| 4 | `WS cmd set_freq {freq,receiver}` | 调谐 | 稳定 | docs/api/command-catalog.md:82 |
| 5 | `WS cmd set_mode {mode}` | 模式（"USB"/"FM"/"CW"…profile modes[]） | 稳定 | docs/api/command-catalog.md:85 |
| 6 | `WS cmd ptt {state}` | PTT（含 ptt_on/ptt_off；只读模式 403） | 稳定 | docs/api/command-catalog.md:118-120 |
| 7 | `WS cmd set_att/set_nb/set_nr/set_nb_level/...` | 功能开关（对应本仓 0x11/0x16 族） | 稳定 | docs/api/command-catalog.md:132-144 |
| 8 | `WS /api/v1/scope`（二进制） | 硬件频谱帧流（0x27 组帧后） | 稳定 | docs/api/web.md:176, protocol.py:56-79 |
| 9 | `WS /api/v1/audio`（二进制+JSON 控制） | RX 播放 / TX 采集（8B 头 + Opus/PCM16） | 稳定 | docs/api/web.md:1300-1310; audio.md |
| 10 | `WS /api/v1/audio-scope` | 音频 FFT 频谱（无硬件 scope 的替代） | 稳定 | docs/api/web.md:176,1284 |
| 11 | `POST /api/v1/commands`（HTTP） | 非订阅场景的单命令（回答即执行完） | 稳定 | docs/api/web.md:362-423 |
| 12 | `POST /api/v1/civ/transaction` | 原始 CI-V 逃生门（自研协议层的过渡桥） | 稳定 | docs/api/web.md:424 |
| 13 | rigplane 自带 rigctld（4532） | WSJT-X/fldigi **直连引擎**（radio-suite 自研 rigctld 的替代位） | 稳定 | docs/api/rigctld.md（`rigplane serve`） |
| 14 | `POST /api/v1/transport/webrtc/offer|ice-candidate` | 音频低延迟可选项（D 节裁决 D2） | 实验（gated） | docs/api/web.md:207-236,153 |

**未文档化**（源码级，spike 不依赖）：`web/_delta_encoder.py`（频谱增量编码——
工单点名注意；协议层面 scope 帧是"16B 头+pixels"整帧，delta 编码若用于 WS 需要
spike 实测确认；protocol.py:56 的 encode_scope_frame 是整帧基准）。

## 2. Wire 格式（客户端解码依据，源码级）

### 2.1 频谱帧（/api/v1/scope，protocol.py:56-79 = 16B 头 + pixels）

| 偏移 | 长度 | 字段 | 说明 |
|---|---|---|---|
| 0 | 1 | msg_type | `0x01` SCOPE |
| 1 | 1 | receiver | 0=MAIN 1=SUB |
| 2 | 1 | mode | 0=center 1=fixed 2=scroll-C 3=scroll-F |
| 3 | 4 | start_freq_hz | LE uint32 |
| 7 | 4 | end_freq_hz | LE uint32 |
| 11 | 2 | sequence | LE uint16（服务端包序，断流检测用） |
| 13 | 1 | flags | bit0 = out_of_range |
| 14 | 2 | pixel_count | LE uint16 |
| 16.. | N | pixels | 幅度 0x00–0xA0（IC-7610 实测 689px/burst、15 seq；scope.md:58-61） |

### 2.2 音频帧（/api/v1/audio，8B 头 + payload）

| 偏移 | 长度 | 字段 | 说明 |
|---|---|---|---|
| 0 | 1 | msg_type | `0x10` RX / `0x11` TX |
| 1 | 1 | codec | `0x01` Opus / `0x02` PCM16 |
| 2 | 2 | sequence | LE uint16 |
| 4 | 2 | sample_rate | **Hz/100** LE uint16（48000→480） |
| 6 | 1 | channels | 1 mono / 2 stereo |
| 7 | 1 | frame_ms | **advisory**（实际时长须由 payload 推，web.md:1310-1318） |

TX 语义（audio.md:279,342）：引擎侧 TX 线格式 = **PCM_1CH_16BIT**（1920B/20ms
@48k，与 kappanhang 移植件一致）；Opus 仅对支持的端点。RX 可 Opus 或 PCM16
（audio_start JSON 控制，`/api/v1/audio` 的 `audio_config`）。

### 2.3 命令 envelope（/api/v1/ws 与 POST /commands 同构）

```json
→ {"type":"cmd","id":"42","name":"set_freq","params":{"freq":14074000,"receiver":0}}
← {"type":"response","id":"42","ok":true,"result":{...}}          // 入队 ACK
← {"type":"command_lifecycle","commandId":"42","state":"failed"}  // 真实结果
```

## 3. spike 四硬指标对应的接口映射（B 节）

| 指标 | 用到的接口 | 测量点 |
|---|---|---|
| 频谱 ≥10fps@700bins、单帧<150ms | WS /api/v1/scope | 帧间时间戳 + sequence 连续性 |
| 音频 RX 10min 不断流 | WS /api/v1/audio（PCM16 优先，免 Opus 解码依赖） | get_audio_stats 等价物=帧计数/丢包 |
| PTT <300ms | WS cmd `ptt` + `command_lifecycle` | 点击时间戳→lifecycle 到达 |
| 断线 5s 错误态+自动重连 | /healthz 轮询 + WS close 信号 | kill sidecar 计时 |

## 4. 与 273 已交付件的处置（边界定案）

| 273 交付件 | 处置 | 理由 |
|---|---|---|
| 自研 `transport_udp`（RS-BA1 协议） | **降级为对照实现**（保留不删）——spike 期 A/B 对照、rigplane 故障时热备 | 已真机级验证，弃之可惜；但不作为主路 |
| 自研 rigctld（8238339） | **降级为对照**；主路用 rigplane 自带 rigctld（rigctld.md `rigplane serve`） | 避免双实现漂移（工单硬边界同款理由） |
| kappanhang 音频移植件（audio_stream.*） | **保留**——其 TX 打包/重排语义与 rigplane TX 线格式同源（PCM_1CH_16BIT 1920B/20ms），可作为 D1 直连 50003 的对照 | 真机排障用 |
| SafetyGate | **保留并加固**：rigplane 有 managed-transmit 闸，客户端 SafetyGate 继续作为 UI 层二次确认（268 硬约束 2） | 纵深防御 |
| HamLog/bus/APRS/SSTV | 不变（radio-suite 的本体价值层） | C3 差异点 |

## 5. 引擎依赖声明（工单 §许可要求）

- rigplane v3.0.0b20（main @ 2026-10-25 实查，4,614 commits），**MIT**，
  https://github.com/rigplane/rigplane-core，`pip install --pre rigplane`
  （stable 通道为 2.x；3.0 功能面以 --pre 为准）
- radio-suite（AGPL-3.0）以 **sidecar 子进程**方式调用（路线 A），不 vendor、
  不复制其 Python 代码；MIT 版权行与 LICENSE 链接保留于本文件与 NOTICE。

## 3.6.5 契约增量（2026-12-15 按装机源码实测，b20 → 3.6.5）

> 依据 = 两份装机树对拉（`rigplane 3.0.0b20` 全局 SDK vs `rigplane 3.6.5` 仓外 venv），
> `git diff --no-index` 命中 **709 个文件变更**。以下只记我们消费的接口面。
> 本节**取代**上文按 b20 写的 §2.1 频谱帧布局；§2 其余小节仍待逐项复核。

### 1. 通道与路径：我们用的三条都还在

| 路径 | b20 | 3.6.5 | 位置 |
|---|---|---|---|
| `/api/v1/ws` | 有 | **有** | `web/api_contract.py:429` |
| `/api/v1/scope` | 有 | **有**（但帧格式换代，见下） | `:435` |
| `/api/v1/audio` | 有 | **有** | `:441` |
| `X-RigPlane-Controller` / `sec-websocket-protocol` 头 | 有 | **同名仍在** | `web/server.py:4237`、`web/web_routing.py:1088,1105` |

新增（我们暂未消费，记档备查）：`/api/v1/scope/summary`（`api_contract.py:10`
`SCOPE_SUMMARY_PATH`）、`/api/v1/audio/candidates`、`/api/v1/transport/webrtc/`（前缀）、
`/api/v1/civ/transaction`、`/api/v1/band-plan/layers`。
另有 `web/websocket.py` **整文件删除**（-390 行），`web/server.py` +1828/-1113。

### 2. scope 帧：**v1 16B 头已消失，改 v2 56B 头 + 每帧自带身份**

b20：`web/protocol.py` `SCOPE_HEADER_SIZE = 16`，`encode_scope_frame()`
= 3 + 4(`start_freq_hz`) + 4(`end_freq_hz`) + 2(seq) + 1 + 2(`pixel_count`)。
我们 `apps/spike/scope_wire.cpp` 的偏移（`d[5..8]`/`d[9..12]`/`d[11..12]` seq、
16B 起像素）正是照此写的——**对 3.6.5 失效**。

3.6.5：`SCOPE_HEADER_SIZE` 与 `encode_scope_frame` **均不存在**，只有
`web/protocol.py:138-214` 的 `MSG_TYPE_SCOPE_V2 = 0x02` +
`SCOPE_V2_HEADER = struct.Struct("<BBBBHHIIqdddd")`（实测 `.size == 56`）。

| 偏移 | 宽 | 字段 | 取值口径（源码 `encode_scope_frame_v2`/`decode_scope_frame_v2`） |
|---|---|---|---|
| 0 | 1 | msg_type | 恒 `0x02` |
| 1 | 1 | source_kind | 索引进 `("radio","audio_fft","iq_fft")`，越界即 `ValueError` |
| 2 | 1 | flags | bit0 = `out_of_range`；bit1 = 带 pixels；`flags & ~3` 非零即非法 |
| 3 | 1 | id_len | 随后 `id_len` 字节 ASCII `source_id`（**每帧自带，无外部源注册表**） |
| 4 | 2 | receiver | LE u16，`65535` 表示 `None` |
| 6 | 2 | width | LE u16，= pixels 字节数 |
| 8 | 4 | epoch | LE u32 |
| 12 | 4 | seq | LE u32（b20 是 u16，**加宽**） |
| 16 | 8 | sent_at_ms | LE i64，`-1` 表示 `None` |
| 24 | 8 | view_start_hz | **double**（b20 是 u32 Hz，改浮点） |
| 32 | 8 | view_end_hz | double |
| 40 | 8 | coverage_start_hz | double，新增 |
| 48 | 8 | coverage_end_hz | double，新增 |
| 56 | id_len | source_id | ASCII |
| 56+id_len | width | pixels | 仅当 `flags & 2` |

整帧长度可自校验：`len == 56 + id_len + (width if flags&2 else 0)`，
解码器不等即报 `invalid v2 message length`。

迁移要点：`scope_wire.h` 要加 `source_id` / `epoch` / `sent_at_ms` / `coverage_*`，
`seq` 升 u32，频率改 double，像素**可选**；`sequence` 不再是 16 位回绕，
丢帧判定逻辑（我们按 u16 回绕写的）要一并改。

### 3. scope 通道多了**订阅握手**（b20 没有）

`web/handlers/scope.py` 收文本帧控制，二进制帧由 hub 推送：

- `subscribe`：`{type, sourceId, receiver, view, width, maxFps[, requestSeq]}`，
  `view` 为 `{startHz,endHz}` 或 `{follow,spanHz}`（字段集**必须精确匹配**，
  多字段即 `ValueError`，见 `protocol.py:233` `_SUBSCRIPTION_FIELDS`）。
- `granted`：`{type, sourceId, receiver, view, coverage|null, width, fps[, requestSeq, requestState]}`
  （`_GRANTED_FIELDS` 同样精确匹配；`requestState` 取 `pending`/`settled`，MOR-4532）。
- `unsubscribe`：`{"type":"unsubscribe"}` 退全部，或带 `sourceId`+`receiver` 退单个。
- `ping` → `{"type":"pong"}`；任何失败回 `{type:"error", message[, sourceId, receiver]}`。

**实测坑（本次踩到）**：rigctld 后端下 `subscribe` 后 **既无 granted 也无 error**，
连接静默挂着——因为该后端根本没有 scope 源可注册。我们做超时兜底时不能只等 error 帧。

### 3b. `/api/v1/ws` 命令通路（3.6.5 实测，非源码推断）

用 `tools/upstream/ws_probe.py` 对活 sidecar 跑出来的事实：

| 项 | 3.6.5 实测 |
|---|---|
| 连上第一条 | `{"type":"hello","proto":1,"version":"3.6.5","radio":"IC-705","connected":true,"radio_ready":true,"capabilities":[…]}` |
| 状态流 | **连上即推**，无需订阅：`{"type":"state_update","data":{"type":"full"/"delta","revision",…,"transportSeq",…}}` |
| `subscribe` 命令 | **已不存在**：发 `{"type":"cmd","name":"subscribe","params":{}}` 回 `{"type":"response","ok":false,"error":"unknown_command","message":"unknown command: 'subscribe'"}` |
| 命令回执 | `{"type":"response","id":"<我们给的 id>","ok":true,"result":{…}}`；失败时带 `error` / `message` / `code` |
| `set_freq` | `params={"freq":14100000,"receiver":0}` → `ok:true, result:{"freq":…,"receiver":0}` ✔ 与本仓发的形状一致 |
| `set_mode` | `params={"mode":"USB","passband":2400,"receiver":0}` → `ok:true` ✔ |
| `ptt` | `params={"state":true}` → `ok:true, result:{"state":true}` ✔；写成 `{"on":true}` 会被拒：`PTT state must be a boolean` |
| 其它推送 | `{"type":"event","name":"managed_transmit_changed","data":{"schemaVersion":1,"sampledAt":…}}` |
| `command_lifecycle` | **默认收不到**。`web/server.py:3355-3377`：只推给「已产生 acknowledged 生命周期事件的发起 session」。rigctld 后端整场 0 条（实测两次） |

⇒ 本仓 spike 的两处修（`63c777f` 之后落地）：`onWsConnected` 不再发 `subscribe`；
指标 3 改用 **response 的 id 关联**计时（`command_lifecycle` 若出现仍兼容计入）。
第三条（W7.5）：`hello.version` 作为版本源，落 `apps/spike/sidecar_compat.{h,cpp}`
做基线哨兵——**按数字逐段比**（`3.10 > 3.6`），解析不出版本也报警不静默。
注意本仓目前**没有** rigplane 的启动/生命周期代码（spike 只连现成的 `:8490`），
所以哨兵只覆盖 spike 通路；集成层另立 W7.5a。

⚠ **别把探针的 RTT 当时延数**：mock 对 `t` 恒回 `0`，sidecar 等 PTT 状态确认才放行回执，
两次实测 1915.7ms / 2044.0ms —— 量级像固定确认窗口，不是射频时延。
指标 3 出真数必须真机（或能回报 ptt 状态的电台）。

### 4. 后端能力边界（决定 WO-274 哪些指标可测）

| 能力 | rigctld 后端 | 原生 Icom（LAN/serial） |
|---|---|---|
| 状态/命令 | 有 | 有 |
| 频谱 scope | **无**（`ScopeCapable` 仅 `backends/_icom_serial_base.py:1799` 实现） | 有 |
| 音频流 | **无**（启动日志：`Audio bridge auto-start failed (non-loopback): active radio does not support audio streaming`） | 有 |

结论：WO-274 的指标 1（频谱 fps/单帧）与指标 2（音频 RX/TX）**不是被 #4352 卡的**，
升到 3.6.5 也仍不可达，需要 LAN 后端 + 真机。指标 3（PTT 往返）与 4（断线重连）
在 rigctld 后端下现在可测。

### 5. 本节的未核项（原因写清）

> 2026-12-15 进度：§2 的 v2 迁移已落本仓（W7.2，`apps/spike/scope_wire.*` +
> `tests/test_engine_spike.cpp`，fixture 由上游 `encode_scope_frame_v2` 生成，
> 见 `tools/upstream/README.md`）。以下仍未核，逐条给原因。

- ~~`/api/v1/ws` 的 cmd envelope 字段~~ —— **已核**（见 §3b，`tools/upstream/ws_probe.py` 实测）：
  本仓发的 `set_freq` / `set_mode` / `ptt` 三条形状在 3.6.5 全部 `ok:true`；
  唯 `subscribe` 命令已消失，spike 已改。
- `/api/v1/audio` 的 8B 帧头（codec/sequence/sample_rate Hz÷100）—— **未核**，
  且 rigctld 后端无音频源，需真机或 LAN 才能实测。
- ~~`rigs/ic705.toml` 的 `[menu]` 地址表~~ —— **已核**（见 §6a）：14 条预设 13 条在两版
  都有同地址证据、零回归；`[menu]` 节名不存在，注释出处需写准。
- ~~`commands/memory.py:build_memory_contents_set`~~ —— **已核**（见 §6b）：b20 确实是
  26 字节块（我们移植无错），但 3.6.5 已改版为 47+16 表驱动且存两份 → **新工项 W7.4a**。
- 我们 `apps/desktop/bus/rigctld_server.cpp` 对 3.6.5 新增两字段
  （`repeater_offset_hz`、`dcd`）是否需要回话 —— 倾向"不需要"（rigctld 后端不读），
  **未实跑验证**。
- **真 v2 报文样本仍缺**：上游 IC-7610 LAN sim 能连上电台，但对 scope 波形直接 NAK
  （`CI-V command 0x27 refused (NAK)`），拿不到带像素的真帧。当前正确性依据是
  "上游编码器产出的字节" + "上游解码器 round-trip 自洽"，**真机复核仍挂欠账**；
  三条订阅口径（`radio` 要 receiver、`audio_fft` 要已观测频率/模式、`iq_fft` 键缺失）
  的实测细节见 `tools/upstream/README.md`。
- 新增一条正向发现：3.6.5 在**关键路径读不到**时不再无限挂起，而是
  `reason=critical_path_unanswered` + 退出码 1 响亮失败（LAN 后端对不上电台时实测得到），
  即我们 issue 里的形态 (c) 安全网也已落地。

## 6. 菜单地址与内存写记录（W7.4，2026-12-15 逐项核）

### 6a. `set_mode_dialog.cpp` 的 14 条菜单预设：**13 条对齐，无升版回归**

`rigs/ic705.toml` 从 1452 行增至 1657 行，**顶层节 127 → 134，零删除**（新增
`[usb]`、`[memory.write_layout]`、3 条 `state_acquisition.field_policies`、
`[[freq_ranges.ranges]]`）。逐条按 `(group,item)` 十六进制字面在两版 toml 里检索：

- 命中 13/14，且行号一致平移 +205（说明条目本身没动）。
- **不存在 `[menu]` 这一节**：本仓那条注释「地址来源：rigplane rigs/ic705.toml
  `[menu]`」措辞不准，实际散落在其它节与注释里（例：`Dot/Dash Ratio` 见注释
  「wfview IC-705: Dash Ratio 0x1A 0x05 0x02 0x52」）。
- 唯一未命中：`01 70 UTC Offset` **两版都无字面**——不是升版引入的差异，
  是本仓该条出处标注不精确（真出处应是 CI-V Reference Guide p.9/p.20）。

⇒ 菜单表**不需要改**，只需把注释里的出处写准。

### 6b. 内存写通道 `1A 00`：b20 的 26 字节块已被上游改版为 **47+16，且存两份**

本次复核最该记住的一条。

| 项 | 本仓 `core/civ.cpp:writeMemoryChannelFrame`（照 b20 移植） | rigplane 3.6.5 |
|---|---|---|
| 块形状 | `bytearray(26)`：scan[0]、freq[1:6]、mode[6]、filter[7]、`datamode<<4｜tonemode`[8]、tone[9:12]、tsql[12:15]、name[15:25]、保留 1 | **表驱动**：`select + 47 字节块 + 16 字节名`，`record_length = 64`，`copies = 2` |
| 名字段 | 10 字节 ASCII 截断 | 16 字节 |
| group | **完全没有** | `[memory] addressing = "group_channel"`，group 0–99 / channel 0–99；`MemoryChannel.group` 留 `None` 直接**拒写**（不静默写 group 0） |
| 覆盖字段 | 8 项 | 14 项，多出 `duplex_tone`、`digital_squelch`(fixed 00)、`dtcs`(3)、`dv_code`(fixed 00)、`duplex_offset`(3, 100 Hz 单位)、`callsigns`(24 字节填 0x20) |
| 出处 | 指向 `commands/memory.py:build_memory_contents_set` | MOR-3644，IC-705 CI-V Reference Guide (A7560-8EX-1 Jul.2020) **p.17**：表格把通道块的位置标号印**两遍**，NOTE 明说第二块是 Split 开时的 TX 数据，"即使 Split 关也要填，建议填同样数据" |

判定：**b20 时代我们移植得没错**（b20 函数体就是 `payload = bytearray(26)`，逐字段一致）；
错的是"它到现在仍然对"这个假设——3.6.5 已按指南把这块重做。

⚠ 风险等级：这是**往电台写真值**的路径。按 3.6.5 口径，我们当前帧缺 group、块短 21 字节、
名短 6 字节、少第二份——轻则电台 NAK，重则写坏频道内容。

⇒ 拆出 **W7.4a**：`MemoryChannel` 需补 `group / dtcs / duplex_offset / duplex_tone /
callsigns`，写侧改表驱动 + 两份拷贝 + 值域校验（tone 走 `[ctcss] standard_50`、
`default_tone_centihz = 8850`、`clear = "1a00_ff"`）。
**本机没有可连的 IC-705，不得盲改后当真机验证过**：实现与逐字段单测可以先做，
验收门必须留一条"真机写一个频道再读回比对"。

> 2026-12-15 追加：**不必干等电台**。上游
> `tests/fixtures/ic705_memory_calibration.json` 是 **2026-10-28 从真 IC-705 走 CI-V(USB)
> 抓的标定**，含被 ACK 的 122 字节写帧、读写对称的读回、空槽 `FF`、以及
> 全零 DTCS / 未设 TSQL 被 `FA` NAK 的样本。据它算出的完整偏移表、拒绝规则、
> 测试计划与 fixture 入仓的许可取舍，见
> **`docs/engine/ic705-memory-write-3644.md`**。
