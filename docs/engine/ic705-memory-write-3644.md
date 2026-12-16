# IC-705 内存写通道（CI-V `1A 00`）施工规格 · W7.4a

> 触发：WO-275 §17 W7.4 复核发现本仓 `core/civ.cpp:writeMemoryChannelFrame` 仍是
> rigplane 3.0.0b20 时代的 26 字节形状，而上游已按 IC-705 CI-V Reference Guide
> p.17（MOR-3644）改版。**本文件是施工规格，不是实现记录。**
> 核对日期 2026-12-15。

## 1. 为什么必须改（三条硬分歧 + 真机证据）

| # | 项 | 本仓现状（照 b20） | 3.6.5 / 真机捕获 | 后果 |
|---|---|---|---|---|
| 1 | 地址字段 | 2 字节 BCD 频道 | **4 字节**：BCD 组(2) + BCD 频道(2)（`[memory] addressing="group_channel"`） | 地址错位，后续所有字段整体偏移 2 字节 |
| 2 | 记录长度 | 26 字节（含 10 字节名） | **111 字节** = `select(1) + 块(47) + 块(47) + 名(16)` | 电台按短包解析 → 写坏或 NAK |
| 3 | mode / filter 编码 | BCD 单字节 | **裸 CI-V 码字节**（`case "mode": bytes([mem.mode])`；filter 1–3 校验） | 模式/滤波器落到错的档位 |

真机证据（上游 `tests/fixtures/ic705_memory_calibration.json`，provenance 记
**Captured from an IC-705 over CI-V (USB), 2026-10-28**，controller `E0` / radio `A4`）：

- 被 ACK 的写帧总长 **122 字节**：`FE FE A4 E0 | 1A 00 | addr(4) | record(111) | FD`
- 写完再读回（`readback_after_write.rx`）**同为 122 字节**，读写形状对称
- **空槽读**返回 `… 1A 00 00010099 FF FD`（单字节 `FF` = 该槽无内容）
- **清空**：`tx = 1A 00 <addr> FF` → `rx = … FB`（ACK）

## 2. 权威字段表（从真机帧切出，offset 相对 record 起点）

| offset | 长度 | 字段 | 编码 | 捕获样本里的值 |
|---|---|---|---|---|
| 0 | 1 | select | 恒 `00`（写侧不暴露 split/选择位） | `00` |
| 1 | 5 | frequency | BCD（读侧同规则，GHz 位恒 0，MOR-3650） | `00 00 97 46 01` / `00 00 61 46 01` |
| 6 | 1 | mode | **裸 CI-V 码** | `05` |
| 7 | 1 | filter | **裸字节，必须 1–3** | `01` |
| 8 | 1 | data_mode | 半字节 `4<<data｜tone` 族 | `01` |
| 9 | 1 | duplex_tone | duplex 0–2（本机无 RPS） | `11` |
| 10 | 1 | digital_squelch | **fixed `00`** | `00` |
| 11 | 3 | tone | BCD centi-Hz（未设走 `[ctcss] standard_50` 默认） | `00 12 30` |
| 14 | 3 | tsql | BCD | `00 08 85` |
| 17 | 3 | dtcs | 极性字节 + 打包 BCD 码（高位恒 0，MOR-3648） | `00 00 23` |
| 20 | 1 | dv_code | **fixed `00`** | `00` |
| 21 | 3 | duplex_offset | **100 Hz 为单位的 BCD**，小端（MOR-3648） | `00 60 00` / `00 00 00` |
| 24 | 24 | callsigns | **fixed 24×`20`**（UR/R1/R2 留空） | `435143514351 2020…` |
| 48 | 16 | name | ASCII 空格 `20` 补齐，**必须可打印 ASCII** | `Ka4WjA…` / `K4GSO…` |

`record_length = 64` 是 **`copies=1` 口径**；真机用的是 111 = `64 + (copies-1)×47`，
即**第二份块插在 name 之前**（name 从 record[95] 起）。上游 `_write_record` 的
`shift = (copies-1) * block_len` 与「offset ≥ name 起的字段要加 shift」这两句就是这个意思。

## 3. 值域与拒绝规则（照抄上游，逐条有真机依据）

