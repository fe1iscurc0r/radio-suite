// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · app/kanban_panel.cpp — 看板（PSDR 进度 + 备忘录，真源课表 :8787）
#include "app/i18n.h"
#include "kanban_panel.h"

#include "ui_common/theme.h"

#include <QFrame>
#include <QColor>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProgressBar>
#include <QPushButton>
#include <QVBoxLayout>

#include "ui_common/app_settings.h"

namespace radio::app {
namespace {

// 状态色一律取自 theme（ui_common/theme.h），这里只留语义名。
// 原来这 6 个是写死的 hex 常量，和全局主题各跑一套（同一"成功绿"两种值）。
QString gatePassed() { return radio::app::theme::qss(radio::app::theme::rx()); }
QString gateBlocked() { return radio::app::theme::qss(radio::app::theme::tx()); }
QString cAmber() { return radio::app::theme::qss(radio::app::theme::warn()); }
QString cGreen() { return radio::app::theme::qss(radio::app::theme::rx()); }
QString cRed() { return radio::app::theme::qss(radio::app::theme::tx()); }
QString cMuted() { return radio::app::theme::qss(radio::app::theme::faint()); }

QString esc(const QString& s) {
  QString out = s;
  out.replace('&', "&amp;")
      .replace('<', "&lt;")
      .replace('>', "&gt;")
      .replace('"', "&quot;");
  return out;
}

QString gateChip(const QJsonObject& gate) {
  const bool passed = gate.value("docState").toString() == QStringLiteral("passed");
  const QString drift =
      gate.value("drift").isObject() ? QStringLiteral(" ⚠漂移") : QString();
  return QStringLiteral("<span style=\"color:%1;font-weight:600\">%2 %3%4</span>")
      .arg(passed ? gatePassed() : gateBlocked(), esc(gate.value("key").toString()),
           passed ? QStringLiteral("已过") : QStringLiteral("未过"), drift);
}

QString statusColor(const QString& status) {
  if (status == QStringLiteral("done")) return cGreen();
  if (status == QStringLiteral("doing")) return cAmber();
  if (status == QStringLiteral("blocked")) return cRed();
  return cMuted();
}

}  // namespace

KanbanPanel::KanbanPanel(QWidget* parent) : QWidget(parent) {
  nam_ = new QNetworkAccessManager(this);
  base_ = radio::ui::appSettings()
              .value(QStringLiteral("kanban/base"),
                     QStringLiteral("http://127.0.0.1:8787"))
              .toString();
  buildUi();
}

KanbanPanel::~KanbanPanel() = default;

QString KanbanPanel::baseUrl() const { return base_; }

void KanbanPanel::setBaseUrl(const QString& url) {
  base_ = url;
  radio::ui::appSettings().setValue(QStringLiteral("kanban/base"), url);
}

void KanbanPanel::buildUi() {
  auto* root = new QVBoxLayout(this);
  root->setContentsMargins(10, 10, 10, 10);
  root->setSpacing(8);

  auto* top = new QHBoxLayout();
  top->addWidget(new QLabel(tr("<b>PSDR fork 进度</b>"), this), 1);
  head_label_ = new QLabel(this);
  top->addWidget(head_label_);
  refresh_btn_ = new QPushButton(tr("刷新"), this);
  refresh_btn_->setToolTip(
      radio::app::I18n::t("从课表服务（%1）拉取最新快照与备忘录").arg(base_));
  top->addWidget(refresh_btn_);
  root->addLayout(top);

  progress_ = new QProgressBar(this);
  progress_->setRange(0, 100);
  progress_->setTextVisible(false);
  progress_->setFixedHeight(8);
  root->addWidget(progress_);

  meta_label_ = new QLabel(this);
  meta_label_->setWordWrap(true);
  meta_label_->setStyleSheet(
      QStringLiteral("color: %1; font-size: 8.5pt;").arg(cMuted()));
  root->addWidget(meta_label_);

  gates_label_ = new QLabel(this);
  gates_label_->setWordWrap(true);
  gates_label_->setTextFormat(Qt::RichText);
  root->addWidget(gates_label_);

  now_label_ = new QLabel(this);
  now_label_->setWordWrap(true);
  now_label_->setTextFormat(Qt::RichText);
  root->addWidget(now_label_, 1);

  commits_label_ = new QLabel(this);
  commits_label_->setWordWrap(true);
  commits_label_->setTextFormat(Qt::RichText);
  commits_label_->setVisible(false);  // showEvent 拉到数据后展开
  root->addWidget(commits_label_);

  auto* line = new QFrame(this);
  line->setFrameShape(QFrame::HLine);
  line->setFrameShadow(QFrame::Sunken);
  root->addWidget(line);

  auto* memo_head = new QHBoxLayout();
  memo_head->addWidget(new QLabel(tr("<b>备忘录</b>"), this), 1);
  del_btn_ = new QPushButton(tr("删除已勾选"), this);
  memo_head->addWidget(del_btn_);
  root->addLayout(memo_head);

  memo_list_ = new QListWidget(this);
  memo_list_->setAlternatingRowColors(true);
  root->addWidget(memo_list_, 2);

  auto* add_row = new QHBoxLayout();
  memo_edit_ = new QLineEdit(this);
  memo_edit_->setPlaceholderText(tr("记一条…（Enter 提交）"));
  memo_edit_->setMaxLength(200);
  add_btn_ = new QPushButton(tr("添加"), this);
  add_row->addWidget(memo_edit_, 1);
  add_row->addWidget(add_btn_);
  root->addLayout(add_row);

  state_label_ = new QLabel(this);
  state_label_->setWordWrap(true);
  state_label_->setStyleSheet(
      QStringLiteral("color: %1; font-size: 8.5pt;").arg(cMuted()));
  root->addWidget(state_label_);

  connect(refresh_btn_, &QPushButton::clicked, this, [this] { refresh(); });
  connect(add_btn_, &QPushButton::clicked, this, [this] { addMemo(); });
  connect(memo_edit_, &QLineEdit::returnPressed, this, [this] { addMemo(); });
  connect(del_btn_, &QPushButton::clicked, this, [this] { deleteChecked(); });
  connect(memo_list_, &QListWidget::itemChanged, this,
          [this](QListWidgetItem* it) { onMemoItemChanged(it); });

  markUnreachable(tr("尚未加载 — 点「刷新」从课表服务拉取"));
}

void KanbanPanel::markUnreachable(const QString& reason) {
  state_label_->setText(radio::app::I18n::t("⚠ 课表服务不可达：%1（base: %2）").arg(reason, base_));
}

void KanbanPanel::applySnapshot(const QJsonObject& snap) {
  const QJsonObject counts = snap.value("counts").toObject();
  const int done = counts.value("done").toInt();
  const int total = snap.value("total").toInt();
  const int pct = total > 0 ? qRound(done * 100.0 / total) : 0;

  head_label_->setText(
      radio::app::I18n::t(QStringLiteral("已完成 %1 / %2（%3%）")).arg(done).arg(total).arg(pct));
  progress_->setValue(pct);

  const QJsonObject head = snap.value("head").toObject();
  meta_label_->setText(radio::app::I18n::t(QStringLiteral("%1 · 分支 %2 · 最后提交 <code>%3</code> %4 · 共 %5 次提交 · 工作区改动 %6 文件"))
                           .arg(esc(snap.value("repo").toString()),
                                esc(snap.value("branch").toString()))
                           .arg(esc(head.value("hash").toString()))
                           .arg(esc(head.value("date").toString()))
                           .arg(snap.value("totalCommits").toInt())
                           .arg(snap.value("dirtyFiles").toInt()));

  QStringList gate_rows;
  const QJsonArray gates = snap.value("gates").toArray();
  for (const auto& gv : gates) {
    const QJsonObject g = gv.toObject();
    gate_rows << QStringLiteral("%1 <b>%2</b> — %3")
                     .arg(gateChip(g), esc(g.value("name").toString()),
                          esc(g.value("blockedBy").toString()));
  }
  gates_label_->setText(gate_rows.join(QStringLiteral("<br>")));

  QStringList now_rows;
  QStringList blocked_rows;
  const QJsonArray items = snap.value("items").toArray();
  for (const auto& iv : items) {
    const QJsonObject it = iv.toObject();
    const QString status = it.value("status").toString();
    QString row =
        QStringLiteral("<span style=\"color:%1\">●</span> %2")
            .arg(statusColor(status), esc(it.value("title").toString()));
    const QString gate = it.value("gate").toString();
    if (!gate.isEmpty()) {
      row += QStringLiteral(" <span style=\"color:%1\">[等%2]</span>")
                 .arg(status == QStringLiteral("blocked") ? cRed() : cAmber(),
                      esc(gate));
    }
    const QString note = it.value("note").toString();
    if (!note.isEmpty()) {
      row += QStringLiteral("<br><span style=\"color:%1;font-size:8pt\">　　%2</span>")
                 .arg(cMuted(), esc(note));
    }
    if (status == QStringLiteral("blocked")) {
      blocked_rows << row;
    } else if (status == QStringLiteral("doing") ||
               status == QStringLiteral("todo")) {
      now_rows << row;
    }
  }
  if (now_rows.isEmpty()) {
    now_label_->setText(tr("手头没有待办（进行中/未开始为空）"));
  } else {
    now_label_->setText(radio::app::I18n::t(QStringLiteral("<b>手头的事</b><br>%1"))
                            .arg(now_rows.join(QStringLiteral("<br>"))));
  }
  if (!blocked_rows.isEmpty()) {
    now_label_->setText(now_label_->text() +
                        radio::app::I18n::t(QStringLiteral("<br><br><b>阻塞（都在等门）</b><br>%1"))
                            .arg(blocked_rows.join(QStringLiteral("<br>"))));
  }

  QStringList commit_rows;
  const QJsonArray commits = snap.value("recentCommits").toArray();
  for (const auto& cv : commits) {
    const QJsonObject cm = cv.toObject();
    commit_rows << QStringLiteral("<code>%1</code> %2 %3")
                       .arg(esc(cm.value("hash").toString()),
                            esc(cm.value("date").toString().right(5)),
                            esc(cm.value("subject").toString()));
  }
  commits_label_->setText(radio::app::I18n::t(QStringLiteral("<b>最近提交（近 14 天 %1 次）</b><br>%2"))
                              .arg(snap.value("recentCount").toInt())
                              .arg(commit_rows.join(QStringLiteral("<br>"))));
}

void KanbanPanel::applyMemos(const QJsonArray& memos) {
  memo_list_->blockSignals(true);
  memo_list_->clear();
  for (const auto& mv : memos) {
    const QJsonObject m = mv.toObject();
    auto* item = new QListWidgetItem(esc(m.value("text").toString()), memo_list_);
    item->setData(Qt::UserRole, m.value("id").toString());
    item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
    const bool done = m.value("done").toBool();
    item->setCheckState(done ? Qt::Checked : Qt::Unchecked);
    QFont f = item->font();
    f.setStrikeOut(done);
    item->setFont(f);
    item->setForeground(done ? radio::app::theme::faint() : radio::app::theme::text());
  }
  memo_list_->blockSignals(false);
}

void KanbanPanel::refresh() {
  if (net_busy_) return;
  net_busy_ = true;
  setBusyUi(true);
  loadSnapshot();
  loadMemos();
}

void KanbanPanel::showEvent(QShowEvent* event) {
  QWidget::showEvent(event);
  refresh();  // net_busy_ 防重入；每次亮出面板都拿最新
  commits_label_->setVisible(true);
}

void KanbanPanel::loadSnapshot() {
  fetchJson(
      "/api/psdr-progress",
      [this](const QJsonObject& o) {
        applySnapshot(o);
        state_label_->setText(
            radio::app::I18n::t("数据源：%1 · 快照 %2")
                .arg(base_, esc(o.value("generatedAt").toString())));
      },
      [this](const QString& reason) { markUnreachable(reason); });
}

void KanbanPanel::loadMemos() {
  fetchJson(
      "/api/memos",
      [this](const QJsonObject& o) {
        applyMemos(o.value("data").toObject().value("memos").toArray());
      },
      [this](const QString& reason) { markUnreachable(reason); });
}

void KanbanPanel::fetchJson(
    const QString& path, const std::function<void(const QJsonObject&)>& on_ok,
    const std::function<void(const QString&)>& on_fail) {
  QNetworkRequest req{QUrl(base_ + path)};
  req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                   QNetworkRequest::NoLessSafeRedirectPolicy);
  auto* reply = nam_->get(req);
  reply->setParent(this);
  connect(reply, &QNetworkReply::finished, this, [this, reply, on_ok, on_fail] {
    reply->deleteLater();
    net_busy_ = false;
    setBusyUi(false);
    if (reply->error() != QNetworkReply::NoError) {
      on_fail(reply->errorString());
      return;
    }
    const QByteArray body = reply->readAll();
    QJsonParseError parse_error{};
    const QJsonDocument doc = QJsonDocument::fromJson(body, &parse_error);
    if (parse_error.error != QJsonParseError::NoError || !doc.isObject()) {
      on_fail(QStringLiteral("快照 JSON 解析失败：%1").arg(parse_error.errorString()));
      return;
    }
    on_ok(doc.object());
  });
}

