// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · tests/test_iq.cpp — WO-276 P2：IQ 格式 / 文件源 / rtl_tcp
//
// 验收对照 WO-276 §P2：③ 回放幂等（连跑 3 次逐 bin 一致）在
// "iq file: replay is deterministic across three passes" 里落成用例；
// ① 与 OnAir 截图同参对照、② 真电视棒 30 分钟无丢块 = 未验（无硬件），
// 见 PR 正文与 docs/WO-276-onair-port.md 的验收标注。
#include <catch2/catch_test_macros.hpp>

#include <QTcpServer>
#include <QTcpSocket>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QHostAddress>
#include <QTimer>
#include <QThread>

#include <array>
#include <atomic>
#include <cmath>
#include <complex>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

#include "iq/iq_file_source.h"
#include "iq/rtl_tcp_proto.h"
#include "dsp/fft.h"
#include "dsp/iq_format.h"
#include "dsp/iq_wav.h"
#include "iq/rtl_tcp_source.h"
#include "qt_test_app.h"

using radio::dsp::IqFormat;
using radio::dsp::IqFormatSpec;

namespace {

constexpr double kPi = 3.14159265358979323846;

std::vector<float> spectrumOf(const std::vector<std::complex<float>>& iq) {
  radio::dsp::SpectrumAnalyzer sa(2048, 2'048'000.0);
  std::vector<float> acc(2048);
  const size_t frames = iq.size() / 2048;
  REQUIRE(frames >= 1);
  for (size_t f = 0; f < frames; ++f) {
    std::vector<float> re(2048);
    for (size_t i = 0; i < 2048; ++i) re[i] = iq[f * 2048 + i].real();
    sa.process(re.data(), re.size());
    const auto& p = sa.powerDb();
    for (size_t i = 0; i < p.size(); ++i) acc[i] += p[i];
  }
  for (auto& v : acc) v /= static_cast<float>(frames);
  return acc;
}

std::string tempPath(const char* name) {
  return std::string("radio-suite-test-") + name + ".cu8";
}

void writeFile(const std::string& path, const std::vector<uint8_t>& bytes) {
  std::FILE* f = std::fopen(path.c_str(), "wb");
  REQUIRE(f != nullptr);
  REQUIRE(std::fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size());
  std::fclose(f);
}

// 32768 个复样本：32 kHz 单音 + 8 kHz 单音，确定性（无 RNG）
std::vector<uint8_t> syntheticCu8() {
  std::vector<uint8_t> out;
  out.reserve(65536);
  for (int i = 0; i < 32768; ++i) {
    const double t = static_cast<double>(i) / 2'048'000.0;
    const float re = 0.5f * std::cos(2.0 * kPi * 32000.0 * t) +
                     0.2f * std::cos(2.0 * kPi * 8000.0 * t);
    const float im = 0.5f * std::sin(2.0 * kPi * 32000.0 * t);
    out.push_back(static_cast<uint8_t>(std::lround(re * 127.0f + 127.5f)));
    out.push_back(static_cast<uint8_t>(std::lround(im * 127.0f + 127.5f)));
  }
  return out;
}

}  // namespace

