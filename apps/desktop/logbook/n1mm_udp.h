// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · logbook/n1mm_udp.h — N1MM+ UDP 广播互操作（硬差距④）
//
// 不造竞赛模块，做互操作：收——监听 N1MM 的 contactinfo/contactreplace
// （默认 12060，SO_REUSEADDR 共享，官方对开发者明示的做法），解析后可落入
// HamLog（去重键 = 呼号+日期+时间）；发——把本机记录的 QSO 组回
// <contactinfo> 广播给网络里其它 N1MM/消费端。
// 字段与单位按官方文档（频率=10Hz 整数，如 352519=3.525190MHz；band 为
// MHz 短串 "3.5"/"14"，本地分隔符可能为逗号——收向容错，发向固定点号）。
#pragma once

#include <QObject>
#include <QString>
#include <QUdpSocket>
#include <QVector>

#include "logbook/logbook.h"

namespace radio::logbook {

struct N1mmContact {
  enum class Kind { Info, Replace, Delete };
  Kind kind = Kind::Info;
  QString call, mycall, mode, band;      // band: N1MM 原样短串
  double freq_khz = 0.0;                 // 由 rxfreq/txfreq(10Hz) 换算
  QString rst_sent, rst_rcvd;            // snt / rcv
  QString name, qth, comment, gridsquare;
  QString timestamp;                     // "2020-01-17 16:43:38"（UTC 惯例）
  QString id;                            // 32B GUID（原样保留）

  // 落 HamLog 的映射（Delete 不映射）。date/time 拆自 timestamp。
  Qso toQso() const;
};

// 纯解析：一个数据报（可能串发包/replace/delete 混排）→ 条目序列。
QVector<N1mmContact> parseN1mmDatagram(const QByteArray& datagram);

// 纯构造：QSO → <contactinfo> XML（UTF-8，与 N1MM 字段名对齐）。
QByteArray buildContactInfo(const Qso& qso, const QString& station_call);

// 收：绑定端口（默认 12060），ReuseAddress 共享。
class N1mmListener : public QObject {
  Q_OBJECT
 public:
  explicit N1mmListener(QObject* parent = nullptr);
  bool start(quint16 port, QString* error);
  void stop();
  bool listening() const;

 signals:
  // kind==Delete 时仅 call+timestamp 有效（上层可忽略或做删除联动）
  void contactReceived(const radio::logbook::N1mmContact& c);

 private:
  QUdpSocket sock_;
};

// 发：向 hosts（"ip:port" 逗号分隔，port 缺省 12060）广播 contactinfo。
class N1mmBroadcaster : public QObject {
  Q_OBJECT
 public:
  explicit N1mmBroadcaster(QObject* parent = nullptr);
  // hosts 空 → 功能关（send 直接 false，不建 socket）
  void setHosts(const QString& hosts);
  bool enabled() const { return !targets_.isEmpty(); }
  bool send(const Qso& qso, const QString& station_call, QString* error);

 private:
  struct Target { QString host; quint16 port; };
  QVector<Target> targets_;
  QUdpSocket sock_;
};

}  // namespace radio::logbook
