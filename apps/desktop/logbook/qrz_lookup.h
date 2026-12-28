// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · logbook/qrz_lookup.h — QRZ.com 呼号内查（XML Callbook API）
//
// 流程（QRZ 官方 XML 服务）：① userid/password 换 <Session><Key>；②
// session+callsign 查号码。Key 在客户端实例里缓存，服务端报会话失效自动
// 重登一次。解析 parseQrzXml/qrzSessionKey 为纯函数（QXmlStreamReader，
// 零网络单测）。未配置账号时工作台退回浏览器跳转（原行为）。
#pragma once

#include <QNetworkAccessManager>
#include <QObject>
#include <QString>
#include <QUrl>

namespace radio::logbook {

struct QrzInfo {
  bool ok = false;
  QString error;  // 服务端 <Error> 原文或网络错误
  QString call, name, qth, state, country, grid, dxcc;
  QString email, class_, image, bio;
};

// 纯解析：查号响应 → QrzInfo（含 <Error> 失败态；无 Callsign 节点=未命中）。
QrzInfo parseQrzXml(const QByteArray& xml);
// 纯解析：认证响应里取会话 Key（无则空）。
QString qrzSessionKey(const QByteArray& xml);

class QrzClient : public QObject {
  Q_OBJECT
 public:
  QrzClient(QString userid, QString password, QObject* parent = nullptr);

  // 异步查呼号，结果经 resultReady 回（同一实例串行使用）。
  void lookup(const QString& call);

 signals:
  void resultReady(const radio::logbook::QrzInfo& info);

 private:
  void authenticate(bool retried);
  void lookupWithSession(bool retried);
  void fail(const QString& message);

  QNetworkAccessManager nam_;
  QString userid_, password_, session_key_, pending_call_;
};

}  // namespace radio::logbook
