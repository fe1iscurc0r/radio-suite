// SPDX-License-Identifier: AGPL-3.0-or-later
#include "session/session.h"

#include <QDateTime>
#include <QDebug>

#include <chrono>

namespace radio::app {
namespace {

// 链路活性只认单调时钟：墙上时钟会被 NTP/VM 挂起往回拨，一拨就出现
// 「判死用的是拨前的 now、现场算 age 用的是拨后的 now」这种自相矛盾
// （2026-11-27 在 WSL 上实测到：同一次运行里日期跨了几天）。
uint64_t monoMs() {
  static const auto t0 = std::chrono::steady_clock::now();
  return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
      std::chrono::steady_clock::now() - t0).count()) + 1;  // +1：0 是「从未收到」的哨兵
}

}  // namespace

RadioSession::RadioSession(std::shared_ptr<core::ICivTransport> transport,
                           uint8_t radio_addr, QObject* parent)
    : QObject(parent), transport_(std::move(transport)), radio_addr_(radio_addr) {
  transport_->setFrameCallback(
      [this](std::span<const uint8_t> f) { onFrame(f); });
  connect(&poll_timer_, &QTimer::timeout, this, &RadioSession::pollRadio);
  connect(&tick_timer_, &QTimer::timeout, this, &RadioSession::onTick);
  cw_timer_.setSingleShot(true);
  connect(&cw_timer_, &QTimer::timeout, this, &RadioSession::endScriptedTx);
}

void RadioSession::start() {
  started_ = true;
  last_rx_ms_ = 0;   // 「还没收到过回帧」和「刚断」必须区分开
  link_alive_ = false;
  if (!transport_->isOpen()) {
    std::string err;
    if (!transport_->open(&err)) {
      qWarning() << "transport open failed:" << QString::fromStdString(err);
      return;
    }
  }
  poll_timer_.start(250);
  tick_timer_.start(100);
  pollRadio();
}

void RadioSession::stop() {
  started_ = false;
  poll_timer_.stop();
  tick_timer_.stop();
  if (link_alive_) {
    link_alive_ = false;
    emit linkChanged(false);
  }
  if (gate_.phase() == core::PttPhase::Tx) {
    gate_.requestRx(nowMs());
    sendPtt(false);
  }
  transport_->close();
}

qint64 RadioSession::replyAgeMs() const {
  if (last_rx_ms_ == 0) return -1;
  return static_cast<qint64>(monoMs() - last_rx_ms_);
}

void RadioSession::refreshLinkLiveness(uint64_t now) {
  if (!started_) return;
  const bool alive =
      last_rx_ms_ != 0 && now - last_rx_ms_ <= link_timeout_ms_;
  if (alive == link_alive_) return;
  link_alive_ = alive;
  emit linkChanged(alive);
}

uint64_t RadioSession::nowMs() const {
  return static_cast<uint64_t>(QDateTime::currentMSecsSinceEpoch());
}

