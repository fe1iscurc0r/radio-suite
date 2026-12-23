// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · app/icons.h — 线性图标集（美术 P2）
//
// 为什么用内嵌 SVG 而不是 .svg 资源文件：图标要按主题色重新着色（选中态、
// 禁用态、深浅底各不同），资源文件走 QIcon 做不到统一着色；这里渲染时把
// 占位符 @C@ 换成目标色即可，桌面与手机同一份代码。
//
// 为什么纯头文件 inline：同 theme.h 的理由——tests 下约 30 个 target 直接编
// apps/desktop/app/*.cpp，做成 .cpp 就得给每个 target 补一行源文件。
//
// Qt6::Svg 属于 qtbase（不是 addon），桌面 6.8.3 与 Android 6.7.3 两套件都带；
// 仍按本仓惯例做成可选：没有 Qt6::Svg 时 icon() 返回空 QIcon，界面退回纯文字，
// 不影响构建（qtwebsockets 那次打破 Android 的教训，见 HANDOVER §7）。
#pragma once

#include <QColor>
#include <QGuiApplication>
#include <QHash>
#include <QIcon>
#include <QPainter>
#include <QPixmap>
#include <QScreen>
#include <QString>
#include <QtGlobal>

#ifdef RADIO_SUITE_HAVE_SVG
#include <QByteArray>
#include <QSvgRenderer>
#endif

