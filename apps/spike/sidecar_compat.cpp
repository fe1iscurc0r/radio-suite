// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apps/spike/sidecar_compat.h"

namespace radio::spike {

namespace {

// 取版本号里的前三段数字；缺的段按 0 计。返回 false 表示一个数字都没读到。
bool parseParts(const QString& version, int* parts, int* found) {
  int idx = 0;
  int consumed = 0;
  int i = 0;
  const int n = version.size();
  while (i < n && idx < 3) {
    if (version[i].isDigit()) {
      int value = 0;
      while (i < n && version[i].isDigit()) {
        value = value * 10 + (version[i].digitValue());
        ++i;
      }
      parts[idx++] = value;
      consumed = idx;
    } else if (version[i] == QLatin1Char('.')) {
      ++i;
    } else {
      break;  // 到 "rc1"/"dev0" 之类的后缀为止
    }
  }
  *found = consumed;
  for (; idx < 3; ++idx) parts[idx] = 0;
  return consumed > 0;
}

}  // namespace

bool sidecarVersionSupported(const QString& version) {
  int parts[3] = {0, 0, 0};
  int found = 0;
  if (!parseParts(version, parts, &found)) return false;
  if (parts[0] != kSidecarBaselineMajor) return parts[0] > kSidecarBaselineMajor;
  if (parts[1] != kSidecarBaselineMinor) return parts[1] > kSidecarBaselineMinor;
  return parts[2] >= kSidecarBaselinePatch;
}

QString sidecarVersionWarning(const QString& version) {
  const QString baseline = QStringLiteral("%1.%2.%3")
                               .arg(kSidecarBaselineMajor)
                               .arg(kSidecarBaselineMinor)
                               .arg(kSidecarBaselinePatch);
  int parts[3] = {0, 0, 0};
  int found = 0;
  if (!parseParts(version, parts, &found)) {
    return QStringLiteral("sidecar 版本无法解析（%1）——本仓按 %2 核对过契约，先确认版本再信指标")
        .arg(version.isEmpty() ? QStringLiteral("未上报") : version, baseline);
  }
  if (sidecarVersionSupported(version)) return QString();
  return QStringLiteral("sidecar %1 低于已核对基线 %2——scope/ws 契约可能不成立")
      .arg(version, baseline);
}

}  // namespace radio::spike
