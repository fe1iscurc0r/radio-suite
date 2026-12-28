// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · cluster/band_map.cpp
#include "cluster/band_map.h"

#include "core/bands.h"

#include <QHash>
#include <algorithm>

namespace radio::cluster {

QString spotBand(const DxSpot& spot) {
  const auto band = radio::core::bandFor(
      static_cast<uint64_t>(spot.freq_khz * 1000.0 + 0.5));
  return band ? QString::fromLatin1(band->name) : QString();
}

QList<DxSpot> mergeSpots(const QList<QList<DxSpot>>& sources) {
  // 去重键 = 被点呼号 + 归一 kHz（取整）+ 点报者；同键保留更新的 received。
  QHash<QString, DxSpot> best;
  for (const QList<DxSpot>& src : sources) {
    for (const DxSpot& s : src) {
      // 去重键 = 被点呼号 + kHz 取整 + 点报者；同键保留更新的 received。
      const QString k = QStringLiteral("%1|%2|%3")
                            .arg(s.spotted)
                            .arg(static_cast<qint64>(s.freq_khz + 0.5))
                            .arg(s.spotter);
      auto it = best.find(k);
      if (it == best.end() || s.received_epoch_ms > it->received_epoch_ms)
        best.insert(k, s);
    }
  }
  QList<DxSpot> out = best.values();
  std::sort(out.begin(), out.end(), [](const DxSpot& a, const DxSpot& b) {
    return a.received_epoch_ms > b.received_epoch_ms;
  });
  return out;
}

QList<DxSpot> filterSpots(const QList<DxSpot>& spots, const QString& band,
                          qint64 now_epoch_ms, int max_age_s) {
  QList<DxSpot> out;
  for (const DxSpot& s : spots) {
    if (!band.isEmpty() && spotBand(s).compare(band, Qt::CaseInsensitive) != 0)
      continue;
    if (max_age_s >= 0 && s.received_epoch_ms > 0 && now_epoch_ms > 0 &&
        (now_epoch_ms - s.received_epoch_ms) / 1000 > max_age_s)
      continue;
    out.append(s);
  }
  return out;
}

}  // namespace radio::cluster
