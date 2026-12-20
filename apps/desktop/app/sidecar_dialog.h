// SPDX-License-Identifier: AGPL-3.0-or-later
// WO-275 §17 W7.5a 第二刀：主程序的 rigplane sidecar 起停面板。
//
// 纪律（都写成用例钉着）：
//   1) 打开面板**不自动启动**——引擎是用户显式动作，不做"顺手拉一个进程"；
//   2) attach 档（只连已运行的 sidecar）**绝不回收别人的进程**；
//   3) 版本不达基线必须**看得见**（复用 radio::engine::sidecarVersionWarning），
//      不许静默；
//   4) 关窗即回收自己拉起的进程，不留孤儿。
#pragma once

#include <QDialog>

#include <memory>

#include "engine/sidecar_launcher.h"
#ifdef RADIO_SUITE_HAVE_SIDECAR_WS
#include "engine/sidecar_client.h"
#endif

class QCheckBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;
class QDoubleSpinBox;

namespace radio::app {

// 从表单字段拼出启动计划（纯函数，可离线断言）。
// attach=true 时 program 强制置空——口径只有一处，不靠调用方记得。
// host 是 sidecar 的所在主机：本机起停填 127.0.0.1，**手机端只能连局域网里
// 另一台机器上跑着的 rigplane**，故必须是可编辑字段而不是写死 localhost。
[[nodiscard]] radio::engine::SidecarSpec sidecarSpecFromFields(
    const QString& program, const QString& base_args, const QString& host,
    quint16 port, bool attach);

class SidecarDialog : public QDialog {
  Q_OBJECT
 public:
  explicit SidecarDialog(QWidget* parent = nullptr);
  ~SidecarDialog() override;

  // 供测试驱动：不碰真实 rigplane，端口由调用方给假 /healthz 服务
  radio::engine::SidecarLauncher& launcher() { return *launcher_; }
#ifdef RADIO_SUITE_HAVE_SIDECAR_WS
  // 数据通路（第三刀）：Ready 之后才能连；与 launcher 共用同一 host/port 口径
  radio::engine::SidecarClient& client() { return *client_; }
#endif
  void applyFieldsForTest();

 private:
  void loadSettings();
  void saveSettings();
  void onStart();
  void onStop();
  void onStateChanged(radio::engine::SidecarLauncher::State state, const QString& detail);
  void closeEvent(QCloseEvent* event) override;
#ifdef RADIO_SUITE_HAVE_SIDECAR_WS
  void onDataConnect();
  void onDataDisconnect();
  void onHello(QString version, int proto, int caps);
  void onCommandReply(QString id, bool ok, QString status, QJsonObject result);
  void onStateFetched(radio::engine::SidecarStateSnapshot s);
  void onLinkClosed(QString reason);
  void applyFreq();
  void applyPtt(bool on);
  void refreshState();
#endif

  QLineEdit* program_ = nullptr;
  QLineEdit* base_args_ = nullptr;
  QLineEdit* host_ = nullptr;
  QSpinBox* port_ = nullptr;
  QCheckBox* attach_ = nullptr;
  QPushButton* start_button_ = nullptr;
  QPushButton* stop_button_ = nullptr;
  QLabel* state_label_ = nullptr;
  QLabel* version_label_ = nullptr;
  QLabel* warn_label_ = nullptr;
  std::unique_ptr<radio::engine::SidecarLauncher> launcher_;

#ifdef RADIO_SUITE_HAVE_SIDECAR_WS
  // 数据通路段（无 qtwebsockets 的套件里整段不存在，面板只剩起停）
  QPushButton* path_button_ = nullptr;      // 连接/断开数据通路（WS）
  QLabel* path_label_ = nullptr;            // 通路状态一行
  QLabel* live_label_ = nullptr;            // 当前 频率/模式/PTT（来自快照）
  QDoubleSpinBox* freq_mhz_ = nullptr;      // 想设的频率
  QPushButton* freq_apply_ = nullptr;
  QPushButton* ptt_button_ = nullptr;
  std::unique_ptr<radio::engine::SidecarClient> client_;
  bool ptt_on_ = false;
#endif
};

}  // namespace radio::app
