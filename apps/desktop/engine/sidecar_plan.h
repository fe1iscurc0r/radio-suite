// SPDX-License-Identifier: AGPL-3.0-or-later
// WO-275 §17 W7.5a：rigplane sidecar 的启动计划与探测解析（纯逻辑，可离线断言）。
//
// 本仓此前**没有** rigplane 的启动与生命周期管理：apps/spike 只连已在 :8490
// 跑着的外部 sidecar。这一层补齐「拉起 → 探健康 → 交版本 → 回收」，
// 把可测的部分（命令行拼装、/healthz 解析、超时/重试判定）全留在纯函数里，
// QProcess/QNetwork 只是薄壳。版本是否达标由 apps/spike 的 sidecar_compat 判
// （已单测），这里只负责如实报出，不擅自降级、不静默。
#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>
#include <QtGlobal>

namespace radio::engine {

struct SidecarSpec {
  // 解释器路径；留空 = attach 模式（不拉进程，只探测已在跑的 sidecar）。
  QString program;
  // 进程级参数，例：{"-m","rigplane","--backend","rigctld","--model","IC-705"}
  QStringList base_args;
  QString host = QStringLiteral("127.0.0.1");
  quint16 port = 8490;
  // 3.6.5 实测约 12.6s 开 /healthz；给冷启动 + 慢盘留足余量
  int health_deadline_ms = 45000;
  int poll_interval_ms = 500;
};

// `web` 子命令 + 监听地址/端口。地址拼装规则实测自 rigplane 3.6.5 --help
// （--listen WEB_HOST / --port WEB_PORT），不改上游语义。
QStringList sidecarWebArgs(const SidecarSpec& spec);

// 健康端点：实测 3.6.5 的 /healthz 回 {"status":"ok","pid":…,"version":"3.6.5"}
QString sidecarHealthUrl(const SidecarSpec& spec);

struct Healthz {
  bool ok = false;
  QString version;
  int pid = 0;
  QString reason;  // 不 ok 时必填：说清是形状不对还是状态非 ok
};

// 解析 /healthz 响应体。非 JSON / 缺字段 / status!=ok 都算不就绪，
// 各自给可区分的 reason——不许把"解析失败"报成"还没起来"。
Healthz parseHealthz(const QByteArray& body);

}  // namespace radio::engine
