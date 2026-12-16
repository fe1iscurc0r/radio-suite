// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · core/civ.h — Icom CI-V 帧编解码
//
// 事实基准（勿凭记忆改协议）：
//   - vendor/rsba1-core/src/rsba1/ctypes_wrappers/civ_commands.py（MIT 参考实现）
//   - docs/真机验证报告.md（IC-705 端到端实测，2026-08-18）
// 帧格式：[FE × n][to][from][cmd (+subcmd+data)][FD]，n 标准 = 2。
// 真机修正记录：0x05=设频率 / 0x06=设模式（曾与直觉写反，2026-08-18 真机确认）。
#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <core/memory_record.h>  // 同目录（radio_core 的 include 基 = apps/desktop）
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <QString>

namespace radio::core::civ {

// ---- 帧定界与地址 ----
inline constexpr uint8_t kPreamble = 0xFE;   // 前导字节（重复 n 次）
inline constexpr uint8_t kPostamble = 0xFD;  // 帧结束
inline constexpr int kDefaultPreambleCount = 2;
inline constexpr uint8_t kIc705Addr = 0xA4;             // IC-705 CI-V 地址
inline constexpr uint8_t kIc7300Addr = 0x04;            // IC-7300
inline constexpr uint8_t kDefaultControllerAddr = 0xE0; // 经典控制器地址（工单帧示例 FE FE A4 E0 03 FD）
// 注：RS-BA1 V2 网络路径控制器地址用 0x00（见参考实现 FROM_ADDR）；两者解析层均接受。

// ---- 命令码 ----
inline constexpr uint8_t kCmdReadFreq = 0x03;   // 读频率（应答回 5 字节 BCD）
inline constexpr uint8_t kCmdReadMode = 0x04;   // 读模式（应答回 [mode, filter]）
inline constexpr uint8_t kCmdSetFreq = 0x05;    // 设频率（携带 5 字节 BCD）
inline constexpr uint8_t kCmdSetMode = 0x06;    // 设模式（携带 [mode, filter]）
inline constexpr uint8_t kCmdReadPtt = 0x1C;    // 读 TX 状态（子命令 0x00；radio_link.py:839 实测）
inline constexpr uint8_t kCmdReadSmeter = 0x1A; // 读 S-meter（子命令 0x03）
inline constexpr uint8_t kCmdPtt = 0x1C;        // PTT 控制（子命令 0x00，数据 01=TX/00=RX）
inline constexpr uint8_t kCmdAtt = 0x11;        // ATT 衰减（0x00=OFF / 0x20=20dB，仅 HF/50MHz）
inline constexpr uint8_t kCmdSw16 = 0x16;       // 0x16 子命令开关族（见 kSub16*）
inline constexpr uint8_t kAck = 0xFB;           // 设置类命令成功应答
inline constexpr uint8_t kNak = 0xFA;           // 设置类命令拒绝应答

// ---- 双 VFO / SUB 带（IC-705 CI-V Reference Guide A7560-8EX-1）----
inline constexpr uint8_t kCmdVfoSelect = 0x07;    // 选择 VFO：00=MAIN(A) / 01=SUB(B)
inline constexpr uint8_t kCmdVfoFreq = 0x25;      // 子命令 00=选中 VFO / 01=未选中 VFO（5B BCD）
inline constexpr uint8_t kCmdVfoMode = 0x26;      // 子命令同上；数据 [mode, data_mode, filter]
inline constexpr uint8_t kSubVfoSelected = 0x00;
inline constexpr uint8_t kSubVfoUnselected = 0x01;
inline constexpr uint8_t kCmdSwapVfo = 0xB0;      // A/B 交换（profiles [vfo] swap_ab）
inline constexpr uint8_t kCmdEqualVfo = 0xA0;     // A=B：当前 VFO 复制到另一 VFO（equal_ab）

// ---- CW Keyer（0x17 发送 ASCII；0x14 电平族 2B BCD MSB-first）----
inline constexpr uint8_t kCmdCw = 0x17;           // ASCII 文本，≤30 字节/帧；0xFF=停止
inline constexpr uint8_t kCmdLevel14 = 0x14;      // 0x14 电平族（2B BCD MSB-first，0..255）
inline constexpr uint8_t kSub14CwPitch = 0x09;    // CW 侧音音高电平
inline constexpr uint8_t kSub14KeySpeed = 0x0C;   // 键速电平（6..48 WPM 线性映射）
inline constexpr uint8_t kSub14BreakInDelay = 0x0F;  // 半插入延时电平
inline constexpr uint8_t kSub16BreakIn = 0x47;    // 半插入（break-in）0/1

// ---- Set Mode / 记忆信道（0x1A 族）----
inline constexpr uint8_t kCmdMenu = 0x1A;         // 0x1A 0x05：菜单项 [group, item, value...]
inline constexpr uint8_t kSubMenu = 0x05;
inline constexpr uint8_t kSubMemoryContents = 0x00;  // 0x1A 0x00：记忆信道内容
inline constexpr uint8_t kCmdMemoryMode = 0x08;   // 0x08 [ch BCD2] / 0x08 A0 [group BCD2]
inline constexpr uint8_t kSubMemoryGroup = 0xA0;  // IC-705 group/channel 寻址
inline constexpr uint8_t kCwStop = 0xFF;

// 0x16 子命令（radio_link.py:778-835，真机验证）
inline constexpr uint8_t kSub16Pamp = 0x02;      // 前置放大 0/1/2
inline constexpr uint8_t kSub16Agc = 0x12;       // AGC 1=fast/2=mid/3=slow
inline constexpr uint8_t kSub16Nb = 0x22;        // 噪声抑制 NB 0/1
inline constexpr uint8_t kSub16Nr = 0x40;        // NR 降噪 0/1
inline constexpr uint8_t kSub16NotchAuto = 0x41; // Auto Notch 0/1
inline constexpr uint8_t kSub16Moni = 0x45;      // MONI 监听 0/1
inline constexpr uint8_t kSub16Vox = 0x46;       // VOX 声控 0/1
inline constexpr uint8_t kSub16NotchMan = 0x48;  // Manual Notch 0/1
// 亚音族（IC-705 CI-V 指南 p.3/p.21）：0x5D 功能模式；0x42/0x43/0x4B 三个开关
inline constexpr uint8_t kSub16ToneSquelch = 0x5D;   // 亚音功能模式（见 ToneSquelch）
inline constexpr uint8_t kSub16RepeaterTone = 0x42;  // 中继音（CTCSS 发射）0/1
inline constexpr uint8_t kSub16RepeaterTsql = 0x43;  // TSQL 亚音静噪 0/1
inline constexpr uint8_t kSub16Dtcs = 0x4B;          // DTCS 数字亚音 0/1
inline constexpr uint8_t kCmdTone = 0x1B;            // 亚音频率 / DTCS 码
inline constexpr uint8_t kSubToneRepeater = 0x00;    // 0x1B 0x00 中继音频率
inline constexpr uint8_t kSubToneTsql = 0x01;        // 0x1B 0x01 TSQL 频率
inline constexpr uint8_t kSubToneDtcs = 0x02;        // 0x1B 0x02 DTCS 码 + 极性
inline constexpr uint8_t kCmdDuplex = 0x0F;     // 频差方向：写 0x10/0x11/0x12，读回 simplex 归一为 0x00（真机 2026-08-24 实测不归一）
inline constexpr uint8_t kCmdSplit = 0x0F;      // Split 同字节另一值域：写 0x00=OFF/0x01=ON（radio_link.py:873）
inline constexpr uint8_t kCmdRit = 0x21;        // RIT/ΔTX 族：子命令 0x01=RIT、0x02=ΔTX

// ---- 模式表（radio_link.py:545）----
enum class Mode : uint8_t {
  LSB = 0, USB = 1, AM = 2, CW = 3, RTTY = 4, FM = 5, WFM = 6,
};
const char* modeName(Mode m);
std::optional<Mode> modeFromCode(uint8_t code);
// 模式名（USB/LSB/AM/CW/FM/WFM，不区分大小写）→ 枚举；rigctld 等外部协议用
std::optional<Mode> modeFromName(const QString& name);

// S-meter 标度（radio_link.py:683）：原始值 0000=S0，0120=S9，0241=S9+60dB。
// 上界按线性外推；>255 未定义。
float smeterToDbm(int raw);
inline float smeterSUnits(int raw) { return raw * 9.0f / 120.0f; }

// ---- 帧 ----
struct CivFrame {
  uint8_t to = 0;
  uint8_t from = 0;
  uint8_t cmd = 0;
  std::vector<uint8_t> payload;  // 子命令 + 数据（不含 cmd / FE / FD）
};

// 构造完整帧：[FE×n][to][from][body][FD]
std::vector<uint8_t> buildFrame(uint8_t to, uint8_t from,
                                std::span<const uint8_t> body,
                                int preamble_count = kDefaultPreambleCount);

// 解析帧。容错策略与参考实现 parse_frame 一致：
// 首字节必须 FE、末字节必须 FD、跳过全部前导 FE、前导后至少 to/from/cmd 三字节。
// 任何不满足返回 std::nullopt（线上数据可能是垃圾，不走异常）。
std::optional<CivFrame> parseFrame(std::span<const uint8_t> data);

// 从**流式字节**里按 FD 定界切帧：每切出一帧调一次 on_frame（含 FE 前导与 FD 尾），
// 返回从 buffer 头部消费掉的字节数，调用方把剩下的留到下次。帧前垃圾与短于
// kMinFrameBytes 的碎片都不上抛，字节数累加进 discarded。
//
// 定界规则只写这一处：TCP 客户端与 PC 侧网关都必须按同一套规则切帧，
// 而且 ICivTransport::send() 的契约是「一次一条完整帧」——TCP 会把多条粘成一包，
// 两边各写一遍迟早漂。
inline constexpr size_t kMinFrameBytes = 6;  // FE FE to from cmd FD

// 攒到这个数还没见到 FD 就判定流错位（对端不是 CI-V、波特率不对、或中间被截断），
// 丢掉重同步比继续攒着诚实。一帧 CI-V 最长也就几十字节，4096 已经很宽。
// 放在这里而不是各传输自己 constexpr 一份：TCP 与串口是同一条字节流的两种入口，
// 各写一遍迟早漂成两个阈值，届时「TCP 认为错位、串口还在攒」这种分歧没法查。
inline constexpr size_t kMaxPendingStreamBytes = 4096;

size_t extractFrames(std::span<const uint8_t> buffer,
                     const std::function<void(std::span<const uint8_t>)>& on_frame,
                     size_t* discarded = nullptr);

// ---- 频率 BCD（5 字节、LSB-first）----
// 例：14270000 Hz -> {00 00 70 42 01}（hex 字面）。
std::optional<std::array<uint8_t, 5>> freqToBcd5(uint64_t hz);       // 超出 10 位 BCD 范围失败
std::optional<uint64_t> bcdToFreq(std::span<const uint8_t> bcd);     // 1..5 字节；半字节 >9 失败

// ---- 常用命令帧构造 ----
std::vector<uint8_t> readFreqFrame(uint8_t to = kIc705Addr,
                                   uint8_t from = kDefaultControllerAddr);
std::vector<uint8_t> setFreqFrame(uint64_t hz,
                                  uint8_t to = kIc705Addr,
                                  uint8_t from = kDefaultControllerAddr);  // 频率越界仍构造（门禁在上层）
std::vector<uint8_t> readModeFrame(uint8_t to = kIc705Addr,
                                   uint8_t from = kDefaultControllerAddr);
std::vector<uint8_t> setModeFrame(Mode mode, int filter = 0,
                                  uint8_t to = kIc705Addr,
                                  uint8_t from = kDefaultControllerAddr);
std::vector<uint8_t> pttFrame(bool tx,
                              uint8_t to = kIc705Addr,
                              uint8_t from = kDefaultControllerAddr);
std::vector<uint8_t> readPttFrame(uint8_t to = kIc705Addr,
                                  uint8_t from = kDefaultControllerAddr);
std::vector<uint8_t> readSmeterFrame(uint8_t to = kIc705Addr,
                                     uint8_t from = kDefaultControllerAddr);
// 复合表（0x1A 0x11）：Po/SWR/ALC，量纲待真机标定（M1）
std::vector<uint8_t> readMeterFrame(uint8_t to = kIc705Addr,
                                    uint8_t from = kDefaultControllerAddr);
// ATT（IC-705 语义：0x00=OFF，0x20=20dB；电台侧仅 HF/50MHz 接受，其余 NAK）
std::vector<uint8_t> attFrame(bool on_20db,
                              uint8_t to = kIc705Addr,
                              uint8_t from = kDefaultControllerAddr);
std::vector<uint8_t> readAttFrame(uint8_t to = kIc705Addr,
                                  uint8_t from = kDefaultControllerAddr);
// 0x16 子命令开关族：设 / 读
std::vector<uint8_t> sw16SetFrame(uint8_t sub, uint8_t value,
                                  uint8_t to = kIc705Addr,
                                  uint8_t from = kDefaultControllerAddr);
std::vector<uint8_t> sw16ReadFrame(uint8_t sub,
                                   uint8_t to = kIc705Addr,
                                   uint8_t from = kDefaultControllerAddr);
// 频差方向（0x0F）：val = 0x10 simplex / 0x11 DUP- / 0x12 DUP+
std::vector<uint8_t> duplexFrame(uint8_t val,
                                 uint8_t to = kIc705Addr,
                                 uint8_t from = kDefaultControllerAddr);
std::vector<uint8_t> readDuplexFrame(uint8_t to = kIc705Addr,
                                     uint8_t from = kDefaultControllerAddr);
// Split（0x0F 0x00/0x01，与 Duplex 同字节另一值域）
std::vector<uint8_t> splitFrame(bool on,
                                uint8_t to = kIc705Addr,
                                uint8_t from = kDefaultControllerAddr);
// RIT / ΔTX（0x21 sub 0x01/0x02）
std::vector<uint8_t> ritFrame(bool on, bool dtx = false,
                              uint8_t to = kIc705Addr,
                              uint8_t from = kDefaultControllerAddr);
std::vector<uint8_t> readRitFrame(bool dtx = false,
                                  uint8_t to = kIc705Addr,
                                  uint8_t from = kDefaultControllerAddr);
// 中继频差（0x0C 读 / 0x0D 写，3B BCD，100Hz 分辨率；DUP± 时 TX=RX∓/±offset）
std::vector<uint8_t> readOffsetFrame(uint8_t to = kIc705Addr,
                                     uint8_t from = kDefaultControllerAddr);
std::vector<uint8_t> offsetFrame(uint32_t offset_hz,
                                 uint8_t to = kIc705Addr,
                                 uint8_t from = kDefaultControllerAddr);

// ---- 亚音 / 数字亚音（0x16 0x5D / 0x42 / 0x43 / 0x4B；0x1B 0x00 / 0x01 / 0x02）----
// 0x16 0x5D 功能模式枚举（指南 p.3）。TONE=模拟亚音发射，TSQL=模拟亚音静噪，
// DTCS=数字亚音；带 (T)/(R) 的组合值表示收发方向不同。
enum class ToneSquelch : uint8_t {
  Off = 0x00,
  Tone = 0x01,
  Tsql = 0x02,
  Dtcs = 0x03,
  DtcsT = 0x06,
  ToneTDtcsR = 0x07,
  DtcsTTsqlR = 0x08,
  ToneTTsqlR = 0x09,
};
const char* toneSquelchName(ToneSquelch t);
std::optional<ToneSquelch> toneSquelchFromCode(uint8_t code);

std::vector<uint8_t> toneSquelchFrame(uint8_t type,
                                      uint8_t to = kIc705Addr,
                                      uint8_t from = kDefaultControllerAddr);
std::vector<uint8_t> readToneSquelchFrame(uint8_t to = kIc705Addr,
                                          uint8_t from = kDefaultControllerAddr);
// 0x16 0x42 中继音 / 0x43 TSQL / 0x4B DTCS：读/写 00/01
std::vector<uint8_t> toneSwitchFrame(uint8_t sub, bool on,
                                     uint8_t to = kIc705Addr,
                                     uint8_t from = kDefaultControllerAddr);
std::vector<uint8_t> readToneSwitchFrame(uint8_t sub,
                                         uint8_t to = kIc705Addr,
                                         uint8_t from = kDefaultControllerAddr);
std::optional<int> parseToneSquelchResponse(const CivFrame& f);
std::optional<bool> parseToneSwitchResponse(const CivFrame& f, uint8_t sub);

// 0x1B 0x00/0x01：亚音频率，deci-Hz（0.1Hz 单位，885=88.5Hz）
// 数据 3 字节：[0x00 固定][100Hz|10Hz][1Hz|0.1Hz]（指南 p.21；88.5→00 08 85）
std::vector<uint8_t> toneFreqFrame(uint8_t sub, uint16_t decihz,
                                   uint8_t to = kIc705Addr,
                                   uint8_t from = kDefaultControllerAddr);
std::vector<uint8_t> readToneFreqFrame(uint8_t sub,
                                       uint8_t to = kIc705Addr,
                                       uint8_t from = kDefaultControllerAddr);
std::optional<uint16_t> parseToneFreqResponse(const CivFrame& f, uint8_t sub);

// 0x1B 0x02：DTCS 码（三位八进制数字 023..754）+ 收发极性
// 数据 3 字节：[高半字节 TX 极性 | 低半字节 RX 极性][码 BCD 高][码 BCD 低]
// 023 常规极性 → 00 00 23；极性字节序按指南 p.21 格式推定，真机未验证。
struct DtcsInfo {
  int code = 23;
  int rx_polarity = 0;  // 0=Normal 1=Reverse
  int tx_polarity = 0;
  bool operator==(const DtcsInfo&) const = default;
};
std::vector<uint8_t> dtcsCodeFrame(const DtcsInfo& info,
                                   uint8_t to = kIc705Addr,
                                   uint8_t from = kDefaultControllerAddr);
std::vector<uint8_t> readDtcsCodeFrame(uint8_t to = kIc705Addr,
                                       uint8_t from = kDefaultControllerAddr);
std::optional<DtcsInfo> parseDtcsCodeResponse(const CivFrame& f);

// 标准 CTCSS（EIA 50 音）与常用 DCS 码表（deci-Hz / 三位码值），UI 下拉数据源
std::span<const uint16_t> ctcssTonesDecihz();
std::span<const uint16_t> dtcsCodes();

// ---- 双 VFO / SUB 带（0x25/0x26/0x07/0xB0/0xA0；指南 p.3/p.15）----
std::vector<uint8_t> readVfoFreqFrame(bool unselected,
                                      uint8_t to = kIc705Addr,
                                      uint8_t from = kDefaultControllerAddr);
std::vector<uint8_t> setVfoFreqFrame(bool unselected, uint64_t hz,
                                     uint8_t to = kIc705Addr,
                                     uint8_t from = kDefaultControllerAddr);
std::vector<uint8_t> readVfoModeFrame(bool unselected,
                                      uint8_t to = kIc705Addr,
                                      uint8_t from = kDefaultControllerAddr);
std::vector<uint8_t> setVfoModeFrame(bool unselected, Mode mode,
                                     int data_mode = 0, int filter = 0,
                                     uint8_t to = kIc705Addr,
                                     uint8_t from = kDefaultControllerAddr);
std::vector<uint8_t> selectVfoFrame(bool sub,
                                    uint8_t to = kIc705Addr,
                                    uint8_t from = kDefaultControllerAddr);
std::vector<uint8_t> swapVfoFrame(uint8_t to = kIc705Addr,
                                  uint8_t from = kDefaultControllerAddr);
std::vector<uint8_t> equalizeVfoFrame(uint8_t to = kIc705Addr,
                                      uint8_t from = kDefaultControllerAddr);
// 0x25/0x26 应答：payload=[sub, 5B BCD] / [sub, mode, data, filter]
struct VfoFreqInfo {
  bool unselected = false;
  uint64_t hz = 0;
};
struct VfoModeInfo {
  bool unselected = false;
  Mode mode = Mode::USB;
  int data_mode = 0;
  int filter = 0;
};
std::optional<VfoFreqInfo> parseVfoFreqResponse(const CivFrame& f);
std::optional<VfoModeInfo> parseVfoModeResponse(const CivFrame& f);

// ---- CW Keyer（0x17 / 0x14 / 0x16 0x47）----
// 文本大写后按 30 字节分帧（commands/cw.py send_cw）
std::vector<std::vector<uint8_t>> cwSendFrames(std::string_view text,
                                               uint8_t to = kIc705Addr,
                                               uint8_t from = kDefaultControllerAddr);
std::vector<uint8_t> cwStopFrame(uint8_t to = kIc705Addr,
                                 uint8_t from = kDefaultControllerAddr);
// 0x14 电平族：2B BCD MSB-first（radio_link.py:689-704 真机实测）
std::vector<uint8_t> level14ReadFrame(uint8_t sub,
                                      uint8_t to = kIc705Addr,
                                      uint8_t from = kDefaultControllerAddr);
std::vector<uint8_t> level14WriteFrame(uint8_t sub, int value,
                                       uint8_t to = kIc705Addr,
                                       uint8_t from = kDefaultControllerAddr);
std::optional<int> parseLevel14Response(const CivFrame& f, uint8_t sub);
// 键速 6..48 WPM ↔ raw 0..255（ic705.toml [controls.key_speed]，nearest_half_down）
int wpmToKeySpeedLevel(int wpm);
int keySpeedLevelToWpm(int level);
// CW 侧音 300..900 Hz ↔ raw 0..255（decode_quantum=5，encode_rounding=ceil）
int hzToCwPitchLevel(int hz);
int cwPitchLevelToHz(int level);
std::vector<uint8_t> breakInFrame(bool on, uint8_t to = kIc705Addr,
                                  uint8_t from = kDefaultControllerAddr);
std::vector<uint8_t> readBreakInFrame(uint8_t to = kIc705Addr,
                                      uint8_t from = kDefaultControllerAddr);
std::optional<bool> parseBreakInResponse(const CivFrame& f);

// ---- Set Mode 菜单项（0x1A 0x05；radio_link.py:966-978 + ic705.toml 菜单地址）----
std::vector<uint8_t> menuReadFrame(uint8_t group, uint8_t item,
                                   uint8_t to = kIc705Addr,
                                   uint8_t from = kDefaultControllerAddr);
std::vector<uint8_t> menuWriteFrame(uint8_t group, uint8_t item,
                                    std::span<const uint8_t> value,
                                    uint8_t to = kIc705Addr,
                                    uint8_t from = kDefaultControllerAddr);
struct MenuValue {
  uint8_t group = 0;
  uint8_t item = 0;
  std::vector<uint8_t> value;
  bool operator==(const MenuValue&) const = default;
};
std::optional<MenuValue> parseMenuResponse(const CivFrame& f);

// ---- 记忆信道（0x1A 0x00；ic705.toml [memory] group/channel 0..99）----
// 形状依据 docs/engine/ic705-memory-write-3644.md（2026-10-28 真机捕获帧核对）：
// 地址 = 组(2B BCD) + 信道(2B BCD)；record = select(1) + 块(47)×2 + 名(16) = 111 字节。
// 注意：IC-705 的记录**不携带 scan**（上游字段表无此项），故本结构无 scan 字段。
struct MemoryChannel {
  int group = -1;  // 0-99；-1 = 未指定 → 读写都必须先给值（上游：绝不静默写 group 0）
  int channel = 0;
  uint64_t freq_hz = 0;
  Mode mode = Mode::USB;
  int filter = 0;
  int data_mode = 0;
  int duplex = 0;  // 0=关 1=DUP- 2=DUP+（本机无 RPS）
  int tone_mode = 0;
  int tone_freq_centihz = 0;  // 0=未设；写侧走电台默认 88.5 Hz（线上是 0.1 Hz 单位）
  int tsql_freq_centihz = 0;
  int dtcs_code = 0;          // 三位八进制 001-777；0=未设 → 写侧默认 023
  int dtcs_polarity = 0;      // 0-0xFF，不得为 0xFD（CI-V 帧结束符）
  uint32_t duplex_offset_hz = 0;  // 100 Hz 的整数倍
  std::string callsigns;      // ≤24 字节，空 = 全 0x20
  std::string name;           // ≤16 可打印 ASCII
  bool operator==(const MemoryChannel&) const = default;
};
// MemoryChannel → 写记录字段（tone/dtcs 的 0 = 未设 → 交给电台默认值）
MemoryWriteFields memoryWriteFieldsFrom(const MemoryChannel& mem);
std::vector<uint8_t> readMemoryChannelFrame(int group, int channel,
                                            uint8_t to = kIc705Addr,
                                            uint8_t from = kDefaultControllerAddr);
std::vector<uint8_t> writeMemoryChannelFrame(const MemoryChannel& mem,
                                             uint8_t to = kIc705Addr,
                                             uint8_t from = kDefaultControllerAddr);
std::vector<uint8_t> selectMemoryGroupFrame(int group,
                                            uint8_t to = kIc705Addr,
                                            uint8_t from = kDefaultControllerAddr);
std::vector<uint8_t> selectMemoryChannelFrame(int channel,
                                              uint8_t to = kIc705Addr,
                                              uint8_t from = kDefaultControllerAddr);
std::optional<MemoryChannel> parseMemoryChannelResponse(const CivFrame& f);

// ---- 应答解析（输入 parseFrame 的产物；cmd/子命令/长度不符返回 nullopt）----
std::optional<uint64_t> parseFreqResponse(const CivFrame& f);   // cmd=0x03 + 5B BCD
struct ModeInfo {
  Mode mode = Mode::USB;
  int filter = 0;
};
std::optional<ModeInfo> parseModeResponse(const CivFrame& f);   // cmd=0x04 + [mode,filter]
std::optional<int> parseSmeterResponse(const CivFrame& f);      // cmd=0x1A + [0x03, raw]
struct MeterInfo {
  int po_raw = 0;    // 功率原始值（显示量纲待真机标定，暂 ×0.1W）
  int swr_raw = 0;   // 驻波原始值（暂 ×0.1）
  int alc = 0;
};
std::optional<MeterInfo> parseMeterResponse(const CivFrame& f);  // cmd=0x1A + [0x11, po2, swr2, alc]
std::optional<bool> parsePttResponse(const CivFrame& f);        // cmd=0x1C + [0x00, 0/1]
std::optional<int> parseAttResponse(const CivFrame& f);         // cmd=0x11 + [val]
std::optional<int> parseSw16Response(const CivFrame& f, uint8_t sub);  // cmd=0x16 + [sub, val]
std::optional<int> parseDuplexResponse(const CivFrame& f);      // cmd=0x0F + [val]（simplex 读回 0x00）
// 0x21 族应答：payload=[sub, on/off]
std::optional<bool> parseRitResponse(const CivFrame& f, bool dtx);
// 0x0C 应答：payload=3B BCD（b0=[1kHz|100Hz] b1=[100kHz|10kHz] b2=[0|1MHz]）
std::optional<uint32_t> parseOffsetResponse(const CivFrame& f);
inline bool isAck(const CivFrame& f) { return f.cmd == kAck; }
inline bool isNak(const CivFrame& f) { return f.cmd == kNak; }

// APRS-IS 通行码（公开算法：0x73e2 种子，字符交错移位异或；SSID 剥离）。
// 供上行（信标/消息）认证；仅对本人呼号计算使用。
uint16_t aprsPasscode(const std::string& callsign);

}  // namespace radio::core::civ
