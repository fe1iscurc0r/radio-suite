// SPDX-License-Identifier: AGPL-3.0-or-later
// 看板面板测试：离屏渲染，直喂 fixture JSON（不依赖课表服务在跑）
#include <catch2/catch_test_macros.hpp>

#include <QApplication>
#include <QJsonArray>
#include <QJsonObject>
#include <QLabel>
#include <QListWidget>
#include <QProgressBar>
#include <QStringList>

#include "app/kanban_panel.h"

namespace {

QApplication& uiApp() {
  static int argc = 1;
  static char name[] = "kanban-ui-tests";
  static char* argv[] = {name, nullptr};
  static QApplication app(argc, argv);
  return app;
}

QJsonObject baseSnapshot() {
  QJsonObject snap;
  snap["repo"] = "D:/my git/PSDR";
  snap["branch"] = "next";
  snap["head"] = QJsonObject{{"hash", "deea7b6"}, {"date", "2026-11-07"}};
  snap["totalCommits"] = 900;
  snap["dirtyFiles"] = 6;
  snap["counts"] = QJsonObject{{"done", 19}, {"doing", 2}, {"blocked", 8}, {"todo", 2}};
  snap["total"] = 31;
  snap["progress"] = 0.613;
  snap["recentCount"] = 114;

  QJsonArray gates;
  gates.append(QJsonObject{{"key", "G1"}, {"name", "器件身份"}, {"docState", "blocked"},
                           {"blockedBy", "原件取不到（Qorvo/MACOM 页面 404）"}});
  gates.append(QJsonObject{{"key", "G2"}, {"name", "数值口径"}, {"docState", "blocked"},
                           {"blockedBy", "需要台架实测"}});
  gates.append(QJsonObject{{"key", "G3"}, {"name", "免改版实验先跑"}, {"docState", "passed"},
                           {"blockedBy", ""}});
  snap["gates"] = gates;

  QJsonArray items;
  items.append(QJsonObject{{"id", "fw-3"}, {"title", "F-3/F-4 DPDT 端口与 mux 通道图"},
                           {"status", "doing"}, {"gate", "G1"}, {"date", "2026-11-05"}});
  items.append(QJsonObject{{"id", "gate-2"}, {"title", "G2 数值口径"},
                           {"status", "blocked"}, {"gate", "G2"}, {"date", "2026-11-05"}});
  items.append(QJsonObject{{"id", "revb-7"}, {"title", "VDDBG 补铜"},
                           {"status", "todo"}, {"date", "2026-11-07"}});
  snap["items"] = items;

  QJsonArray commits;
  commits.append(QJsonObject{{"hash", "deea7b6"}, {"date", "2026-11-07"}, {"subject", "docs: x"}});
  snap["recentCommits"] = commits;
  return snap;
}

}  // namespace

TEST_CASE("kanban: snapshot rendering", "[kanban][ui]") {
  uiApp();
  radio::app::KanbanPanel panel;
  panel.applySnapshot(baseSnapshot());

  CHECK(panel.findChild<QProgressBar*>() != nullptr);
  const auto* progress = panel.findChild<QProgressBar*>();
  REQUIRE(progress != nullptr);
  CHECK(progress->value() == 61);  // 19/31
  CHECK(progress->maximum() == 100);
}

TEST_CASE("kanban: gates rendered with state", "[kanban][ui]") {
  uiApp();
  radio::app::KanbanPanel panel;
  panel.applySnapshot(baseSnapshot());

  QStringList gate_texts;
  const auto labels = panel.findChildren<QLabel*>();
  QString all;
  for (const auto* l : labels) all += l->text();

  CHECK(all.contains("G1 未过"));
  CHECK(all.contains("G2 未过"));
  CHECK(all.contains("G3 已过"));
  CHECK(all.contains("器件身份"));
  CHECK(all.contains("原件取不到"));
}

TEST_CASE("kanban: now/blocked split", "[kanban][ui]") {
  uiApp();
  radio::app::KanbanPanel panel;
  panel.applySnapshot(baseSnapshot());

  QString all;
  for (const auto* l : panel.findChildren<QLabel*>()) all += l->text();

  CHECK(all.contains("手头的事"));
  CHECK(all.contains("F-3/F-4 DPDT 端口与 mux 通道图"));  // doing → 手头
  CHECK(all.contains("VDDBG 补铜"));                      // todo → 手头
  CHECK(all.contains("阻塞（都在等门）"));
  CHECK(all.contains("G2 数值口径"));
}

TEST_CASE("kanban: memos render and strikethrough", "[kanban][ui]") {
  uiApp();
  radio::app::KanbanPanel panel;
  const QJsonArray memos{
      QJsonObject{{"id", "m1"}, {"text", "问 Michael U304 实装"}, {"done", false},
                  {"createdAt", "2026-11-09T00:00:00"}},
      QJsonObject{{"id", "m2"}, {"text", "打样配额：每月两次"}, {"done", true},
                  {"createdAt", "2026-11-09T00:00:00"}},
  };
  panel.applyMemos(memos);

  const auto* list = panel.findChild<QListWidget*>();
  REQUIRE(list != nullptr);
  REQUIRE(list->count() == 2);
  CHECK(list->item(0)->text() == "问 Michael U304 实装");
  CHECK(list->item(0)->checkState() == Qt::Unchecked);
  CHECK(list->item(1)->checkState() == Qt::Checked);
  CHECK(list->item(1)->font().strikeOut());
  CHECK(list->item(0)->data(Qt::UserRole).toString() == "m1");
}

TEST_CASE("kanban: unreachable keeps panel consistent", "[kanban][ui]") {
  uiApp();
  radio::app::KanbanPanel panel;
  panel.applySnapshot(baseSnapshot());
  panel.markUnreachable("connection refused");

  // 状态行说明降级原因，进度区保留最后一次数据（不闪空）
  QString all;
  for (const auto* l : panel.findChildren<QLabel*>()) all += l->text();
  CHECK(all.contains("课表服务不可达"));
  CHECK(all.contains("connection refused"));
  const auto* progress = panel.findChild<QProgressBar*>();
  CHECK(progress->value() == 61);  // 旧数据保留
}
