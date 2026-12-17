// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "confirmdialog.h"
#include <QCoreApplication>
#include "uistyle.h"

#include "ElaContentDialog.h"
#include "ElaPushButton.h"
#include "ElaText.h"

#include <QDialog>
#include <QVBoxLayout>
#include <QWidget>

namespace {

bool showContentDialog(QWidget* parent, const QString& title, const QString& message,
                       const QString& cancelText, const QString& confirmText)
{
    ElaContentDialog dialog(parent);

    auto* body = new QWidget(&dialog);
    auto* layout = new QVBoxLayout(body);
    layout->setContentsMargins(20, 24, 20, 14);

    auto* titleText = new ElaText(title, UiStyle::FontDialogTitle, body);
    titleText->setWordWrap(false);
    auto* messageText = new ElaText(message, UiStyle::FontItemTitle, body);
    if (cancelText.isEmpty()) {
        messageText->setTextFormat(Qt::RichText);
        messageText->setTextInteractionFlags(Qt::TextBrowserInteraction);
        messageText->setOpenExternalLinks(true);
        messageText->setWordWrap(true);
        constexpr int contentWidth = 480;
        messageText->setFixedWidth(contentWidth);
        messageText->setMinimumHeight(messageText->heightForWidth(contentWidth));
    } else {
        messageText->setWordWrap(false);
    }
    layout->addWidget(titleText);
    layout->addSpacing(10);
    layout->addWidget(messageText);
    layout->addStretch();
    dialog.setCentralWidget(body);

    dialog.setLeftButtonText(cancelText);
    dialog.setMiddleButtonText(QString());
    dialog.setRightButtonText(confirmText);
    if (cancelText.isEmpty()) {
        for (auto* button : dialog.findChildren<ElaPushButton*>()) {
            if (button->text().isEmpty()) button->hide();
        }
        dialog.adjustSize();
    }

    return dialog.exec() == QDialog::Accepted;
}

} // namespace

bool confirmAction(QWidget* parent, const QString& title, const QString& message,
                   const QString& confirmText)
{
    return showContentDialog(parent, title, message, QCoreApplication::translate("rs4a", "取消"), confirmText);
}

void showInformationDialog(QWidget* parent, const QString& title, const QString& richText)
{
    showContentDialog(parent, title, richText, {}, QCoreApplication::translate("rs4a", "关闭"));
}