void RadioSession::pollRadio() {
  transport_->send(core::civ::readFreqFrame(radio_addr_));
  transport_->send(core::civ::readModeFrame(radio_addr_));
  // PTT 方向必须回读：写 0x1C 只回 ACK，不回状态。以前这里不发读帧，
  // 于是 store 的 ptt_on 永远是 false —— /api/state 对着正在发射的电台报「RX」。
  transport_->send(core::civ::readPttFrame(radio_addr_));
  transport_->send(core::civ::readSmeterFrame(radio_addr_));
  transport_->send(core::civ::readMeterFrame(radio_addr_));
  // 功能开关回读（0x11 + 0x16 族 + 0x0F），mock/真机均支持裸查询
  transport_->send(core::civ::readAttFrame(radio_addr_));
  transport_->send(core::civ::sw16ReadFrame(core::civ::kSub16Nb, radio_addr_));
  transport_->send(core::civ::sw16ReadFrame(core::civ::kSub16Nr, radio_addr_));
  transport_->send(core::civ::sw16ReadFrame(core::civ::kSub16Moni, radio_addr_));
  transport_->send(core::civ::sw16ReadFrame(core::civ::kSub16NotchAuto, radio_addr_));
  transport_->send(core::civ::sw16ReadFrame(core::civ::kSub16Vox, radio_addr_));
  transport_->send(core::civ::sw16ReadFrame(core::civ::kSub16Pamp, radio_addr_));
  transport_->send(core::civ::sw16ReadFrame(core::civ::kSub16Agc, radio_addr_));
  transport_->send(core::civ::readDuplexFrame(radio_addr_));
  transport_->send(core::civ::readRitFrame(false, radio_addr_));
  transport_->send(core::civ::readRitFrame(true, radio_addr_));
  transport_->send(core::civ::readOffsetFrame(radio_addr_));
  // 亚音 / 数字亚音（0x16 0x5D/0x42/0x43/0x4B + 0x1B 0x00/0x01/0x02）
  transport_->send(core::civ::readToneSquelchFrame(radio_addr_));
  transport_->send(core::civ::readToneSwitchFrame(core::civ::kSub16RepeaterTone, radio_addr_));
  transport_->send(core::civ::readToneSwitchFrame(core::civ::kSub16RepeaterTsql, radio_addr_));
  transport_->send(core::civ::readToneSwitchFrame(core::civ::kSub16Dtcs, radio_addr_));
  transport_->send(core::civ::readToneFreqFrame(core::civ::kSubToneRepeater, radio_addr_));
  transport_->send(core::civ::readToneFreqFrame(core::civ::kSubToneTsql, radio_addr_));
  transport_->send(core::civ::readDtcsCodeFrame(radio_addr_));
  // 双 VFO（SUB 带）+ CW Keyer：0x25/0x26 选中/未选中两个 VFO、0x14 电平族、0x16 0x47
  transport_->send(core::civ::readVfoFreqFrame(false, radio_addr_));
  transport_->send(core::civ::readVfoFreqFrame(true, radio_addr_));
  transport_->send(core::civ::readVfoModeFrame(false, radio_addr_));
  transport_->send(core::civ::readVfoModeFrame(true, radio_addr_));
  transport_->send(core::civ::level14ReadFrame(core::civ::kSub14CwPitch, radio_addr_));
  transport_->send(core::civ::level14ReadFrame(core::civ::kSub14KeySpeed, radio_addr_));
  transport_->send(core::civ::level14ReadFrame(core::civ::kSub14BreakInDelay, radio_addr_));
  transport_->send(core::civ::readBreakInFrame(radio_addr_));
  transport_->poll();  // mock：同步回调 onFrame
}

void RadioSession::onTick() {
  refreshLinkLiveness(monoMs());
  const uint64_t now = nowMs();  // PTT 门禁仍用墙钟（对外可见的剩余秒数按墙钟走）
  const core::PttPhase before = gate_.phase();
  gate_.tick(now);
  const core::PttPhase after = gate_.phase();
  if (before != after) {
    // TX 超时自动回 RX：门禁驱动，命令补发在此同步
    if (before == core::PttPhase::Tx && after == core::PttPhase::Rx) sendPtt(false);
    if (after != last_phase_) {
      last_phase_ = after;
      emit pttPhaseChanged(static_cast<int>(after));
    }
  }
}

