// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · app/i18n.cpp — R9 中英文切换（控件树重译，见 i18n.h 头部取舍说明）
#include "i18n.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDebug>
#include <QEvent>
#include <QGroupBox>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QSettings>
#include <QTabWidget>
#include <QTableWidget>
#include <QVariantMap>
#include <QWidget>

#include <functional>

#include "ui_common/app_settings.h"

namespace radio::app {

namespace {
// 动态属性：slot 名 -> 中文原文（还原锚点）。空 map 时整体删掉，不留脏属性。
constexpr const char kProp[] = "_i18nZh";
}  // namespace

I18n& I18n::instance() {
  // 有意常驻不析构：事件过滤器挂在 qApp，单例先析构会留下悬 filter。
  static I18n* s = new I18n;
  return *s;
}

I18n::I18n() {
  loadCatalog();
  for (auto it = zh2en_.constBegin(); it != zh2en_.constEnd(); ++it)
    en2zh_.insert(it.value(), it.key());  // 英文值撞车保留先插入的：还原优先靠动态属性锚点，这里只是兜底
  const QString saved = radio::ui::appSettings()
                            .value(QStringLiteral("ui/lang"), QStringLiteral("zh"))
                            .toString();
  lang_ = saved == QLatin1String("en") ? En : Zh;
}

QString I18n::t(const QString& zh) {
  const auto& self = instance();
  const auto it = self.zh2en_.find(zh);
  return it == self.zh2en_.constEnd() ? zh : it.value();
}

void I18n::setLang(Lang l) {
  if (l == lang_) return;
  lang_ = l;
  QSettings st = radio::ui::appSettings();
  st.setValue(QStringLiteral("ui/lang"), l == En ? QStringLiteral("en")
                                                 : QStringLiteral("zh"));
  st.sync();
  // 全部顶层都走一遍（含隐藏窗口）：applyTree 幂等，隐藏窗 Show 时过滤器还会兜底。
  const auto tops = QApplication::topLevelWidgets();
  for (QWidget* w : tops) applyTree(w);
  emit languageChanged(l);
}

void I18n::applyTree(QObject* root) {
  if (!root) return;
  const bool en = lang_ == En;

  QList<QObject*> objs;
  objs.append(root);
  objs.append(root->findChildren<QObject*>());

  for (QObject* o : objs) {
    QVariantMap m = o->property(kProp).toMap();
    bool dirty = false;

    // 单个槽位重译/还原。三种现场都要处理：
    //  en：首次命中中文 / 已译过（含程序改写后回中文原句）/ 程序改成别的字典文案；
    //  zh：优先用锚点属性还原，其次按英文值反查。
    auto slot = [&](const QString& key, const std::function<QString()>& get,
                    const std::function<void(const QString&)>& set) {
      const QString cur = get();
      if (cur.isEmpty()) return;
      const QString orig = m.value(key).toString();
      if (en) {
        QString zh;
        if (!orig.isEmpty()) {
          const QString want = zh2en_.value(orig);
          if (cur == want || cur == orig)
            zh = orig;  // 正常路径 / 程序把文案改回了原中文
          else if (zh2en_.contains(cur))
            zh = cur;   // 程序改写成了另一条字典文案，跟随新锚点
          // 其余：程序写入了非字典运行期文本 → 不动，保留还原锚点
        } else if (en2zh_.contains(cur)) {
          zh = en2zh_.value(cur);
        } else if (zh2en_.contains(cur)) {
          zh = cur;
        }
        if (zh.isEmpty()) return;
        if (orig != zh) {
          m.insert(key, zh);
          dirty = true;
        }
        const QString want = zh2en_.value(zh);
        if (cur != want) set(want);
      } else {
        if (!orig.isEmpty()) {
          m.remove(key);
          dirty = true;
          if (cur != orig) set(orig);
        } else if (en2zh_.contains(cur)) {
          set(en2zh_.value(cur));
        }
      }
    };

    if (auto* w = qobject_cast<QWidget*>(o)) {
      slot(QStringLiteral("win"), [w] { return w->windowTitle(); },
           [w](const QString& s) { w->setWindowTitle(s); });
      slot(QStringLiteral("tip"), [w] { return w->toolTip(); },
           [w](const QString& s) { w->setToolTip(s); });
    }
    if (auto* lbl = qobject_cast<QLabel*>(o)) {
      slot(QStringLiteral("text"), [lbl] { return lbl->text(); },
           [lbl](const QString& s) { lbl->setText(s); });
    }
    if (auto* ab = qobject_cast<QAbstractButton*>(o)) {
      slot(QStringLiteral("text"), [ab] { return ab->text(); },
           [ab](const QString& s) { ab->setText(s); });
    }
    if (auto* act = qobject_cast<QAction*>(o)) {
      slot(QStringLiteral("text"), [act] { return act->text(); },
           [act](const QString& s) { act->setText(s); });
    }
    if (auto* gb = qobject_cast<QGroupBox*>(o)) {
      slot(QStringLiteral("title"), [gb] { return gb->title(); },
           [gb](const QString& s) { gb->setTitle(s); });
    }
    if (auto* le = qobject_cast<QLineEdit*>(o)) {
      slot(QStringLiteral("ph"), [le] { return le->placeholderText(); },
           [le](const QString& s) { le->setPlaceholderText(s); });
    }
    if (auto* tw = qobject_cast<QTabWidget*>(o)) {
      for (int i = 0; i < tw->count(); ++i) {
        const QString key = QStringLiteral("tab%1").arg(i);
        slot(key, [tw, i] { return tw->tabText(i); },
             [tw, i](const QString& s) { tw->setTabText(i, s); });
      }
    }
    if (auto* cb = qobject_cast<QComboBox*>(o)) {
      for (int i = 0; i < cb->count(); ++i) {
        const QString key = QStringLiteral("item%1").arg(i);
        slot(key, [cb, i] { return cb->itemText(i); },
             [cb, i](const QString& s) { cb->setItemText(i, s); });
      }
    }
    if (auto* tb = qobject_cast<QTableWidget*>(o)) {
      for (int i = 0; i < tb->columnCount(); ++i) {
        QTableWidgetItem* it = tb->horizontalHeaderItem(i);
        if (!it) continue;
        const QString key = QStringLiteral("h%1").arg(i);
        slot(key, [it] { return it->text(); },
             [it](const QString& s) { it->setText(s); });
      }
    }

    if (dirty) {
      if (m.isEmpty())
        o->setProperty(kProp, QVariant());
      else
        o->setProperty(kProp, m);
    }
  }
}

void I18n::install() {
  if (installed_ || !qApp) return;
  installed_ = true;
  qApp->installEventFilter(this);
}

bool I18n::eventFilter(QObject* watched, QEvent* ev) {
  // 顶层窗口/弹出菜单 Show 时套用当前语言：覆盖一切「后建」的对话框。
  if (ev->type() == QEvent::Show && lang_ == En && watched->isWidgetType()) {
    auto* w = static_cast<QWidget*>(watched);
    if (w->isWindow()) applyTree(w);
  }
  return false;  // 不吃事件
}

}  // namespace radio::app