void KanbanPanel::postJson(
    const QString& path, const QJsonObject& payload,
    const std::function<void(const QJsonObject&)>& on_ok,
    const std::function<void(const QString&)>& on_fail) {
  QNetworkRequest req{QUrl(base_ + path)};
  req.setHeader(QNetworkRequest::ContentTypeHeader,
                QStringLiteral("application/json; charset=utf-8"));
  auto* reply = nam_->post(req, QJsonDocument(payload).toJson(QJsonDocument::Compact));
  reply->setParent(this);
  connect(reply, &QNetworkReply::finished, this, [this, reply, on_ok, on_fail] {
    reply->deleteLater();
    if (reply->error() != QNetworkReply::NoError) {
      on_fail(reply->errorString());
      return;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
    on_ok(doc.isObject() ? doc.object() : QJsonObject());
  });
}

void KanbanPanel::setBusyUi(bool busy) {
  refresh_btn_->setEnabled(!busy);
  refresh_btn_->setText(busy ? tr("拉取中…") : tr("刷新"));
}

void KanbanPanel::flash(const QString& message, bool error) {
  emit statusMessage(message, error);
}

void KanbanPanel::addMemo() {
  const QString text = memo_edit_->text().trimmed();
  if (text.isEmpty()) {
    flash(tr("先写点什么再添加"), true);
    return;
  }
  add_btn_->setEnabled(false);
  postJson(
      "/api/memos", QJsonObject{{QStringLiteral("text"), text}},
      [this](const QJsonObject&) {
        add_btn_->setEnabled(true);
        memo_edit_->clear();
        loadMemos();
      },
      [this](const QString& reason) {
        add_btn_->setEnabled(true);
        flash(tr("添加失败：%1").arg(reason), true);
      });
}

void KanbanPanel::onMemoItemChanged(QListWidgetItem* item) {
  if (!item) return;
  const QString id = item->data(Qt::UserRole).toString();
  if (id.isEmpty()) return;
  // 勾选框回弹由 loadMemos 重绘兜底；这里只管发请求
  postJson(
      QStringLiteral("/api/memos/%1/toggle").arg(id), {},
      [this](const QJsonObject&) { loadMemos(); },
      [this](const QString& reason) {
        flash(tr("勾选失败：%1").arg(reason), true);
        loadMemos();  // 回弹到服务端真值
      });
}

void KanbanPanel::deleteChecked() {
  QStringList ids;
  for (QListWidgetItem* it : memo_list_->selectedItems()) {
    if (it->checkState() == Qt::Checked) {
      ids << it->data(Qt::UserRole).toString();
    }
  }
  // 没有选中的就删所有勾选的（常见用法：勾完一批，一键清掉）
  if (ids.isEmpty()) {
    for (int i = 0; i < memo_list_->count(); ++i) {
      QListWidgetItem* it = memo_list_->item(i);
      if (it->checkState() == Qt::Checked) {
        ids << it->data(Qt::UserRole).toString();
      }
    }
  }
  if (ids.isEmpty()) {
    flash(tr("没有勾选的备忘可删"), true);
    return;
  }
  del_btn_->setEnabled(false);
  auto* remaining = new int(static_cast<int>(ids.size()));
  for (const QString& id : ids) {
    postJson(
        QStringLiteral("/api/memos/%1/delete").arg(id), {},
        [this, remaining](const QJsonObject&) {
          if (--(*remaining) <= 0) {
            delete remaining;
            del_btn_->setEnabled(true);
            loadMemos();
          }
        },
        [this, remaining](const QString& reason) {
          if (--(*remaining) <= 0) {
            delete remaining;
            del_btn_->setEnabled(true);
          }
          flash(tr("删除失败：%1").arg(reason), true);
        });
  }
}

}  // namespace radio::app