void RadioSession::onFrame(std::span<const uint8_t> raw) {
  auto f = core::civ::parseFrame(raw);
  if (!f) return;
  // 任何能解析的回帧都算「电台还在说话」。解析不出的字节不算——那可能只是
  // 流错位，拿它续命会把断链显示成在线。
  last_rx_ms_ = monoMs();

  core::RadioState s = store_.snapshot();
  bool changed = false;
  if (auto hz = core::civ::parseFreqResponse(*f)) {
    s.freq_hz = *hz;
    changed = true;
  } else if (auto mi = core::civ::parseModeResponse(*f)) {
    s.mode = mi->mode;
    s.filter = mi->filter;
    changed = true;
  } else if (auto vf = core::civ::parseVfoFreqResponse(*f)) {
    // 线上 sub=0 是「当前选中 VFO」，按 selected_sub 折算回 A/MAIN 与 B/SUB
    const bool to_sub = s.selected_sub ? !vf->unselected : vf->unselected;
    (to_sub ? s.sub_freq_hz : s.freq_hz) = vf->hz;
    changed = true;
  } else if (auto vm = core::civ::parseVfoModeResponse(*f)) {
    const bool to_sub = s.selected_sub ? !vm->unselected : vm->unselected;
    if (to_sub) {
      s.sub_mode = vm->mode;
      s.sub_filter = vm->filter;
    } else {
      s.mode = vm->mode;
      s.filter = vm->filter;
    }
    changed = true;
  } else if (auto mem = core::civ::parseMemoryChannelResponse(*f)) {
    s.memory_channel = *mem;
    s.memory_index = mem->channel;
    changed = true;
  } else if (auto menu = core::civ::parseMenuResponse(*f)) {
    const uint16_t key = static_cast<uint16_t>((static_cast<uint16_t>(menu->group) << 8) |
                                               menu->item);
    s.menu_values[key] = menu->value;
    changed = true;
  } else if (auto lv = core::civ::parseLevel14Response(*f, core::civ::kSub14CwPitch)) {
    s.cw_pitch_level = *lv;
    changed = true;
  } else if (auto lv = core::civ::parseLevel14Response(*f, core::civ::kSub14KeySpeed)) {
    s.cw_key_speed_level = *lv;
    changed = true;
  } else if (auto lv = core::civ::parseLevel14Response(*f, core::civ::kSub14BreakInDelay)) {
    s.break_in_delay_level = *lv;
    changed = true;
  } else if (auto bi = core::civ::parseBreakInResponse(*f)) {
    s.break_in = *bi;
    changed = true;
  } else if (auto sm = core::civ::parseSmeterResponse(*f)) {
    s.smeter_raw = *sm;
    s.smeter_dbm = core::civ::smeterToDbm(*sm);
    changed = true;
  } else if (auto mi = core::civ::parseMeterResponse(*f)) {
    s.po_w = static_cast<float>(mi->po_raw) * 0.1f;
    s.swr = static_cast<float>(mi->swr_raw) * 0.1f;
    s.alc = mi->alc;
    changed = true;
  } else if (auto ptt = core::civ::parsePttResponse(*f)) {
    s.ptt_on = *ptt;
    changed = true;
  } else if (auto att = core::civ::parseAttResponse(*f)) {
    s.att_20db = *att == 0x20;
    changed = true;
  } else if (auto nb = core::civ::parseSw16Response(*f, core::civ::kSub16Nb)) {
    s.nb = *nb != 0;
    changed = true;
  } else if (auto nr = core::civ::parseSw16Response(*f, core::civ::kSub16Nr)) {
    s.nr = *nr != 0;
    changed = true;
  } else if (auto moni = core::civ::parseSw16Response(*f, core::civ::kSub16Moni)) {
    s.moni = *moni != 0;
    changed = true;
  } else if (auto na = core::civ::parseSw16Response(*f, core::civ::kSub16NotchAuto)) {
    s.notch_auto = *na != 0;
    changed = true;
  } else if (auto vox = core::civ::parseSw16Response(*f, core::civ::kSub16Vox)) {
    s.vox = *vox != 0;
    changed = true;
  } else if (auto pamp = core::civ::parseSw16Response(*f, core::civ::kSub16Pamp)) {
    s.pamp = *pamp;
    changed = true;
  } else if (auto agc = core::civ::parseSw16Response(*f, core::civ::kSub16Agc)) {
    s.agc = *agc;
    changed = true;
  } else if (auto dup = core::civ::parseDuplexResponse(*f)) {
    s.duplex_raw = *dup;
    changed = true;
  } else if (auto rit = core::civ::parseRitResponse(*f, false)) {
    s.rit = *rit;
    changed = true;
  } else if (auto dtx = core::civ::parseRitResponse(*f, true)) {
    s.dtx = *dtx;
    changed = true;
  } else if (auto off = core::civ::parseOffsetResponse(*f)) {
    s.offset_hz = *off;
    changed = true;
  } else if (auto ts = core::civ::parseToneSquelchResponse(*f)) {
    s.tone_squelch = *ts;
    changed = true;
  } else if (auto rpt = core::civ::parseToneSwitchResponse(*f, core::civ::kSub16RepeaterTone)) {
    s.repeater_tone = *rpt;
    changed = true;
  } else if (auto tq = core::civ::parseToneSwitchResponse(*f, core::civ::kSub16RepeaterTsql)) {
    s.tsql = *tq;
    changed = true;
  } else if (auto dcs = core::civ::parseToneSwitchResponse(*f, core::civ::kSub16Dtcs)) {
    s.dtcs_on = *dcs;
    changed = true;
  } else if (auto tf = core::civ::parseToneFreqResponse(*f, core::civ::kSubToneRepeater)) {
    s.tone_decihz = *tf;
    changed = true;
  } else if (auto tf = core::civ::parseToneFreqResponse(*f, core::civ::kSubToneTsql)) {
    s.tsql_decihz = *tf;
    changed = true;
  } else if (auto di = core::civ::parseDtcsCodeResponse(*f)) {
    s.dtcs_code = di->code;
    s.dtcs_rx_polarity = di->rx_polarity;
    s.dtcs_tx_polarity = di->tx_polarity;
    changed = true;
  } else if (core::civ::isNak(*f)) {
    // 0xFA 的 payload[0] 是被拒的那条命令。以前只 qWarning，UI 完全不知道命令
    // 被电台拒了，tuneTo 这类返回值也就成了假成功。
    const quint8 rejected =
        f->payload.empty() ? core::civ::kNak : f->payload.front();
    qWarning() << "radio NAK — 命令被拒（频段限制或参数），opcode=0x"
               << QString::number(rejected, 16);
    // 设频被拒 = 电台没挪，store 里的频率就是真相，别让 pending 一直卡着发射
    if (rejected == core::civ::kCmdSetFreq) pending_freq_hz_.reset();
    emit commandRejected(rejected);
  }
  // 回读追上 target 了，pending 的使命结束（0x03 与 0x25 两条回读路都汇到这里）
  if (pending_freq_hz_ && s.freq_hz == *pending_freq_hz_) pending_freq_hz_.reset();
  if (changed) {
    s.last_update_ms = nowMs();
    store_.update(s);
    emit stateChanged();
  }
}