| 规则 | 依据 |
|---|---|
| **DTCS 全零被电台 NAK**，`023` 被 ACK | 捕获 `zero_dtcs_rejected.rx = FE FE E0 A4 FA FD`（`FA`=NAK） |
| **TSQL 未设（全零）被 NAK** | 捕获 `unset_tsql_rejected.rx = … FA FD` |
| DTCS 码必须是三位八进制 001–777 | `_encode_record_dtcs` |
| DTCS 极性字节 **不能等于 `0xFD`**（CI-V 帧结束符，会提前截断帧） | `_encode_record_dtcs` 注释 |
| duplex offset 必须是非负 100 的整数倍，≤ 3 字节 BCD | `_encode_record_duplex_offset` |
| 10 MHz 位只有在 profile 的 `offset_10mhz_groups` 里才合法（IC-9700 的 1.2G 段） | 同上 |
| name ≤ 声明长度、ASCII、可打印（`0x20–0x7E`），不足补 `0x20` | `_encode_record_name` |
| 频率必须是正整数、≤ `max_hz=999_999_999`，且落在该 group 的 `freq_ranges` 内 | `_encode_record_frequency` |
| `group` 不给就**拒写**，绝不静默写 group 0 | `build_memory_contents_set` docstring |

> **2026-12-15 进度**：**接线完成**（同日第二刀）——`civ.{h,cpp}` 的
> `MemoryChannel`/`readMemoryChannelFrame`/`writeMemoryChannelFrame`/
> `parseMemoryChannelResponse` 全部切到本形状；mock 读写同步（空槽按真机口径回
> `FF` 不回 NAK）；`RadioSession::readMemoryChannel(group, channel)`、写前本地校验
> （拒发空帧）；记忆对话框补 组/双工/差频/DTCS、名 16。`ctest` 325/325 全绿。
> 语义注意：写侧把"未设"亚音/DTCS 解析成电台默认（88.5 Hz / 023），**读回带的是
> 已解析值**——roundtrip 相等要求调用方显式给值（三个测试因此改过）。

## 4. 实现清单（本仓）

> **2026-12-15 进度**：第 1、2 条已落地为独立模块
> `apps/desktop/core/memory_record.{h,cpp}`（进 `RADIO_CORE_SRC`），
> 由 `tests/test_memory_record.cpp` 8 个用例钉住——其中金标准用例断言
> **我们产出的 122 字节帧与真机被 ACK 的捕获帧逐字节相等**。
> 同日**接线完成**（见 §4 开头的进度注）：第 3–5 条全部落地，`ctest` 325/325 全绿。

1. `core/civ.h:struct MemoryChannel` 补：`group`（用 `-1`/`std::optional` 表达"未给"）、
   `dtcs_code`、`dtcs_polarity`、`duplex_tone`、`duplex_offset_hz`、`callsigns`（24B，默认全 `0x20`）；
   名字段容量 10 → 16。
   实际落点：`tone_freq_hz/tsql_freq_hz`（Hz）改为 **`*_centihz`**（线上是 0.1 Hz 单位，
   Hz 整数会丢 0.5 Hz）；`scan` **删除**（IC-705 记录不携带，对话框同步去掉该行）。
2. `core/civ.cpp:writeMemoryChannelFrame` 重写为**表驱动**：字段表当数据放
   （照 §2），`copies=2` 展开，name 位移 +47；地址写 4 字节 BCD。
3. 写前校验全部失败即**返回空 vector 并 `qWarning`**，不得发出半成品帧
   （对齐 §10「发射/写硬件值要收口」的既有纪律）。
4. `transport_mock.cpp` 的内存表按新形状存取（否则自环测试会假绿）。
5. `session.cpp:writeMemoryChannel` 的范围校验补 group；`memory_channel.cpp` 对话框
   补字段输入与"未填 group 不许写"的门。

## 5. 测试计划

- **金标准对账**：以 §1 捕获帧为期望输出，断言我们的编码器产出的
  `1A 00` **整帧逐字节相等**（含 `FE FE A4 E0` 头与 `FD` 尾）。
