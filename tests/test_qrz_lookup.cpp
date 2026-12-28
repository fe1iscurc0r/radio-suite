// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>

#include "logbook/qrz_lookup.h"

using radio::logbook::parseQrzXml;
using radio::logbook::qrzSessionKey;

// QRZ XML API 真实响应形状（字段节选自官方 XML Interface Spec）。
static const char* kAuthResp =
    "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
    "<QRZDatabase xmlns=\"http://www.qrz.com/xml\">"
    "<Session><SessionHasError>No</SessionHasError>"
    "<SessionKey>SECRET-KEY-123</SessionKey>"
    "<Key>SECRET-KEY-123</Key><Count>42</Count></Session></QRZDatabase>";

static const char* kLookupResp =
    "<QRZDatabase xmlns=\"http://www.qrz.com/xml\">"
    "<Callsign><call>JA1ABC</call><dxcc>339</dxcc>"
    "<fname>Hiro</fname><qth>Tokyo</qth><state>Kanto</state>"
    "<country>Japan</country><grid>PM95LU</grid>"
    "<email>ja1abc@example.jp</email><class>Amateur</class>"
    "<image>https://www.qrz.com/DB/73/abc.jpg</image>"
    "<bio>73 de JA1ABC</bio></Callsign>"
    "<Session><Key>SECRET-KEY-123</Key></Session></QRZDatabase>";

TEST_CASE("qrzSessionKey: extracts Key, empty on error body", "[qrz]") {
  CHECK(qrzSessionKey(QByteArray(kAuthResp)) == "SECRET-KEY-123");
  CHECK(qrzSessionKey("<QRZDatabase><Error>Username not found</Error></QRZDatabase>")
            .isEmpty());
}

TEST_CASE("parseQrzXml: full lookup maps fields", "[qrz]") {
  const auto info = parseQrzXml(QByteArray(kLookupResp));
  REQUIRE(info.ok);
  CHECK(info.call == "JA1ABC");
  CHECK(info.name == "Hiro");
  CHECK(info.qth == "Tokyo");
  CHECK(info.grid == "PM95LU");
  CHECK(info.dxcc == "339");
  CHECK(info.image.contains("qrz.com"));
}

TEST_CASE("parseQrzXml: server Error surfaces", "[qrz]") {
  const auto info = parseQrzXml(
      "<QRZDatabase><Error>Session timed out</Error></QRZDatabase>");
  CHECK_FALSE(info.ok);
  CHECK(info.error.contains("Session timed out"));
}

TEST_CASE("parseQrzXml: not-found has no Callsign node", "[qrz]") {
  const auto info = parseQrzXml(
      "<QRZDatabase><Session><Key>k</Key></Session></QRZDatabase>");
  CHECK_FALSE(info.ok);  // 无 Callsign 且无 Error → 未命中
  CHECK(info.call.isEmpty());
}

TEST_CASE("parseQrzXml: malformed body flags error", "[qrz]") {
  const auto info = parseQrzXml("<QRZDatabase><Broken");
  CHECK_FALSE(info.ok);
}
