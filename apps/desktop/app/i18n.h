// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · app/i18n.h — R9 中英文切换
//
// 取舍（为什么不是逐点 tr() + lupdate）：
//  · 本仓 UI 全部是手写构造（无 .ui 文件），650+ 处中文字面量；逐点包 tr() 是一次
//    伤筋动骨的大规模改写，回归面不可控。
//  · 这里改用「控件树重译」：源语言中文原样写死；切换时遍历顶层窗口，命中静态
//    文案字典（i18n_catalog.cpp）就把文本换成英文，原文记在控件动态属性里，切回
//    中文即精确还原。事件过滤器挂在 qApp 上：任何顶层窗口/对话框 Show 时自动套用
//    当前语言，后建的对话框天然覆盖。
//  · 已知边界：带 %1 的运行期格式化串（状态行、错误提示）v1 不进字典，保持中文；
//    程序中途 setText 改写过的标签按新文本重新查字典（见 applyTree 逻辑）。
#pragma once

#include <QHash>
#include <QObject>
#include <QRegularExpression>
#include <QString>
#include <QVector>

namespace radio::app {

class I18n : public QObject {
  Q_OBJECT
 public:
  enum Lang { Zh, En };

  static I18n& instance();

  Lang lang() const { return lang_; }
  // 持久化到 ui/lang，并对所有可见顶层窗口立即重译。同值调用无副作用。
  void setLang(Lang l);
  void toggle() { setLang(lang_ == En ? Zh : En); }

  // 查字典；未收录原样返回。
  static QString t(const QString& zh);

  // 把 root 及其子树按当前语言重译（可逆、幂等）。public 便于测试直接驱动。
  void applyTree(QObject* root);

  // 装 qApp 事件过滤器（顶层 Show 时自动 applyTree）。重复调用无效。
  void install();

 signals:
  void languageChanged(radio::app::I18n::Lang lang);

 private:
  I18n();
  // i18n_catalog.cpp 生成的静态目录。
  void loadCatalog();
  bool eventFilter(QObject* watched, QEvent* event) override;

  // 带 %N 的模板编译成整串正则（v2：构造期已格式化的文本也能被 walker 认出）。
  struct Templ {
    QRegularExpression re;
    QString zh;       // 模板原文（含 %1…）
    QString en;       // 模板译文
    QVector<int> ord; // 捕获组 i(1-based) 对应的占位序号
  };
  void buildTemplates();
  // cur 命中某模板的格式化结果时返回译文并给出原文锚点；否则返回 false。
  bool matchFormatted(const QString& cur, QString* anchor_zh, QString* en_out) const;
  // 反向：cur 是英文格式化文本时，回填中文模板（切回中文时锚点失效的兜底）。
  bool matchFormattedEn(const QString& cur, QString* zh_out) const;

  QHash<QString, QString> zh2en_;
  QHash<QString, QString> en2zh_;  // 反查用（同值冲突保留首个）
  QVector<Templ> templs_;          // 中文模板正则（长模板优先）
  QVector<Templ> templs_en_;       // 英文模板正则（反向还原用）
  Lang lang_ = Zh;
  bool installed_ = false;
};

}  // namespace radio::app