- NAK 用例：全零 DTCS / 未设 TSQL 必须**在本地就拒发**，不发到线上。
- 移位用例：name 必须落在 record[95..110]，且第二份块与第一份**逐字节相同**。
- 边界用例：`group` 缺失、`filter=0/4`、offset 非 100 倍数、name 含非 ASCII、
  频率越 out of range —— 全部应产出空帧 + 告警。

## 6. 验收门（不许拿单测当真机过）

单测全绿 = **"与上游 2026-10-28 那次捕获的字节一致"**，不等于"我们的电台写入正常"。
终验仍是：**真机写一个频道 → 读回比对 → 清空 → 再读确认为 `FF`**。本机无可连 IC-705，
该门保持未过状态，交付说明里写"未验 + 原因"。

## 7. 一个待你裁定的许可/边界问题

金标准 fixture 在上游 `rigplane-core`（**MIT**）里，本仓是 **AGPL-3.0**，且 WO-274 立的硬边界是
「不抄代码、不改其仓，只按 REST/CI-V 契约写客户端」。三种走法：

| 方案 | 说明 | 我的倾向 |
|---|---|---|
| A 直接 vendor 该 JSON 进 `tests/fixtures/` | 最省事；MIT→AGPL 许可兼容，但**属"搬运上游资产"**，且随上游刷新要维护 | 需你点头 |
| B 只把**必需的那几条 hex** 抄进我们自己的测试注释/常量 | 出处写在注释里（`Captured from IC-705, 2026-10-28, via rigplane-core tests/fixtures/ic705_memory_calibration.json`），不建依赖 | **倾向这个** |
| C 等自己拿到 IC-705 再抓一遍 | 最干净，但 W7.4a 一直悬着 | 不必，B 已够用 |

本文档自身只**引用**出处并记录我们自己算出的偏移表，不含上游文件副本。

## 8. 已落地：`memory_record` 模块（未接线）

`apps/desktop/core/memory_record.{h,cpp}` 提供三个纯函数：

| 函数 | 作用 |
|---|---|
| `validateMemoryWrite(f)` | 通过返回空串，否则返回原因。**在发出任何字节之前**把电台会 NAK 的取值挡掉 |
| `buildMemoryWriteRecord(f)` | 111 字节 record（`select + 块47×2 + 名16`）；校验不过返回空 |
| `buildMemoryWriteFrame(f, to, from)` | 完整 CI-V 帧 `FE FE to from 1A 00 <addr4> <record111> FD`；校验不过返回空 |

已钉住的行为（`tests/test_memory_record.cpp`，8 用例 46 断言）：

- **金标准**：`dtcs_023_accepted` 输入 → 产出与该帧**逐字节相等**（含头尾，122 字节）。
- 形状：`select` 恒 `00`；两份块**逐字节相同**；name 落在 record[95..110] 且空格补齐。
- 偏移表逐字段：freq `0000614601` / mode `05` / filter `01` / data `01` / duplex_tone `11`
  / dsq `00` / tone `001230` / tsql `000885` / dtcs `000023` / dv `00` / offset `000000`
  / callsigns 24×`20`。
- 默认值：tone/tsql 未给 → `000885`（88.5 Hz）；dtcs 未给 → `000023`。
- 端序：duplex offset 600 kHz → `006000`；`freqToBcd5(146970000)` → `0000974601`。
- **本地拒绝**（不发帧）：缺 group、DTCS 码 0、TSQL 0、filter∉1-3、duplex>2、
  offset 非 100 倍数、name 非 ASCII、频率越 `max_hz`、DTCS 极性 `0xFD`。

### 施工中学到、也差点坑了自己的三件事

1. **模块内 include 走 `core/xxx.h`**，不是仓根路径（`civ.cpp` 就是 `"core/civ.h"`）。
2. `radio_tests` 的 include 目录同时有仓根与 `apps/desktop`，所以**测试里**要写
   `"apps/desktop/core/…"`；两处口径不同，混用就报"不是成员/找不到文件"。
3. 金标准 hex 常量**必须程序化取自 fixture**。我第一版手抄，少抄了 5 字节，
   于是一个正确的实现被判 FAIL，排查方向整个被带偏——**测试自身要先被验真**。