bool RadioSession::txFrequencyAllowed(uint64_t& hz) const {
  hz = store_.snapshot().freq_hz;
  if (!core::SafetyGate::authorizeTx(hz)) return false;
  // 设频帧已发、回读还没到：电台可能已经挪过去了，两个频率都得在业余段才放行。
  // 只看 store 会漏放（实测 12 轮漏 10 轮）；只看 target 又会在电台 NAK 没挪时误放。
  if (pending_freq_hz_ && !core::SafetyGate::authorizeTx(*pending_freq_hz_)) {
    hz = *pending_freq_hz_;
    return false;
  }
  return true;
}

void RadioSession::pttButtonPressed() {
  const uint64_t now = nowMs();
  switch (gate_.phase()) {
    case core::PttPhase::Rx:
      gate_.requestTx(now);
      break;
    case core::PttPhase::ConfirmPending:
      if (gate_.confirmTx(now)) {
        // 发射门禁最后一道：非业余段（广播/航空等）可听不可发
        uint64_t hz = 0;
        if (!txFrequencyAllowed(hz)) {
          gate_.requestRx(now);
          emit txBlocked(static_cast<quint64>(hz));
        } else {
          sendPtt(true);
        }
      }
      break;
    case core::PttPhase::Tx:
      gate_.requestRx(now);
      sendPtt(false);
      break;
  }
  last_phase_ = gate_.phase();
  emit pttPhaseChanged(static_cast<int>(last_phase_));
}

