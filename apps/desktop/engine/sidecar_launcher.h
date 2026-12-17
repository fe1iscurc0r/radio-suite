// SPDX-License-Identifier: AGPL-3.0-or-later
// WO-275 §17 W7.5a：rigplane sidecar 生命周期壳（QProcess 拉起 + /healthz 探测 + 回收）。
//
// 判定全在 sidecar_plan 的纯函数里；这里只负责把事件如实翻成状态机。
// 两条硬纪律：
//   1) 不静默——进程崩、探测超时、响应畸形，都要带原因落到 Failed；
//   2) 不假装拥有——attach 模式（program 留空）绝不 kill 别人的进程。
#pragma once

#include <QNetworkAccessManager>
#include <QObject>
#include <QProcess>
#include <QString>
#include <QTimer>

#include "engine/sidecar_plan.h"

namespace radio::engine {

class SidecarLauncher : public QObject {
  Q_OBJECT
 public:
  enum class State { Idle, Starting, Ready, Failed, Stopping };
  Q_ENUM(State)

  explicit SidecarLauncher(QObject* parent = nullptr);

  void configure(const SidecarSpec& spec);
  const SidecarSpec& spec() const { return spec_; }

  // 幂等：Ready/Starting 期间重复 start() 无副作用。
  void start();
  // 只回收自己拉起的进程；attach 模式仅停探测。
  void stop();

  State state() const { return state_; }
  QString version() const { return version_; }
  QString lastError() const { return last_error_; }
  // 我们是否拥有子进程（attach 模式为 false）
  bool ownsProcess() const { return owns_proc_; }

 signals:
  void stateChanged(radio::engine::SidecarLauncher::State state,
                    const QString& detail);

 private:
  void setState(State s, const QString& detail);
  void pollOnce();
  void probeDeadline();

  SidecarSpec spec_;
  QProcess proc_;
  QNetworkAccessManager nam_;
  QTimer poll_;
  QTimer deadline_;
  State state_ = State::Idle;
  QString version_;
  QString last_error_;
  bool owns_proc_ = false;
};

}  // namespace radio::engine
