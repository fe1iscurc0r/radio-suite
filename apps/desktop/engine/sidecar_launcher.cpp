// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · apps/desktop/engine/sidecar_launcher.cpp
#include "engine/sidecar_launcher.h"

#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrl>

namespace radio::engine {
namespace {
constexpr int kKillWaitMs = 2000;
}

SidecarLauncher::SidecarLauncher(QObject* parent) : QObject(parent) {
  poll_.setTimerType(Qt::CoarseTimer);
  deadline_.setSingleShot(true);
  connect(&poll_, &QTimer::timeout, this, &SidecarLauncher::pollOnce);
  connect(&deadline_, &QTimer::timeout, this, &SidecarLauncher::probeDeadline);

  connect(&proc_, &QProcess::errorOccurred, this,
          [this](QProcess::ProcessError e) {
            if (state_ != State::Starting && state_ != State::Ready) return;
            if (e == QProcess::FailedToStart) {
              // macOS/Linux 上 start() 的失败是异步派发的（Windows 同步，见 start()
              // 内的快速路径）：进程压根不存在，谈不上所有权，也没有可等的端点
              // ——停掉探测直接判死，与同步路径语义一致。
              owns_proc_ = false;
              poll_.stop();
              deadline_.stop();
            }
            setState(State::Failed,
                     e == QProcess::FailedToStart
                         ? QStringLiteral("sidecar 进程无法启动：%1（program=%2）")
                               .arg(proc_.errorString(), spec_.program)
                         : QStringLiteral("sidecar 进程错误：%1").arg(proc_.errorString()));
          });

  connect(&proc_, &QProcess::finished, this,
          [this](int code, QProcess::ExitStatus status) {
            if (state_ == State::Stopping) {
              owns_proc_ = false;
              poll_.stop();
              deadline_.stop();
              setState(State::Idle, QStringLiteral("已回收（exit=%1）").arg(code));
              return;
            }
            if (state_ != State::Starting && state_ != State::Ready) return;
            owns_proc_ = false;
            poll_.stop();
            deadline_.stop();
            setState(State::Failed,
                     QStringLiteral("sidecar 进程提前退出：code=%1 status=%2")
                         .arg(code)
                         .arg(status == QProcess::CrashExit ? QStringLiteral("崩溃")
                                                            : QStringLiteral("正常返回")));
          });
}

void SidecarLauncher::configure(const SidecarSpec& spec) {
  if (state_ == State::Starting || state_ == State::Ready) {
    // 运行中改配置是误用：不悄悄重启，显式拒绝。
    last_error_ = QStringLiteral("运行中不可改配置，请先 stop()");
    return;
  }
  spec_ = spec;
}

void SidecarLauncher::start() {
  if (state_ == State::Starting || state_ == State::Ready) return;
  version_.clear();
  last_error_.clear();

  if (spec_.program.isEmpty()) {
    owns_proc_ = false;  // attach 模式：只探测，绝不回收别人的进程
  } else {
    proc_.setProgram(spec_.program);
    proc_.setArguments(sidecarWebArgs(spec_));
    proc_.setProcessChannelMode(QProcess::ForwardedChannels);
    owns_proc_ = true;
    proc_.start();
    if (proc_.error() == QProcess::FailedToStart) {
      owns_proc_ = false;
      setState(State::Failed,
               QStringLiteral("sidecar 进程无法启动：%1（program=%2）")
                   .arg(proc_.errorString(), spec_.program));
      return;
    }
  }

  setState(State::Starting,
           owns_proc_ ? QStringLiteral("等待 /healthz（已拉起进程）")
                      : QStringLiteral("等待 /healthz（attach 已有 sidecar）"));
  poll_.start(spec_.poll_interval_ms);
  deadline_.start(spec_.health_deadline_ms);
  pollOnce();  // 不等第一个 tick，省一个轮询周期
}

void SidecarLauncher::stop() {
  poll_.stop();
  deadline_.stop();
  if (!owns_proc_ || state_ == State::Idle) {
    owns_proc_ = false;
    setState(State::Idle, QStringLiteral("已停止探测（未拥有进程）"));
    return;
  }
  setState(State::Stopping, QStringLiteral("正在回收 sidecar 进程"));
  proc_.terminate();
  if (!proc_.waitForFinished(5000)) {
    proc_.kill();
    proc_.waitForFinished(kKillWaitMs);
  }
  owns_proc_ = false;
  setState(State::Idle, QStringLiteral("已停止"));
}

void SidecarLauncher::pollOnce() {
  if (state_ != State::Starting) return;
  if (nam_.findChild<QNetworkReply*>(QStringLiteral("healthz-probe"))) return;  // 单飞

  QNetworkRequest req{QUrl(sidecarHealthUrl(spec_))};
  req.setTransferTimeout(spec_.poll_interval_ms * 2);
  auto* reply = nam_.get(req);
  reply->setObjectName(QStringLiteral("healthz-probe"));
  connect(reply, &QNetworkReply::finished, this, [this, reply]() {
    reply->deleteLater();
    if (state_ != State::Starting) return;
    if (reply->error() != QNetworkReply::NoError) {
      // 还没开门是常态（connection refused）：记原因继续等，别报成失败。
      last_error_ = QStringLiteral("探测未就绪：%1").arg(reply->errorString());
      return;
    }
    const Healthz h = parseHealthz(reply->readAll());
    if (!h.ok) {
      last_error_ = h.reason;
      return;
    }
    poll_.stop();
    deadline_.stop();
    version_ = h.version;
    if (version_.isEmpty()) {
      // status=ok 但不带版本：如实说，让调用方用 sidecar_compat 决定。
      setState(State::Ready, QStringLiteral("sidecar 就绪，但 /healthz 未报版本"));
    } else {
      setState(State::Ready, QStringLiteral("sidecar 就绪：rigplane %1").arg(version_));
    }
  });
}

void SidecarLauncher::probeDeadline() {
  if (state_ != State::Starting) return;
  poll_.stop();
  QString reason = QStringLiteral("/healthz 在 %1 ms 内未就绪").arg(spec_.health_deadline_ms);
  if (!last_error_.isEmpty()) reason += QStringLiteral("（最后原因：%1）").arg(last_error_);
  setState(State::Failed, reason);
}

void SidecarLauncher::setState(State s, const QString& detail) {
  state_ = s;
  if (s == State::Failed) last_error_ = detail;
  emit stateChanged(s, detail);
}

}  // namespace radio::engine