void RadioSession::requestRxNow() {
  // 「关发射」不等于「再按一次」。两下 pttButtonPressed() 从 Rx 出发是
  // Rx→ConfirmPending→Tx，也就是说这个动作会把电台推向发射；从 Tx 出发则停在
  // ConfirmPending（还 armed）。所以取消/关闭一律直接落 RX：
  // ConfirmPending 只清门禁，不发 PTT ON；真在发才补一次 PTT OFF。
  const uint64_t now = nowMs();
  const bool was_tx = gate_.phase() == core::PttPhase::Tx;
  gate_.requestRx(now);
  if (was_tx) sendPtt(false);
  last_phase_ = gate_.phase();
  emit pttPhaseChanged(static_cast<int>(last_phase_));
}

bool RadioSession::beginScriptedTx() {
  const uint64_t now = nowMs();
  if (gate_.phase() != core::PttPhase::Tx) {
    if (!gate_.requestTx(now) || !gate_.confirmTx(now)) return false;
    uint64_t hz = 0;
    if (!txFrequencyAllowed(hz)) {
      gate_.requestRx(now);
      last_phase_ = gate_.phase();
      emit pttPhaseChanged(static_cast<int>(last_phase_));
      emit txBlocked(static_cast<quint64>(hz));
      return false;
    }
    sendPtt(true);
  }
  last_phase_ = gate_.phase();
  emit pttPhaseChanged(static_cast<int>(last_phase_));
  return true;
}

void RadioSession::endScriptedTx() {
  if (gate_.phase() == core::PttPhase::Tx) {
    gate_.requestRx(nowMs());
    sendPtt(false);
  }
  last_phase_ = gate_.phase();
  emit pttPhaseChanged(static_cast<int>(last_phase_));
}

bool RadioSession::tuneTo(uint64_t hz) {
  if (!core::SafetyGate::authorizeSetFreq(hz)) {
    qWarning() << "tuneTo rejected by RX range:" << hz << "Hz";
    emit tuneRejected(static_cast<quint64>(hz));
    return false;
  }
  // 发射中调谐：目标频率必须仍可发射（否则把 TX 频率挪出业余段=违规发射）
  if (gate_.phase() == core::PttPhase::Tx &&
      !core::SafetyGate::authorizeTx(hz)) {
    qWarning() << "tuneTo rejected while TX (non-amateur target):" << hz << "Hz";
    emit txBlocked(static_cast<quint64>(hz));
    return false;
  }
  transport_->send(core::civ::setFreqFrame(hz, radio_addr_));
  pending_freq_hz_ = hz;  // 回读到之前，发射门禁按这个 target 一起校验
  transport_->poll();
  return true;
}

bool RadioSession::tuneBy(int64_t delta_hz) {
  const uint64_t cur = store_.snapshot().freq_hz;
  if (delta_hz < 0 && cur < static_cast<uint64_t>(-delta_hz)) return false;
  const uint64_t target = cur + static_cast<uint64_t>(delta_hz);
  return tuneTo(target);
}

void RadioSession::setMode(core::civ::Mode m) {
  transport_->send(core::civ::setModeFrame(m, 0, radio_addr_));
  transport_->poll();
}

void RadioSession::setAtt(bool on_20db) {
  transport_->send(core::civ::attFrame(on_20db, radio_addr_));
  transport_->poll();
}

void RadioSession::setSw16(uint8_t sub, uint8_t value) {
  transport_->send(core::civ::sw16SetFrame(sub, value, radio_addr_));
  transport_->poll();
}

