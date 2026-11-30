# WO-276 P1-c：瀑布色标（OnAir 表移植）

日期：2026-11-30。同一输入 dmr.cs8（2.4 MS/s @ 422.082 MHz），IQ 视图
（`--iq-file … --iq-rate 2400000 --iq-center 422082000`）。

## 做了什么

- `apps/desktop/app/waterfall_colormap.h`（header-only，纯函数）：
  移植 OnAir `app/gfx/colormap.h` 的 9 张 stop 表（Classic/Grey/Viridis/
  Inferno/SdrSmooth/NavyHeat/Amber/Paper）+ Turbo 多项式（含噪底 smoothstep 压黑）。
  GPLv3 §13 并入 AGPL；署名与登记见 `NOTICE.md`、`docs/licensing-onair.md`。
- GL 侧：片元着色器不再写彩虹式，改采样 256×1 RGBA **LUT 纹理**
  （`GL_TEXTURE1`，`waterfallMapLut()` 生成）；色标条（QPainter）调同一函数。
  旧 `spectrum_axis::waterfallColorAt` 删除——一条轴只留一份口径（#64 的教训）。
- 设置键 `ui/waterfall_map`：`classic|turbo|viridis|inferno|grey|sdrpp|navy|amber|paper`，
  默认 `classic`；桌面与安卓创建瀑布处都读它。

## 截图

- `radio-suite-classic.png`：默认 Classic（深蓝→青→近白），DMR 突发近白。
- `radio-suite-navy.png`：`ui/waterfall_map=navy`（SDR++ 15 档，蓝→白→黄→红），
  证明 LUT 重建路径生效。
- `onair-for-reference.png`：OnAir 4.7.0 同文件同参（来自
  `evidence/2026-11-30-iq-ui/` 的缩小版）。

## 判据

- 单测（`[ui][spectrum][colormap]`）：Classic 首/中/末 stop 精确值、Turbo 两端
  （v=0 黑、v=1 暗红、中段偏绿）、Navy 第 8 档复用橙、名字往返、LUT 首末项与
  alpha。全量 ctest **300/300**。
- 目测：Classic 与 OnAir 参考帧的色相/明度走向一致（噪声底深蓝、信号趋白）；
  差异留在 dB 窗与帧率上，与本批无关。

## 未验

- 手机端色标（键能读、未装真机帧）。
- Paper/Amber 等其余 7 张表的目测帧（数值断言已覆盖）。
