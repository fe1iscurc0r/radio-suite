// SPDX-License-Identifier: AGPL-3.0-or-later
// Ported from OnAir (GPL-3.0-or-later), core/src/dsp/zoom_spectrum.cpp specwin
// namespace (upstream commit d751df2, 2026-12-16).
// Copyright (C) 2026 Kristijonas Adomaitis and OnAir contributors
// Ported into radio-suite (AGPL-3.0-or-later) per GPLv3 §13 — see
// docs/licensing-onair.md (WO-276 P1). Local changes: Hann handled through the
// same periodic cosine-sum path (upstream defers to its spectrum.cpp helper),
// header-only, namespaced radio::dsp::specwin.
#pragma once

#include <cmath>
#include <vector>

namespace radio::dsp::specwin {

// Display window family with unit-RMS scaling (sum of w^2 = n): a frame of
// white noise reads the same level whatever the window. Callers that keep a
// dBFS convention normalize by the coherent gain (sum w) instead — see
// IqSpectrumAnalyzer::setWindowType.
enum Type { Hann = 0, BlackmanHarris = 1, Nuttall = 2, FlatTop = 3, Rect = 4, NumTypes = 5 };

inline const char* name(int t) {
  switch (t) {
    case BlackmanHarris: return "Blackman-Harris";
    case Nuttall: return "Nuttall";
    case FlatTop: return "Flat top";
    case Rect: return "Rectangular";
    default: return "Hann";
  }
}

// n points of the window, scaled to unit rms (sum of w^2 = n). Periodic
// cosine sums (i / n) as the analysers' Hann.
inline void make(int t, float* w, int n) {
  if (n <= 0) return;
  static constexpr double kPi = 3.14159265358979323846;
  static const double kBh[4] = {0.35875, 0.48829, 0.14128, 0.01168};
  static const double kNut[4] = {0.3635819, 0.4891775, 0.1365995, 0.0106411};
  static const double kFt[5] = {0.21557895, 0.41663158, 0.277263158, 0.083578947, 0.006947368};
  static const double kHann[2] = {0.5, 0.5};
  const double* a = t == BlackmanHarris ? kBh : t == Nuttall ? kNut : t == Hann ? kHann : kFt;
  const int terms = t == FlatTop ? 5 : (t == Hann ? 2 : 4);
  double ss = 0;
  std::vector<double> v(static_cast<size_t>(n));
  for (int i = 0; i < n; i++) {
    double s = 0;
    if (t == Rect) {
      s = 1;
    } else {
      for (int k = 0; k < terms; k++) s += (k & 1 ? -a[k] : a[k]) * std::cos(2.0 * kPi * k * i / n);
    }
    v[static_cast<size_t>(i)] = s;
    ss += s * s;
  }
  const double g = ss > 0 ? std::sqrt(static_cast<double>(n) / ss) : 1.0;  // unit rms
  for (int i = 0; i < n; i++) w[i] = static_cast<float>(v[static_cast<size_t>(i)] * g);
}

// The equivalent noise bandwidth of the window in bins
// (Hann 1.5, Blackman-Harris 2.0, flat top 3.8, rectangular 1).
inline double enbwBins(int t) {
  switch (t) {
    case BlackmanHarris: return 2.0044;
    case Nuttall: return 1.9761;
    case FlatTop: return 3.7702;
    case Rect: return 1.0;
    default: return 1.5;
  }
}

}  // namespace radio::dsp::specwin