void RadioSession::setDuplex(uint8_t val) {
  transport_->send(core::civ::duplexFrame(val, radio_addr_));
  transport_->send(core::civ::readDuplexFrame(radio_addr_));
  transport_->poll();
}

void RadioSession::setSplit(bool on) {
  transport_->send(core::civ::splitFrame(on, radio_addr_));
  transport_->poll();
}

void RadioSession::setRit(bool on, bool dtx) {
  transport_->send(core::civ::ritFrame(on, dtx, radio_addr_));
  transport_->poll();
}

bool RadioSession::setOffset(uint32_t offset_hz) {
  if (offset_hz % 100 != 0 || offset_hz > 9'999'900U) {
    qWarning() << "setOffset rejected:" << offset_hz;
    return false;
  }
  transport_->send(core::civ::offsetFrame(offset_hz, radio_addr_));
  transport_->send(core::civ::readOffsetFrame(radio_addr_));
  transport_->poll();
  return true;
}

void RadioSession::setToneSquelch(core::civ::ToneSquelch type) {
  transport_->send(
      core::civ::toneSquelchFrame(static_cast<uint8_t>(type), radio_addr_));
  transport_->send(core::civ::readToneSquelchFrame(radio_addr_));
  transport_->poll();
}

void RadioSession::setRepeaterTone(bool on) {
  transport_->send(
      core::civ::toneSwitchFrame(core::civ::kSub16RepeaterTone, on, radio_addr_));
  transport_->send(
      core::civ::readToneSwitchFrame(core::civ::kSub16RepeaterTone, radio_addr_));
  transport_->poll();
}

void RadioSession::setRepeaterTsql(bool on) {
  transport_->send(
      core::civ::toneSwitchFrame(core::civ::kSub16RepeaterTsql, on, radio_addr_));
  transport_->send(
      core::civ::readToneSwitchFrame(core::civ::kSub16RepeaterTsql, radio_addr_));
  transport_->poll();
}

void RadioSession::setDtcsFunction(bool on) {
  transport_->send(
      core::civ::toneSwitchFrame(core::civ::kSub16Dtcs, on, radio_addr_));
  transport_->send(
      core::civ::readToneSwitchFrame(core::civ::kSub16Dtcs, radio_addr_));
  transport_->poll();
}

bool RadioSession::setToneFreq(uint16_t decihz, bool tsql) {
  if (decihz > 2999) {  // 100Hz 位上限 2：最高 299.9Hz
    qWarning() << "setToneFreq rejected:" << decihz;
    return false;
  }
  const uint8_t sub = tsql ? core::civ::kSubToneTsql : core::civ::kSubToneRepeater;
  transport_->send(core::civ::toneFreqFrame(sub, decihz, radio_addr_));
  transport_->send(core::civ::readToneFreqFrame(sub, radio_addr_));
  transport_->poll();
  return true;
}

bool RadioSession::setDtcsCode(const core::civ::DtcsInfo& info) {
  const int code = info.code;
  if (code < 0 || code > 777 || code % 10 > 7 || (code / 10) % 10 > 7 ||
      code / 100 > 7 || info.rx_polarity < 0 || info.rx_polarity > 1 ||
      info.tx_polarity < 0 || info.tx_polarity > 1) {
    qWarning() << "setDtcsCode rejected:" << code;
    return false;
  }
  transport_->send(core::civ::dtcsCodeFrame(info, radio_addr_));
  transport_->send(core::civ::readDtcsCodeFrame(radio_addr_));
  transport_->poll();
  return true;
}

// ---------------- 双 VFO / SUB 带 ----------------

bool RadioSession::selectVfo(bool sub) {
  if (gate_.phase() == core::PttPhase::Tx) {
    qWarning() << "selectVfo refused while TX";
    return false;
  }
  transport_->send(core::civ::selectVfoFrame(sub, radio_addr_));
  transport_->poll();
  {
    core::RadioState s = store_.snapshot();
    s.selected_sub = sub;  // 0x07 无回读：本地记账
    s.last_update_ms = nowMs();
    store_.update(s);
    emit stateChanged();
  }
  pollRadio();  // 重新按 A/MAIN、B/SUB 折算回读
  return true;
}