TEST_CASE("iq format: all five sample formats normalize to cf32", "[iq][format]") {
  using radio::dsp::iqConvertToCf32;

  SECTION("cu8: 127.5 is zero, full scale maps to ±0.9961") {
    const uint8_t src[4] = {0, 255, 127, 128};
    std::vector<std::complex<float>> out;
    iqConvertToCf32(IqFormatSpec{IqFormat::Cu8, false}, src, 2, out);
    REQUIRE(out.size() == 2);
    CHECK(out[0].real() == -127.5f / 128.0f);
    CHECK(out[0].imag() == 127.5f / 128.0f);
    CHECK(std::abs(out[1].real() + 0.5f / 128.0f) < 1e-6f);
    CHECK(std::abs(out[1].imag() - 0.5f / 128.0f) < 1e-6f);
  }

  SECTION("cs8: signed bytes over 128") {
    const uint8_t src[2] = {0x40, 0xC0};  // +64, -64
    std::vector<std::complex<float>> out;
    iqConvertToCf32(IqFormatSpec{IqFormat::Cs8, false}, src, 1, out);
    CHECK(out[0].real() == 0.5f);
    CHECK(out[0].imag() == -0.5f);
  }

  SECTION("ci16 little/big endian are distinct byte orders") {
    const uint8_t le[4] = {0x00, 0x40, 0x00, 0x80};  // +16384, -32768
    const uint8_t be[4] = {0x40, 0x00, 0x80, 0x00};
    std::vector<std::complex<float>> a;
    std::vector<std::complex<float>> b;
    iqConvertToCf32(IqFormatSpec{IqFormat::Ci16, false}, le, 1, a);
    iqConvertToCf32(IqFormatSpec{IqFormat::Ci16, true}, be, 1, b);
    REQUIRE(a.size() == 1);
    REQUIRE(b.size() == 1);
    CHECK(a[0].real() == 0.5f);
    CHECK(a[0].imag() == -1.0f);
    CHECK(a[0] == b[0]);
  }

  SECTION("cu16: 32768 is zero") {
    const uint8_t src[4] = {0xFF, 0xFF, 0x00, 0x80};  // 65535, 32768
    std::vector<std::complex<float>> out;
    iqConvertToCf32(IqFormatSpec{IqFormat::Cu16, false}, src, 1, out);
    CHECK(std::abs(out[0].real() - (65535.0f - 32768.0f) / 32768.0f) < 1e-6f);
    CHECK(out[0].imag() == 0.0f);
  }

  SECTION("cf32 little endian passes through unchanged") {
    float f[2] = {0.25f, -0.75f};
    uint8_t src[8];
    std::memcpy(src, f, sizeof src);
    std::vector<std::complex<float>> out;
    iqConvertToCf32(IqFormatSpec{IqFormat::Cf32, false}, src, 1, out);
    CHECK(out[0].real() == 0.25f);
    CHECK(out[0].imag() == -0.75f);
  }
}

TEST_CASE("iq format: SigMF datatype strings map onto the same formats", "[iq][format]") {
  CHECK(radio::dsp::iqFormatFromString("cu8") ==
        IqFormatSpec{IqFormat::Cu8, false});
  CHECK(radio::dsp::iqFormatFromString("ci16_le") ==
        IqFormatSpec{IqFormat::Ci16, false});
  CHECK(radio::dsp::iqFormatFromString("ci16_be") ==
        IqFormatSpec{IqFormat::Ci16, true});
  CHECK(radio::dsp::iqFormatFromString("cf32_le") ==
        IqFormatSpec{IqFormat::Cf32, false});
  CHECK(radio::dsp::iqFormatFromString("cu16_be") ==
        IqFormatSpec{IqFormat::Cu16, true});
  CHECK_FALSE(radio::dsp::iqFormatFromString("ri16_le").has_value());
  CHECK_FALSE(radio::dsp::iqFormatFromString("").has_value());
  CHECK(radio::dsp::iqBytesPerComplex(IqFormatSpec{IqFormat::Cu8, false}) == 2);
  CHECK(radio::dsp::iqBytesPerComplex(IqFormatSpec{IqFormat::Ci16, false}) == 4);
  CHECK(radio::dsp::iqBytesPerComplex(IqFormatSpec{IqFormat::Cf32, true}) == 8);
}

