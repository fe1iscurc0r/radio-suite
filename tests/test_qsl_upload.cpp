// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>

#include "logbook/qsl_upload.h"

using namespace radio::logbook;

// ---- QRZ Logbook ----
TEST_CASE("parseQrzReply: single Result=Ok is success", "[qsl][qrz]") {
  auto r = parseQrzReply("Result=Recieved", 0);
  CHECK(r.ok);
}
TEST_CASE("parseQrzReply: Error= is failure with message", "[qsl][qrz]") {
  auto r = parseQrzReply("Error=Username login failed", 0);
  CHECK_FALSE(r.ok);
  CHECK(r.message.contains("login failed"));
}
TEST_CASE("parseQrzReply: batch counts accepted/rejected", "[qsl][qrz]") {
  const char* body =
      "Result=Recieved\n"
      "<log type=\"batchrecords\">"
      "<record><Status>Accepted</Status><Call>BG1A</Call></record>"
      "<record><Status>Accepted</Status><Call>BG1B</Call></record>"
      "<record><Status>Rejected</Status><ErrDesc>duplicate</ErrDesc></record>"
      "</log>";
  auto r = parseQrzReply(body, 0);
  CHECK(r.ok);
  CHECK(r.accepted == 2);
  CHECK(r.rejected == 1);
}
TEST_CASE("parseQrzReply: network error short-circuits", "[qsl][qrz]") {
  auto r = parseQrzReply("", 4);
  CHECK_FALSE(r.ok);
  CHECK(r.message.contains("network error"));
}

// ---- Club Log ----
TEST_CASE("parseClublogReply: accepted/rejected attrs", "[qsl][clublog]") {
  const char* body =
      "<?xml version=\"1.0\"?>"
      "<QRZLogItResponse><Status accepted=\"5\" rejected=\"0\"/>"
      "<Rejected_calls></Rejected_calls></QRZLogItResponse>";
  auto r = parseClublogReply(body, 0);
  CHECK(r.ok);
  CHECK(r.accepted == 5);
  CHECK(r.rejected == 0);
}
TEST_CASE("parseClublogReply: all duplicates still success roundtrip",
          "[qsl][clublog]") {
  auto r = parseClublogReply("<Status accepted=\"0\" rejected=\"3\"/>", 0);
  CHECK(r.ok);
  CHECK(r.rejected == 3);
}
TEST_CASE("parseClublogReply: auth failure text is not ok", "[qsl][clublog]") {
  auto r = parseClublogReply("<Status>Missing Callsign</Status>", 0);
  CHECK_FALSE(r.ok);
  CHECK(r.message.contains("Missing Callsign"));
}

// ---- eQSL ----
TEST_CASE("parseEqslReply: processed count is success", "[qsl][eqsl]") {
  auto r = parseEqslReply("Processed 4 ADIF records. 4 new records uploaded.", 0);
  CHECK(r.ok);
  CHECK(r.accepted == 4);
}
TEST_CASE("parseEqslReply: invalid credentials flagged", "[qsl][eqsl]") {
  auto r = parseEqslReply("Invalid eQSL.cc user name/password supplied.", 0);
  CHECK_FALSE(r.ok);
}
TEST_CASE("parseEqslReply: already-uploaded counts as rejected", "[qsl][eqsl]") {
  auto r = parseEqslReply("Processed 3 records. 2 already uploaded to eQSL.", 0);
  CHECK(r.ok);
  CHECK(r.rejected == 2);
}

// ---- dispatch ----
TEST_CASE("parseReply routes by service", "[qsl]") {
  CHECK(parseReply(QslService::Qrz, "Result=Ok", 0).ok);
  CHECK(parseReply(QslService::Eqsl, "Invalid user", 0).ok == false);
}
