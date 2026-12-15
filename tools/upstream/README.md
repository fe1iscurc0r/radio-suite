# tools/upstream — 上游 rigplane 契约复测工装

这里放**只读复核上游行为**的工装，不放产品代码，也不 import 上游测试文件
（`WO-274` 路线 A 硬边界：不抄 rigplane 代码）。产物用于回答两件事：
sidecar 在我们给的 mock 下能不能起来、起不来卡在哪些路径。

## gate_probe.py

内置最小 rigctld mock（纯标准库 `socketserver`），拉起
`python -m rigplane --backend rigctld --model IC-705 web`，每秒轮 `/healthz`，
把启动 gate 的关键判据原样打印：开门与否、耗时、最后一轮 `still waiting on`
的路径清单、mock 实际应答过的命令数、sidecar 日志尾巴。

```bash
# 测某个版本：把 --rigplane-python 指向装有该版本的解释器
python tools/upstream/gate_probe.py \
    --rigplane-python D:/tmp/rp365/.venv/Scripts/python.exe \
    --control-port 14540 --web-port 18500 --max-seconds 60 --log gate-probe.log

python tools/upstream/gate_probe.py \
    --rigplane-python C:/Users/ASUS/python-sdk/python3.13.2/python.exe \
    --control-port 14541 --web-port 18501 --max-seconds 60 --log gate-probe.log
```

退出码：`0` listener 开门；`2` 超时未开门（缺陷复现）；`3` sidecar 提前退出。

mock 应答集（10 条去重命令即覆盖 rigctld 后端真正会发的读）：
`f` `m` `s` `t` `v` `l RF/AF/PREAMP/ATT/STRENGTH/SWR` `u NB/NR/ANF/MON/VOX`
`\chk_vfo` `\get_powerstat` `\get_split_freq`，以及 `f VFOB` / `m VFOB`
（单接收机无真值，回主值）。

## 判据记录（2026-12-15 实测，同一工装、同一台机、唯一变量=版本）

| 版本 | 结果 | 关键输出 |
|---|---|---|
| `3.0.0b20` | 退出码 **2**，60s 未开门 | 最后一轮 stuck 恰为 3 条：`global.tx_state.split`、`receiver.main.unselected.freq_mode.freq_hz`、`.mode`；无 `acquisition complete` |
| `3.6.5` | 退出码 **0**，**12.57s / 13.07s** 两次开门 | `/healthz` → `200 {"status":"ok","version":"3.6.5"}`；`initial state acquisition complete` → `web server listening`；stuck 57 条全部随 10s 非关键 deadline 释放 |

同一 mock 在 b20 下让 gate 永闭、在 3.6.5 下正常放行 —— 即上游
`rigplane-core#4352` 已由 3.6.5 修复。源码依据与上游回复留档见
`docs/upstream-rigplane-issue.md` 末尾「2026-12-15 上游回复与复测」一节。

## 移植表复核工装（W7.4）

`toml_probe.py`：只读比对，不写仓内任何文件。

```bash
python tools/upstream/toml_probe.py \
    --b20 C:/Users/ASUS/python-sdk/python3.13.2/Lib/site-packages/rigplane \
    --new D:/tmp/rp365/.venv/Lib/site-packages/rigplane
```

判据（2026-12-15 实测，结论详见 `docs/engine/rigplane-api-notes.md` §6）：

- `rigs/ic705.toml`：1452 → 1657 行，顶层节 127 → 134，**零删除**。
- 14 条菜单预设：**13 条在两版都有同地址字面证据**，行号一致平移 +205；
  唯一 `01 70 UTC Offset` 两版皆无（本仓出处标注问题，非升版差异）。
- **`[menu]` 这一节不存在**——`set_mode_dialog.cpp:30` 的注释措辞要改。
- `build_memory_contents_set`：b20 = `bytearray(26)`；3.6.5 = 表驱动
  `record_length=64`（`select + 47 块 + 16 名`）、`copies=2`、
  `[memory] addressing="group_channel"`（group 未给直接拒写）
  → **拆出 W7.4a**，写侧要重做，且**必须真机写读回**才算验收。

## ws_probe.py — `/api/v1/ws` 契约探针（W7.3）