TEST_CASE("iq wav: stereo PCM16/float32 parse, mono rejected", "[iq][wav]") {
  const auto make_wav = [](uint16_t fmt, uint16_t channels, uint16_t bits,
                           uint32_t rate, const std::vector<uint8_t>& data) {
    std::vector<uint8_t> w;
    const uint32_t data_len = static_cast<uint32_t>(data.size());
    const uint32_t riff_len = 4 + 8 + 16 + 8 + data_len;
    const auto put32 = [&](uint32_t v) {
      w.push_back(v & 0xFF);
      w.push_back((v >> 8) & 0xFF);
      w.push_back((v >> 16) & 0xFF);
      w.push_back((v >> 24) & 0xFF);
    };
    const auto put16 = [&](uint16_t v) {
      w.push_back(v & 0xFF);
      w.push_back((v >> 8) & 0xFF);
    };
    w.insert(w.end(), {'R', 'I', 'F', 'F'});
    put32(riff_len);
    w.insert(w.end(), {'W', 'A', 'V', 'E'});
    w.insert(w.end(), {'f', 'm', 't', ' '});
    put32(16);
    put16(fmt);
    put16(channels);
    put32(rate);
    put32(rate * channels * bits / 8);
    put16(channels * bits / 8);
    put16(bits);
    w.insert(w.end(), {'d', 'a', 't', 'a'});
    put32(data_len);
    w.insert(w.end(), data.begin(), data.end());
    return w;
  };

  SECTION("PCM16 stereo -> ci16_le with header rate") {
    const std::vector<uint8_t> data = {0x00, 0x40, 0x00, 0x80, 0x00, 0x00, 0x00, 0x00};
    const auto wav = make_wav(1, 2, 16, 48000, data);
    const auto info = radio::dsp::iqParseWav(wav.data(), wav.size());
    REQUIRE(info.has_value());
    CHECK(info->spec == IqFormatSpec{IqFormat::Ci16, false});
    CHECK(info->data_bytes == 8);
    CHECK(info->sample_rate == 48000);
    CHECK(wav.size() - info->data_offset == 8);
  }

  SECTION("float32 stereo -> cf32; mono rejected") {
    std::vector<uint8_t> f32(16, 0);
    const auto ok = make_wav(3, 2, 32, 96000, f32);
    const auto info = radio::dsp::iqParseWav(ok.data(), ok.size());
    REQUIRE(info.has_value());
    CHECK(info->spec == IqFormatSpec{IqFormat::Cf32, false});
    CHECK(info->sample_rate == 96000);

    const auto mono = make_wav(1, 1, 16, 48000, {0, 0});
    CHECK_FALSE(radio::dsp::iqParseWav(mono.data(), mono.size()).has_value());
  }

  SECTION("garbage / truncated header rejected") {
    const std::vector<uint8_t> junk = {'R', 'I', 'F', 'F', 0, 0};
    CHECK_FALSE(radio::dsp::iqParseWav(junk.data(), junk.size()).has_value());
  }
}

TEST_CASE("rtl_tcp proto: commands are 5 bytes big-endian, dongle info parsed",
          "[iq][rtl_tcp]") {
  using namespace radio::iq::rtltcp;
  const auto freq = command(kSetFrequency, 14'270'000u);
  CHECK(freq == std::array<uint8_t, 5>{0x01, 0x00, 0xD9, 0xBE, 0x30});
  const auto rate = command(kSetSampleRate, 2'048'000u);
  CHECK(rate == std::array<uint8_t, 5>{0x02, 0x00, 0x1F, 0x40, 0x00});

  std::array<uint8_t, 12> info{};
  std::memcpy(info.data(), "RTL0", 4);
  info[7] = 0x05;   // tuner_type E4000
  info[11] = 0x1D;  // 29 个增益步
  const auto parsed = parseDongleInfo(info);
  CHECK(parsed.ok);
  CHECK(parsed.tuner_type == 5);
  CHECK(parsed.tuner_gain_count == 29);

  info[0] = 'X';
  CHECK_FALSE(parseDongleInfo(info).ok);
}

TEST_CASE("iq file: replay is deterministic across three passes", "[iq][file]") {
  const std::string path = tempPath("posix");
  writeFile(path, syntheticCu8());

  radio::iq::IqFileSource src(path);
  src.setSampleRate(2'048'000.0);
  std::string err;
  REQUIRE(src.open(&err));
  CHECK(src.totalComplexSamples() == 32768);
  CHECK(src.format() == IqFormatSpec{IqFormat::Cu8, false});

  std::vector<float> first;
  uint64_t blocks = 0;
  for (int pass = 0; pass < 3; ++pass) {
    REQUIRE(src.rewind());
    std::vector<std::complex<float>> all;
    radio::iq::IqBlock blk;
    while (src.readBlock(blk)) {
      ++blocks;
      all.insert(all.end(), blk.samples.begin(), blk.samples.end());
    }
    REQUIRE(all.size() == 32768);
    const auto spec = spectrumOf(all);
    if (pass == 0) {
      first = spec;
    } else {
      // 逐 bin 完全一致（同一文件、同一块长 → 逐字节确定）
      CHECK(spec == first);
    }
  }
  CHECK(blocks == 3 * 2);  // 32768 / 16384 = 2 块/次
  std::remove(path.c_str());
}

TEST_CASE("iq file: missing file and empty SigMF dataset fail with reasons",
          "[iq][file]") {
  radio::iq::IqFileSource missing("definitely-missing-input.cu8");
  std::string err;
  CHECK_FALSE(missing.open(&err));
  CHECK_FALSE(err.empty());

  const std::string data_path = tempPath("sigmf") + ".sigmf-data";
  writeFile(data_path, std::vector<uint8_t>(64, 127));
  radio::iq::IqFileSource sigmf(data_path);
  err.clear();
  CHECK_FALSE(sigmf.open(&err));  // 缺 .sigmf-meta
  CHECK(err.find("sigmf-meta") != std::string::npos);
  std::remove(data_path.c_str());
}


