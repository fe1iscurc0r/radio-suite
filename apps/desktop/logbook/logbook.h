// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · logbook/logbook.h — HamLog 融合：直读直写 HamLog(R) 的 Log.db
//
// 数据路径与字段与 scratchpad hamlog_adapter（AGPL，D:/…/scratchpad-unified/
// mcpserver/adapters/hamlog_adapter/adapter.py）完全一致——同一份日志库，
// 两个程序天然互通。HamLog R1.0.0 为 PyQt6 桌面程序，库在
// %APPDATA%/HamLog/Log.db，log 表 18 列（见 .cpp）。
#pragma once

#include <cstdint>
#include <optional>
#include <QString>
#include <QStringList>
#include <vector>

namespace radio::logbook {

struct Qso {
  int64_t id = 0;         // 0 = 新录入
  QString callsign;
  double freq_mhz = 0.0;
  int year = 0, month = 0, day = 0;
  QString time_hhmm;      // HamLog Time 字段（HHMM）
  QString mode;
  QString rst_sent, rst_rcvd;
  QString qth;
  QString device;
  QString remarks;
  QString qsl_rx, qsl_send;  // YYYYMMDD，空=未收/未发
  QString create_time;
};

class HamLogDb {
 public:
  // %APPDATA%/HamLog/Log.db（Windows）；Android 上没有 HamLog 桌面程序，
  // 库落在应用自己的可写目录（见 ensureLocalDb）。拿不到可写路径返回空。
  static QString defaultDbPath();

  // 建库：log(18 列) + settings 两张表，全部 IF NOT EXISTS——已存在的表和行
  // 一律不动，所以对 HamLog 自己的库重复调用是安全的。
  static bool createDatabase(const QString& path, QString* error = nullptr);

#ifdef Q_OS_ANDROID
  // 桌面端库归 HamLog 所有（我们只读写、不建壳）；Android 上没人建，
  // 不建就整个「日志」页都摆不出来，所以启动时确保有一份。
  static bool ensureLocalDb(QString* error = nullptr);
#endif

  explicit HamLogDb(QString db_path = {});

  bool available() const;          // 库文件存在且 log 表可读
  const QString& lastError() const { return err_; }
  QString myCallsign() const;      // settings 表 my_callsign（无则空）

  std::vector<Qso> recent(int limit = 8) const;
  // 模糊搜索（对齐原版 HamLog AutoDeal.search：Callsign/QTH/Device/Remarks
  // 四字段 %kw%；空串=全部，按日期时间倒序）
  std::vector<Qso> search(const QString& keyword, int limit = 500) const;
  // 去重呼号（新→旧），补全与 DXCC 计数的数据源。
  QStringList distinctCallsigns(int limit = 5000) const;
  std::optional<Qso> getById(int64_t id) const;
  bool update(const Qso& q);       // 按 id 全字段更新
  bool remove(int64_t id);
  // settings 表直读写（my_callsign/my_name/my_qth/my_grid，与原版同 key）
  QString getSetting(const QString& key) const;
  bool setSetting(const QString& key, const QString& value);
  bool insert(const Qso& q);       // 写入 HamLog 库（radio-suite 与 HamLog 立即可见）

 private:
  bool open() const;  // 连接池式打开（QSqlDatabase 全局命名连接），路径只读
  QString path_;
  mutable QString err_;  // const 探测/查询方法也要能记错误
};

// ADIF 3.x 导出（子集）。设计移植自 scratchpad tools/adif.py（AGPL-3.0，
// 修改：C++ 重写、字段按 radio-suite 需要裁剪），字段格式为 ADIF 开放标准。
QString toAdif(const std::vector<Qso>& qsos, const QString& my_call);

// 频率(MHz)→ADIF 官方波段名（160m…1.25cm，含 WARC）。非火腿波段返回空
// ——LoTW 按 band 匹配记录，缺 BAND 的导出会在 ARRL 侧拒配，故导出必须带上。
QString bandForFreq(double freq_mhz);

}  // namespace radio::logbook
