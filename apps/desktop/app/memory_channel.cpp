// SPDX-License-Identifier: AGPL-3.0-or-later
#include "app/i18n.h"
#include "app/memory_channel.h"

#include "ui_common/theme.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

#include <algorithm>

#include "session/session.h"
#include "app/touch_dialog.h"

namespace radio::app {

MemoryChannelDialog::MemoryChannelDialog(RadioSession* session, QWidget* parent)
    : QDialog(parent), session_(session) {
  setWindowTitle("Memory Channel — 记忆信道");
  setMinimumWidth(440);

  auto* root = new QVBoxLayout(this);
  auto* form = new QFormLayout();

  group_ = new QSpinBox(this);
  group_->setObjectName("mem_group");
  group_->setRange(0, 99);
  group_->setValue(1);
  form->addRow("记忆组", group_);

  channel_ = new QSpinBox(this);
  channel_->setObjectName("mem_channel");
  channel_->setRange(0, 99);
  channel_->setValue(1);
  form->addRow("信道", channel_);

  freq_mhz_ = new QDoubleSpinBox(this);
  freq_mhz_->setObjectName("mem_freq");
  freq_mhz_->setRange(0.1, 1450.0);
  freq_mhz_->setDecimals(6);
  freq_mhz_->setValue(14.27);
  form->addRow("频率 (MHz)", freq_mhz_);

  mode_ = new QComboBox(this);
  mode_->setObjectName("mem_mode");
  for (radio::core::civ::Mode m : {radio::core::civ::Mode::LSB,
                                   radio::core::civ::Mode::USB,
                                   radio::core::civ::Mode::AM,
                                   radio::core::civ::Mode::CW,
                                   radio::core::civ::Mode::RTTY,
                                   radio::core::civ::Mode::FM,
                                   radio::core::civ::Mode::WFM})
    mode_->addItem(radio::core::civ::modeName(m), static_cast<int>(m));
  mode_->setCurrentIndex(1);  // USB
  form->addRow("模式", mode_);

  filter_ = new QSpinBox(this);
  filter_->setObjectName("mem_filter");
  filter_->setRange(0, 3);
  filter_->setValue(1);
  form->addRow("滤波器", filter_);

  duplex_ = new QComboBox(this);
  duplex_->setObjectName("mem_duplex");
  duplex_->addItem("OFF", 0);
  duplex_->addItem("DUP-", 1);
  duplex_->addItem("DUP+", 2);
  form->addRow("双工", duplex_);

  offset_khz_ = new QDoubleSpinBox(this);
  offset_khz_->setObjectName("mem_offset");
  offset_khz_->setRange(0.0, 39.99);  // 100 Hz 步进；3 字节 BCD 上限
  offset_khz_->setDecimals(2);
  offset_khz_->setSingleStep(0.1);
  offset_khz_->setSuffix(" kHz");
  form->addRow("差频", offset_khz_);

  dtcs_ = new QSpinBox(this);
  dtcs_->setObjectName("mem_dtcs");
  dtcs_->setRange(0, 777);
  dtcs_->setValue(23);  // 0 = 未设 → 电台默认 023
  form->addRow("DTCS 码", dtcs_);

  data_mode_ = new QSpinBox(this);
  data_mode_->setObjectName("mem_data");
  data_mode_->setRange(0, 1);
  form->addRow("DATA", data_mode_);

  tone_mode_ = new QSpinBox(this);
  tone_mode_->setObjectName("mem_tone");
  tone_mode_->setRange(0, 15);
  form->addRow("Tone", tone_mode_);

  name_ = new QLineEdit(this);
  name_->setObjectName("mem_name");
  name_->setMaxLength(16);
  name_->setPlaceholderText("≤16 可打印 ASCII");
  form->addRow("名称", name_);
  root->addLayout(form);

  auto* hint = new QLabel(
      "0x1A 0x00 读/写：地址 = 组(2B BCD)+信道(2B BCD)；记录 = select + 47 字节块×2 + "
      "16 字节名（2026-10-28 真机捕获核对）。组/信道均 0-99，组必须显式给。",
      this);
  hint->setStyleSheet(radio::app::theme::qssFaint());
  hint->setWordWrap(true);
  root->addWidget(hint);

  readback_ = new QLabel("—", this);
  readback_->setObjectName("mem_readback");
  readback_->setStyleSheet(radio::app::theme::qssAccent());
  readback_->setWordWrap(true);
  root->addWidget(readback_);

  auto* buttons = new QDialogButtonBox(this);
  auto* read = buttons->addButton("读取", QDialogButtonBox::ActionRole);
  auto* write = buttons->addButton("写入", QDialogButtonBox::ActionRole);
  auto* sel_group = buttons->addButton("选组", QDialogButtonBox::ActionRole);
  auto* sel_ch = buttons->addButton("选信道", QDialogButtonBox::ActionRole);
  read->setObjectName("mem_read");
  write->setObjectName("mem_write");
  buttons->addButton(QDialogButtonBox::Close);
  root->addWidget(buttons);

  connect(read, &QPushButton::clicked, this, &MemoryChannelDialog::readChannel);
  connect(write, &QPushButton::clicked, this, &MemoryChannelDialog::writeChannel);
  connect(sel_group, &QPushButton::clicked, this,
          [this] { session_->selectMemoryGroup(group_->value()); });
  connect(sel_ch, &QPushButton::clicked, this,
          [this] { session_->selectMemoryChannel(channel_->value()); });
  connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
  connect(session_, &RadioSession::stateChanged, this,
          &MemoryChannelDialog::syncFromState);

  radio::app::touch::fitDialog(this);
}

void MemoryChannelDialog::readChannel() {
  pending_channel_ = channel_->value();
  apply_pending_ = true;
  session_->readMemoryChannel(group_->value(), pending_channel_);
  syncFromState();
}

void MemoryChannelDialog::writeChannel() {
  radio::core::civ::MemoryChannel m;
  m.group = group_->value();
  m.channel = channel_->value();
  m.freq_hz = static_cast<uint64_t>(freq_mhz_->value() * 1e6 + 0.5);
  m.mode = static_cast<radio::core::civ::Mode>(mode_->currentData().toInt());
  m.filter = filter_->value();
  m.duplex = duplex_->currentData().toInt();
  m.duplex_offset_hz = static_cast<uint32_t>(offset_khz_->value() * 1000.0 + 0.5);
  m.dtcs_code = dtcs_->value();
  m.data_mode = data_mode_->value();
  m.tone_mode = tone_mode_->value();
  m.name = name_->text().toStdString();
  pending_channel_ = m.channel;
  apply_pending_ = true;
  session_->writeMemoryChannel(m);
  syncFromState();
}

void MemoryChannelDialog::syncFromState() {
  if (!apply_pending_) return;
  const auto s = session_->store().snapshot();
  if (!s.memory_channel) {
    readback_->setText("回读：尚无信道内容（未读取或电台 NAK）");
    return;
  }
  const auto& m = *s.memory_channel;
  if (m.channel != pending_channel_) return;
  apply_pending_ = false;
  readback_->setText(
      QString(radio::app::I18n::t("回读：G%1 CH%2 %3 · %4 · filter %5 · DUP %6 · DATA %7 · Tone %8 · DTCS %9 · %10"))
          .arg(m.group)
          .arg(m.channel)
          .arg(m.freq_hz / 1e6, 0, 'f', 6)
          .arg(radio::core::civ::modeName(m.mode))
          .arg(m.filter)
          .arg(m.duplex)
          .arg(m.data_mode)
          .arg(m.tone_mode)
          .arg(m.dtcs_code)
          .arg(QString::fromStdString(m.name)));

  // 回读后把内容灌回表单（写后确认也是同一路径）
  freq_mhz_->setValue(m.freq_hz / 1e6);
  mode_->setCurrentIndex(mode_->findData(static_cast<int>(m.mode)));
  filter_->setValue(m.filter);
  duplex_->setCurrentIndex(std::max(0, duplex_->findData(m.duplex)));
  offset_khz_->setValue(m.duplex_offset_hz / 1000.0);
  dtcs_->setValue(m.dtcs_code);
  data_mode_->setValue(m.data_mode);
  tone_mode_->setValue(m.tone_mode);
  if (!m.name.empty()) name_->setText(QString::fromStdString(m.name));
}

}  // namespace radio::app