namespace radio::app::icons {

// 24×24 视口、1.7 描边、圆角端点；@C@ 是着色占位符。
// 只画"认得出的形状"，不追求细节——26px 下细节只会糊成一团。
inline QString svgSource(const char* name) {
  const QString head = QStringLiteral(
      "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' "
      "stroke='@C@' stroke-width='1.7' stroke-linecap='round' stroke-linejoin='round'>");
  const QString tail = QStringLiteral("</svg>");
  QString body;
  const QString n = QString::fromLatin1(name);

  if (n == "aprs") {  // 地图定位 + 无线覆盖
    body = QStringLiteral("<path d='M12 21s6-5.4 6-10a6 6 0 1 0-12 0c0 4.6 6 10 6 10z'/>"
                          "<circle cx='12' cy='11' r='2.2'/>");
  } else if (n == "scan") {  // 雷达扫描
    body = QStringLiteral("<path d='M12 12 4.5 7.5'/><path d='M12 3a9 9 0 1 1-9 9'/>"
                          "<circle cx='12' cy='12' r='1.6'/><path d='M12 12l7-4'/>");
  } else if (n == "signal") {  // 波形
    body = QStringLiteral("<path d='M2 14c2 0 2-6 4-6s2 10 4 10 2-10 4-10 2 6 4 6h0'/>");
  } else if (n == "satellite") {  // 卫星 + 轨道
    body = QStringLiteral("<circle cx='12' cy='12' r='3'/>"
                          "<path d='M5 5l3 3M19 5l-3 3M19 19l-3-3M5 19l3-3'/>"
                          "<path d='M12 2v3M12 19v3M2 12h3M19 12h3'/>");
  } else if (n == "wsjtx") {  // 数字栅格（瀑布格）
    body = QStringLiteral("<rect x='3' y='5' width='18' height='14' rx='2'/>"
                          "<path d='M7 15c1-3 2-3 3 0s2 3 3 0 2-3 3 0'/>");
  } else if (n == "ft8") {  // 8 个周期栅格
    body = QStringLiteral("<path d='M3 12h2l2-5 2 10 2-10 2 10 2-5h4'/>");
  } else if (n == "kanban") {  // 看板三列
    body = QStringLiteral("<rect x='3' y='4' width='5' height='16' rx='1.5'/>"
                          "<rect x='10' y='4' width='5' height='11' rx='1.5'/>"
                          "<rect x='17' y='4' width='4' height='7' rx='1.5'/>");
  } else if (n == "sstv") {  // 图像
    body = QStringLiteral("<rect x='3' y='5' width='18' height='14' rx='2'/>"
                          "<circle cx='8.5' cy='10' r='1.6'/><path d='M4 17l5-4 4 3 3-2 4 3'/>");
  } else if (n == "dtmf") {  // 九宫格键盘
    body = QStringLiteral("<circle cx='6' cy='6' r='1.4'/><circle cx='12' cy='6' r='1.4'/>"
                          "<circle cx='18' cy='6' r='1.4'/><circle cx='6' cy='12' r='1.4'/>"
                          "<circle cx='12' cy='12' r='1.4'/><circle cx='18' cy='12' r='1.4'/>"
                          "<circle cx='6' cy='18' r='1.4'/><circle cx='12' cy='18' r='1.4'/>"
                          "<circle cx='18' cy='18' r='1.4'/>");
  } else if (n == "voice") {  // 麦克风
    body = QStringLiteral("<rect x='9' y='3' width='6' height='11' rx='3'/>"
                          "<path d='M5 11a7 7 0 0 0 14 0M12 18v3M8.5 21h7'/>");
  } else if (n == "cw") {  // 摩尔斯点划
    body = QStringLiteral("<circle cx='4.5' cy='12' r='1.6'/><path d='M9 12h5'/>"
                          "<circle cx='18' cy='12' r='1.6'/><path d='M3 6h18M3 18h18'/>");
  } else if (n == "settings") {  // 滑杆组
    body = QStringLiteral("<path d='M4 7h9M17 7h3M4 12h3M11 12h9M4 17h11M19 17h1'/>"
                          "<circle cx='15' cy='7' r='2'/><circle cx='9' cy='12' r='2'/>"
                          "<circle cx='17' cy='17' r='2'/>");
  } else if (n == "memory") {  // 书签
    body = QStringLiteral("<path d='M6 4h12v16l-6-4-6 4z'/>");
  } else if (n == "selfcheck") {  // 台账 + 勾
    body = QStringLiteral("<rect x='4' y='3' width='16' height='18' rx='2'/>"
                          "<path d='M8 8h8M8 12h5'/><path d='M8 16l2 2 4-4'/>");
  } else if (n == "engine") {  // 芯片
    body = QStringLiteral("<rect x='6' y='6' width='12' height='12' rx='2'/>"
                          "<path d='M9 3v3M15 3v3M9 18v3M15 18v3M3 9h3M3 15h3M18 9h3M18 15h3'/>");
  } else if (n == "log") {  // 列表
    body = QStringLiteral("<path d='M4 6h16M4 12h16M4 18h10'/>");
  } else if (n == "tune") {  // 旋钮
    body = QStringLiteral("<circle cx='12' cy='12' r='8'/><path d='M12 12l4.5-3.5'/>"
                          "<path d='M12 4v2M20 12h-2M12 20v-2M4 12h2'/>");
  } else if (n == "spectrum") {  // 谱线
    body = QStringLiteral("<path d='M3 18l4-7 3 4 4-9 3 6 4-3'/>");
  } else if (n == "mode") {  // 制式：正弦波（手机左窄轨用）
    body = QStringLiteral("<path d='M2 12c2.5-7 5-7 7.5 0s5 7 7.5 0 3.5-5 5-2'/>");
  } else if (n == "panel") {  // 面板：四宫格（手机左窄轨用）
    body = QStringLiteral("<rect x='3' y='3' width='7' height='7' rx='1'/>"
                          "<rect x='14' y='3' width='7' height='7' rx='1'/>"
                          "<rect x='3' y='14' width='7' height='7' rx='1'/>"
                          "<rect x='14' y='14' width='7' height='7' rx='1'/>");
  } else if (n == "close") {
    body = QStringLiteral("<path d='M6 6l12 12M18 6L6 18'/>");
  } else if (n == "refresh") {
    body = QStringLiteral("<path d='M20 12a8 8 0 1 1-2.5-5.8'/><path d='M20 4v5h-5'/>");
  } else {
    body = QStringLiteral("<circle cx='12' cy='12' r='8'/>");
  }
  return head + body + tail;
}

// 渲染并缓存。tint 传主题里的语义色（如 theme::text() / theme::dim()）。
// px 是**逻辑像素**：真机 dpr=2.75 时若直接画 px 张物理像素，Qt 会把它放大到
// px*dpr，结果既糊又占掉文字宽度（实测 20 逻辑 px 被画成 20 物理 px 后放大到
// 约 55 物理 px，"扫描台"因此折成"扫描/台"）。所以按 dpr 画够像素并告知 pixmap。
inline QIcon icon(const char* name, const QColor& tint, int px = 22) {
#ifdef RADIO_SUITE_HAVE_SVG
  static QHash<QString, QIcon> cache;
  const qreal dpr = QGuiApplication::primaryScreen()
                        ? QGuiApplication::primaryScreen()->devicePixelRatio()
                        : 1.0;
  const int phys = qMax(1, static_cast<int>(px * dpr + 0.5));
  const QString key = QString::fromLatin1(name) + QLatin1Char('|') + tint.name() +
                      QLatin1Char('|') + QString::number(px) + QLatin1Char('@') +
                      QString::number(dpr, 'f', 2);
  const auto hit = cache.constFind(key);
  if (hit != cache.constEnd()) return hit.value();

  QString svg = svgSource(name);
  svg.replace(QStringLiteral("@C@"), tint.name(QColor::HexRgb));
  QSvgRenderer renderer(svg.toUtf8());
  QPixmap pm(phys, phys);
  pm.fill(Qt::transparent);
  // 设了 DPR 后 QPainter 的坐标已经是**逻辑坐标**（0..px），
  // 再手动 scale(dpr) 会把图形画到可视区外——真机表现为图标直接消失。
  pm.setDevicePixelRatio(dpr);
  QPainter p(&pm);
  p.setRenderHint(QPainter::Antialiasing, true);
  if (renderer.isValid()) renderer.render(&p, QRectF(0, 0, px, px));
  p.end();
  QIcon out(pm);
  cache.insert(key, out);
  return out;
#else
  (void)name; (void)tint; (void)px;
  return QIcon();  // 没 QtSvg 的套件：退回纯文字按钮，不影响功能
#endif
}

}  // namespace radio::app::icons
