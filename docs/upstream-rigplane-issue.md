# 上游 issue #4352（rigplane）：rigctld 后端无法满足 IC-705 profile 的 unselected 观测

> **状态：已提交 2026-10-26 → 上游已回复并已修，我方回帖 2026-12-22 已发送**
> → https://github.com/rigplane/rigplane-core/issues/4352
> （opened by fe1iscurc0r；正文与下方完全一致，已回读核对）
> 工单硬边界：不改 rigplane 仓，只走 issue/PR。本文留档最终正文与提交前复核证据。

## 提交前复核（2026-10-26）

同一套最小 rigctld mock、同一组参数，分别跑：

| 版本 | 结果 |
|---|---|
| `3.0.0b20`（PyPI 最新 `--pre`，即本地 sidecar 钉定版） | `/healthz` 45s 全程 connection refused |
| `main @ 134f8446`（2026-10-25 21:14Z，含 #4347 等 post-b20 修复） | 同上，日志签名逐字相同 |

实测日志（两版一致，节选）：

```
INFO waiting for initial state acquisition: 65 fields outstanding
INFO initial state acquisition: no answer for <62 paths> after 10s; serving without them
INFO initial state acquisition still waiting on global.tx_state.split,
     receiver.main.unselected.freq_mode.freq_hz, receiver.main.unselected.freq_mode.mode
... 每 5s 重复；/healthz 全程 refused
```

即 MOR-2749 的 10s 非关键降级是生效的（65→3），**卡住的只有三条被判定为
"safety-critical" 的路径**。复核环境：Windows 11、Python 3.13.2、mock 正确应答
`f/m/s/t/v/l RF/l AF/l PREAMP/l ATT/u NB/\chk_vfo/\get_powerstat/\get_split_freq/f VFOB/m VFOB`。

## 根因要点（源码行号均按 main @ 134f8446）

1. `rigs/ic705.toml:129-133`：unselected 频率/模式声明为 `polling_only`。
2. rigctld 客户端只读主接收（active）：
   - `backends/rigctld_client/radio.py:863-864`（`get_freq`）、`:885-886`（`get_mode`）
     都调 `_require_main_receiver(...)`，无 `f VFOB`/`x` 形式；
   - `backends/rigctld_client/observations.py:261-267`（`read_freq_mode_controls`）
     只读 active 频率/模式/滤波 + RF/AF；其外部 acquisition profile（`:102-215`）
     既没有 unselected 路径，也没有 `global.tx_state.split` capability。
3. `core/state_pipeline_contracts.py:597-612` 判定 critical 只看**字段名**：
   `_STARTUP_CRITICAL_FREQ_MODE_NAMES`（`:589-591`）= `_LIVE_TUNING_FIELD_NAMES`
   （`:495`）= `("freq_hz", "mode")`，**不看 slot/receiver**。于是
   `receiver.main.unselected.freq_mode.*` 被当成 active 调谐对被判 critical；
   `global.tx_state.split` 也按名（`:592-594`）判 critical。
4. `web/web_startup.py:585-601` 只对非 critical 路径做 10s 过期；
   critical 路径靠 `:602-620` 的 `consecutive_request_timeouts` 收口。但适配器根本
   不发这两类读请求，超时计数恒为 0 → 缺陷分支永不触发 → 无限等待。

LAN 后端不受影响：unselected 走原生 CI-V `0x25 0x01`/`0x26 0x01`
（`rigs/ic705.toml:1085-1091`）。

## 提交正文（与 #4352 一致）

---

## Summary

