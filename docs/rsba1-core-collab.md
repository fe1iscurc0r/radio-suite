# rsba1-core 与 rigplane、radio-suite 的三方关系（师傅 2026-10-25 定案）

> 师傅原话精神："radio-suite 是新仓库，rsba1-core 是旧仓库；radio-suite 独立于
> rigplane 项目路线；**引擎是 rigplane**；**rsba1-core 准备与 rigplane 合并**。
> 两个不一样。做完继续写代码。"

## 三方关系图

```
rsba1-core（MIT，旧仓 fe1iscurc0r/rsba1-core）
    │  RS-BA1 协议 Python 实现（IC-705 E2E 验证）
    │  ★ 准备与 rigplane 合并（贡献为 rigplane 的 RS-BA1 后端）
    ▼
rigplane（MIT，引擎）──────────── sidecar REST/WS/音频 ────────────┐
    多机型 · 音频 · 频谱 · rigctld · webUI                          │
                                                                    ▼
                                    radio-suite（AGPL，新仓，本项目）
                                    = C++ 客户端（apps/desktop）+ HamLog
                                      + APRS + SSTV + bus + agent 生态
```

## 各自的边界

| 仓 | 角色 | 本仓对待它的方式 |
|---|---|---|
| **rsba1-core**（旧） | RS-BA1 协议实现，**将并入 rigplane** | `libs/protocol/rsba1-core/` 跟随副本（fixtures/桥的来源）；合并完成后此目录退役，引擎直接原生支持 RS-BA1 |
| **rigplane**（引擎） | 多机型引擎（sidecar） | **不抄代码、不改其仓**；只按其 REST/WS 契约写客户端（274 路线 A）；改进走 issue/PR |
| **radio-suite**（新，本仓） | 引擎的客户端 + 价值层 | 协议层不自研（274 作废旧 transport 主管道）；HamLog/APRS/SSTV/bus/agent 集成是本体 |

## 对 273 集成图谱的修正

- 图谱 v1 里"kappanhang 音频移植进本仓协议层"保留为**对照实现**（270bedde），
  但主管道让位给 rigplane 引擎（274）。
- rsba1-core 的归宿从"本仓活子项目"修正为"**上游待并入 rigplane**"——本仓的
  `libs/protocol/rsba1-core/` 是跟随副本（fixtures 生成 + Python 桥 import 用），
  rsba1-core→rigplane 合并落地后退役。
- 本仓 SafetyGate 保留：引擎侧有 managed-transmit 闸，客户端二次确认是纵深防御。

## 同步与回归（rsba1-core 跟随副本）

```bash
# 上游 rsba1-core 有新提交（尤其它向 rigplane 合并的过程）→ 跟随：
git subtree pull --prefix=libs/protocol/rsba1-core \
  https://github.com/fe1iscurc0r/rsba1-core main --squash
python tests/fixtures/gen_from_reference.py   # fixtures 互锁再生成
cmake --build build && ctest --test-dir build --output-on-failure
```

许可不变：rsba1-core（MIT）→ rigplane（MIT）合并是同许可；radio-suite（AGPL）
只消费 rigplane 的运行时接口（sidecar），不复制其代码。

## 2026-12-15 改判（上游 `#4340` 裁决落地，师傅认可）

上游在 rigplane-core `#4340`（2026-12-15T02:13:37Z）逐条答复了我们的边界提案。
结论：**关系图不变，"合并范围"要缩小，mailslot 那条从"待并入"改判为"自有旁路"**。
这不影响可用性——被否的是"进不进他们的仓"，不是"我们能不能用"。

### 1. 合并范围：从"整仓待并入"改为"除 Windows 原生后端外"

| rsba1-core 的组成部分 | 2026-10-25 原判 | 2026-12-15 改判 |
|---|---|---|
| RS-BA1 协议实现（IC-705/9700，E2E 验证过） | 准备并入 rigplane | 不变，仍走上游 PR 通道 |
| MCP server（现固定 32 工具） | 未定 | **欢迎进上游**，作 optional extra，按四条件改造（见下） |
| Windows 原生后端（mailslot IPC + `UtyCtrl.dll` 静态分析，~2.2k 行） | 拟并入 | **不进 rigplane**，留在 rsba1-core 由我们自持 |

上游拒绝 `UtyCtrl.dll` 的四条理由（原文摘要）：Icom 闭源专有许可、可能与 MIT 项目
不兼容；绑 Icom 付费 RS-BA1 且 Windows-only；Icom 任意更新即可破坏该 DLL 而我们
无法维护支持；rigplane 已有自研网络协议、无缺口。他们承诺把这条写进自己的文档。

### 2. 自有旁路的处置（不砍功能，加护栏）

定性：**研究性自有资产**，不是待并入代码，也不进本仓主管道。三条纪律——

1. **不迁移进本仓**：本仓继续只按 sidecar 契约消费（路线 A 不变）；`UtyCtrl.dll`
   相关代码留在 rsba1-core 自有仓，用户自行安装 Icom 软件后按原样使用。
2. **版本哨兵**：加载 `UtyCtrl.dll` 时校验 9 个导出（含 ordinal 与 cmd_code 表指纹），
   指纹不符即显式报错并打印期望/实际，**禁止**静默降级或猜测行为。这是上游"无法维护"
   那条理由唯一能对冲的办法。
3. **停止新功能投入**：只修坏，不加能；上游 `rigplane` 原生 RS-BA1/网络路径推进到哪，
   这条旁路就让位到哪。

### 3. MCP 改造的四条硬口径（上游给的 spec，照做即可）

1. 装成 **optional extra**，普通安装不拉 MCP 依赖。
2. 一律走 rigplane **既有 command path**（与 webUI/API 同一条），不开自己的旁路——
   电台行为、拒绝、发射释放只有一处收口。
3. 工具表由所连电台的 **capabilities 派生**，弃掉固定 32 条。
4. 带**不依赖真机**的测试。
5. 第一刀小而聚焦（建议：频率 / 模式 / S 表 / PTT 四类），全套工具分步跟。

对本仓 `tools/mcp_radio/`（main 已在位）的影响：它的定位从"本仓 agent 通路"降级为
"**消费上游 `rigplane[mcp]` 的本地胶水**"，工具表改为向 sidecar `/api/v1/capabilities`
取，不再自持固定清单。详见 roadmap 的引擎升版 lane。

### 4. 待办

- [ ] rsba1-core 侧加 `UtyCtrl.dll` 导出指纹哨兵 + 文档写明"上游不收、责任在此"。
- [ ] MCP 按四条件出第一刀上游 PR（**另纸批准**，且上游要求先在 `#4340` thread 打招呼）。
- [ ] 本文件"三方关系图"下方补一行注记的时间戳维护（下次 subtree 同步时一并）。
