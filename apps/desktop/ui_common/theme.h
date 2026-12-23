// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · ui_common/theme.h — 视觉令牌（唯一口径）
//
// 这里放的是**颜色与尺度的语义名**，不是十六进制常量堆：任何控件要上色，
// 只能问"我是什么角色"（背景 / 面板 / 描边 / 主文本 / 强调 / 发射 / 接收 / 告警），
// 不许再写 `#ffb300`。理由很直白：改主题前全局配色散在 24 个文件 60 多处
// setStyleSheet 里，同一个"选中态琥珀"在 MainWindow_panels.cpp 和
// mode_buttons.cpp 各写一遍，改一次色要全仓 grep。
//
// 色值口径来自 docs/design/ui-redesign-proposal.html（SDR++ / GQRX 风格，
// 强调色=青）。中性色三套主题共用，状态色固定，只有 accent 随主题变。
//
// 纯头文件 inline（同 waterfall_colormap.h / spectrum_axis.h 的理由）：
// tests 下有约 30 个 target 直接编 apps/desktop/app/*.cpp，若令牌是个 .cpp，
// 每个用到它的测试 target 都要多挂一行源文件，漏一个就是链接错误。
#pragma once

#include <QColor>
#include <QString>

namespace radio::app::theme {

// 触摸尺度（手机）开关。由 MainWindow 在 applyTheme 时用 touch::touchEnabled()
// 置位——放在这里而不是直接调 touch 模块，是为了让本头文件不引入链接依赖。
inline bool& compactFlag() {
  static bool v = false;
  return v;
}
inline void setCompact(bool compact) { compactFlag() = compact; }
inline bool isCompact() { return compactFlag(); }

// ---- 中性 ----
inline QColor bg()     { return {0x0F, 0x11, 0x14}; }   // 应用底色（最深画布）
inline QColor panel()  { return {0x16, 0x19, 0x1D}; }   // 顶栏 / 侧栏 / 检查器
inline QColor raised() { return {0x1D, 0x21, 0x26}; }   // 按钮等抬起控件
inline QColor raisedHover() { return {0x25, 0x2A, 0x31}; }
inline QColor raisedDown()  { return {0x2C, 0x32, 0x3A}; }
inline QColor field()  { return {0x12, 0x15, 0x19}; }   // 输入域（比 raised 更深一档）
inline QColor line()   { return {0x2A, 0x30, 0x37}; }   // 分隔线 / 描边
inline QColor line2()  { return {0x35, 0x3C, 0x45}; }   // 强描边（hover / 焦点）
inline QColor text()   { return {0xE6, 0xE9, 0xEC}; }
inline QColor dim()    { return {0x98, 0xA1, 0xAB}; }
inline QColor faint()  { return {0x5E, 0x67, 0x70}; }
inline QColor listBg() { return {0x14, 0x17, 0x1C}; }   // 列表/表格底
inline QColor groupBg(){ return {0x13, 0x16, 0x1A}; }   // 分组框底
inline QColor scrollHandle() { return {0x3A, 0x42, 0x4C}; }

// ---- 强调（选中 / 活动）----
inline QColor accent()     { return {0x35, 0xC8, 0xE8}; }  // 青：与频谱描迹同色系
inline QColor accentInk()  { return {0x06, 0x18, 0x1D}; }  // 强调底上的文字
inline QColor accentDim()  { return {0x35, 0xC8, 0xE8, 36}; }
inline QColor accentLine() { return {0x35, 0xC8, 0xE8, 115}; }

// ---- 状态（语义固定，不随主题变）----
inline QColor tx()    { return {0xE5, 0x48, 0x4D}; }  // 发射 / 危险
inline QColor txInk() { return {0xFF, 0xFF, 0xFF}; }
inline QColor rx()    { return {0x3D, 0xD6, 0x8C}; }  // 接收 / 正常活动
inline QColor warn()  { return {0xF5, 0xA5, 0x24}; }  // 告警 / 待确认
inline QColor info()  { return {0x5B, 0xB8, 0xFF}; }  // 信息 / 次要活动

// ---- LCD 读数区 ----
inline QColor lcdBg()   { return {0x06, 0x08, 0x0A}; }
inline QColor lcdLine() { return {0x2C, 0x31, 0x3A}; }
inline QColor lcdFreq() { return text(); }            // 主频率：白，最亮一级
inline QColor lcdMode() { return rx(); }              // 制式
inline QColor lcdTx()   { return {0xFF, 0x8A, 0x65}; } // 发射副频（DUP±）
inline QColor lcdSub()  { return accent(); }          // SUB VFO

// ---- 频谱 / 瀑布绘制口径 ----
// 这几支画在 GL/QPainter 里、不走 QSS，但必须和界面同源，
// 否则"改主题改不到频谱"（本仓 2026-11-16 的轴刻度漂移就是同类问题）。
inline QColor specTrace() { return {0x66, 0xE5, 0xFF}; }
inline QColor specFill()  { return {0x66, 0xE5, 0xFF, 46}; }   // 同色 0.18 alpha
inline QColor specPeak()  { return {0xF2, 0xC9, 0x4C}; }       // 峰值保持
inline QColor specGrid()  { return {0x32, 0x32, 0x32}; }
inline QColor specAxis()  { return dim(); }

// 工作台识别色：索引顺序与 buildBigButtons() 返回顺序一致。
// 统一取同明度带，避免原方案里蓝/紫/青绿/深青饱和度乱飘。
inline QColor work(int index) {
  static const QColor kTable[15] = {
      {0x2F, 0x6F, 0xB0},  // APRS
      {0x1E, 0x7F, 0x8C},  // 扫描台
      {0x2B, 0x7A, 0x64},  // 信号台
      {0x2F, 0x8C, 0x5A},  // 卫星
      {0x4A, 0x5F, 0xA8},  // WSJT-X
      {0x3F, 0x7D, 0x74},  // FT8
      {0x7A, 0x5C, 0x8C},  // 看板
      {0x8C, 0x5A, 0x7A},  // SSTV
      {0x8C, 0x6A, 0x2F},  // DTMF
      {0x8C, 0x5A, 0x2F},  // 语音
      {0x6B, 0x4A, 0x8A},  // CW
      {0x4A, 0x6B, 0x8A},  // 设置
      {0x4A, 0x8A, 0x6B},  // 存储信道
      {0x7A, 0x64, 0x4A},  // 自检
      {0x54, 0x6E, 0x7A},  // 引擎
  };
  if (index < 0 || index >= 15) return kTable[0];
  return kTable[index];
}
inline int workCount() { return 15; }

// ---- 尺度 ----
inline int ctlHeight(bool compact) { return compact ? 44 : 32; }
inline int radius()       { return 4; }   // 控件圆角（不用大圆角）
inline int radiusPanel()  { return 6; }   // 面板圆角
inline int gap()          { return 8; }
inline int fontBody(bool compact)  { return compact ? 11 : 10; }  // pt
inline int fontSmall(bool compact) { return compact ? 10 : 9; }

// QSS 里的颜色写法（rgba 而非 #AARRGGBB，避免 Qt 版本差异）
inline QString qss(const QColor& c) {
  return QStringLiteral("rgba(%1,%2,%3,%4)")
      .arg(c.red()).arg(c.green()).arg(c.blue()).arg(c.alpha());
}
// 同色强制 alpha（0-255）。用于"淡底 + 实色描边"这类派生态，
// 免得调用点自己拼 rgba(%1,%2,%3,26) 这种容易写错占位符的串。
inline QString qssAlpha(const QColor& c, int alpha) {
  const int a = alpha < 0 ? 0 : (alpha > 255 ? 255 : alpha);
  return QStringLiteral("rgba(%1,%2,%3,%4)")
      .arg(c.red()).arg(c.green()).arg(c.blue()).arg(a);
}

// ---- 现成的文字着色串 ----
// 面板里大量"某标签用某语义色"的一行 setStyleSheet。写成
// setStyleSheet("color:#9e9e9e;") 这种就是把色值又散回业务代码了，
// 所以这里把最常见的几种直接做成串，调用点只问角色不问色值。
inline QString qssTextColor(const QColor& c) {
  return QStringLiteral("color: %1;").arg(qss(c));
}
inline QString qssDim()    { return qssTextColor(dim()); }     // 提示/说明
inline QString qssFaint()  { return qssTextColor(faint()); }   // 更弱的辅助文字
inline QString qssText()   { return qssTextColor(text()); }    // 正文
inline QString qssAccent() { return qssTextColor(accent()); }  // 读数/回显
inline QString qssRx()     { return qssTextColor(rx()); }      // 正常/成功
inline QString qssTx()     { return qssTextColor(tx()); }      // 错误/危险
inline QString qssWarn()   { return qssTextColor(warn()); }    // 告警
inline QString qssTxBold() { return QStringLiteral("color: %1; font-weight: bold;").arg(qss(tx())); }
inline QString qssWarnBold(){ return QStringLiteral("color: %1; font-weight: bold;").arg(qss(warn())); }
inline QString qssRxBold() { return QStringLiteral("color: %1; font-weight: bold;").arg(qss(rx())); }

// 全局样式表：覆盖 applyTheme 以前没管到的 QScrollBar / QHeaderView /
// QMenu / QTabBar / QSlider / QSpinBox 箭头等部件。
inline QString styleSheet() {
  const bool compact = isCompact();
  const int h = ctlHeight(compact);
  const QString r = QString::number(radius());
  const QString rp = QString::number(radiusPanel());
  const QString fs = QString::number(fontBody(compact)) + "pt";
  const QString fsm = QString::number(fontSmall(compact)) + "pt";
  const QString pad = compact ? "6px 10px" : "4px 8px";
  const QString sbw = QString::number(compact ? 8 : 10);

  QString s;
  s += "QWidget{background:" + qss(bg()) + ";color:" + qss(text()) +
       ";font-size:" + fs + ";}";
  s += "QLabel{background:transparent;color:" + qss(dim()) + ";}";

  // 按钮：抬起态 + hover/pressed + 选中（强调色）+ 禁用
  s += "QPushButton{background:" + qss(raised()) + ";border:1px solid " + qss(line2()) +
       ";border-radius:" + r + "px;color:" + qss(text()) + ";padding:" + pad +
       ";min-height:" + QString::number(h - 12) + "px;}";
  s += "QPushButton:hover{background:" + qss(raisedHover()) + ";border-color:" +
       qss(QColor(0x45, 0x4D, 0x58)) + ";}";
  s += "QPushButton:pressed{background:" + qss(raisedDown()) + ";}";
  s += "QPushButton:checked{background:" + qss(accent()) + ";border-color:" + qss(accent()) +
       ";color:" + qss(accentInk()) + ";font-weight:bold;}";
  s += "QPushButton:disabled{color:" + qss(faint()) + ";border-color:" + qss(line()) +
       ";background:" + qss(QColor(0x18, 0x1B, 0x20)) + ";}";

  // 竖轨导航（手机左窄轨，P4）：图标在上文字在下，选中用强调色淡底
  s += "QToolButton{background:transparent;border:1px solid transparent;border-radius:" + r +
       "px;color:" + qss(dim()) + ";padding:2px;}";
  s += "QToolButton:checked{background:" + qss(accentDim()) + ";color:" + qss(accent()) +
       ";border-color:" + qss(accentLine()) + ";}";
  s += "QToolButton:pressed{background:" + qss(raised()) + ";}";

  // 手机抽屉（P4-b）：覆盖在页面右侧的滑出面板
  s += "QFrame#navDrawer{background:" + qss(panel()) + ";border-left:1px solid " +
       qss(line2()) + ";}";

  // 输入域
  s += "QLineEdit,QPlainTextEdit,QTextEdit{background:" + qss(field()) +
       ";border:1px solid " + qss(line2()) + ";border-radius:" + r + "px;color:" +
       qss(text()) + ";padding:" + pad + ";selection-background-color:" + qss(accent()) +
       ";selection-color:" + qss(accentInk()) + ";}";
  s += "QLineEdit:focus,QPlainTextEdit:focus,QTextEdit:focus{border-color:" +
       qss(accentLine()) + ";}";
  s += "QSpinBox,QDoubleSpinBox{background:" + qss(field()) + ";border:1px solid " +
       qss(line2()) + ";border-radius:" + r + "px;color:" + qss(accent()) +
       ";padding:" + pad + ";}";
  // 数字框箭头：真机上曾被裁到屏外，这里给足宽度
  const QString spin_w = QString::number(compact ? 26 : 18);
  s += "QSpinBox::up-button,QDoubleSpinBox::up-button{subcontrol-origin:border;"
       "subcontrol-position:top right;width:" + spin_w + "px;background:" +
       qss(raised()) + ";border-left:1px solid " + qss(line()) + ";}";
  s += "QSpinBox::down-button,QDoubleSpinBox::down-button{subcontrol-origin:border;"
       "subcontrol-position:bottom right;width:" + spin_w + "px;background:" +
       qss(raised()) + ";border-left:1px solid " + qss(line()) + ";}";

  s += "QComboBox{background:" + qss(field()) + ";border:1px solid " + qss(line2()) +
       ";border-radius:" + r + "px;color:" + qss(text()) + ";padding:" + pad + ";}";
  s += "QComboBox:hover{border-color:" + qss(accentLine()) + ";}";
  s += "QComboBox::drop-down{border:none;width:" + QString::number(compact ? 28 : 20) + "px;}";
  s += "QComboBox QAbstractItemView{background:" + qss(panel()) + ";border:1px solid " +
       qss(line2()) + ";color:" + qss(text()) + ";selection-background-color:" +
       qss(accent()) + ";selection-color:" + qss(accentInk()) + ";}";

  s += "QCheckBox,QRadioButton{background:transparent;color:" + qss(dim()) + ";spacing:6px;}";
  const QString ind = QString::number(compact ? 20 : 15);
  s += "QCheckBox::indicator,QRadioButton::indicator{width:" + ind + "px;height:" + ind + "px;}";

  // 滑块
  s += "QSlider::groove:horizontal{height:4px;background:" + qss(QColor(0x26, 0x2C, 0x33)) +
       ";border-radius:2px;}";
  s += "QSlider::sub-page:horizontal{background:" + qss(accent()) + ";border-radius:2px;}";
  s += "QSlider::handle:horizontal{width:" + QString::number(compact ? 18 : 12) + "px;height:" +
       QString::number(compact ? 18 : 12) + "px;margin:-" + QString::number(compact ? 7 : 4) +
       "px 0px;border-radius:" + QString::number(compact ? 9 : 6) + "px;background:" +
       qss(text()) + ";}";

  s += "QProgressBar{background:" + qss(QColor(0x23, 0x28, 0x2E)) + ";border:none;"
       "border-radius:2px;text-align:center;color:" + qss(dim()) + ";}";
  s += "QProgressBar::chunk{background:" + qss(accent()) + ";border-radius:2px;}";

  // 列表 / 表格 / 树
  s += "QListWidget,QTableView,QTreeView{background:" + qss(listBg()) + ";border:1px solid " +
       qss(line()) + ";border-radius:" + rp + "px;color:" + qss(text()) + ";}";
  s += "QListWidget::item:selected,QTableView::item:selected,QTreeView::item:selected{"
       "background:" + qss(accentDim()) + ";color:" + qss(accent()) + ";}";
  s += "QHeaderView::section{background:" + qss(panel()) + ";color:" + qss(dim()) +
       ";border:none;border-bottom:1px solid " + qss(line()) + ";padding:5px 8px;}";

  // 分组框
  s += "QGroupBox{border:1px solid " + qss(line()) + ";border-radius:" + rp +
       "px;margin-top:10px;padding-top:6px;background:" + qss(groupBg()) + ";}";
  s += "QGroupBox::title{subcontrol-origin:margin;left:10px;padding:0 4px;color:" +
       qss(accent()) + ";font-size:" + fsm + ";}";

  // 页签
  s += "QTabWidget::pane{border:1px solid " + qss(line()) + ";border-radius:" + rp + "px;}";
  s += "QTabBar::tab{background:transparent;color:" + qss(dim()) + ";padding:" + pad +
       ";border-bottom:2px solid transparent;}";
  s += "QTabBar::tab:selected{color:" + qss(accent()) + ";border-bottom-color:" +
       qss(accent()) + ";}";

  // 菜单 / 提示
  s += "QMenu{background:" + qss(panel()) + ";border:1px solid " + qss(line2()) + ";}";
  s += "QMenu::item{padding:" + pad + ";color:" + qss(text()) + ";}";
  s += "QMenu::item:selected{background:" + qss(accentDim()) + ";color:" + qss(accent()) + ";}";
  s += "QToolTip{background:" + qss(field()) + ";color:" + qss(accent()) + ";border:1px solid " +
       qss(accentLine()) + ";}";

  // 滚动条：手机端不隐藏（用户要靠它判断还有内容），但做细
  s += "QScrollBar:vertical{background:transparent;width:" + sbw + "px;margin:0;}";
  s += "QScrollBar::handle:vertical{background:" + qss(scrollHandle()) + ";border-radius:" +
       QString::number(compact ? 4 : 5) + "px;min-height:28px;}";
  s += "QScrollBar::handle:vertical:hover{background:" + qss(accentLine()) + ";}";
  s += "QScrollBar:horizontal{background:transparent;height:" + sbw + "px;margin:0;}";
  s += "QScrollBar::handle:horizontal{background:" + qss(scrollHandle()) + ";border-radius:" +
       QString::number(compact ? 4 : 5) + "px;min-width:28px;}";
  s += "QScrollBar::add-line,QScrollBar::sub-line{width:0;height:0;}";
  s += "QScrollBar::add-page,QScrollBar::sub-page{background:transparent;}";

  // 既有 objectName 专用件（只换色源，不改语义）
  s += "QFrame#lcdBand{background:" + qss(lcdBg()) + ";border:2px solid " + qss(lcdLine()) +
       ";border-radius:" + r + ";}";
  s += "QFrame#tuneDeck{background:" + qss(QColor(0x15, 0x18, 0x1D)) + ";border:1px solid " +
       qss(line()) + ";border-radius:" + QString::number(radiusPanel() + 2) + ";}";

  return s;
}

}  // namespace radio::app::theme