bool RadioSession::swapVfo() {
  if (gate_.phase() == core::PttPhase::Tx) {
    qWarning() << "swapVfo refused while TX";
    return false;
  }
  transport_->send(core::civ::swapVfoFrame(radio_addr_));
  transport_->poll();
  pollRadio();
  return true;
}

bool RadioSession::equalizeVfo() {
  if (gate_.phase() == core::PttPhase::Tx) {
    qWarning() << "equalizeVfo refused while TX";
    return false;
  }
  transport_->send(core::civ::equalizeVfoFrame(radio_addr_));
  transport_->poll();
  pollRadio();
  return true;
}

bool RadioSession::tuneSubTo(uint64_t hz) {
  if (!core::SafetyGate::authorizeSetFreq(hz)) {
    qWarning() << "tuneSubTo rejected by RX range:" << hz << "Hz";
    emit tuneRejected(static_cast<quint64>(hz));
    return false;
  }
  // Split 时 TX 频率 = 另一 VFO：发射中改它等同改 TX 频率
  if (gate_.phase() == core::PttPhase::Tx && store_.snapshot().split &&
      !core::SafetyGate::authorizeTx(hz)) {
    qWarning() << "tuneSubTo rejected while TX (non-amateur target):" << hz << "Hz";
    emit txBlocked(static_cast<quint64>(hz));
    return false;
  }
  transport_->send(core::civ::setVfoFreqFrame(true, hz, radio_addr_));
  transport_->poll();
  pollRadio();
  return true;
}

bool RadioSession::setSubMode(core::civ::Mode m, int data_mode, int filter) {
  transport_->send(
      core::civ::setVfoModeFrame(true, m, data_mode, filter, radio_addr_));
  transport_->poll();
  pollRadio();
  return true;
}

// ---------------- CW Keyer ----------------

bool RadioSession::sendCwText(std::string_view text, int wpm) {
  auto frames = core::civ::cwSendFrames(text, radio_addr_);
  if (frames.empty()) return false;
  if (wpm < 6) wpm = 6;
  if (wpm > 48) wpm = 48;
  if (!beginScriptedTx()) return false;  // 非业余段/门禁拒绝：不键入
  size_t chars = 0;
  for (const auto& fr : frames) chars += fr.size() > 6 ? fr.size() - 6 : 0;
  for (const auto& fr : frames) transport_->send(fr);
  transport_->poll();
  // PARIS 估时：1 字符 ≈ 1.2 s / WPM；+1 s 余量避免提前收尾
  const int ms = static_cast<int>(chars * 1200u / static_cast<size_t>(wpm)) + 1000;
  cw_timer_.start(ms);
  return true;
}

void RadioSession::stopCw() {
  cw_timer_.stop();
  transport_->send(core::civ::cwStopFrame(radio_addr_));
  transport_->poll();
  endScriptedTx();
}

void RadioSession::setKeySpeed(int wpm) {
  const int level = core::civ::wpmToKeySpeedLevel(wpm);
  transport_->send(core::civ::level14WriteFrame(core::civ::kSub14KeySpeed, level,
                                                radio_addr_));
  transport_->send(core::civ::level14ReadFrame(core::civ::kSub14KeySpeed, radio_addr_));
  transport_->poll();
}

void RadioSession::setCwPitch(int hz) {
  const int level = core::civ::hzToCwPitchLevel(hz);
  transport_->send(core::civ::level14WriteFrame(core::civ::kSub14CwPitch, level,
                                                radio_addr_));
  transport_->send(core::civ::level14ReadFrame(core::civ::kSub14CwPitch, radio_addr_));
  transport_->poll();
}

void RadioSession::setBreakIn(bool on) {
  transport_->send(core::civ::breakInFrame(on, radio_addr_));
  transport_->send(core::civ::readBreakInFrame(radio_addr_));
  transport_->poll();
}

