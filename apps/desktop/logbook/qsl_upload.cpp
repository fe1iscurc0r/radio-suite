// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · logbook/qsl_upload.cpp
#include "logbook/qsl_upload.h"

#include "app/i18n.h"
#include "logbook/logbook.h"
#include "ui_common/theme.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPushButton>
#include <QRegularExpression>
#include <QTextEdit>
#include <QUrlQuery>
#include <QVBoxLayout>

namespace radio::logbook {
namespace {

QString qrzValue(const QByteArray& body, const char* key) {
  // QRZ 用 "Key=Value" 行（首个匹配）。
  QRegularExpression re(QString::fromLatin1("%1=([^\\r\\n]*)").arg(key));
  const auto m = re.match(QString::fromUtf8(body));
  return m.hasMatch() ? m.captured(1).trimmed() : QString();
}

int countMatches(const QString& text, const QRegularExpression& re) {
  int n = 0;
  auto it = re.globalMatch(text);
  while (it.hasNext()) { it.next(); ++n; }
  return n;
}

}  // namespace

QslUploadResult parseQrzReply(const QByteArray& body, int network_error) {
  QslUploadResult r;
  const QString text = QString::fromUtf8(body);
  if (network_error != 0) {
    r.message = QStringLiteral("network error %1").arg(network_error);
    return r;
  }
  const QString err = qrzValue(body, "Error");
  if (!err.isEmpty()) {
    r.message = err;
    // QRZ 的 duplicate 是良性拒收，计数不算失败整批。
    return r;
  }
  QRegularExpression acc(QStringLiteral("<Status>\\s*Accepted",
                                         QRegularExpression::CaseInsensitiveOption));
  QRegularExpression rej(QStringLiteral("<Status>\\s*Rejected",
                                         QRegularExpression::CaseInsensitiveOption));
  r.accepted = countMatches(text, acc);
  r.rejected = countMatches(text, rej);
  const QString result = qrzValue(body, "Result");
  if (!result.isEmpty()) r.message = result;
  // 无 batch 结构且无 Error：Result=Ok/Recieved 即成功（单条）。
  r.ok = r.accepted > 0 || !result.isEmpty();
  if (r.accepted == 0 && r.rejected == 0 && result.isEmpty()) {
    r.ok = false;
    r.message = text.left(200);
  }
  return r;
}

QslUploadResult parseClublogReply(const QByteArray& body, int network_error) {
  QslUploadResult r;
  const QString text = QString::fromUtf8(body);
  if (network_error != 0) {
    r.message = QStringLiteral("network error %1").arg(network_error);
    return r;
  }
  QRegularExpression acc(QStringLiteral("accepted=\"(\\d+)\""));
  QRegularExpression rej(QStringLiteral("rejected=\"(\\d+)\""));
  const auto ma = acc.match(text);
  const auto mr = rej.match(text);
  if (ma.hasMatch()) r.accepted = ma.captured(1).toInt();
  if (mr.hasMatch()) r.rejected = mr.captured(1).toInt();
  if (ma.hasMatch() || mr.hasMatch()) {
    r.ok = true;  // Club Log 用 accepted/rejected 计数表达结果，全 duplicate 也算成功往返
    QRegularExpression errre(QStringLiteral("<error>([^<]*)</error>"));
    const auto me = errre.match(text);
    if (me.hasMatch()) r.message = me.captured(1);
    return r;
  }
  // 非计数响应（认证失败/权限）常是纯文本或带 <Status> 文本。
  QRegularExpression st(QStringLiteral("<Status>([^<]*)</Status>"));
  const auto ms = st.match(text);
  r.message = ms.hasMatch() ? ms.captured(1).trimmed() : text.left(200);
  r.ok = false;
  return r;
}

QslUploadResult parseEqslReply(const QByteArray& body, int network_error) {
  QslUploadResult r;
  const QString text = QString::fromUtf8(body);
  if (network_error != 0) {
    r.message = QStringLiteral("network error %1").arg(network_error);
    return r;
  }
  // eQSL 返回英文散文：错误优先。
  static const char* kBad[] = {"Invalid", "must supply", "Sorry",
                               "not appear to be", "blocked", "Incorrect"};
  for (const char* b : kBad) {
    if (text.contains(QString::fromLatin1(b), Qt::CaseInsensitive)) {
      r.ok = false;
      r.message = text.left(240);
      return r;
    }
  }
  QRegularExpression processed(QStringLiteral(
      "(?:Processed|Recorded|imported)[^0-9]*(\\d+)",
      QRegularExpression::CaseInsensitiveOption));
  const auto mp = processed.match(text);
  if (mp.hasMatch()) r.accepted = mp.captured(1).toInt();
  QRegularExpression dupes(QStringLiteral(
      "(\\d+)[^0-9]*(?:already|duplicate)",
      QRegularExpression::CaseInsensitiveOption));
  const auto md = dupes.match(text);
  if (md.hasMatch()) r.rejected = md.captured(1).toInt();
  r.ok = !text.trimmed().isEmpty();  // 收到良性回执即成功
  r.message = text.left(240);
  return r;
}

QslUploadResult parseReply(QslService service, const QByteArray& body,
                           int network_error) {
  switch (service) {
    case QslService::Qrz:     return parseQrzReply(body, network_error);
    case QslService::ClubLog:  return parseClublogReply(body, network_error);
    case QslService::Eqsl:     return parseEqslReply(body, network_error);
  }
  return {};
}

// ---- 网络执行器 ----
QslUploader::QslUploader(QObject* parent) : QObject(parent) {
  nam_.setTransferTimeout(60000);
}

void QslUploader::upload(QslService service, const QString& user,
                         const QString& password, const QString& adif) {
  QUrl url;
  QUrlQuery form;
  const QString agent = QStringLiteral("radio-suite");
  switch (service) {
    case QslService::Qrz:
      url = QUrl("https://logbook.qrz.com/api");
      form.addQueryItem("action", "add");
      form.addQueryItem("format", "adif");
      form.addQueryItem("mode", "done");
      form.addQueryItem("skipdupes", "0");
      form.addQueryItem("agent", agent);
      form.addQueryItem("username", user);
      form.addQueryItem("password", password);
      form.addQueryItem("data", adif);
      break;
    case QslService::ClubLog:
      url = QUrl("https://clublog.org/qrupload.php");
      form.addQueryItem("callsign", user);
      form.addQueryItem("password", password);
      form.addQueryItem("agent", agent);
      form.addQueryItem("adif", adif);
      break;
    case QslService::Eqsl:
      url = QUrl("https://eqsl.cc/qslcard/ImportADIF.txt");
      form.addQueryItem("EqslUser", user);
      form.addQueryItem("Passwd", password);
      form.addQueryItem("MODE", "Upload");
      form.addQueryItem("ADIF", adif);
      break;
  }
  QNetworkRequest req(url);
  req.setHeader(QNetworkRequest::ContentTypeHeader,
                "application/x-www-form-urlencoded; charset=UTF-8");
  req.setHeader(QNetworkRequest::ContentLengthHeader,
                QUrlQuery(form).query(QUrl::FullyEncoded).toUtf8().size());
  auto* reply = nam_.post(req, QUrlQuery(form).query(QUrl::FullyEncoded).toUtf8());
  connect(reply, &QNetworkReply::finished, this, [this, reply, service]() {
    const int err = static_cast<int>(reply->error());
    const QByteArray body = reply->readAll();
    reply->deleteLater();
    emit finished(parseReply(service, body, err));
  });
}

// ---- 对话框 ----
namespace {
const char* settingKey(QslService s) {
  switch (s) {
    case QslService::Qrz:    return "qrz_user";
    case QslService::ClubLog: return "clublog_user";
    case QslService::Eqsl:    return "eqsl_user";
  }
  return "";
}
}  // namespace

QslUploadDialog::QslUploadDialog(HamLogDb& db, QWidget* parent)
    : QDialog(parent), db_(db) {
  setWindowTitle(radio::app::I18n::t("在线上传（QRZ / Club Log / eQSL）"));
  setMinimumWidth(520);
  auto* root = new QVBoxLayout(this);
  auto* form = new QFormLayout();

  service_ = new QComboBox(this);
  service_->addItem("QRZ Logbook");
  service_->addItem("Club Log");
  service_->addItem("eQSL.cc");
  form->addRow(radio::app::I18n::t("服务"), service_);

  user_ = new QLineEdit(this);
  user_->setPlaceholderText(radio::app::I18n::t("呼号 / 账号"));
  form->addRow(radio::app::I18n::t("账号"), user_);

  pass_ = new QLineEdit(this);
  pass_->setEchoMode(QLineEdit::Password);
  form->addRow(radio::app::I18n::t("密码"), pass_);

  remember_ = new QCheckBox(radio::app::I18n::t("记住账号（密码不存）"), this);
  remember_->setChecked(true);
  form->addRow(QString(), remember_);
  root->addLayout(form);

  upload_btn_ = new QPushButton(radio::app::I18n::t("开始上传"), this);
  upload_btn_->setStyleSheet(QString("QPushButton { background: %1; color: %2; }")
      .arg(radio::app::theme::qss(radio::app::theme::accent()),
           radio::app::theme::qss(radio::app::theme::accentInk())));
  connect(upload_btn_, &QPushButton::clicked, this, &QslUploadDialog::onUpload);
  root->addWidget(upload_btn_);

  log_ = new QTextEdit(this);
  log_->setReadOnly(true);
  log_->setMinimumHeight(140);
  root->addWidget(log_, 1);

  auto* close = new QPushButton(radio::app::I18n::t("关闭"), this);
  connect(close, &QPushButton::clicked, this, &QDialog::accept);
  root->addWidget(close, 0, Qt::AlignRight);

  connect(service_, &QComboBox::currentIndexChanged, this,
          &QslUploadDialog::onServiceChanged);
  connect(&uploader_, &QslUploader::finished, this,
          &QslUploadDialog::onFinished);
  onServiceChanged(0);
}

void QslUploadDialog::onServiceChanged(int index) {
  const auto svc = static_cast<QslService>(index);
  user_->setText(db_.getSetting(settingKey(svc)));
  pass_->clear();
}

void QslUploadDialog::onUpload() {
  const int index = service_->currentIndex();
  const auto svc = static_cast<QslService>(index);
  const QString adif = toAdif(db_.search(""), db_.myCallsign());
  if (adif.isEmpty()) {
    log_->append(radio::app::I18n::t("日志为空，无记录可上传"));
    return;
  }
  if (user_->text().isEmpty() || pass_->text().isEmpty()) {
    log_->append(radio::app::I18n::t("请填写账号与密码"));
    return;
  }
  if (remember_->isChecked())
    db_.setSetting(settingKey(svc), user_->text());
  upload_btn_->setEnabled(false);
  log_->append(QString(radio::app::I18n::t("上传 %1 条 → %2…"))
                   .arg(db_.search("").size())
                   .arg(service_->currentText()));
  uploader_.upload(svc, user_->text(), pass_->text(), adif);
}

void QslUploadDialog::onFinished(const QslUploadResult& result) {
  upload_btn_->setEnabled(true);
  if (result.ok) {
    log_->append(QString(radio::app::I18n::t("✓ 成功：接受 %1 · 拒收/重复 %2"))
                     .arg(result.accepted).arg(result.rejected));
    if (!result.message.isEmpty()) log_->append(result.message);
  } else {
    log_->append(QString(radio::app::I18n::t("✗ 失败：%1")).arg(result.message));
  }
}

}  // namespace radio::logbook
