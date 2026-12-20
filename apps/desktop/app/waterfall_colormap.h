// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · app/waterfall_colormap.h — 瀑布色标（纯函数，唯一口径）
//
// 色标表移植自 OnAir（app/gfx/colormap.h, GPL-3.0-or-later,
// © 2026 Kristijonas Adomaitis and OnAir contributors），按 GPLv3 §13 并入本仓
// AGPL-3.0-or-later；§7(b) 署名见 NOTICE.md「OnAir」行。渲染侧（GLSL LUT 纹理）
// 与色标条（QPainter）都只能调用这里的同一份实现，不许再写第二套式子——
// 2026-11-16 的轴刻度漂移就是这么来的（手写版与带单测版各跑各的）。
//
// 纯头文件 inline（同 spectrum_axis.h 的理由）：测试目标不该为了测一把色表
// 去链接整个 GUI 应用。
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace radio::app {

enum class WaterfallMap : int {
  Classic = 0,   // 深蓝→青→近白（OnAir 默认观感）
  Turbo,
  Viridis,
  Inferno,
  Grey,
  SdrSmooth,     // SDR++ 平滑观感
  NavyHeat,      // SDR++ Classic（15 档）
  Amber,
  Paper,         // 白底纸质（昼间）
  Count,
};

struct WaterfallRgb {
  float r = 0.0f;  // 0..1
  float g = 0.0f;
  float b = 0.0f;
};

inline const char* waterfallMapName(WaterfallMap m) {
  switch (m) {
    case WaterfallMap::Classic: return "classic";
    case WaterfallMap::Turbo: return "turbo";
    case WaterfallMap::Viridis: return "viridis";
    case WaterfallMap::Inferno: return "inferno";
    case WaterfallMap::Grey: return "grey";
    case WaterfallMap::SdrSmooth: return "sdrpp";
    case WaterfallMap::NavyHeat: return "navy";
    case WaterfallMap::Amber: return "amber";
    case WaterfallMap::Paper: return "paper";
    default: return "classic";
  }
}

// 名字 → 枚举（设置键 ui/waterfall_map 用）；未知名字返回 Classic
inline WaterfallMap waterfallMapFromName(const char* name) {
  if (name != nullptr) {
    for (int i = 0; i < static_cast<int>(WaterfallMap::Count); ++i) {
      const auto m = static_cast<WaterfallMap>(i);
      if (std::strcmp(name, waterfallMapName(m)) == 0) return m;
    }
  }
  return WaterfallMap::Classic;
}

namespace colormap_detail {

struct Stop {
  float r, g, b;  // 0..255 口径（与 OnAir 表一致，最后再归一）
};

// 逐 stop 线性混合（OnAir cmap::stopsColor 同口径）
inline WaterfallRgb stopsColor(const Stop* s, int n, float v) {
  v = std::clamp(v, 0.0f, 1.0f);
  const float f = v * static_cast<float>(n - 1);
  const int i = std::min(n - 2, static_cast<int>(f));
  const float t = f - static_cast<float>(i);
  const auto ch = [&](float a, float b) { return (a + (b - a) * t) / 255.0f; };
  return {ch(s[i].r, s[i + 1].r), ch(s[i].g, s[i + 1].g), ch(s[i].b, s[i + 1].b)};
}

// OnAir 的 9 张表（其余 map 见上游；本仓只开放这 9 张）
inline constexpr Stop kClassic[5] = {{6, 10, 20}, {16, 38, 70}, {30, 100, 140}, {110, 190, 205}, {240, 250, 250}};
inline constexpr Stop kGrey[5] = {{0, 0, 0}, {34, 34, 33}, {96, 95, 92}, {170, 168, 162}, {244, 242, 236}};
inline constexpr Stop kViridis[9] = {{68, 1, 84}, {71, 44, 122}, {59, 81, 139}, {44, 113, 142}, {33, 144, 141}, {39, 173, 129}, {92, 200, 99}, {170, 220, 50}, {253, 231, 37}};
inline constexpr Stop kInferno[9] = {{0, 0, 4}, {31, 12, 72}, {85, 15, 109}, {136, 34, 106}, {186, 54, 85}, {227, 89, 51}, {249, 140, 10}, {249, 201, 50}, {252, 255, 164}};
inline constexpr Stop kSdrSmooth[9] = {{0, 0, 0}, {0, 4, 40}, {0, 12, 110}, {0, 60, 200}, {0, 200, 250}, {255, 245, 40}, {255, 150, 0}, {255, 70, 10}, {255, 255, 255}};
inline constexpr Stop kNavyHeat[15] = {{0, 0, 32}, {0, 0, 48}, {0, 0, 80}, {0, 0, 145}, {30, 144, 255}, {255, 255, 255}, {255, 255, 0}, {254, 109, 22},
                                       {254, 109, 22}, {255, 0, 0}, {255, 0, 0}, {198, 0, 0}, {159, 0, 0}, {117, 0, 0}, {74, 0, 0}};
inline constexpr Stop kAmber[6] = {{0, 0, 0}, {34, 18, 0}, {110, 60, 0}, {214, 130, 0}, {255, 190, 40}, {255, 245, 200}};
inline constexpr Stop kPaper[7] = {{246, 248, 252}, {214, 228, 246}, {150, 190, 235}, {70, 130, 215}, {30, 80, 170}, {20, 40, 110}, {10, 14, 50}};

inline WaterfallRgb turboColor(float v) {
  // Google Turbo 多项式；噪声底用 smoothstep 压到黑（与 OnAir 同口径）
  const float t = 0.12f + 0.84f * v;
  const auto poly = [t](float a0, float a1, float a2, float a3, float a4, float a5) {
    return std::clamp(a0 + t * (a1 + t * (a2 + t * (a3 + t * (a4 + t * a5)))), 0.0f, 1.0f);
  };
  const float r = poly(0.13572138f, 4.61539260f, -42.66032258f, 132.13108234f, -152.94239396f, 59.28637943f);
  const float g = poly(0.09140261f, 2.19418839f, 4.84296658f, -14.18503333f, 4.27729857f, 2.82956604f);
  const float b = poly(0.10667330f, 12.64194608f, -60.58204836f, 110.36276771f, -89.90310912f, 27.34824973f);
  const float f = std::min(1.0f, v / 0.22f);
  const float k = f * f * (3.0f - 2.0f * f);
  return {r * k, g * k, b * k};
}

}  // namespace colormap_detail

// v ∈ [0,1] → RGB；v 越界钳住。就是 OnAir cmap::color 的逐 stop 线性混合口径。
inline WaterfallRgb waterfallMapColor(WaterfallMap m, float v) {
  using namespace colormap_detail;
  v = std::clamp(v, 0.0f, 1.0f);
  switch (m) {
    case WaterfallMap::Turbo: return turboColor(v);
    case WaterfallMap::Viridis: return stopsColor(kViridis, 9, v);
    case WaterfallMap::Inferno: return stopsColor(kInferno, 9, v);
    case WaterfallMap::Grey: return stopsColor(kGrey, 5, v);
    case WaterfallMap::SdrSmooth: return stopsColor(kSdrSmooth, 9, v);
    case WaterfallMap::NavyHeat: return stopsColor(kNavyHeat, 15, v);
    case WaterfallMap::Amber: return stopsColor(kAmber, 6, v);
    case WaterfallMap::Paper: return stopsColor(kPaper, 7, v);
    case WaterfallMap::Classic:
    default: return stopsColor(kClassic, 5, v);
  }
}

// 256 级 LUT（RGBA8888，行优先 t=0..1）——GL 纹理与截图复用同一口径
inline void waterfallMapLut(WaterfallMap m, uint8_t* rgba_out, int levels = 256) {
  if (rgba_out == nullptr || levels <= 0) return;
  for (int i = 0; i < levels; ++i) {
    const float v = levels == 1 ? 0.0f : static_cast<float>(i) / static_cast<float>(levels - 1);
    const auto c = waterfallMapColor(m, v);
    const auto q = [](float x) {
      return static_cast<uint8_t>(std::clamp(std::lround(x * 255.0f), 0L, 255L));
    };
    rgba_out[i * 4 + 0] = q(c.r);
    rgba_out[i * 4 + 1] = q(c.g);
    rgba_out[i * 4 + 2] = q(c.b);
    rgba_out[i * 4 + 3] = 255;
  }
}

}  // namespace radio::app
