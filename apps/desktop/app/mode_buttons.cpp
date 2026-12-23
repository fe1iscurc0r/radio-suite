// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · app/mode_buttons.cpp
#include "app/mode_buttons.h"

#include <QColor>
#include <QFont>

#include "ui_common/theme.h"
#include "modes/mode_registry.h"

namespace radio::app {

std::vector<ModeButton> makeWorkflowModeButtons(QWidget* parent) {
  std::vector<ModeButton> out;
  for (const auto& spec : modes::ModeRegistry::instance().snapshot()) {
    if (spec.family == modes::ModeFamily::Radio) continue;
    QString text = QString::fromStdString(spec.name);
    if (!spec.subtitle.empty()) text += "\n" + QString::fromStdString(spec.subtitle);
    auto* button = new QPushButton(text, parent);
    button->setObjectName(QString::fromStdString(spec.id));
    button->setMinimumHeight(64);
    button->setMinimumWidth(130);
    QFont font = button->font();
    font.setPointSize(12);
    font.setBold(true);
    button->setFont(font);
    const QColor color((spec.color_rgb >> 16) & 0xff, (spec.color_rgb >> 8) & 0xff,
                       spec.color_rgb & 0xff);
    button->setStyleSheet(QString("QPushButton { background: %1; color: %2; }"
                                 "QPushButton:checked { background: %3; color: %4;"
                                 " font-weight: bold; border: 2px solid %3; }")
                             .arg(radio::app::theme::qss(color),
                                  radio::app::theme::qss(radio::app::theme::text()),
                                  radio::app::theme::qss(radio::app::theme::accent()),
                                  radio::app::theme::qss(radio::app::theme::accentInk())));
    if (!spec.description.empty())
      button->setToolTip(QString::fromStdString(spec.description));
    out.push_back({button, spec.id});
  }
  return out;
}

}  // namespace radio::app
