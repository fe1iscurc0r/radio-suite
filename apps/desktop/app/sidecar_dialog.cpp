// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · apps/desktop/app/sidecar_dialog.cpp
#include "app/sidecar_dialog.h"

#include <QCheckBox>
#include <QCloseEvent>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>
#include <QVBoxLayout>

#include "engine/sidecar_compat.h"
#include "ui_common/app_settings.h"

namespace radio::app {
namespace {
constexpr char kKeyPython[] = "engine/rigplane_python";
constexpr char kKeyArgs[] = "engine/rigplane_args";
constexpr char kKeyPort[] = "engine/port";
constexpr char kKeyAttach[] = "engine/attach";

const char* stateText(radio::engine::SidecarLauncher::State s) {
  using St = radio::engine::SidecarLauncher::State;
  switch (s) {
    case St::Starting: return "启动中";
    case St::Ready: return "就绪";
    case St::Failed: return "失败";
    case St::Stopping: return "回收中";
    case St::Idle: break;
  }
  return "未启动";
}
}  // namespace

radio::engine::SidecarSpec sidecarSpecFromFields(const QString& program,
                                                 const QString& base_args,
                                                 quint16 port, bool attach) {
  radio::engine::SidecarSpec spec;
  spec.program = attach ? QString() : program.trimmed();  // attach：口径只有一处
  QStringList parts = base_args.split(QLatin1Char(' '), Qt::SkipEmptyParts);
  spec.base_args = parts;
  spec.port = port;
  return spec;
}

SidecarDialog::SidecarDialog(QWidget* parent) : QDialog(parent) {
  setWindowTitle(QStringLiteral("rigplane sidecar — WO-275 W7.5a"));
  setMinimumWidth(520);
  auto* root = new QVBoxLayout(this);

  root->addWidget(new QLabel(
      "本面板只管起停与健康探测；电台控制仍走既有会话链路。", this));

  program_ = new QLineEdit(this);
  program_->setObjectName(QStringLiteral("program"));
  program_->setPlaceholderText(QStringLiteral("python.exe 或 venv 内解释器全路径"));
  base_args_ = new QLineEdit(this);
  base_args_->setObjectName(QStringLiteral("baseArgs"));
  base_args_->setPlaceholderText(QStringLiteral("-m rigplane --backend rigctld --host 127.0.0.1 --control-port 14532 --model IC-705"));
  port_ = new QSpinBox(this);
  port_->setObjectName(QStringLiteral("port"));
  port_->setRange(1, 65535);
  port_->setValue(8490);
  attach_ = new QCheckBox(QStringLiteral("只连接已在运行的 sidecar（不拉进程、不回收别人的进程）"), this);
  attach_->setObjectName(QStringLiteral("attach"));

  auto* form = new QFormLayout();
  form->addRow(QStringLiteral("解释器"), program_);
  form->addRow(QStringLiteral("进程参数"), base_args_);
  form->addRow(QStringLiteral("端口"), port_);
  form->addRow(QString(), attach_);
  root->addLayout(form);

  start_button_ = new QPushButton(QStringLiteral("启动"), this);
  start_button_->setObjectName(QStringLiteral("start"));
  stop_button_ = new QPushButton(QStringLiteral("停止"), this);
  stop_button_->setObjectName(QStringLiteral("stop"));
  stop_button_->setEnabled(false);
  auto* row = new QHBoxLayout();
  row->addWidget(start_button_);
  row->addWidget(stop_button_);
  row->addStretch(1);
  root->addLayout(row);

  state_label_ = new QLabel(QStringLiteral("未启动"), this);
  state_label_->setObjectName(QStringLiteral("state"));
  version_label_ = new QLabel(QStringLiteral("版本：—"), this);
  version_label_->setObjectName(QStringLiteral("version"));
  warn_label_ = new QLabel(QString(), this);
  warn_label_->setObjectName(QStringLiteral("warn"));
  warn_label_->setWordWrap(true);
  warn_label_->setStyleSheet(QStringLiteral("color:#ff9a3c;"));
  root->addWidget(state_label_);
  root->addWidget(version_label_);
  root->addWidget(warn_label_);

  launcher_ = std::make_unique<radio::engine::SidecarLauncher>(this);
  connect(launcher_.get(), &radio::engine::SidecarLauncher::stateChanged,
          this, &SidecarDialog::onStateChanged);
  connect(start_button_, &QPushButton::clicked, this, &SidecarDialog::onStart);
  connect(stop_button_, &QPushButton::clicked, this, &SidecarDialog::onStop);
  connect(attach_, &QCheckBox::toggled, this, [this](bool on) {
    program_->setEnabled(!on);
    base_args_->setEnabled(!on);
  });

  loadSettings();
}

SidecarDialog::~SidecarDialog() {
  if (launcher_ && launcher_->ownsProcess()) launcher_->stop();  // 不留孤儿
}

void SidecarDialog::loadSettings() {
  QSettings st = radio::ui::appSettings();
  program_->setText(st.value(QLatin1String(kKeyPython)).toString());
  base_args_->setText(st.value(QLatin1String(kKeyArgs),
                               QStringLiteral("-m rigplane --backend rigctld --host 127.0.0.1 --control-port 14532 --model IC-705"))
                          .toString());
  port_->setValue(st.value(QLatin1String(kKeyPort), 8490).toInt());
  attach_->setChecked(st.value(QLatin1String(kKeyAttach), false).toBool());
  program_->setEnabled(!attach_->isChecked());
  base_args_->setEnabled(!attach_->isChecked());
}

void SidecarDialog::saveSettings() {
  QSettings st = radio::ui::appSettings();
  st.setValue(QLatin1String(kKeyPython), program_->text().trimmed());
  st.setValue(QLatin1String(kKeyArgs), base_args_->text().trimmed());
  st.setValue(QLatin1String(kKeyPort), port_->value());
  st.setValue(QLatin1String(kKeyAttach), attach_->isChecked());
}

void SidecarDialog::applyFieldsForTest() {
  launcher_->configure(sidecarSpecFromFields(program_->text(), base_args_->text(),
                                             static_cast<quint16>(port_->value()),
                                             attach_->isChecked()));
}

void SidecarDialog::onStart() {
  saveSettings();
  applyFieldsForTest();
  warn_label_->clear();
  version_label_->setText(QStringLiteral("版本：—"));
  launcher_->start();
  // 不自动启动是硬纪律；此处只应被用户点击到达
  start_button_->setEnabled(false);
  stop_button_->setEnabled(true);
}

void SidecarDialog::onStop() {
  launcher_->stop();
  start_button_->setEnabled(true);
  stop_button_->setEnabled(false);
}

void SidecarDialog::onStateChanged(radio::engine::SidecarLauncher::State state,
                                   const QString& detail) {
  using St = radio::engine::SidecarLauncher::State;
  state_label_->setText(QString::fromUtf8(stateText(state)) +
                        (state == St::Failed ? QStringLiteral("：%1").arg(detail)
                                             : QString()));
  if (state == St::Ready) {
    const QString v = launcher_->version();
    version_label_->setText(v.isEmpty() ? QStringLiteral("版本：sidecar 未上报")
                                        : QStringLiteral("版本：%1").arg(v));
    // 哨兵：不达基线必须显眼，不静默
    const QString warn = radio::engine::sidecarVersionWarning(v);
    warn_label_->setText(warn);
    start_button_->setEnabled(false);
    stop_button_->setEnabled(true);
  } else if (state == St::Failed || state == St::Idle) {
    start_button_->setEnabled(state == St::Idle);
    stop_button_->setEnabled(false);
  }
}

void SidecarDialog::closeEvent(QCloseEvent* event) {
  saveSettings();
  if (launcher_ && launcher_->ownsProcess()) {
    launcher_->stop();  // 关窗即回收：不留孤儿进程
    start_button_->setEnabled(true);
    stop_button_->setEnabled(false);
  }
  QDialog::closeEvent(event);
}

}  // namespace radio::app