void RadioSession::setBreakInDelay(int raw) {
  transport_->send(core::civ::level14WriteFrame(core::civ::kSub14BreakInDelay, raw,
                                                radio_addr_));
  transport_->send(
      core::civ::level14ReadFrame(core::civ::kSub14BreakInDelay, radio_addr_));
  transport_->poll();
}

void RadioSession::readCwSettings() {
  transport_->send(core::civ::level14ReadFrame(core::civ::kSub14CwPitch, radio_addr_));
  transport_->send(core::civ::level14ReadFrame(core::civ::kSub14KeySpeed, radio_addr_));
  transport_->send(
      core::civ::level14ReadFrame(core::civ::kSub14BreakInDelay, radio_addr_));
  transport_->send(core::civ::readBreakInFrame(radio_addr_));
  transport_->poll();
}

// ---------------- Set Mode 菜单项 ----------------

void RadioSession::readMenuItem(uint8_t group, uint8_t item) {
  transport_->send(core::civ::menuReadFrame(group, item, radio_addr_));
  transport_->poll();
}

void RadioSession::writeMenuItem(uint8_t group, uint8_t item,
                                 std::span<const uint8_t> value) {
  transport_->send(core::civ::menuWriteFrame(group, item, value, radio_addr_));
  transport_->send(core::civ::menuReadFrame(group, item, radio_addr_));
  transport_->poll();
}

// ---------------- 记忆信道 ----------------

void RadioSession::readMemoryChannel(int group, int channel) {
  if (group < 0 || group > 99 || channel < 0 || channel > 99) {
    qWarning() << "readMemoryChannel out of range: group" << group << "channel" << channel;
    return;
  }
  transport_->send(core::civ::readMemoryChannelFrame(group, channel, radio_addr_));
  transport_->poll();
}

void RadioSession::writeMemoryChannel(const core::civ::MemoryChannel& mem) {
  // group 必须显式给（IC-705 分组记忆；上游口径：缺失直接拒，不静默写 group 0）
  if (mem.group < 0 || mem.group > 99 || mem.channel < 0 || mem.channel > 99) {
    qWarning() << "writeMemoryChannel out of range: group" << mem.group
               << "channel" << mem.channel;
    return;
  }
  const auto frame = core::civ::writeMemoryChannelFrame(mem, radio_addr_);
  if (frame.empty()) {
    // 帧构造器本地校验失败（会遭电台 NAK 的取值），不发送
    qWarning() << "writeMemoryChannel: invalid channel content refused locally";
    return;
  }
  transport_->send(frame);
  transport_->send(core::civ::readMemoryChannelFrame(mem.group, mem.channel, radio_addr_));
  transport_->poll();
}

void RadioSession::selectMemoryGroup(int group) {
  if (group < 0 || group > 99) {
    qWarning() << "selectMemoryGroup out of range:" << group;
    return;
  }
  transport_->send(core::civ::selectMemoryGroupFrame(group, radio_addr_));
  transport_->poll();
  core::RadioState s = store_.snapshot();
  s.memory_group = group;
  s.last_update_ms = nowMs();
  store_.update(s);
  emit stateChanged();
}

void RadioSession::selectMemoryChannel(int channel) {
  if (channel < 0 || channel > 99) {
    qWarning() << "selectMemoryChannel out of range:" << channel;
    return;
  }
  transport_->send(core::civ::selectMemoryChannelFrame(channel, radio_addr_));
  transport_->poll();
  core::RadioState s = store_.snapshot();
  s.memory_index = channel;
  s.last_update_ms = nowMs();
  store_.update(s);
  emit stateChanged();
}

void RadioSession::sendPtt(bool on) {
  if (last_ptt_sent_ == on) return;
  transport_->send(core::civ::pttFrame(on, radio_addr_));
  transport_->poll();
  last_ptt_sent_ = on;
}

}  // namespace radio::app
