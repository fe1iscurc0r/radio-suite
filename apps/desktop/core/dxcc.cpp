// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · core/dxcc.cpp
#include "core/dxcc.h"

#include <QRegularExpression>

#include <unordered_map>
#include <vector>

namespace radio::core {
namespace {

// 340 个现行实体，来自 tools/gen_dxcc_table.py（ARRL DXCC 2026-01 edition，
// 经 k0swe/dxcc-json 提供 prefixRegex）。仅含 deleted==false。
struct DxccRow {
  int code;
  const char* name;
  const char* prefixRegex;
};
#include "core/dxcc_table.inc"

// 编译期无法跑正则，故运行时把每条 prefixRegex 编好缓存（函数级 static，
// 首次调用构造，之后只读；单线程 GUI 场景无竞态）。
const std::vector<QRegularExpression>& compiled() {
  static const std::vector<QRegularExpression> kCompiled = [] {
    std::vector<QRegularExpression> v;
    v.reserve(kDxccCurrentCount);
    for (int i = 0; i < kDxccCurrentCount; ++i)
      v.emplace_back(QString::fromLatin1(kDxccCurrent[i].prefixRegex));
    return v;
  }();
  return kCompiled;
}

}  // namespace

DxccResult dxccForCall(const QString& callRaw) {
  DxccResult res;
  const QString call = callRaw.trimmed().toUpper();
  if (call.isEmpty()) return res;

  const auto& regs = compiled();
  for (int i = 0; i < kDxccCurrentCount; ++i) {
    const QRegularExpression& re = regs[static_cast<size_t>(i)];
    if (re.pattern().isEmpty()) continue;  // 极少数无 regex 的行跳过
    if (re.match(call).hasMatch()) {
      res.candidates.append(
          {kDxccCurrent[i].code, QString::fromUtf8(kDxccCurrent[i].name)});
    }
  }
  res.definite = res.candidates.size() == 1;
  return res;
}

}  // namespace radio::core
