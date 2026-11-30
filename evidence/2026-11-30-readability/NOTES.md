# 2026-11-30 · WO-276 P1-b：可读性层（对照 OnAir 基线补齐）

## 改了什么（全部自己实现，不涉 OnAir 代码）

| 件 | 行为 |
|---|---|
| dB 网格/标尺 | 谱线区带每 10 dB 一条横线 + 左缘标注（`dbTickValues` 纯函数，单测锁住对齐与边界） |
| RBW/每像素 | 顶右角 `RBW x.xx kHz/点 · y.yy kHz/px`；RBW 用**分析器真实 FFT 点数**（2048，由主窗 `setFftSize` 注入），FFT 尺寸未知时改口叫「列宽」，不冒充 RBW |
| 色标 colorbar | 瀑布右缘 64 级渐变 + 上下端的 ceil/floor 数值；配色用 `waterfallColorAt`，与片元着色器同式（单测锁端点） |
| 时间轴 | 瀑布左缘四个刻度（秒）；行间隔取 `pushRow` 到达间隔的 EMA，不猜帧率 |
| 频率刻度 | 改走 `setSampleRate`（默认 48 kHz，行为不变），不再写死常量 |
| 光标读数 | hover 竖准线 + `★ x.xx kHz · yy dB`（该列 dB 取谱线数据） |

## 判据

- `[ui][spectrum][axis]` 新增一例：dB 刻度对齐（-110…-20 十个）、非整步从 floor 之后起算、
  非法输入空表、色标端点与着色器同式。
- 全量 ctest **287/287**。
- 实窗截图：`readability-layer.png`（--mock 30 fps；RBW 显示 0.02 kHz/点 = 48000/2048）。

## 未验

- **光标读数没有截到 hover 帧**：Computer Use 没有不触发调谐的悬停手段（点一下会发 `freqPicked`），
  代码路径同在 `mouseMoveEvent`，但这一条的视觉证据留到用户随手一扫即可补；验收前按「未截图」记。
- 手机真机帧未截（设备不在线）。
