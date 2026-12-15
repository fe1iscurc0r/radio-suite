// SPDX-License-Identifier: AGPL-3.0-or-later
// W7.5 版本哨兵：纯函数，逐条钉语义（尤其"按数字比、不按字符串比"）
#include <catch2/catch_test_macros.hpp>

#include <QString>

#include "apps/spike/sidecar_compat.h"

namespace {
// 用 fromUtf8：断言里有中文文案，fromLatin1 会把它们打成 "?"（首轮就是这么红的）
QString v(const char* s) { return QString::fromUtf8(s); }
}  // namespace

TEST_CASE("sidecar version sentinel: accepts baseline and above", "[compat][sidecar]") {
  using namespace radio::spike;
  CHECK(sidecarVersionSupported(v("3.6.5")));
  CHECK(sidecarVersionSupported(v("3.6.6")));
  CHECK(sidecarVersionSupported(v("3.7.0")));
  CHECK(sidecarVersionSupported(v("4.0.0")));
  // 3.10 > 3.6：必须按数字比。写成字符串比较会误判成不兼容（回归点）
  CHECK(sidecarVersionSupported(v("3.10.0")));
  CHECK(sidecarVersionSupported(v("3.10")));
}

TEST_CASE("sidecar version sentinel: rejects below-baseline and parses suffixes", "[compat][sidecar]") {
  using namespace radio::spike;
  CHECK_FALSE(sidecarVersionSupported(v("3.6.4")));  // 已核对基线之前
  CHECK_FALSE(sidecarVersionSupported(v("3.5.9")));
  CHECK_FALSE(sidecarVersionSupported(v("2.9.9")));  // stable 通道 2.x
  CHECK_FALSE(sidecarVersionSupported(v("")));       // 没上报版本
  CHECK_FALSE(sidecarVersionSupported(v("unknown")));
  // 带后缀照常取前三段数字
  CHECK(sidecarVersionSupported(v("3.6.5.dev0")));
  CHECK_FALSE(sidecarVersionSupported(v("3.6.4rc1")));
}

TEST_CASE("sidecar version sentinel: warning text agrees with verdict", "[compat][sidecar]") {
  using namespace radio::spike;
  CHECK(sidecarVersionWarning(v("3.6.5")).isEmpty());
  CHECK_FALSE(sidecarVersionWarning(v("3.0.0b20")).isEmpty());
  // 解析不出版本也要给出话术，不能静默放过
  const QString w = sidecarVersionWarning(v(""));
  CHECK_FALSE(w.isEmpty());
  CHECK(w.contains(v("无法解析")));
}
