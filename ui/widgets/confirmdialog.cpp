#include "confirmdialog.h"
#include "uistyle.h"

#include "ElaContentDialog.h"
#include "ElaText.h"

#include <QDialog>
#include <QVBoxLayout>
#include <QWidget>

bool confirmAction(QWidget* parent,
                   const QString& title,
                   const QString& message,
                   const QString& confirmText)
{
    ElaContentDialog dialog(parent);

    auto* body = new QWidget(&dialog);
    auto* layout = new QVBoxLayout(body);
    layout->setContentsMargins(20, 24, 20, 14);

    // 字号取设置页自己的层级（标题 18 / 正文 15）：两者只差一档，
    // 不用 ElaTextType::Title —— 那是 28px 加粗，和正文摆在一起反差过大。
    auto* titleText = new ElaText(title, UiStyle::FontDialogTitle, body);
    auto* messageText = new ElaText(message, UiStyle::FontItemTitle, body);
    // 折行 QLabel 的 minimumSizeHint 只按“最长的词”算，长文案撑不出第二行会被裁；
    // 关掉折行后最小宽度等于整行文本宽度，对话框会自己加宽到放得下。
    // （mainwindow.cpp 的退出框是同一个坑，同一套解法。）
    messageText->setWordWrap(false);
    layout->addWidget(titleText);
    layout->addSpacing(10);
    layout->addWidget(messageText);
    layout->addStretch();
    dialog.setCentralWidget(body);

    dialog.setLeftButtonText(QStringLiteral("取消"));
    dialog.setMiddleButtonText(QString());
    dialog.setRightButtonText(confirmText);

    return dialog.exec() == QDialog::Accepted;
}