TEST_CASE("rtl_tcp source: handshake + samples against a fake server",
          "[iq][rtl_tcp]") {
  qtTestApp();

  // 全单线程：服务端与 RtlTcpSource 同在主线程，用 processEvents 泵。
  // （跨线程 socket 在 std::thread 里没有 QEventDispatcher，实测 notifier
  // 失效：accept 不触发 / 写缓冲不落地。异步 open 让单线程泵成为可能。）
  QTcpServer server;
  REQUIRE(server.listen(QHostAddress::LocalHost, 0));

  radio::iq::RtlTcpSource src;
  src.setEndpoint(QStringLiteral("127.0.0.1"), server.serverPort());
  src.setTuning(14'270'000, 2'048'000);
  bool opened = false;
  QString link_err;
  QObject::connect(&src, &radio::iq::RtlTcpSource::opened, [&] { opened = true; });
  QObject::connect(&src, &radio::iq::RtlTcpSource::linkError,
                   [&](const QString& why) { link_err = why; });

  const auto pumpUntil = [](auto pred, int ms) {
    QElapsedTimer t;
    t.start();
    bool ok = false;
    while (t.elapsed() < ms) {
      if (pred()) {
        ok = true;
        break;
      }
      QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
      QThread::msleep(2);
    }
    return ok;
  };

  std::string open_err;
  REQUIRE(src.open(&open_err));
  REQUIRE(pumpUntil([&] { return server.hasPendingConnections(); }, 3000));
  QTcpSocket* c = server.nextPendingConnection();
  REQUIRE(c != nullptr);

  std::array<uint8_t, 12> info{};
  std::memcpy(info.data(), "RTL0", 4);
  info[7] = 0x05;   // tuner_type = E4000
  info[11] = 0x1D;  // 29 个增益步
  c->write(reinterpret_cast<const char*>(info.data()), 12);

  REQUIRE(pumpUntil([&] { return opened || !link_err.isEmpty(); }, 3000));
  INFO("link error: " << link_err.toStdString());
  REQUIRE(link_err.isEmpty());
  CHECK(src.isOpen());
  CHECK(src.tunerType() == 5);
  CHECK(src.tunerGainCount() == 29);
  CHECK(src.sampleRate() == 2'048'000.0);
  CHECK(src.centerFrequency() == 14'270'000u);

  // 下发顺序：0x01 频率、0x02 采样率、0x03 自动增益（各 5 字节，参数大端）
  REQUIRE(pumpUntil([&] { return c->bytesAvailable() >= 15; }, 3000));
  std::array<uint8_t, 15> cmds{};
  REQUIRE(c->read(reinterpret_cast<char*>(cmds.data()), 15) == 15);
  CHECK(cmds[0] == 0x01);
  CHECK(cmds[1] == 0x00);
  CHECK(cmds[2] == 0xD9);
  CHECK(cmds[3] == 0xBE);
  CHECK(cmds[4] == 0x30);
  CHECK(cmds[5] == 0x02);
  CHECK(cmds[6] == 0x00);
  CHECK(cmds[7] == 0x1F);
  CHECK(cmds[8] == 0x40);
  CHECK(cmds[9] == 0x00);
  CHECK(cmds[10] == 0x03);
  CHECK((cmds[11] == 0x00 && cmds[14] == 0x00));

  const uint8_t block[8] = {0, 255, 127, 128, 64, 192, 255, 0};
  c->write(reinterpret_cast<const char*>(block), 8);
  c->flush();
  radio::iq::IqBlock blk;
  const bool got = pumpUntil([&] { return src.readBlock(blk); }, 3000);
  INFO("bytesReceived=" << src.bytesReceived() << " serverPending=" << c->bytesToWrite()
        << " serverState=" << static_cast<int>(c->state()));
  REQUIRE(got);
  REQUIRE(blk.samples.size() == 4);
  CHECK(blk.samples[0] == std::complex<float>(-127.5f / 128.0f, 127.5f / 128.0f));
  CHECK(std::abs(blk.samples[2].real() - (-63.5f / 128.0f)) < 1e-6f);
  CHECK(src.bytesReceived() == 8);

  src.close();
  CHECK_FALSE(src.isOpen());
  delete c;
}
