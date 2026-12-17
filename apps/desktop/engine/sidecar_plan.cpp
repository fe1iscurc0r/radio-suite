// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · apps/desktop/engine/sidecar_plan.cpp
#include "engine/sidecar_plan.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>

namespace radio::engine {

QStringList sidecarWebArgs(const SidecarSpec& spec) {
  QStringList args = spec.base_args;
  args << QStringLiteral("web")
       << QStringLiteral("--listen") << spec.host
       << QStringLiteral("--port") << QString::number(spec.port);
  return args;
}

QString sidecarHealthUrl(const SidecarSpec& spec) {
  return QStringLiteral("http://%1:%2/healthz").arg(spec.host).arg(spec.port);
}

Healthz parseHealthz(const QByteArray& body) {
  Healthz h;
  QJsonParseError err{};
  const QJsonDocument doc = QJsonDocument::fromJson(body, &err);
  if (err.error != QJsonParseError::NoError || !doc.isObject()) {
    h.reason = QStringLiteral("healthz 响应不是 JSON 对象");
    return h;
  }
  const QJsonObject o = doc.object();
  const QJsonValue status = o.value(QStringLiteral("status"));
  if (!status.isString()) {
    h.reason = QStringLiteral("healthz 缺 status 字段");
    return h;
  }
  if (status.toString() != QLatin1String("ok")) {
    h.reason = QStringLiteral("healthz status=%1（非 ok）").arg(status.toString());
    return h;
  }
  h.ok = true;
  const QJsonValue v = o.value(QStringLiteral("version"));
  if (v.isString()) h.version = v.toString();
  const QJsonValue p = o.value(QStringLiteral("pid"));
  if (p.isDouble()) h.pid = p.toInt();
  return h;
}

}  // namespace radio::engine