复用本目录 `gate_probe.py` 的 rigctld mock，起 3.6.5 sidecar 后按本仓 spike 的
实际发法走一遍命令通路，输出 hello 字段、PTT 回执与消息类型计数。

```bash
python tools/upstream/ws_probe.py \
    --rigplane-python D:/tmp/rp365/.venv/Scripts/python.exe \
    --control-port 14566 --web-port 18526 --log ws-probe.log
```

实测判据（2026-12-15，两次）：

- `hello` = `proto=1, version=3.6.5, radio=IC-705, radio_ready=True, capabilities=10`
  （`af_level / attenuator / nb / nr / preamp / rf_gain / tx / vfo / vfo_equalize / vfo_swap`）
  → **版本哨兵与能力派生都有现成数据源，不必自己数端口**。
- `set_freq` / `set_mode` / `ptt({"state":bool})` 全部 `ok:true`，与本仓发的形状一致。
- `subscribe` 命令已消失（`unknown_command`）；`state_update` 连上即推。
- `command_lifecycle` 整场 0 条（只推给已 acknowledged 的发起 session，见
  `docs/engine/rigplane-api-notes.md` §3b）。

⚠ 探针打印的 PTT RTT（1915.7 / 2044.0 ms）**不是射频时延**：mock 对 `t` 恒回 `0`，
sidecar 要等状态确认才放行回执，所以那是个确认窗口。**指标 3 出真数必须真机。**

## make_scope_v2_fixtures.py — v2 帧 fixture 生成器

`tests/scope_v2_fixture.g.h` 的字节**不是手写的**，是用上游自己的编码器产的：

```bash
# 需要装有 rigplane 3.6.5 的解释器
<venv-py> tools/upstream/make_scope_v2_fixtures.py tests/scope_v2_fixture.g.h
```

依据链：`web/server.py:1950` 用 `ScopeHub(encoder=encode_scope_frame_v2)` 构造 hub，
即**每一帧发到线上的 v2 字节都出自这个函数**。所以由它生成的 fixture 与真实报文同构；
脚本内还做了一次 `decode_scope_frame_v2` round-trip 自校验，字段表随头文件一起落到
同名 `.json` 旁（旁注用，不入库）。

## 想要"真机链路"级证据时（本次试过，记坑）

上游 `rigplane_testkit.sim` 有 IC-7610 **LAN** 模拟器，能让 3.6.5 真连上电台
（`state` 出 `active=MAIN`、`powerOn=true`），比 rigctld mock 更接近真机：

```bash
git clone --depth 1 --filter=blob:none --sparse https://github.com/rigplane/rigplane-core
git -C <clone> sparse-checkout set rigplane_testkit tests/fixtures/ic7610   # 两个都要
python -m rigplane_testkit.sim serve --radio ic7610 --control 127.0.0.1:39111
# 启动行 JSON 给出 control_port（随机），必须传给 sidecar：
#   rigplane --backend lan --model IC-7610 --host 127.0.0.1 --control-port <它> --user testuser …
```

三条踩过的坑，省后人时间：

1. `--control-port` 不传给 sidecar → 它去默认 50001 找电台，报 `Not connected to radio`。
2. `tests/fixtures/ic7610` **必须一起检出**：`_load_scope_templates()` 读
   `tests/fixtures/ic7610/civ_pairs.jsonl`，缺了就不只是降级，是启动行 fidelity 直接从
   `A` 掉到 `C`。
3. 但 **scope 波形仍被 NAK**：订阅 `radio` 源回
   `{"type":"error","message":"CI-V command 0x27 refused (NAK)"}`，
   `audio_fft` 要"已观测到的频率与模式"，`iq_fft` 键缺失。也就是说 sim 不喂 scope 像素，
   **想要真 scope 帧只能上真机（IC-705/7610）或走 `/api/v1/scope/summary` 之外的路径**。
   本仓的 v2 迁移因此以上游编码器为唯一可信字节源。

## 环境

Windows 11（本机中文控制台为 GBK，日志请落文件再读）、Python 3.13.2、
`rigplane==3.6.5` 装于仓外隔离 venv（`pip install -i https://pypi.tuna.tsinghua.edu.cn/simple`），
b20 留在全局 SDK 作 A/B 基线，**不要覆盖它**。
