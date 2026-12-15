// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include <QJsonDocument>
#include <QJsonObject>

#include <cstring>
#include <string>

#include "apps/spike/scope_wire.h"
#include "scope_v2_fixture.g.h"

namespace {

// 手工拼一帧 v2，用于制造畸形帧（正常用例走上游编码器产出的 fixture）
struct V2Builder {
  uint8_t msg = radio::spike::kScopeV2MsgType;
  uint8_t source_kind = 0;  // 0 radio / 1 audio_fft / 2 iq_fft
  uint8_t flags = 0x02;     // bit1 = 带 pixels
  std::string id = "s1";
  uint16_t receiver = 0;
  uint16_t width = 0;
  uint32_t epoch = 0;
  uint32_t seq = 0;
  int64_t sent_at_ms = -1;
  double view0 = 0.0;
  double view1 = 0.0;
  double cov0 = 0.0;
  double cov1 = 0.0;
  std::string pixels;

  QByteArray bytes(bool with_pixels_field = true) const {
    QByteArray b;
    auto put = [&](uint64_t v, int n) {
      for (int i = 0; i < n; ++i) b.append(char((v >> (8 * i)) & 0xFF));
    };
    auto putd = [&](double v) {
      uint64_t bits = 0;
      std::memcpy(&bits, &v, sizeof(bits));
      put(bits, 8);
    };
    b.append(char(msg));
    b.append(char(source_kind));
    b.append(char(flags));
    b.append(char(id.size()));
    put(receiver, 2);
    put(width, 2);
    put(epoch, 4);
    put(seq, 4);
    put(uint64_t(sent_at_ms), 8);
    putd(view0);
    putd(view1);
    putd(cov0);
    putd(cov1);
    b.append(id.data(), int(id.size()));
    if (with_pixels_field) b.append(pixels.data(), int(pixels.size()));
    return b;
  }
};

QByteArray fromFixture(const unsigned char* raw, int len) {
  return QByteArray(reinterpret_cast<const char*>(raw), len);
}

}  // namespace

