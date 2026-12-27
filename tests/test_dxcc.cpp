// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>

#include "core/dxcc.h"

using radio::core::dxccForCall;

TEST_CASE("dxcc: unambiguous single-entity callsigns", "[dxcc]") {
  auto r = dxccForCall("JA1ABC");
  REQUIRE(r.definite);
  CHECK(r.best().code == 339);  // Japan

  CHECK(dxccForCall("BG5T01").best().code == 318);   // China
  CHECK(dxccForCall("G4XYZ").best().code == 223);    // England
  CHECK(dxccForCall("VE3ABC").best().code == 1);     // Canada
  CHECK(dxccForCall("ZL1ABC").best().code == 170);   // New Zealand
  CHECK(dxccForCall("VK2XYZ").best().code == 150);   // Australia
}

TEST_CASE("dxcc: case-insensitive and whitespace tolerant", "[dxcc]") {
  CHECK(dxccForCall("  ja1abc ").best().code == 339);
  CHECK(dxccForCall("Ja1AbC").best().code == 339);
}

TEST_CASE("dxcc: portable host prefix governs (F/VE3 = France)", "[dxcc]") {
  // 呼叫含 '/'：DXCC 按被叫所在实体=左侧 host 前缀；F/ 命中 France(227)，
  // Canada 的 V[A-GOY] 正则因首字符是 F 而不命中，天然得到 host 判定。
  auto r = dxccForCall("F/VE3ABC");
  REQUIRE(r.candidates.size() >= 1);
  CHECK(r.best().code == 227);  // France
}

TEST_CASE("dxcc: shared allocations are ambiguous, never a false single",
          "[dxcc]") {
  // 3D2 = 斐济 + 罗图马（+ 已删的 Conway Reef 不在现行表）；不得武断报一个。
  auto r = dxccForCall("3D2R");
  CHECK_FALSE(r.definite);
  CHECK(r.candidates.size() >= 2);
}

TEST_CASE("dxcc: unknown / empty yields no candidates", "[dxcc]") {
  CHECK(dxccForCall("").candidates.isEmpty());
  CHECK(dxccForCall("1234").candidates.isEmpty());
  CHECK(dxccForCall("QQ9ZZZ").candidates.isEmpty());  // 未分配前缀
}

TEST_CASE("dxcc: US and Russia resolve", "[dxcc]") {
  CHECK(dxccForCall("K1ABC").best().code == 291);      // USA
  CHECK(dxccForCall("W2DEF").best().code == 291);
  CHECK(dxccForCall("UA1ABC").best().code == 54);      // European Russia
  CHECK(dxccForCall("UA9ABC").best().code == 15);      // Asiatic Russia
  // RA 系：源表 R[A-Z] 两条都命中（号段不分欧亚），真·多义 → 不许武断。
  auto rr = dxccForCall("RA9ABC");
  CHECK_FALSE(rr.definite);
  CHECK(rr.candidates.size() >= 2);
}
