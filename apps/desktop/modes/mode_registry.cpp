// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · modes/mode_registry.cpp
#include "modes/mode_registry.h"

#include <algorithm>
#include <utility>

namespace radio::modes {

ModeRegistry& ModeRegistry::instance() {
  static ModeRegistry registry;
  return registry;
}

ModeRegistry::ModeRegistry() {
  using radio::core::civ::Mode;
  registerBuiltin({
      .id = "civ.lsb", .name = "LSB", .family = ModeFamily::Radio,
      .action = ModeAction::SetCivMode, .civ_mode = Mode::LSB,
      .bandwidth_hz = 2400.0, .sample_rate_hz = 48000.0,
      .test_signal = "ssb-1khz",
  });
  registerBuiltin({
      .id = "civ.usb", .name = "USB", .family = ModeFamily::Radio,
      .action = ModeAction::SetCivMode, .civ_mode = Mode::USB,
      .bandwidth_hz = 2400.0, .sample_rate_hz = 48000.0,
      .test_signal = "ssb-1khz",
  });
  registerBuiltin({
      .id = "civ.am", .name = "AM", .family = ModeFamily::Radio,
      .action = ModeAction::SetCivMode, .civ_mode = Mode::AM,
      .bandwidth_hz = 6000.0, .sample_rate_hz = 48000.0,
      .test_signal = "am-carrier",
  });
  registerBuiltin({
      .id = "civ.cw", .name = "CW", .family = ModeFamily::Radio,
      .action = ModeAction::SetCivMode, .civ_mode = Mode::CW,
      .bandwidth_hz = 500.0, .sample_rate_hz = 48000.0,
      .default_frequency_hz = 14'070'000, .test_signal = "cw-600hz",
  });
  registerBuiltin({
      .id = "civ.fm", .name = "FM", .family = ModeFamily::Radio,
      .action = ModeAction::SetCivMode, .civ_mode = Mode::FM,
      .bandwidth_hz = 12500.0, .sample_rate_hz = 48000.0,
      .test_signal = "fm-1khz",
  });
  registerBuiltin({
      .id = "civ.wfm", .name = "WFM", .family = ModeFamily::Radio,
      .action = ModeAction::SetCivMode, .civ_mode = Mode::WFM,
      .bandwidth_hz = 150000.0, .sample_rate_hz = 48000.0,
      .test_signal = "wfm-stereo",
  });
  registerBuiltin({
      .id = "workflow.ft8", .name = "FT8", .subtitle = "本机",
      .description = "FT8 本机解码：50003 下行音频直接解，不需要 WSJT-X",
      .family = ModeFamily::Digital, .action = ModeAction::OpenFt8,
      .bandwidth_hz = 50.0, .sample_rate_hz = 48000.0,
      .default_frequency_hz = 14'074'000, .test_signal = "ft8-15s",
      .color_rgb = 0x10516b,
  });
  registerBuiltin({
      .id = "workflow.aprs", .name = "APRS", .subtitle = "台流",
      .description = "APRS 工作台：地图/台站/消息/过滤器/RF+iGate",
      .family = ModeFamily::Digital, .action = ModeAction::OpenAprs,
      .bandwidth_hz = 12500.0, .sample_rate_hz = 48000.0,
      .default_frequency_hz = 144'800'000, .test_signal = "afsk-1200",
      .color_rgb = 0x00697c,
  });
  registerBuiltin({
      .id = "workflow.sstv", .name = "SSTV", .subtitle = "发送",
      .description = "慢扫描电视：图片→Robot36 音频（发送/接收解码）",
      .family = ModeFamily::Utility, .action = ModeAction::OpenSstv,
      .bandwidth_hz = 3000.0, .sample_rate_hz = 48000.0,
      .default_frequency_hz = 14'230'000, .test_signal = "sstv-m1",
      .color_rgb = 0x8e24aa,
  });
  registerBuiltin({
      .id = "workflow.dtmf", .name = "DTMF", .subtitle = "拨号",
      .description = "双音多频小键盘（ITU Q.23，生成 .wav）",
      .family = ModeFamily::Utility, .action = ModeAction::OpenDtmf,
      .bandwidth_hz = 6000.0, .sample_rate_hz = 48000.0,
      .test_signal = "dtmf-digits", .color_rgb = 0x00695c,
  });
  registerBuiltin({
      .id = "workflow.cw", .name = "CW", .subtitle = "键控",
      .description = "CW Keyer：0x17 文本发送 + 键速/侧音/半插入（原厂件）",
      .family = ModeFamily::Utility, .action = ModeAction::OpenCwKeyer,
      .bandwidth_hz = 500.0, .sample_rate_hz = 48000.0,
      .default_frequency_hz = 14'070'000, .test_signal = "cw-600hz",
      .color_rgb = 0x5d4037,
  });
}

void ModeRegistry::registerBuiltin(ModeSpec spec) {
  modes_.push_back(std::move(spec));
}

std::vector<ModeSpec> ModeRegistry::snapshot() const {
  std::lock_guard lock(mutex_);
  return modes_;
}

std::optional<ModeSpec> ModeRegistry::find(std::string_view id) const {
  std::lock_guard lock(mutex_);
  const auto it = std::find_if(modes_.begin(), modes_.end(),
                               [id](const ModeSpec& m) { return m.id == id; });
  if (it == modes_.end()) return std::nullopt;
  return *it;
}

bool ModeRegistry::registerMode(ModeSpec spec, std::string* error) {
  if (spec.id.empty() || spec.name.empty()) {
    if (error) *error = "mode id and name must not be empty";
    return false;
  }
  std::lock_guard lock(mutex_);
  const auto duplicate = std::any_of(modes_.begin(), modes_.end(),
                                     [&spec](const ModeSpec& m) { return m.id == spec.id; });
  if (duplicate) {
    if (error) *error = "duplicate mode id: " + spec.id;
    return false;
  }
  modes_.push_back(std::move(spec));
  return true;
}

bool ModeRegistry::unregisterMode(std::string_view id) {
  std::lock_guard lock(mutex_);
  const auto it = std::find_if(modes_.begin(), modes_.end(),
                               [id](const ModeSpec& m) { return m.id == id; });
  if (it == modes_.end()) return false;
  modes_.erase(it);
  return true;
}

}  // namespace radio::modes
