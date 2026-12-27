// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

using Catch::Approx;

#include "cluster/band_map.h"
#include "cluster/pota_client.h"

using namespace radio::cluster;

// ---- POTA 解析 ----
static const char* kPotaJson = R"JSON([
 {"spotId":1,"activator":"LB7DJ","frequency":"7047","mode":"CW","reference":"NO-2595",
  "name":"Mule Varde","spotTime":"2026-12-27T11:54:16","spotter":"MM0ZBH",
  "comments":"4 dB 16 WPM","source":"RBN","invalid":null},
 {"spotId":2,"activator":"K1XYZ","frequency":"14074.0","mode":"FT8","reference":"K-1234",
  "name":"Blue Ridge","spotTime":"2026-12-27T12:10:00","spotter":"N0CALL","source":"WEB"},
 {"spotId":3,"activator":"","frequency":"bad","reference":"X"}
])JSON";

TEST_CASE("parsePotaSpots maps fields and drops bad rows", "[bandmap][pota]") {
  const auto spots = parsePotaSpots(QByteArray(kPotaJson));
  REQUIRE(spots.size() == 2);  // 第三条 activator 空/freq 坏 → 丢弃
  // 最新在前：12:10 的 K1XYZ 排第一
  CHECK(spots.first().spotted == "K1XYZ");
  const DxSpot& lb = spots.at(spots.size() - 1);
  CHECK(lb.spotted == "LB7DJ");
  CHECK(lb.freq_khz == Approx(7047.0));
  CHECK(lb.mode == "CW");
  CHECK(lb.spotter == "MM0ZBH");
  CHECK(lb.hour == 11);
  CHECK(lb.minute == 54);
  CHECK(lb.comment.contains("NO-2595"));
  CHECK(lb.comment.contains("via RBN"));
  CHECK(lb.received_epoch_ms > 0);
}

TEST_CASE("parsePotaSpots rejects non-array body", "[bandmap][pota]") {
  CHECK(parsePotaSpots(R"({"error":"nope"})").isEmpty());
  CHECK(parsePotaSpots("not json").isEmpty());
}

// ---- 聚合/过滤 ----
static DxSpot mk(const QString& spotted, double khz, const QString& spotter,
                 qint64 recv) {
  DxSpot s;
  s.spotted = spotted;
  s.freq_khz = khz;
  s.spotter = spotter;
  s.received_epoch_ms = recv;
  return s;
}

TEST_CASE("spotBand uses core authority table", "[bandmap]") {
  CHECK(spotBand(mk("A", 14074.0, "B", 0)) == "20m");
  CHECK(spotBand(mk("A", 7047.0, "B", 0)) == "40m");
  CHECK(spotBand(mk("A", 145000.0, "B", 0)) == "2m");
  CHECK(spotBand(mk("A", 9999999.0, "B", 0)).isEmpty());  // 非火腿段
}

TEST_CASE("mergeSpots dedups across sources keeping newest, sorted desc",
          "[bandmap]") {
  QList<QList<DxSpot>> srcs = {
      {mk("JA1ABC", 14074.0, "SP1", 1000), mk("DL1XYZ", 21074.0, "SP2", 500)},
      {mk("JA1ABC", 14074.0, "SP1", 2000), mk("K1ABC", 7047.0, "SP3", 1500)},
  };
  const auto merged = mergeSpots(srcs);
  CHECK(merged.size() == 3);  // JA1ABC 去重
  CHECK(merged.first().spotted == "JA1ABC");  // received 最大在前
  CHECK(merged.first().received_epoch_ms == 2000);  // 保留更新的一条
}

TEST_CASE("filterSpots by band and age", "[bandmap]") {
  QList<DxSpot> spots = {
      mk("A", 14074.0, "S", 900'000),   // 20m, 距 now 100s
      mk("B", 21074.0, "S", 100'000),   // 15m, 很旧
  };
  const qint64 now = 1'000'000;
  CHECK(filterSpots(spots, "20m", now, -1).size() == 1);
  CHECK(filterSpots(spots, "", now, 300).size() == 1);  // 只留 age<=300s
  CHECK(filterSpots(spots, "", now, -1).size() == 2);   // 不过滤
}
