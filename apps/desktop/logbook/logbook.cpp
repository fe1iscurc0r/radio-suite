// SPDX-License-Identifier: AGPL-3.0-or-later
#include "logbook/logbook.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>

#include "ui_common/app_settings.h"

namespace radio::logbook {

// HamLog log 表 18 列（与 hamlog_adapter._LOG_TABLE_COLUMNS 对齐）
namespace {
constexpr const char* kCols[] = {
    "id", "Callsign", "Freq", "Year", "Month", "Day", "Time", "Mode",
    "Power_self", "Power_side", "Rst_self", "Rst_side", "QTH", "Device",
    "QSL_RX", "QSL_SEND", "Remarks", "CreateTime"};

// 建表语句与 hamlog_adapter 的表形状一致；IF NOT EXISTS 是「不碰别人数据」的保证
constexpr const char* kCreateLogTable =
    "CREATE TABLE IF NOT EXISTS log ("
    "id INTEGER PRIMARY KEY AUTOINCREMENT,"
    "Callsign TEXT,Freq REAL,Year INTEGER,Month INTEGER,Day INTEGER,"
    "Time TEXT,Mode TEXT,Power_self TEXT,Power_side TEXT,"
    "Rst_self TEXT,Rst_side TEXT,QTH TEXT,Device TEXT,"
    "QSL_RX TEXT,QSL_SEND TEXT,Remarks TEXT,CreateTime TEXT)";
constexpr const char* kCreateSettingsTable =
    "CREATE TABLE IF NOT EXISTS settings (key TEXT PRIMARY KEY,value TEXT)";
}  // namespace

QString HamLogDb::defaultDbPath() {
#ifdef Q_OS_ANDROID
  // Android 上没有 %APPDATA%，也没有 HamLog 桌面程序：库放在应用自己的可写目录，
  // 可写目录的取法和 app_settings.h 同源（applicationDirPath 是 root 属主的 native
  // 库目录，写不进去，不能当候选）。
  const QString dir = radio::ui::settingsDir();
  if (dir.isEmpty()) return {};
  return QDir(dir).filePath(QStringLiteral("HamLog/Log.db"));
#else
  const QString appdata = qEnvironmentVariable("APPDATA");
  if (appdata.isEmpty()) return {};
  return QDir(appdata).filePath("HamLog/Log.db");
#endif
}

bool HamLogDb::createDatabase(const QString& path, QString* error) {
  if (path.isEmpty()) {
    if (error) *error = QStringLiteral("库路径为空");
    return false;
  }
  QDir().mkpath(QFileInfo(path).absolutePath());
  // 独立连接名：建表要早于任何查询，不能和 radio_logbook 那条复用连接纠缠。
  // 局部 QSqlDatabase 必须在 removeDatabase 之前析构，否则 Qt 会告警。
  const QString conn = QStringLiteral("radio_logbook_init");
  {
    QSqlDatabase db = QSqlDatabase::contains(conn)
                          ? QSqlDatabase::database(conn)
                          : QSqlDatabase::addDatabase("QSQLITE", conn);
    db.setDatabaseName(path);
    if (!db.open()) {
      if (error) *error = "打开失败: " + db.lastError().text();
      return false;
    }
    QSqlQuery q(db);
    if (!q.exec(kCreateLogTable)) {
      if (error) *error = "log 建表失败: " + q.lastError().text();
      return false;
    }
    if (!q.exec(kCreateSettingsTable)) {
      if (error) *error = "settings 建表失败: " + q.lastError().text();
      return false;
    }
    db.close();
  }
  QSqlDatabase::removeDatabase(conn);
  return true;
}

#ifdef Q_OS_ANDROID
bool HamLogDb::ensureLocalDb(QString* error) {
  return createDatabase(defaultDbPath(), error);
}
#endif

HamLogDb::HamLogDb(QString db_path)
    : path_(db_path.isEmpty() ? HamLogDb::defaultDbPath() : db_path) {}

bool HamLogDb::available() const {
  if (path_.isEmpty() || !QFile::exists(path_)) {
    err_ = "HamLog 库不存在: " + path_ + "（先运行一次 HamLog）";
    return false;
  }
  return true;
}

bool HamLogDb::open() const {
  if (!available()) return false;
  // 单连接复用：同名连接即已打开
  const QString conn = "radio_logbook";
  QSqlDatabase db = QSqlDatabase::contains(conn)
                        ? QSqlDatabase::database(conn)
                        : QSqlDatabase::addDatabase("QSQLITE", conn);
  db.setDatabaseName(path_);
  if (!db.open()) {
    err_ = "打开失败: " + db.lastError().text();
    return false;
  }
  return true;
}

QString HamLogDb::myCallsign() const {
  if (!open()) return {};
  QSqlQuery q(QSqlDatabase::database("radio_logbook"));
  q.exec("SELECT value FROM settings WHERE key='my_callsign'");
  return q.next() ? q.value(0).toString() : QString();
}

std::vector<Qso> HamLogDb::recent(int limit) const {
  std::vector<Qso> out;
  if (!open()) return out;
  QSqlQuery q(QSqlDatabase::database("radio_logbook"));
  q.prepare("SELECT id,Callsign,Freq,Year,Month,Day,Time,Mode,Rst_self,Rst_side,"
            "QTH,Device,QSL_RX,QSL_SEND,Remarks,CreateTime "
            "FROM log ORDER BY id DESC LIMIT ?");
  q.addBindValue(limit);
  if (!q.exec()) {
    err_ = "查询失败: " + q.lastError().text();
    return out;
  }
  while (q.next()) {
    Qso r;
    r.id = q.value(0).toLongLong();
    r.callsign = q.value(1).toString();
    r.freq_mhz = q.value(2).toDouble();
    r.year = q.value(3).toInt();
    r.month = q.value(4).toInt();
    r.day = q.value(5).toInt();
    r.time_hhmm = q.value(6).toString();
    r.mode = q.value(7).toString();
    r.rst_sent = q.value(8).toString();
    r.rst_rcvd = q.value(9).toString();
    r.qth = q.value(10).toString();
    r.device = q.value(11).toString();
    r.qsl_rx = q.value(12).toString();
    r.qsl_send = q.value(13).toString();
    r.remarks = q.value(14).toString();
    r.create_time = q.value(15).toString();
    out.push_back(std::move(r));
  }
  return out;
}

namespace {
// SELECT 列序（多处共用）：16 列
constexpr const char* kSelectCols =
    "SELECT id,Callsign,Freq,Year,Month,Day,Time,Mode,Rst_self,"
    "Rst_side,QTH,Device,QSL_RX,QSL_SEND,Remarks,CreateTime ";
Qso rowToQso(const QSqlQuery& q) {
  Qso r;
  r.id = q.value(0).toLongLong();
  r.callsign = q.value(1).toString();
  r.freq_mhz = q.value(2).toDouble();
  r.year = q.value(3).toInt();
  r.month = q.value(4).toInt();
  r.day = q.value(5).toInt();
  r.time_hhmm = q.value(6).toString();
  r.mode = q.value(7).toString();
  r.rst_sent = q.value(8).toString();
  r.rst_rcvd = q.value(9).toString();
  r.qth = q.value(10).toString();
  r.device = q.value(11).toString();
  r.qsl_rx = q.value(12).toString();
  r.qsl_send = q.value(13).toString();
  r.remarks = q.value(14).toString();
  r.create_time = q.value(15).toString();
  return r;
}
}  // namespace

std::vector<Qso> HamLogDb::search(const QString& keyword, int limit) const {
  std::vector<Qso> out;
  if (!open()) return out;
  QSqlQuery q(QSqlDatabase::database("radio_logbook"));
  if (keyword.trimmed().isEmpty()) {
    q.prepare(QString(kSelectCols) +
              "FROM log ORDER BY Year DESC, Month DESC, Day DESC, Time DESC LIMIT ?");
    q.addBindValue(limit);
  } else {
    // 原版语义（AutoDeal.search）：Callsign/QTH/Device/Remarks 四字段 %kw% 模糊
    const QString pattern = "%" + keyword.trimmed() + "%";
    q.prepare(QString(kSelectCols) +
              "FROM log WHERE Callsign LIKE ? OR QTH LIKE ? OR Device LIKE ? "
              "OR Remarks LIKE ? "
              "ORDER BY Year DESC, Month DESC, Day DESC, Time DESC LIMIT ?");
    q.addBindValue(pattern);
    q.addBindValue(pattern);
    q.addBindValue(pattern);
    q.addBindValue(pattern);
    q.addBindValue(limit);
  }
  if (!q.exec()) {
    err_ = "搜索失败: " + q.lastError().text();
    return out;
  }
  while (q.next()) out.push_back(rowToQso(q));
  return out;
}

std::optional<Qso> HamLogDb::getById(int64_t id) const {
  if (!open()) return std::nullopt;
  QSqlQuery q(QSqlDatabase::database("radio_logbook"));
  q.prepare(QString(kSelectCols) + "FROM log WHERE id=?");
  q.addBindValue(static_cast<qlonglong>(id));
  if (!q.exec() || !q.next()) return std::nullopt;
  return rowToQso(q);
}

bool HamLogDb::update(const Qso& q) {
  if (!open() || q.id == 0) return false;
  QSqlQuery u(QSqlDatabase::database("radio_logbook"));
  u.prepare("UPDATE log SET Callsign=?,Freq=?,Year=?,Month=?,Day=?,Time=?,"
            "Mode=?,Rst_self=?,Rst_side=?,QTH=?,Device=?,QSL_RX=?,QSL_SEND=?,"
            "Remarks=? WHERE id=?");
  u.addBindValue(q.callsign);
  u.addBindValue(q.freq_mhz);
  u.addBindValue(q.year);
  u.addBindValue(q.month);
  u.addBindValue(q.day);
  u.addBindValue(q.time_hhmm);
  u.addBindValue(q.mode);
  u.addBindValue(q.rst_sent);
  u.addBindValue(q.rst_rcvd);
  u.addBindValue(q.qth);
  u.addBindValue(q.device);
  u.addBindValue(q.qsl_rx);
  u.addBindValue(q.qsl_send);
  u.addBindValue(q.remarks);
  u.addBindValue(static_cast<qlonglong>(q.id));
  if (!u.exec()) {
    err_ = "更新失败: " + u.lastError().text();
    return false;
  }
  return true;
}

bool HamLogDb::remove(int64_t id) {
  if (!open()) return false;
  QSqlQuery q(QSqlDatabase::database("radio_logbook"));
  q.prepare("DELETE FROM log WHERE id=?");
  q.addBindValue(static_cast<qlonglong>(id));
  if (!q.exec()) {
    err_ = "删除失败: " + q.lastError().text();
    return false;
  }
  return true;
}

QString HamLogDb::getSetting(const QString& key) const {
  if (!open()) return {};
  QSqlQuery q(QSqlDatabase::database("radio_logbook"));
  q.prepare("SELECT value FROM settings WHERE key=?");
  q.addBindValue(key);
  return q.exec() && q.next() ? q.value(0).toString() : QString();
}

bool HamLogDb::setSetting(const QString& key, const QString& value) {
  if (!open()) return false;
  QSqlQuery q(QSqlDatabase::database("radio_logbook"));
  q.prepare("INSERT OR REPLACE INTO settings (key, value) VALUES (?, ?)");
  q.addBindValue(key);
  q.addBindValue(value);
  if (!q.exec()) {
    err_ = "设置写入失败: " + q.lastError().text();
    return false;
  }
  return true;
}

bool HamLogDb::insert(const Qso& q) {
  if (!open()) return false;
  QSqlQuery ins(QSqlDatabase::database("radio_logbook"));
  ins.prepare("INSERT INTO log (Callsign,Freq,Year,Month,Day,Time,Mode,"
              "Rst_self,Rst_side,QTH,Device,QSL_RX,QSL_SEND,Remarks,CreateTime) "
              "VALUES (?,?,?,?,?,?,?,?,?,?,?,?,?,?,?)");
  ins.addBindValue(q.callsign);
  ins.addBindValue(q.freq_mhz);
  ins.addBindValue(q.year);
  ins.addBindValue(q.month);
  ins.addBindValue(q.day);
  ins.addBindValue(q.time_hhmm);
  ins.addBindValue(q.mode);
  ins.addBindValue(q.rst_sent.isEmpty() ? "59" : q.rst_sent);
  ins.addBindValue(q.rst_rcvd.isEmpty() ? "59" : q.rst_rcvd);
  ins.addBindValue(q.qth);
  ins.addBindValue(q.device.isEmpty() ? "IC-705" : q.device);
  ins.addBindValue(q.qsl_rx);
  ins.addBindValue(q.qsl_send);
  ins.addBindValue(q.remarks);
  ins.addBindValue(QDateTime::currentDateTimeUtc().toString("yyyy-MM-dd hh:mm:ss"));
  if (!ins.exec()) {
    err_ = "写入失败: " + ins.lastError().text();
    return false;
  }
  return true;
}

// ---- ADIF（设计移植自 scratchpad tools/adif.py，AGPL-3.0；格式为 ADIF 开放标准）----
namespace {
void adifField(QString* out, const char* name, const QString& value) {
  if (value.isEmpty()) return;
  out->append(
      QString("<%1:%2>%3").arg(name).arg(value.toUtf8().size()).arg(value));
}

// ADIF 官方波段名表（MHz 闭区间，主流火腿分配；含 WARC 30/17/12m）。
// 区间重叠的区域别名（如 R1 的 75m）取最广用名，与多数 logger 导出口径一致。
struct BandRow {
  double lo, hi;
  const char* name;
};
constexpr BandRow kBands[] = {
    {0.1357, 0.1378, "2200m"},   {0.472, 0.479, "630m"},
    {1.8, 2.0, "160m"},          {3.5, 4.0, "80m"},
    {5.06, 5.45, "60m"},         {7.0, 7.3, "40m"},
    {10.1, 10.15, "30m"},        {14.0, 14.35, "20m"},
    {18.068, 18.168, "17m"},     {21.0, 21.45, "15m"},
    {24.89, 24.99, "12m"},       {28.0, 29.7, "10m"},
    {50.0, 54.0, "6m"},          {70.0, 71.0, "4m"},
    {144.0, 148.0, "2m"},        {222.0, 225.0, "1.25m"},
    {420.0, 450.0, "70cm"},      {902.0, 928.0, "33cm"},
    {1240.0, 1300.0, "23cm"},    {2300.0, 2450.0, "13cm"},
    {3300.0, 3500.0, "9cm"},     {5650.0, 5925.0, "6cm"},
    {10000.0, 10500.0, "3cm"},   {24000.0, 24250.0, "1.25cm"},
};
}  // namespace

QString bandForFreq(double freq_mhz) {
  for (const BandRow& b : kBands)
    if (freq_mhz >= b.lo && freq_mhz <= b.hi)
      return QString::fromLatin1(b.name);
  return {};
}

QString toAdif(const std::vector<Qso>& qsos, const QString& my_call) {
  QString out;
  out += "<ADIF_VER:5>3.1.4<PROGRAMID:11>radio-suite<EOH>\n";
  for (const Qso& q : qsos) {
    adifField(&out, "CALL", q.callsign);
    adifField(&out, "STATION_CALLSIGN", my_call);
    if (q.freq_mhz > 0) {
      adifField(&out, "FREQ", QString::number(q.freq_mhz, 'f', 6));
      // LoTW 按 band 匹配：缺 BAND 的记录在 ARRL 侧拒配（award 同样按 band 计）
      adifField(&out, "BAND", bandForFreq(q.freq_mhz));
    }
    adifField(&out, "QSO_DATE", QString("%1%2%3")
                                  .arg(q.year, 4, 10, QChar('0'))
                                  .arg(q.month, 2, 10, QChar('0'))
                                  .arg(q.day, 2, 10, QChar('0')));
    adifField(&out, "TIME_ON", q.time_hhmm + "00");
    adifField(&out, "MODE", q.mode);
    adifField(&out, "RST_SENT", q.rst_sent);
    adifField(&out, "RST_RCVD", q.rst_rcvd);
    adifField(&out, "QTH", q.qth);
    adifField(&out, "NOTES", q.remarks);
    out += "<EOR>\n";
  }
  return out;
}

}  // namespace radio::logbook
