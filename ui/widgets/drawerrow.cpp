// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "drawerrow.h"
#include "uistyle.h"

#include "ElaDrawerArea.h"
#include "ElaText.h"

#include <QHBoxLayout>
#include <QSizePolicy>
#include <QVBoxLayout>
#include <QWidget>

namespace DrawerRow {

Row add(ElaDrawerArea* drawer, const QString& title, const QString& description)
{
    auto* row = new QWidget;
    auto* layout = new QHBoxLayout(row);
    layout->setContentsMargins(UiStyle::CardMargin, UiStyle::ListRowMarginV,
                               UiStyle::CardMargin, UiStyle::ListRowMarginV);
    layout->setSpacing(UiStyle::DrawerRowSpacing);

    auto* text = new QWidget(row);
    text->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    auto* textLayout = new QVBoxLayout(text);
    textLayout->setContentsMargins(0, 0, 0, 0);
    textLayout->setSpacing(0);

    // 说明标签总是建出来：它的行高就是“说明那一行”的高度，后面算居中要靠它。
    auto* detail = new ElaText(description, UiStyle::FontDescription, text);
    detail->setWordWrap(true);
    detail->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    UiStyle::ApplyDetailTextColor(detail);

    auto* titleLabel = new ElaText(title, UiStyle::FontItemTitle, text);
    titleLabel->setWordWrap(false);
    textLayout->addWidget(titleLabel);
    if (description.isEmpty())
    {
        // 没有说明也把那一行的高度留出来（行高与有说明的行一致），
        // 但标题在整块里居中：上下各补 (说明行高 + 行距) / 2 —— 补完总高不变。
        detail->hide();
        const int pad = (detail->fontMetrics().height() + UiStyle::TitleDescSpacing) / 2;
        textLayout->insertSpacing(0, pad);
        textLayout->addSpacing(pad);
    }
    else
    {
        textLayout->addSpacing(UiStyle::TitleDescSpacing);
        textLayout->addWidget(detail);
    }

    layout->addWidget(text, 1);
    drawer->addDrawer(row);
    return Row{row, layout, detail};
}

} // namespace DrawerRow