TEST_CASE("engine: scope v2 decode of upstream-encoded fixtures", "[engine]") {
  using namespace radio::spike;
  static_assert(fixture::kScopeV2HeaderSize == kScopeV2HeaderSize,
                "本仓头长常量与上游 fixture 生成器不一致");

  SECTION("radio / receiver 0 / 带像素 / seq 超过 16 位") {
    ScopeWireFrame f;
    REQUIRE(decodeScopeFrame(fromFixture(fixture::kRaw_kRadioMain, fixture::kLen_kRadioMain), &f));
    CHECK(f.source == "radio");
    CHECK(f.source_id == "ic7610-main");
    CHECK(f.receiver == 0);
    CHECK(f.width == 8);
    CHECK(f.has_pixels);
    CHECK(f.pixels == std::vector<uint8_t>({0, 32, 64, 96, 128, 160, 255, 16}));
    CHECK_FALSE(f.out_of_range);
    CHECK(f.epoch == 7);
    CHECK(f.seq == 70'000u);  // > 0xFFFF：v2 的 seq 是 u32，不会像 v1 那样回绕
    CHECK(f.sent_at_ms == 1'700'000'000'123);
    CHECK(f.view_start_hz == Catch::Approx(13'000'000.0));
    CHECK(f.view_end_hz == Catch::Approx(30'000'000.0));
    CHECK(f.coverage_start_hz == Catch::Approx(14'000'000.0));
    CHECK(f.coverage_end_hz == Catch::Approx(14'300'000.0));
  }

  SECTION("仅元数据：pixels 缺席 + out_of_range + sent_at_ms 为 None") {
    ScopeWireFrame f;
    REQUIRE(decodeScopeFrame(fromFixture(fixture::kRaw_kMetaOnly, fixture::kLen_kMetaOnly), &f));
    CHECK_FALSE(f.has_pixels);
    CHECK(f.pixels.empty());
    CHECK(f.width == 4);  // 声明了宽度但没跟像素，仍要读出
    CHECK(f.out_of_range);
    CHECK(f.sent_at_ms == -1);  // None 哨兵
    CHECK(f.seq == 1);
  }

  SECTION("audio_fft：receiver 缺席 + seq 取 u32 上界") {
    ScopeWireFrame f;
    REQUIRE(decodeScopeFrame(fromFixture(fixture::kRaw_kAudioFft, fixture::kLen_kAudioFft), &f));
    CHECK(f.source == "audio_fft");
    CHECK(f.source_id == "fft-1");
    CHECK(f.receiver == -1);  // 线上是 0xFFFF 哨兵
    CHECK(f.seq == 4'294'967'295u);
    CHECK(f.sent_at_ms == 0);  // 0 是合法值，不能被当成 None
    CHECK(f.pixels == std::vector<uint8_t>({1, 2, 3, 4, 5, 6}));
  }
}

TEST_CASE("engine: scope v2 rejects malformed frames", "[engine]") {
  using namespace radio::spike;
  ScopeWireFrame f;

  V2Builder ok;
  ok.width = 2;
  ok.pixels = std::string(2, char(0x7F));
  REQUIRE(decodeScopeFrame(ok.bytes(), &f));  // 前提：合法帧本身要能过

  CHECK_FALSE(decodeScopeFrame(QByteArray(55, 0), &f));  // 不足 56

  QByteArray old_frame(16, 0);
  old_frame[0] = char(0x01);
  CHECK_FALSE(decodeScopeFrame(old_frame, &f));

  {
    V2Builder b = ok;
    b.msg = 0x03;
    CHECK_FALSE(decodeScopeFrame(b.bytes(), &f));  // msg_type 非 0x02
  }
  {
    V2Builder b = ok;
    b.source_kind = 3;  // 越界源类型
    CHECK_FALSE(decodeScopeFrame(b.bytes(), &f));
  }
  {
    V2Builder b = ok;
    b.flags = 0x04 | 0x02;  // 保留位
    CHECK_FALSE(decodeScopeFrame(b.bytes(), &f));
  }
  {
    V2Builder b = ok;
    auto raw = b.bytes();
    raw.append(char(0x00));  // 尾部多一字节 → 总长不等
    CHECK_FALSE(decodeScopeFrame(raw, &f));
  }
  {
    V2Builder b = ok;
    b.flags = 0x02;  // 声明带像素
    auto raw = b.bytes(false);  // 却不给像素
    CHECK_FALSE(decodeScopeFrame(raw, &f));
  }
  {
    V2Builder b = ok;
    b.width = 8;  // 声明 8 像素
    b.pixels = std::string(2, char(0x01));  // 只给 2
    CHECK_FALSE(decodeScopeFrame(b.bytes(), &f));
  }
  {
    V2Builder b = ok;
    b.id = std::string(1, static_cast<char>(0xC3));  // 非 ASCII source_id
    CHECK_FALSE(decodeScopeFrame(b.bytes(), &f));
  }
  CHECK_FALSE(decodeScopeFrame(ok.bytes(), nullptr));
}

TEST_CASE("engine: command envelope encoding", "[engine]") {
  const auto encoded = radio::spike::makeCommandEnvelope(
      "t1", "set_freq", QByteArrayLiteral("{\"freq\":14100000,\"receiver\":0}"));
  const auto doc = QJsonDocument::fromJson(encoded);
  REQUIRE(doc.isObject());
  const auto root = doc.object();
  CHECK(root.value("type").toString() == "cmd");
  CHECK(root.value("id").toString() == "t1");
  CHECK(root.value("name").toString() == "set_freq");
  REQUIRE(root.value("params").isObject());
  CHECK(root.value("params").toObject().value("freq").toInteger() == 14'100'000);
  CHECK(root.value("params").toObject().value("receiver").toInt() == 0);
}
