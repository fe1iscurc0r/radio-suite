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

## 环境

Windows 11（本机中文控制台为 GBK，日志请落文件再读）、Python 3.13.2、
`rigplane==3.6.5` 装于仓外隔离 venv（`pip install -i https://pypi.tuna.tsinghua.edu.cn/simple`），
b20 留在全局 SDK 作 A/B 基线，**不要覆盖它**。
