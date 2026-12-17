// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "pairingdialog.h"
#include <QCoreApplication>

#include "notify.h"
#include "uistyle.h"

#include "ElaContentDialog.h"
#include "ElaLineEdit.h"
#include "ElaPushButton.h"
#include "ElaText.h"

#include <QDialog>
#include <QRegularExpression>
#include <QRegularExpressionValidator>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>

namespace {

bool isSixDigits(const QString& text)
{
    if (text.size() != 6)
    {
        return false;
    }
    for (const QChar ch : text)
    {
        if (!ch.isDigit())
        {
            return false;
        }
    }
    return true;
}

} // namespace

bool askWirelessPairingCode(QWidget* parent,
                            const QString& deviceName,
                            const QString& endpoint,
                            QString* code)
{
    ElaContentDialog dialog(parent);

    auto* body = new QWidget(&dialog);
    auto* layout = new QVBoxLayout(body);
    layout->setContentsMargins(20, 24, 20, 14);
    layout->setSpacing(10);

    const QString title = deviceName.trimmed().isEmpty()
        ? QCoreApplication::translate("rs4a", "无线配对")
        : QCoreApplication::translate("rs4a", "配对 %1").arg(deviceName.trimmed());
    auto* titleText = new ElaText(title, UiStyle::FontDialogTitle, body);
    titleText->setWordWrap(false);
    layout->addWidget(titleText);

    auto* endpointText = new ElaText(endpoint, UiStyle::FontDescription, body);
    endpointText->setWordWrap(false);
    layout->addWidget(endpointText);

    auto* codeEdit = new ElaLineEdit(body);
    codeEdit->setPlaceholderText(QCoreApplication::translate("rs4a", "六位配对码"));
    codeEdit->setMaxLength(6);
    codeEdit->setFixedWidth(200);
    codeEdit->setValidator(new QRegularExpressionValidator(
        QRegularExpression(QStringLiteral("\\d{0,6}")), codeEdit));
    layout->addWidget(codeEdit);

    auto* hint = new ElaText(
        QCoreApplication::translate("rs4a", "配对码显示在手机的“使用配对码配对设备”弹窗中"), UiStyle::FontDescription,
        body);
    hint->setWordWrap(true);
    layout->addWidget(hint);
    layout->addStretch();

    dialog.setCentralWidget(body);
    dialog.setLeftButtonText(QCoreApplication::translate("rs4a", "取消"));
    dialog.setMiddleButtonText(QString());
    dialog.setRightButtonText(QCoreApplication::translate("rs4a", "配对"));

    // ElaContentDialog 没暴露按钮指针，只能按文字找。找不到就退化为
    // exec() 之后统一校验，功能不受影响。
    ElaPushButton* confirm = nullptr;
    for (ElaPushButton* button : dialog.findChildren<ElaPushButton*>())
    {
        if (button->text() == QCoreApplication::translate("rs4a", "配对"))
        {
            confirm = button;
            break;
        }
    }
    if (confirm)
    {
        confirm->setEnabled(false);
        QObject::connect(codeEdit, &QLineEdit::textChanged, confirm,
                         [confirm](const QString& text) {
                             confirm->setEnabled(isSixDigits(text));
                         });
        QObject::connect(codeEdit, &QLineEdit::returnPressed, confirm, [confirm]() {
            if (confirm->isEnabled())
            {
                confirm->click();
            }
        });
    }

    QTimer::singleShot(0, codeEdit, [codeEdit]() { codeEdit->setFocus(); });

    if (dialog.exec() != QDialog::Accepted)
    {
        return false;
    }

    const QString value = codeEdit->text().trimmed();
    if (!isSixDigits(value))
    {
        notifyError(parent, QCoreApplication::translate("rs4a", "无线配对"), QCoreApplication::translate("rs4a", "请输入 6 位配对码"));
        return false;
    }

    if (code)
    {
        *code = value;
    }
    return true;
}
