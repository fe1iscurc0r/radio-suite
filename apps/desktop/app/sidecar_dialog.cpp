// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · apps/desktop/app/sidecar_dialog.cpp
#include "app/i18n.h"
#include "app/sidecar_dialog.h"

#include "ui_common/theme.h"

#include <QCheckBox>
#include <QCloseEvent>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>
#include <QVBoxLayout>
#include "app/touch_dialog.h"
#ifdef RADIO_SUITE_HAVE_SIDECAR_WS
#include <QDoubleSpinBox>
#endif

#include "engine/sidecar_compat.h"
#include "ui_common/app_settings.h"

namespace radio::app {
namespace {
constexpr char kKeyPython[] = "engine/rigplane_python";
constexpr char kKeyArgs[] = "engine/rigplane_args";
constexpr char kKeyHost[] = "engine/host";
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
                                                 const QString& host,
                                                 quint16 port, bool attach) {
  radio::engine::SidecarSpec spec;
  spec.program = attach ? QString() : program.trimmed();  // attach：口径只有一处
  spec.base_args = base_args.split(QLatin1Char(' '), Qt::SkipEmptyParts);
  // 空白 host 回落本机：空串会让 URL 变成 http://:8490，探活必然失败且原因难查
  const QString h = host.trimmed();
  spec.host = h.isEmpty() ? QStringLiteral("127.0.0.1") : h;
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
  host_ = new QLineEdit(this);
  host_->setObjectName(QStringLiteral("host"));
  host_->setPlaceholderText(QStringLiteral("127.0.0.1；手机端连局域网另一台机器时填那台的地址"));
  port_ = new QSpinBox(this);
  port_->setObjectName(QStringLiteral("port"));
  port_->setRange(1, 65535);
  port_->setValue(8490);
  attach_ = new QCheckBox(QStringLiteral("只连接已在运行的 sidecar（不拉进程、不回收别人的进程）"), this);
  attach_->setObjectName(QStringLiteral("attach"));

  auto* form = new QFormLayout();
  form->addRow(QStringLiteral("解释器"), program_);
  form->addRow(QStringLiteral("进程参数"), base_args_);
  form->addRow(QStringLiteral("主机"), host_);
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
  warn_label_->setStyleSheet(radio::app::theme::qssWarn());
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

#ifdef RADIO_SUITE_HAVE_SIDECAR_WS
  // ---- 数据通路（第三刀）：sidecar Ready 之后才能连；命令走 WS 既有 command
  // path，状态读 REST 快照。没有 qtwebsockets 的套件里整段不存在，面板只剩起停。
  root->addWidget(new QLabel(QStringLiteral("── 数据通路 ──"), this));
  path_button_ = new QPushButton(QStringLiteral("连接数据通路"), this);
  path_button_->setObjectName(QStringLiteral("pathConnect"));
  path_button_->setEnabled(false);  // sidecar 没就绪就没有可连的通路
  path_label_ = new QLabel(QStringLiteral("未连接"), this);
  path_label_->setObjectName(QStringLiteral("pathState"));
  live_label_ = new QLabel(QStringLiteral("—"), this);
  live_label_->setObjectName(QStringLiteral("live"));
  freq_mhz_ = new QDoubleSpinBox(this);
  freq_mhz_->setObjectName(QStringLiteral("freqMhz"));
  freq_mhz_->setRange(0.03, 500.0);
  freq_mhz_->setDecimals(6);
  freq_mhz_->setSuffix(QStringLiteral(" MHz"));
  freq_apply_ = new QPushButton(QStringLiteral("应用频率"), this);
  freq_apply_->setObjectName(QStringLiteral("freqApply"));
  freq_apply_->setEnabled(false);
  ptt_button_ = new QPushButton(QStringLiteral("PTT"), this);
  ptt_button_->setObjectName(QStringLiteral("pttToggle"));
  ptt_button_->setEnabled(false);
  ptt_button_->setCheckable(true);
  auto* freq_row = new QHBoxLayout();
  freq_row->addWidget(freq_mhz_, 1);
  freq_row->addWidget(freq_apply_);
  freq_row->addWidget(ptt_button_);
  root->addWidget(path_button_);
  root->addWidget(path_label_);
  root->addWidget(live_label_);
  root->addLayout(freq_row);

  connect(path_button_, &QPushButton::clicked, this, [this]() {
    if (client_->isConnected()) onDataDisconnect();
    else onDataConnect();
  });
  connect(freq_apply_, &QPushButton::clicked, this, &SidecarDialog::applyFreq);
  connect(ptt_button_, &QPushButton::clicked, this,
          [this]() { applyPtt(ptt_button_->isChecked()); });

  client_ = std::make_unique<radio::engine::SidecarClient>(this);
  connect(client_.get(), &radio::engine::SidecarClient::helloReceived,
          this, &SidecarDialog::onHello);
  connect(client_.get(), &radio::engine::SidecarClient::commandReply,
          this, &SidecarDialog::onCommandReply);
  connect(client_.get(), &radio::engine::SidecarClient::stateFetched,
          this, &SidecarDialog::onStateFetched);
  connect(client_.get(), &radio::engine::SidecarClient::linkClosed,
          this, &SidecarDialog::onLinkClosed);
#endif

  loadSettings();
  // 手机端本对话框是"连局域网 PC 上的 rigplane"（attach 远端），控件多且要能滚动。
  // 与其余 14 个对话框同口径；不接的话手机上同样会右裁、且没有关闭按钮。
  radio::app::touch::fitDialog(this);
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
  host_->setText(st.value(QLatin1String(kKeyHost), QStringLiteral("127.0.0.1")).toString());
  port_->setValue(st.value(QLatin1String(kKeyPort), 8490).toInt());
  attach_->setChecked(st.value(QLatin1String(kKeyAttach), false).toBool());
  program_->setEnabled(!attach_->isChecked());
  base_args_->setEnabled(!attach_->isChecked());
}

void SidecarDialog::saveSettings() {
  QSettings st = radio::ui::appSettings();
  st.setValue(QLatin1String(kKeyPython), program_->text().trimmed());
  st.setValue(QLatin1String(kKeyArgs), base_args_->text().trimmed());
  st.setValue(QLatin1String(kKeyHost), host_->text().trimmed());
  st.setValue(QLatin1String(kKeyPort), port_->value());
  st.setValue(QLatin1String(kKeyAttach), attach_->isChecked());
}

void SidecarDialog::applyFieldsForTest() {
  launcher_->configure(sidecarSpecFromFields(program_->text(), base_args_->text(),
                                             host_->text(),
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
#ifdef RADIO_SUITE_HAVE_SIDECAR_WS
  if (client_ && client_->isConnected()) onDataDisconnect();
#endif
  launcher_->stop();
  start_button_->setEnabled(true);
  stop_button_->setEnabled(false);
#ifdef RADIO_SUITE_HAVE_SIDECAR_WS
  path_button_->setEnabled(false);
#endif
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
    warn_label_->setText(radio::engine::sidecarVersionWarning(v));
    start_button_->setEnabled(false);
    stop_button_->setEnabled(true);
#ifdef RADIO_SUITE_HAVE_SIDECAR_WS
    path_button_->setEnabled(true);  // 有健康的 sidecar 才有可连的通路
#endif
  } else if (state == St::Failed || state == St::Idle) {
    start_button_->setEnabled(state == St::Idle);
    stop_button_->setEnabled(false);
#ifdef RADIO_SUITE_HAVE_SIDECAR_WS
    // 引擎没了，通路自然断：如实降级，不假装还能发命令
    if (client_ && client_->isConnected()) onDataDisconnect();
    path_button_->setEnabled(false);
#endif
  }
}

#ifdef RADIO_SUITE_HAVE_SIDECAR_WS
// ---- 数据通路（第三刀）--------------------------------------------------

void SidecarDialog::onDataConnect() {
  // 与 launcher 同一 host/port 口径，不另设一套设置键
  client_->connectTo(launcher_->spec().host, launcher_->spec().port);
  path_label_->setText(QStringLiteral("连接中…"));
  path_button_->setText(QStringLiteral("断开数据通路"));
}

void SidecarDialog::onDataDisconnect() {
  if (ptt_on_) {
    // 断通路前先放手：命令通路都要没了还压着 PTT 是危险的
    ptt_on_ = false;
    ptt_button_->setChecked(false);
  }
  client_->disconnectFromSidecar();
  path_label_->setText(QStringLiteral("未连接"));
  path_button_->setText(QStringLiteral("连接数据通路"));
  freq_apply_->setEnabled(false);
  ptt_button_->setEnabled(false);
}

void SidecarDialog::onHello(QString version, int proto, int caps) {
  path_label_->setText(radio::app::I18n::t(QStringLiteral("通路已连：sidecar %1（proto %2，%3 项能力）"))
                           .arg(version)
                           .arg(proto)
                           .arg(caps));
  freq_apply_->setEnabled(true);
  ptt_button_->setEnabled(true);
  refreshState();
}

void SidecarDialog::onCommandReply(QString id, bool ok, QString status,
                                   QJsonObject result) {
  // 命令回执必须可见：nak / 拒绝不能吞
  if (ok) {
    refreshState();  // 下发成功 → 拉快照回显真实状态
  } else {
    path_label_->setText(radio::app::I18n::t(QStringLiteral("命令被拒（id=%1 status=%2 %3）"))
                             .arg(id, status,
                                  result.value(QStringLiteral("error")).toString()));
  }
}

void SidecarDialog::onStateFetched(radio::engine::SidecarStateSnapshot s) {
  if (!s.ok) {
    live_label_->setText(radio::app::I18n::t(QStringLiteral("快照不可用：%1")).arg(s.reason));
    return;
  }
  live_label_->setText(QStringLiteral("%1  %2  PTT %3")
                           .arg(QString::number(s.freq_hz / 1e6, 'f', 6))
                           .arg(s.mode)
                           .arg(s.ptt ? QStringLiteral("ON") : QStringLiteral("off")));
  // 快照是真相：本地按钮状态跟它对齐，别自以为是
  if (ptt_on_ != s.ptt) {
    ptt_on_ = s.ptt;
    ptt_button_->setChecked(s.ptt);
  }
  freq_mhz_->setValue(s.freq_hz / 1e6);
}

void SidecarDialog::onLinkClosed(QString reason) {
  path_label_->setText(radio::app::I18n::t(QStringLiteral("通路断开：%1")).arg(reason));
  path_button_->setText(QStringLiteral("连接数据通路"));
  freq_apply_->setEnabled(false);
  ptt_button_->setEnabled(false);
  if (ptt_on_) {
    ptt_on_ = false;
    ptt_button_->setChecked(false);
  }
}

void SidecarDialog::applyFreq() {
  client_->setFreqHz(static_cast<quint64>(freq_mhz_->value() * 1e6));
}

void SidecarDialog::applyPtt(bool on) {
  ptt_on_ = on;
  client_->setPtt(on);
  // 发送后不本地改显示——等快照回来对齐，别在"以为"和"真实"之间二选一
}

void SidecarDialog::refreshState() { client_->fetchState(); }
#endif  // RADIO_SUITE_HAVE_SIDECAR_WS

void SidecarDialog::closeEvent(QCloseEvent* event) {
  saveSettings();
#ifdef RADIO_SUITE_HAVE_SIDECAR_WS
  if (client_ && client_->isConnected()) onDataDisconnect();
#endif
  if (launcher_ && launcher_->ownsProcess()) {
    launcher_->stop();  // 关窗即回收：不留孤儿进程
    start_button_->setEnabled(true);
    stop_button_->setEnabled(false);
  }
  QDialog::closeEvent(event);
}

}  // namespace radio::app
