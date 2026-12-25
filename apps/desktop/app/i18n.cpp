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
#include <QSet>
#include <QSettings>
#include <QTabWidget>
#include <QTableWidget>
#include <QVariantMap>
#include <QWidget>

#include <algorithm>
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
  buildTemplates();
  const QString saved = radio::ui::appSettings()
                            .value(QStringLiteral("ui/lang"), QStringLiteral("zh"))
                            .toString();
  lang_ = saved == QLatin1String("en") ? En : Zh;
}

namespace {
// 模板串 → 整串匹配正则 + 占位序号表；失败（重复占位）返回 false。
bool buildPattern(const QString& tpl, QRegularExpression* re, QVector<int>* ord) {
  QString pat = QStringLiteral("^");
  QSet<int> seen;
  bool dup = false;
  for (int i = 0; i < tpl.size();) {
    const QChar c = tpl[i];
    if (c == QLatin1Char('%') && i + 1 < tpl.size() && tpl[i + 1].isDigit()) {
      const int n = tpl[i + 1].digitValue();
      if (seen.contains(n)) dup = true;
      seen.insert(n);
      ord->append(n);
      pat += QStringLiteral("(.+?)");
      i += 2;
    } else {
      pat += QRegularExpression::escape(QString(c));
      ++i;
    }
  }
  pat += QStringLiteral("$");
  if (dup || ord->isEmpty()) return false;
  re->setPatternOptions(QRegularExpression::UseUnicodePropertiesOption);
  *re = QRegularExpression(pat);
  return re->isValid();
}
}  // namespace

void I18n::buildTemplates() {
  // v2：带 %N 的目录键双向编译——中文格式化文本可被认出翻英，
  // 英文格式化文本也可被认出还中（程序改写后锚点失效时的兜底）。
  for (auto it = zh2en_.constBegin(); it != zh2en_.constEnd(); ++it) {
    if (!it.key().contains(QLatin1Char('%'))) continue;
    QRegularExpression re;
    QVector<int> ord;
    if (!buildPattern(it.key(), &re, &ord)) continue;
    templs_.append({re, it.key(), it.value(), ord});
    QRegularExpression reen;
    QVector<int> orden;
    if (buildPattern(it.value(), &reen, &orden))
      templs_en_.append({reen, it.key(), it.value(), orden});
  }
  // 长模板优先：更具体的匹配先试
  std::sort(templs_.begin(), templs_.end(),
            [](const Templ& a, const Templ& b) { return a.zh.size() > b.zh.size(); });
  std::sort(templs_en_.begin(), templs_en_.end(),
            [](const Templ& a, const Templ& b) { return a.en.size() > b.en.size(); });
}

bool I18n::matchFormatted(const QString& cur, QString* anchor_zh, QString* en_out) const {
  for (const Templ& t : templs_) {
    const QRegularExpressionMatch m = t.re.match(cur);
    if (!m.hasMatch()) continue;
    QString out = t.en;
    for (int gi = 0; gi < t.ord.size(); ++gi) {
      const QString g = m.captured(gi + 1);
      if (g.isEmpty()) continue;
      out.replace(QStringLiteral("%%1").arg(t.ord[gi]), g);  // 按占位序号回填
    }
    *anchor_zh = cur;
    *en_out = out;
    return true;
  }
  return false;
}

bool I18n::matchFormattedEn(const QString& cur, QString* zh_out) const {
  for (const Templ& t : templs_en_) {
    const QRegularExpressionMatch m = t.re.match(cur);
    if (!m.hasMatch()) continue;
    QString out = t.zh;
    for (int gi = 0; gi < t.ord.size(); ++gi) {
      const QString g = m.captured(gi + 1);
      if (g.isEmpty()) continue;
      out.replace(QStringLiteral("%%1").arg(t.ord[gi]), g);
    }
    *zh_out = out;
    return true;
  }
  return false;
}

QString I18n::t(const QString& zh) {
  const auto& self = instance();
  if (self.lang_ != En) return zh;  // 中文模式原样返回：调用点包 t() 不得改变源语言行为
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

    // 单个槽位重译/还原。v2 现场分四类：
    //  字典精确串（正/反查）；模板格式化串（双向正则识别）；
    //  程序改写成另一条字典/模板文案（跟随新锚点）；非目录运行期文本（不动）。
    auto slot = [&](const QString& key, const std::function<QString()>& get,
                    const std::function<void(const QString&)>& set) {
      const QString cur = get();
      if (cur.isEmpty()) return;
      const QString orig = m.value(key).toString();
      // 锚点对应的期望英文形态（锚点可能是模板格式化结果，不在字典里）
      auto wantOf = [this](const QString& anchor) {
        const QString direct = zh2en_.value(anchor);
        if (!direct.isEmpty()) return direct;
        QString a, e;
        return matchFormatted(anchor, &a, &e) && a == anchor ? e : QString();
      };
      if (en) {
        QString zh;
        if (!orig.isEmpty()) {
          const QString want = wantOf(orig);
          if (cur == want || cur == orig)
            zh = orig;  // 正常路径 / 程序把文案改回了原中文
          else if (zh2en_.contains(cur))
            zh = cur;   // 程序改写成了另一条字典文案，跟随新锚点
        } else if (en2zh_.contains(cur)) {
          zh = en2zh_.value(cur);
        }
        if (zh.isEmpty() && zh2en_.contains(cur)) zh = cur;
        if (!zh.isEmpty()) {
          if (orig != zh) {
            m.insert(key, zh);
            dirty = true;
          }
          const QString want = wantOf(zh);
          if (cur != want) set(want);
          return;
        }
        // 模板格式化文本（构造期已 arg 过的，如「步进 1 kHz」）
        QString anchor, enFmt;
        if (matchFormatted(cur, &anchor, &enFmt)) {
          if (orig != anchor) {
            m.insert(key, anchor);
            dirty = true;
          }
          if (cur != enFmt) set(enFmt);
          return;
        }
        // cur 已是英文格式化串（程序用 t() 改写过）：反推锚点，文本不动
        QString zhFmt;
        if (matchFormattedEn(cur, &zhFmt) && zh2en_.contains(zhFmt)) {
          if (orig != zhFmt) {
            m.insert(key, zhFmt);
            dirty = true;
          }
          return;
        }
        // 程序写入了非目录文本：旧锚点已失真，丢弃防误还原
        if (!orig.isEmpty()) {
          m.remove(key);
          dirty = true;
        }
        return;
      }
      // zh 方向
      if (!orig.isEmpty()) {
        const QString want = wantOf(orig);
        if (cur == want || cur == orig) {
          m.remove(key);
          dirty = true;
          if (cur != orig) set(orig);
          return;
        }
        // 锚点陈旧（程序改写过）：弃锚，按 cur 反查
        m.remove(key);
        dirty = true;
      }
      if (en2zh_.contains(cur)) {
        set(en2zh_.value(cur));
        return;
      }
      QString zhFmt;
      if (matchFormattedEn(cur, &zhFmt)) set(zhFmt);
      // 都不命中：运行期文本，原样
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
