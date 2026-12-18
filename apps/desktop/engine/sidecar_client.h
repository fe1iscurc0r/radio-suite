// SPDX-License-Identifier: AGPL-3.0-or-later
// WO-275 §17 W7.5a 第三刀：sidecar 数据通路客户端。
//
// 语义按 #4340 裁决「只走 rigplane 既有 command path」：
//   - 命令走 WS `/api/v1/ws` 信封 {"type":"cmd","id","name","params"}，
//     响应 {"ok","status","result","id"}（W7.3 实测：command_lifecycle 不推，
//     必须 id 关联；subscribe 是 scope 通道的事，与状态无关）。
//   - 状态读走 REST `/api/v1/state` **快照**。WS 的 state_update 是 delta
//     编码，v1 不啃 delta——键路径实测（真 3.6.5 + mock，2026-12-17）：
//     `main.freqHz` / `main.mode` / `ptt`。
// 纯函数（信封拼装、快照解析、响应关联）都在这里，QWebSocket 只是壳。
#pragma once

#include <QByteArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QObject>
#include <QString>
#include <QtGlobal>
#include <QWebSocket>

namespace radio::engine {

// ---- 纯函数 -------------------------------------------------------------

// 命令信封：name/params 合法性由上游 _COMMANDS 把关，这里只管拼形状。
// params 里的键名必须与上游 handler 逐字一致（如 set_freq 的 "freq"）。
QByteArray sidecarCommandEnvelope(const QString& id, const QString& name,
                                  const QJsonObject& params);

struct SidecarStateSnapshot {
  bool ok = false;
  quint64 freq_hz = 0;
  QString mode;
  bool ptt = false;
  QString reason;  // !ok 时必填
};

// 解析 /api/v1/state 快照。只取面板要的三样；缺键算 ok=false 并说明缺哪个。
SidecarStateSnapshot parseSidecarState(const QByteArray& body);

struct SidecarReply {
  bool ok = false;
  QString status;   // "response" / "nak" / ...
  QJsonObject result;
  QString reason;
};

// 关联响应：id 匹配才认。nak / 畸形 / id 不符都要能区分。
SidecarReply parseSidecarReply(const QByteArray& body, const QString& expected_id);

// ---- 客户端壳 -----------------------------------------------------------

class SidecarClient : public QObject {
  Q_OBJECT
 public:
  explicit SidecarClient(QObject* parent = nullptr);

  // host/port 来自 SidecarSpec 同一处口径。真实 sidecar WS 与 HTTP 同端口；
  // 测试用假服务时可分开（http_port 覆盖，默认与 port 相同）。
  void connectTo(const QString& host, quint16 port, quint16 http_port = 0);
  void disconnectFromSidecar();
  bool isConnected() const { return ws_.isValid(); }

  // 命令（connectTo 成功后可用）；id 自动递增，reply 按 id 关联
  void setFreqHz(quint64 hz);
  void setPtt(bool on);
  // 状态快照（REST，不依赖 WS）；timeout_ms 供测试注入短超时
  void fetchState(int timeout_ms = 5000);

  QString helloVersion() const { return hello_version_; }
  int helloCapabilities() const { return hello_caps_; }
  quint64 nextCommandId();

 signals:
  void helloReceived(QString version, int proto, int capabilities);
  void commandReply(QString id, bool ok, QString status, QJsonObject result);
  void stateFetched(radio::engine::SidecarStateSnapshot snapshot);
  void linkClosed(QString reason);

 private:
  void onText(const QString& text);
  QWebSocket ws_;
  QNetworkAccessManager nam_;
  QString host_;
  quint16 port_ = 0;
  quint16 http_port_ = 0;
  QString hello_version_;
  int hello_caps_ = 0;
  int proto_ = 0;
  quint64 id_seq_ = 0;
};

}  // namespace radio::engine
