// SPDX-License-Identifier: AGPL-3.0-or-later
// R9 i18n 回归：目录查表、控件树重译/还原、程序改写文案跟随、动态文本免疫、
// Show 事件自动套用、ui/lang 持久化。全部离屏，不依赖真实显示。
#include <QEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QScroller>
#include <QSettings>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QToolButton>
#include <QWidget>

#include <mutex>

#include <catch2/catch_all.hpp>

#include "app/i18n.h"
#include "app/touch_scroll.h"
#include "qt_test_gui_app.h"
#include "ui_common/app_settings.h"

using radio::app::I18n;

namespace {
// 环境准备：① QApplication 必须先于任何 QWidget（qt_test_gui_app.h 的共享语义，
// Release 下漏建会一路走到平台插件解析并弹模态框——真机踩过）；
// ② 第一个碰到 I18n 的用例把设置文件隔离到临时目录（appSettings 认这个环境变量）。
void ensureTestEnv() {
  qtTestGuiApp();
  static std::once_flag once;
  std::call_once(once, [] {
    static QTemporaryDir* dir = new QTemporaryDir;  // 有意常驻
    if (dir->isValid())
      qputenv("RADIO_SUITE_SETTINGS_DIR", dir->path().toUtf8());
  });
}
}  // namespace

TEST_CASE("i18n catalog: hit returns English, miss passes through") {
  ensureTestEnv();
  auto& i = I18n::instance();
  // zh 模式必须原样返回——调用点包 t() 不许改变源语言行为（回归自 v2 真 bug）
  i.setLang(I18n::Zh);
  CHECK(I18n::t(QStringLiteral("设置")) == QStringLiteral("设置"));
  i.setLang(I18n::En);
  CHECK(I18n::t(QStringLiteral("设置")) == QStringLiteral("Settings"));
  CHECK(I18n::t(QStringLiteral("关闭")) == QStringLiteral("Close"));
  CHECK(I18n::t(QStringLiteral("卫星跟踪")) == QStringLiteral("Satellite tracking"));
  CHECK(I18n::t(QStringLiteral("没编进目录的词")) == QStringLiteral("没编进目录的词"));
  CHECK(I18n::t(QString()).isEmpty());
  // 模板先译再 arg（v2 动态串口径）
  CHECK(I18n::t(QStringLiteral("步进 %1")).arg(QStringLiteral("1k")) ==
        QStringLiteral("Step 1k"));
  i.setLang(I18n::Zh);
}

TEST_CASE("i18n tree: English retranslate and exact Chinese restore") {
  ensureTestEnv();
  auto& i = I18n::instance();
  i.setLang(I18n::Zh);

  QWidget win;
  auto* btn = new QPushButton(QStringLiteral("卫星跟踪"), &win);
  auto* lbl = new QLabel(QStringLiteral("未连接"), &win);
  auto* edit = new QLineEdit(&win);
  edit->setPlaceholderText(QStringLiteral("呼号"));
  auto* tabs = new QTabWidget(&win);
  tabs->addTab(new QWidget(tabs), QStringLiteral("消息"));
  win.setWindowTitle(QStringLiteral("网络音频"));
  btn->setToolTip(QStringLiteral("刷新"));

  i.setLang(I18n::En);
  i.applyTree(&win);
  CHECK(btn->text() == QStringLiteral("Satellite tracking"));
  CHECK(btn->toolTip() == QStringLiteral("Refresh"));
  CHECK(lbl->text() == QStringLiteral("Not connected"));
  CHECK(edit->placeholderText() == QStringLiteral("Callsign"));
  CHECK(tabs->tabText(0) == QStringLiteral("Message"));
  CHECK(win.windowTitle() == QStringLiteral("Network audio"));

  // 幂等：再走一遍不许二次变形
  i.applyTree(&win);
  CHECK(btn->text() == QStringLiteral("Satellite tracking"));

  i.setLang(I18n::Zh);
  i.applyTree(&win);
  CHECK(btn->text() == QStringLiteral("卫星跟踪"));
  CHECK(btn->toolTip() == QStringLiteral("刷新"));
  CHECK(lbl->text() == QStringLiteral("未连接"));
  CHECK(edit->placeholderText() == QStringLiteral("呼号"));
  CHECK(tabs->tabText(0) == QStringLiteral("消息"));
  CHECK(win.windowTitle() == QStringLiteral("网络音频"));
}

