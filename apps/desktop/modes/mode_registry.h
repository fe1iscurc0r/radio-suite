// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · modes/mode_registry.h — 表驱动模式注册表（WO-276 P3）
//
// 结构参考 OnAir 的 ModeTuning/registry 思路（一行一种模式：名称/族/带宽/
// 解调入口/测试信号），实现为本仓原创；不复制上游代码。UI 与面板入口只认 id，
// 新增模式不需要在 MainWindow 里再加一个按钮或一条 if。
#pragma once

#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/civ.h"

namespace radio::modes {

enum class ModeFamily : uint8_t { Radio, Digital, Utility };

enum class ModeAction : uint8_t {
  None,
  SetCivMode,
  OpenFt8,
  OpenAprs,
  OpenSstv,
  OpenDtmf,
  OpenCwKeyer,
};

struct ModeSpec {
  std::string id;                 // 稳定键：设置/动作分发都用它
  std::string name;               // 选择器显示名
  std::string subtitle;           // 大按键第二行（电台模式留空）
  std::string description;        // 选择器/大按键 tooltip
  ModeFamily family = ModeFamily::Utility;
  ModeAction action = ModeAction::None;
  std::optional<radio::core::civ::Mode> civ_mode;  // 仅电台模式有值
  double bandwidth_hz = 0.0;      // 标称信道带宽（0 = 未指定）
  double sample_rate_hz = 0.0;    // 建议采样率（0 = 未指定）
  uint64_t default_frequency_hz = 0;
  std::string test_signal;        // 合成测试信号标识（供 P4 工作台使用）
  uint32_t color_rgb = 0x37474f;  // 工作流大按键底色（0xRRGGBB）
};

class ModeRegistry {
 public:
  static ModeRegistry& instance();

  // snapshot 按注册顺序返回副本；UI 刷新/测试不持有内部指针，避免增删失效。
  std::vector<ModeSpec> snapshot() const;
  std::optional<ModeSpec> find(std::string_view id) const;

  // 运行时登记（插件/测试 dummy 与内置模式走同一个入口）；id 唯一。
  bool registerMode(ModeSpec spec, std::string* error = nullptr);
  bool unregisterMode(std::string_view id);

 private:
  ModeRegistry();
  void registerBuiltin(ModeSpec spec);

  mutable std::mutex mutex_;
  std::vector<ModeSpec> modes_;
};

}  // namespace radio::modes
