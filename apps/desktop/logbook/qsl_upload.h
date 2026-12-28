// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · logbook/qsl_upload.h — 在线日志上传：QRZ Logbook / Club Log / eQSL.cc
//
// 与 LoTW（lotw_upload_dialog，TQSL 签名链）互补：这三家都是纯 HTTPS 表单/
// multipart 提交 ADIF，无外部依赖。响应解析做成纯函数（parseReply），
// 单测无网络（tests/test_qsl_upload.cpp）。凭证：账号可记住（settings 表
// <service>_user，明文 sqlite，本机个人站口径同 HamLog），密码不持久化。
// 上传内容 = 当前库全量 ADIF（三家各自去重：QRZ batch 报 duplicate、
// Club Log 服务端去重、eQSL 报 Already uploaded）。
#pragma once

#include <QByteArray>
#include <QDialog>
#include <QNetworkAccessManager>
#include <QObject>
#include <QString>

class QDialog;
class QLabel;
class QCheckBox;
class QLineEdit;
class QNetworkAccessManager;
class QNetworkReply;
class QComboBox;
class QPushButton;
class QTextEdit;

namespace radio::logbook {

class HamLogDb;

enum class QslService { Qrz, ClubLog, Eqsl };

struct QslUploadResult {
  bool ok = false;
  int accepted = 0;
  int rejected = 0;
  QString message;  // 人话结果/错误摘要
};

// --- 纯解析（无网络，单测面） ---
// network_error：QNetworkReply::NetworkError（0=成功）。
QslUploadResult parseQrzReply(const QByteArray& body, int network_error);
QslUploadResult parseClublogReply(const QByteArray& body, int network_error);
QslUploadResult parseEqslReply(const QByteArray& body, int network_error);
QslUploadResult parseReply(QslService service, const QByteArray& body,
                           int network_error);

// --- 网络执行器 ---
class QslUploader : public QObject {
  Q_OBJECT
 public:
  explicit QslUploader(QObject* parent = nullptr);
  // 一次只跑一个服务的一次上传；finished 后复用。
  void upload(QslService service, const QString& user, const QString& password,
              const QString& adif);
 signals:
  void finished(const radio::logbook::QslUploadResult& result);

 private:
  QNetworkAccessManager nam_;
};

// --- 对话框（工作台「在线上传」入口） ---
class QslUploadDialog : public QDialog {
  Q_OBJECT
 public:
  explicit QslUploadDialog(HamLogDb& db, QWidget* parent = nullptr);

 private slots:
  void onServiceChanged(int index);
  void onUpload();
  void onFinished(const radio::logbook::QslUploadResult& result);

 private:
  HamLogDb& db_;
  QComboBox* service_ = nullptr;
  QLineEdit* user_ = nullptr;
  QLineEdit* pass_ = nullptr;
  QCheckBox* remember_ = nullptr;
  QPushButton* upload_btn_ = nullptr;
  QTextEdit* log_ = nullptr;
  QslUploader uploader_;
};

}  // namespace radio::logbook