TEST_CASE("i18n tree: runtime text rewrite follows new anchor, restores latest Chinese") {
  ensureTestEnv();
  auto& i = I18n::instance();
  i.setLang(I18n::Zh);

  QWidget win;
  auto* lbl = new QLabel(QStringLiteral("未连接"), &win);

  i.setLang(I18n::En);
  i.applyTree(&win);
  REQUIRE(lbl->text() == QStringLiteral("Not connected"));

  lbl->setText(QStringLiteral("已停止"));  // 业务把标签改成了另一条字典文案
  i.applyTree(&win);
  CHECK(lbl->text() == QStringLiteral("Stopped"));

  i.setLang(I18n::Zh);
  i.applyTree(&win);
  CHECK(lbl->text() == QStringLiteral("已停止"));  // 还原到新中文，不是旧的「未连接」
}

TEST_CASE("i18n tree: non-catalog runtime text survives both directions") {
  ensureTestEnv();
  auto& i = I18n::instance();
  i.setLang(I18n::Zh);

  QWidget win;
  auto* lbl = new QLabel(QStringLiteral("已解 %1 槽").arg(7), &win);
  const QString runtime = lbl->text();

  i.setLang(I18n::En);
  i.applyTree(&win);
  CHECK(lbl->text() == runtime);

  i.setLang(I18n::Zh);
  i.applyTree(&win);
  CHECK(lbl->text() == runtime);
}

TEST_CASE("i18n tree: formatted-at-construction text matched via templates") {
  ensureTestEnv();
  auto& i = I18n::instance();
  i.setLang(I18n::Zh);

  QWidget win;
  auto* lbl = new QLabel(QStringLiteral("步进 1k"), &win);

  i.setLang(I18n::En);  // win 是未 show 的顶层，setLang 会遍历到
  CHECK(lbl->text() == QStringLiteral("Step 1k"));

  // 程序改写步进值（英文），再切回中文：反推模板，不得还原成陈旧锚点
  lbl->setText(QStringLiteral("Step 10k"));
  i.setLang(I18n::Zh);
  CHECK(lbl->text() == QStringLiteral("步进 10k"));

  i.setLang(I18n::En);
  CHECK(lbl->text() == QStringLiteral("Step 10k"));
  i.setLang(I18n::Zh);
  CHECK(lbl->text() == QStringLiteral("步进 10k"));
}

TEST_CASE("i18n install: top-level Show applies language, switch back restores") {
  ensureTestEnv();
  auto& i = I18n::instance();
  i.install();  // 幂等
  i.setLang(I18n::Zh);

  QWidget win;  // 是顶层（parent=nullptr）但不真 show：手动投递 Show 事件
  auto* btn = new QPushButton(QStringLiteral("设置"), &win);

  i.setLang(I18n::En);  // setLang 遍历全部顶层窗口（含未 show 的），当场翻译
  CHECK(btn->text() == QStringLiteral("Settings"));

  QEvent show{QEvent::Show};
  QApplication::sendEvent(&win, &show);
  CHECK(btn->text() == QStringLiteral("Settings"));  // Show 兜底幂等，不二次变形

  i.setLang(I18n::Zh);
  CHECK(btn->text() == QStringLiteral("设置"));  // 顶层统一还原
}

TEST_CASE("i18n persistence: setLang writes ui/lang") {
  ensureTestEnv();
  auto& i = I18n::instance();
  i.setLang(I18n::En);
  CHECK(radio::ui::appSettings().value("ui/lang").toString() == QStringLiteral("en"));
  i.setLang(I18n::Zh);
  CHECK(radio::ui::appSettings().value("ui/lang").toString() == QStringLiteral("zh"));
}

TEST_CASE("touch scroll: grant attaches gesture once") {
  ensureTestEnv();
  QListWidget list;
  for (int i = 0; i < 50; ++i) list.addItem(QStringLiteral("row %1").arg(i));
  list.show();
  QCoreApplication::processEvents();
  QWidget* vp = list.viewport();
  auto grabbed = [vp] {
    return QScroller::hasScroller(vp) && vp->property("_tsGot").toInt() != 0;
  };
  vp->setProperty("_tsGrab", false);
  radio::app::grantTouchScroll(&list);
  CHECK(grabbed());
  radio::app::grantTouchScroll(&list);  // 幂等：不重复抓
  CHECK(grabbed());
  QWidget plain;
  radio::app::grantTouchScroll(&plain);  // 非 item view：安全无操作
  list.hide();
}