`rigplane web` with `--backend rigctld --model IC-705` never opens its listener against a
single-receiver hamlib `rigctld`: the startup gate waits forever on three observations the
backend never reads. Verified on **3.0.0b20** (latest PyPI `--pre`) and on **main @ 134f8446**
(2026-10-25 21:14Z, includes #4347), so this is not a release-only artifact.

```
initial state acquisition still waiting on
  global.tx_state.split,
  receiver.main.unselected.freq_mode.freq_hz,
  receiver.main.unselected.freq_mode.mode
```

The process stays alive, the observation poller keeps running, `/healthz` is refused for the
whole 45 s poll window.

## Reproduction

Minimal rigctld that answers every command the backend actually sends (`f`, `m`, `s`, `t`, `v`,
`l RF`, `l AF`, `l PREAMP`, `l ATT`, `u NB`, `\chk_vfo`, `\get_powerstat`, `\get_split_freq`,
`f VFOB`, `m VFOB`):

```python
# mock: f->14270000  m->USB\n2400  s->0\nVFOA  t->0  v->VFOA
#       l RF->0.500000  l AF->0.500000  l PREAMP->0.500000  l ATT->0.500000
#       u NB->0  \chk_vfo->CHKVFO 0  \get_powerstat->1  \get_split_freq->0
#       f VFOB->7074000  m VFOB->USB\n2400
python -m rigplane --backend rigctld --host 127.0.0.1 --control-port 14532 \
    --model IC-705 web --listen 127.0.0.1 --port 18490
```

Observed (b20, and identically on main):

```
INFO waiting for initial state acquisition: 65 fields outstanding
INFO initial state acquisition: no answer for <62 paths> after 10s; serving without them
INFO initial state acquisition still waiting on global.tx_state.split,
     receiver.main.unselected.freq_mode.freq_hz, receiver.main.unselected.freq_mode.mode
... repeats every 5 s; /healthz connection refused throughout
```

Note the MOR-2749 non-critical release does work (62 of 65 paths lapse at 10 s). Only these
three remain, and all three are classified safety-critical.

## Root cause

1. `rigs/ic705.toml:129-133` declares the unselected VFO pair as `polling_only`
   (`receiver.main.unselected.freq_mode.freq_hz` / `.mode`).
2. The external rigctld adapter only reads the active main pair and controls —
   `backends/rigctld_client/observations.py:261-267` (`read_freq_mode_controls` reads
   `get_freq`, `get_mode`, `get_rf_gain`, `get_af_level`); its external profile
   (`:102-215`) declares no unselected path and no `global.tx_state.split` capability. The
   client itself rejects non-main receivers: `backends/rigctld_client/radio.py:863-864`
   (`get_freq`) and `:885-886` (`get_mode`) call `_require_main_receiver(...)`. There is no
   read path for the unselected VFO at all (no `f VFOB` / `x` form).
3. The gate keeps waiting because of how "safety-critical" is decided:
   `web/web_startup.py:585-601` only expires **non**-critical paths after 10 s, and
   `core/state_pipeline_contracts.py:597-612` decides criticality by field **name**:
   `_STARTUP_CRITICAL_FREQ_MODE_NAMES` (`:589-591`) is `_LIVE_TUNING_FIELD_NAMES`
   (`:495`) = `("freq_hz", "mode")`, with no slot/receiver check. So
   `receiver.main.unselected.freq_mode.freq_hz` and `.mode` match the active tuning pair and
   are treated as safety-critical, even though they are the unselected slot.
   `global.tx_state.split` is critical by name as well (`:592-594`).
4. Because the adapter never issues a read for these paths, no answer-window timeout is
   recorded for them, so the MOR-2749 defect branch at `web/web_startup.py:602-620`
   (`consecutive_request_timeouts`) never fires either. The loop waits forever.

The LAN backend is unaffected because it reads unselected through native CI-V `0x25 0x01` /
`0x26 0x01` (`rigs/ic705.toml:1085-1091`); the mismatch is rigctld-only.

## Expected

Either shape (or both) would let startup complete:

- **(a) backend mapping**: read the unselected pair and split over hamlib — `f VFOB` /
  `m VFOB` (or the `x`/`X` split commands added in #4275/#4341 for split) — and expose them
  through the external acquisition profile so the gate's paths can be observed.
- **(b) gate/profile gating**: make `startup_critical_path` slot-aware so an `unselected`
  freq/mode path is not safety-critical, and/or mark the paths this backend cannot produce as
  unsupported in `build_external_rigctld_acquisition_profile`, so `unobserved_startup_paths`
  does not include them.
- **(c) safety net**: a critical path that the provider never even queues for reading should
  not block startup indefinitely — the critical-attempt accounting only covers paths that are
  actually read.

Happy to send a PR once you point at the preferred fix shape (backend mapping vs. profile
capability gating). Related: #4275, #4323, #4341, #4347, #4351, #3819, #2749.

## Environment

- rigplane 3.0.0b20 (PyPI `--pre`) and main @ 134f8446 (2026-10-25)
- Windows 11, Python 3.13.2, single-receiver hamlib `rigctld` mock (answers all polling
  commands correctly; no real radio involved)

---

*（留档说明：后续上游回复/修复进展追加在本文末尾；工单硬边界=不改 rigplane 仓。）*

## 2026-12-15 上游回复与复测（已修，**回帖已于 2026-12-22 发送**）

### 上游回复

`#4352` 由 `morozsm` 于 2026-12-15T02:15:46Z 回复（comment id `7720893904`）：
为 10 月未回致歉；称报告之后改了启动判定——只有 active freq/mode 仍属必需，
unselected 与 split 改为可选，未答/被拒的可选读不再阻塞启动（指向 `#4802`
`fix(MOR-4819)`，2026-11-26T06:26:17Z 合并，及后续 startup 改动）；**他们尚未跑过
我们的 mock**，要求我们在最新 release 上复测，若仍卡那三条就贴日志与版本；
并明确让我们**先按住 PR**，他们要先确认还有没有剩下的要修。

同批还有 `#4340`（边界提案）的回复，见下节。

### 复测结论：**3.6.5 已修复；3.6.7 复跑同样通过**（本文正文描述的缺陷不再复现）

工装：`tools/upstream/gate_probe.py`（内置自有 mock，不 import 上游
`tests/fake_rigctld.py`，守路线 A）。同一台机、同一工装，唯一变量=版本。

| 版本 | 结果 | 判据 |
|---|---|---|
| `3.0.0b20` | **仍复现**（退出码 2） | 60s 内 `still waiting on global.tx_state.split, receiver.main.unselected.freq_mode.freq_hz, .mode` 每 5s 重复，`/healthz` 全程 refused |
| `3.6.5` | **通过**（退出码 0） | `initial state acquisition complete` → `web server listening`，`/healthz` 首次 **200 于 12.57s / 13.07s** 两次跑 |
| `3.6.7`（2026-12-22 复跑，最新） | **通过**（退出码 0，0 条卡住路径） | 三次独立跑 `/healthz` 首次 **200 于 2.52s / 3.03s / 7.77s**；首行 outstanding 字段数变成 **12**（b20=65、3.6.5=67） |

另用上游 main 版 `tests/fake_rigctld.py`（`743564ce`，11 788 B）做同构复核，
结果一致：b20 60s 不开门，3.6.5 开门于 **12.68s**。两套后端都得同一结论，
排除"是我们 mock 的运气"。

### 源码依据（`rigplane 3.6.5` 装机树实测，不看说法看代码）

上游落的正是本文「Expected」里提的**形态 (b)**：

- `core/state_pipeline_contracts.py:625-648` `startup_critical_path()` 现在按 **slot** 判定：
  `return path.slot in (None, VfoSlot.ACTIVE) and path.name in _STARTUP_CRITICAL_FREQ_MODE_NAMES`
  —— 注释标 **MOR-5291**：「the live tuning pair is the active (or slotless) reading.
  A/B slot leaves and unselected readings are optional extras」。
- 同文件 `:622` `_STARTUP_CRITICAL_TX_STATE_NAMES = frozenset()` **已空集**——
  注释标 **MOR-4456**：PTT 与 split 移出 critical，未答的发射态读在 deadline 后
  以 unknown 供给，不再拒绝绑定。

即本文根因第 3 条（criticality 只看字段名、不看 slot/receiver）已被正面修掉。

### 顺带测出的版本跨度事实（升版要吃的账）

- 采集字段数 **65 → 67**：新增 `receiver.main.operator_controls.repeater_offset_hz`、
  `receiver.main.operator_toggles.dcd`。二者 profile 声明但 rigctld 后端**不读**，
  10s deadline 后以 unknown 供给，不阻塞。
- `/api/v1/scope` 帧格式换代（16B → **scope v2 56B** + 订阅握手），
  `apps/spike/scope_wire.*` 需迁移。契约明细与迁移规格见
  `docs/engine/rigplane-api-notes.md` 末尾「3.6.5 契约增量」一节。
- **rigctld 后端无 scope 源、无音频流**（实测：WS 连上、subscribe 无 granted；
  启动日志 `Audio bridge auto-start failed (non-loopback): active radio does not
  support audio streaming`）。`ScopeCapable` 仅由 `backends/_icom_serial_base.py:1799`
  实现。=> WO-274 的频谱/音频两指标**与 #4352 无关，仍需 LAN 后端（真机）**才可达。

### 待办

- [x] 回帖 `#4352` —— **已于 2026-12-22T15:06:07Z 发送**（comment id `7955992098`，
      作者 `fe1iscurc0r`，回读核对 3150 字符完整）。按 WO-275 §0.4/§10.7 走外部边界批准：
      用户看过中文版并明确指示"直接帮我发了"。上游已要求先按住 PR，故**只回测结论、不提 PR**。
- [x] 回帖 `#4340` —— **已于 2026-12-22T15:06:09Z 发送**（comment id `7955993115`）。

### 实际发送版与下方草稿的差异（2026-12-22）

下面那份是 12-17 的草稿；实际发出去的版本在它基础上加了三处，**以发送版为准**：

1. 补 **3.6.7** 复跑（三次 2.52s / 3.03s / 7.77s，0 条卡住路径），并点出启动比 3.6.5 快 4–5 倍；
2. 补**许可段**：工装现居 AGPL 主仓，主动提出按 **MIT** 提供（走 rsba1-core 兄弟仓，
   或对该单文件显式重新授权）——上游说要把它留作回归测试，不先说清就是给他们埋雷；
3. 把"别把断言钉在字段数上"的证据从"65→67"升级为"**65→67→12**"（同一工装同一 mock，
   数字仍漂两次），并给出替代判据（空 stuck-path 集合 + 开门 + `/healthz` 200）。

两条回帖末尾都加了一行 AI 协助声明（"本人撰写，AI 协助整理措辞与格式；数据均来自自己复跑"）。

### 回帖终稿（2026-12-17 刷新；**已被 2026-12-22 实际发送版取代**，见上节差异）

新增两条本 lane 收尾时挖到的硬证据：形态 (c) 安全网也已落地（响亮失败
`reason=critical_path_unanswered` + 退出码 1，不再无限挂起）；65→67 字段数
对回归断言的版本敏感性提醒。

```markdown
Verified on **3.6.5** — resolved, and holding as resolved on our side too.
Same harness, same interpreter (Python 3.13.2, Windows 11), same backend both
runs; the only variable is the rigplane version.

- **3.0.0b20**: 65 fields outstanding → after the 10 s non-critical lapse exactly
  `global.tx_state.split`, `receiver.main.unselected.freq_mode.freq_hz`,
  `receiver.main.unselected.freq_mode.mode` remain, repeating every 5 s;
  `/healthz` refused for the full 60 s (exit 2 on our harness).
- **3.6.5**: 67 fields outstanding → `initial state acquisition complete`, then
  `web server listening`; first `/healthz` **200 at ~12.6 s** (two independent
  runs: 12.57 s / 13.07 s; exit 0). Cross-checked with your own
  `tests/fake_rigctld.py` (main @ `743564ce`) as the backend — same outcome
  (opens at 12.68 s), so it isn't an artifact of our mock.

Reading the installed 3.6.5 tree confirms the shape you landed on is our
"suggestion (b)": `core/state_pipeline_contracts.py` `startup_critical_path()`
is now slot-aware (MOR-5291) and `_STARTUP_CRITICAL_TX_STATE_NAMES` is empty
(MOR-4456), so an `unselected` freq/mode read no longer gates startup.

Two things worth flagging:

1. The (c) safety net appears to be in as well: with the LAN backend pointed at
   a simulator that doesn't answer the active-frequency read, 3.6.5 fails
   loudly instead of hanging — `web startup aborted: ... [reason=critical_path_unanswered]`,
   exit code 1. Much better failure mode than the b20 behaviour this issue was
   filed against.
2. The outstanding-field count moved **65 → 67** between b20 and 3.6.5
   (`receiver.main.operator_controls.repeater_offset_hz`,
   `receiver.main.operator_toggles.dcd` — declared in the profile, supplied as
   unknown by the rigctld backend). If you add the harness as a regression
   test, an assertion pinned to that number is version-dependent.

As you asked, no PR for now. If a test-only PR (fake rigctld + startup
assertion) becomes useful once you've confirmed nothing else is outstanding,
say the word.
```
- [ ] `WO-275 §13`「rigplane sidecar 不切正式版」该行前提解除，改判见 roadmap。

### `#4340` 边界提案的上游裁决（同批，2026-12-15T02:13:37Z，comment id `7720850958`）

- **MCP：欢迎进上游，作为 optional extra**，四个条件——① optional extra，普通安装
  不拉 MCP 依赖；② 只走 rigplane 既有 command path（与 webUI/API 同一条），不开旁路，
  保证电台行为/拒绝/发射释放在一处；③ 工具表由电台 capabilities 派生，**不用固定 32 条**；
  ④ 带不依赖真机的测试。第一刀小而聚焦，全套可分步；开工前若有别扭点先在该 thread 说。
- **mailslot / `UtyCtrl.dll`：不进 rigplane**。理由：Icom 闭源专有许可、绑 Icom 付费
  RS-BA1 且 Windows-only、DLL 可随时变更无法维护、rigplane 已有自研网络协议无缺口。
  他们会写进文档；若保留，**rsba1-core 是正确的家，责任归我们**。
- 关系定档：本仓路线不受损，改判落在 `docs/rsba1-core-collab.md`。

#### 我方回帖（2026-12-22T15:06:09Z 已发送，comment id `7955993115`）

要点（英文原文见该 comment）：

- **四个条件逐条接受**并说明怎么落：`[mcp]` extra 才拉依赖 / 适配层不自己碰电台、
  全走既有 command path / 工具表由 capabilities 派生不写死 / 假后端跑 CI 不需硬件；
  第一刀小而聚焦，**开工前若有别扭点先在该 thread 说**。
- **认同 mailslot / `UtyCtrl.dll` 不进 rigplane**，并明确承认法律风险判断成立
  （Icom 自有条款不由我们解释、可能本就禁止；绑付费 + Windows-only；DLL 随时可改）。
- 表态：**逆向 Icom 的代码从"使用"逐步转"参考"**——可替换的换成自研或走 rigplane
  既有网络路径，逆向所得保留为文档与测试 fixtures，可执行依赖逐步清零；
  确实保留的 Windows 原生部分留在 **rsba1-core**，责任归我们。
- 重申通道：**进 rigplane 的代码一律从 MIT 的 rsba1-core 出，AGPL 主仓不外灌**。

### 仍未闭合的两件事

- [ ] **MCP 第一刀**：上游已点头且条件明确，但代码要落在 `rsba1-core`（MIT），
      不是本仓；开工前需在 rsba1-core 侧确认 capabilities 派生工具表的取数口径。
- [ ] `WO-275 §13`「rigplane sidecar 不切正式版」该行前提解除，改判见 roadmap。
      （3.6.7 已实测通过，前提确实解除，但**是否切正式版是决定，不是记录**，留待拍板。）
