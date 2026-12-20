// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · app/kanban_panel.h — 看板（PSDR 进度 + 备忘录）
//
// 数据真源在课表服务（Node :8787）：
//   GET  /api/psdr-progress          PSDR 进度快照（npm run psdr:refresh 生成）
//   GET  /api/memos                  备忘录清单 {data:{memos:[...]}}
//   POST /api/memos {text}           新增
//   POST /api/memos/{id}/toggle      勾选/取消
//   POST /api/memos/{id}/delete      删除
// 课表服务没起 → 降级态（不是错误），刷新按钮重试。
// 备忘录三端同步：课表 / scratchpad 看板 / 本面板读写同一份。
#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <QWidget>
#include <functional>

class QLabel;
class QLineEdit;
class QListWidget;
class QListWidgetItem;
class QNetworkAccessManager;
class QProgressBar;
class QPushButton;
class QVBoxLayout;

namespace radio::app {

class KanbanPanel : public QWidget {
  Q_OBJECT
 public:
  explicit KanbanPanel(QWidget* parent = nullptr);
  ~KanbanPanel() override;

  // 服务基地址（appSettings 键 kanban/base，默认 http://127.0.0.1:8787）
  QString baseUrl() const;
  void setBaseUrl(const QString& url);

  // 供网络回调与测试直接喂数据：解析与渲染分离（照 WsjtxPanel::applyStatus 的可测性模式）
  void applySnapshot(const QJsonObject& snap);
  void applyMemos(const QJsonArray& memos);
  void markUnreachable(const QString& reason);

  void refresh();

 signals:
  void statusMessage(const QString& message, bool error);

 protected:
  void showEvent(QShowEvent* event) override;

 private:
  void buildUi();
  void fetchJson(const QString& path,
                 const std::function<void(const QJsonObject&)>& on_ok,
                 const std::function<void(const QString&)>& on_fail);
  void postJson(const QString& path, const QJsonObject& payload,
                const std::function<void(const QJsonObject&)>& on_ok,
                const std::function<void(const QString&)>& on_fail);
  void loadSnapshot();
  void loadMemos();
  void addMemo();
  void onMemoItemChanged(QListWidgetItem* item);
  void deleteChecked();
  void setBusyUi(bool busy);
  void flash(const QString& message, bool error = false);

  QNetworkAccessManager* nam_ = nullptr;
  QString base_;

  // PSDR 进度区
  QLabel* state_label_ = nullptr;
  QProgressBar* progress_ = nullptr;
  QLabel* head_label_ = nullptr;
  QLabel* meta_label_ = nullptr;
  QLabel* gates_label_ = nullptr;
  QLabel* now_label_ = nullptr;
  QLabel* commits_label_ = nullptr;
  QPushButton* refresh_btn_ = nullptr;

  // 备忘录区
  QListWidget* memo_list_ = nullptr;
  QLineEdit* memo_edit_ = nullptr;
  QPushButton* add_btn_ = nullptr;
  QPushButton* del_btn_ = nullptr;

  bool net_busy_ = false;
};

}  // namespace radio::app
