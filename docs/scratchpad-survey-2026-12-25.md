# scratchpad 侧调研 · radio-suite 可借鉴清单（2026-12-25）

> 来源：`D:/my git/scratchpad` 的工单、论文组、内置电台界面代码。
> 只记「能落到 radio-suite 的」；rf_brain/LoRaCanary/NEKO 线的条目与本仓无关，不抄。
> 结论分级：**近期可做**（改动小收益直接）/ **观察**（依赖硬件或量大）/ **已对齐**（不用做）。

## 一、竞品与定位（WO-597，2026-12-22）

- 唯一差异点口径：**能被 agent 调用、QSO 直落 HamLog、可嵌进总线的电台后端 + 双端壳**——
  不做「又一个电台客户端」。radio-suite 现状（0x27 频谱、50003 音频、bus、MCP、HamLog）
  已把该单 10 月时判定的「真空」全部补齐。
- 最危险对手 `rigplane`（MIT、日更、web UI 带 scope+waterfall、自带 rigctld）：
  **已对齐**——我们的 sidecar attach 路线把它当后端消费，不拼协议栈。
- **近期可做**：借 sdroxide 的「多后端抽象」把 `libs/protocol` 接口面收敛为
  `连接/读频/设频/PTT/音频流/0x27帧流` 六件套——这正是将来接 SDR 后端的地基
  （现状 civ/rsba1/udp 各走各的，加 rtl_tcp 时要先补这层）。

## 二、解码/优化可借鉴（论文物料）

1. **R54 MODEM73 KISS TNC**（P1，工单点名 radio-suite）：`RFnexus/modem73`（OFDM/ROBUST/MFSK，
   任意 2400Hz 电台+声卡，Hamlib/rigctl）。声卡 I/Q → MODEM73 → KISS → APRS/数据。
   与现有 FT8/SSTV/WSJT-X 互补，开出 Winlink/PACTOR 类新通道。**先核许可**（工单未标）。
2. **R48 STRIPE 统计滤波干扰识别**：子带能量阈值 + 时域累积去毛刺——直接可升级
   scanner_workbench 的占用判定（现状是简单功率/SNR 门限，误判窄带脉冲）。纯 C++ 可实现，无 ML 依赖。
3. **R43 信息熵频谱压缩**：按频段熵/谱平坦度丢低信息量段——适用 IQ 上行带宽压缩
   （50003 或未来 SDR 流）。观察级。
4. **radio-modulation AI 盲识别**（MIT，RadioML 系 CNN）：规则解调前置「猜调制」再细解。
   成熟度低（likes=0），观察级；若做，走 ONNX 轻量部署。
5. **R49/R52（隔离森林异常筛选 / IDSD 深度展开替代 CFAR）**：ML 路线、依赖训练管线，
   属 rf_brain 线，本仓暂不接。

## 三、内置电台界面（frontend/src/views/RadioView.vue 等）

Vue Web 壳（apiserver 后端），交互层可抄的点：

1. **waterfallRenderer.ts（移植自 gbozo/no-sdr，MIT）**——四个可直接搬进 WaterfallWidget 的做法：
   - **帧历史 renderAll**：缩放/换配色/resize 后从帧缓冲整幅重绘，不留空白
     （对照本仓：zoom 变化时瀑布会空一截，等历史行慢慢滚回来——可修）；
   - **降采样用分块均值**（比取峰值平滑）、升采样线性插值；
   - **~30fps 节流**（瀑布不需要满帧率，省电——安卓端尤其值）；
   - **gamma 曲线**色标映射。
2. **RadioView 三态在线状态机**（connecting 骨架/online/offline）：本仓状态行是纯文本，
   可升级三态 + 断线骨架提示。
3. **频段表 × 后端白名单交叉校验**（越界项 UI 前置拦截）：**已对齐**——本仓 TX 门禁同思路，
   且更严（真机验证过）。
4. **SpectrumPanel 的 zoom/pan 手势体系**（63/83 处引用）：对照本仓瀑布缩放交互，
   缺「双指平移」——安卓端候选增强。

## 四、SDR 与策略转向（用户 2026-12-25 口径：不限业余波段，小功率豁免，后续买 SDR）

1. **rtl_tcp 路线（勘察已给结论）**：`rtl_tcp` 协议是公开标准，**独立实现无 GPL 传染**
   （rtl_tcp_andro 实现本身 GPL-2.0，只参考设计）。落点：给 `iq/source` 加一种
   `rtl_tcp://host:port` 源——scanner/信号工作台/未来 SDR 分析全部直接受益。
   手机侧还能用 rtl_tcp_andro 当免费 I/Q 源（OTG + RTL dongle）。
2. **频段策略化**：本仓 TX 门禁与频段白名单目前按业余段硬编码（IC-705 口径）。
   策略转向后应把「允许发射段/功率上限」做成**可配置 band-plan profile**
   （默认仍是业余段，豁免场景换 profile），而不是散在代码里。改动点：
   `core` 的 gating + `apps/desktop` 各对话框的「非业余段拒发」文案。
3. **rtlamr2mqtt 的总线 topic 三分法**（state/attributes/availability + 自引用发现载荷）：
   bus 对外遥测语义可对齐这套命名，方便以后接 MQTT/Home Assistant。

## 五、建议动手顺序

1. WaterfallWidget 帧历史重绘 + 30fps 节流（小、直接、安卓收益大）
2. scanner 占用判定升级（STRIPE 式子带阈值 + 时域累积）
3. `iq/source` 加 rtl_tcp 客户端（等 SDR 硬件到位即可用）
4. 频段门禁 profile 化（配合策略转向）
5. MODEM73 接入调研（先核许可）
