// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "settingspage.h"
#include <QCoreApplication>
#include "uistyle.h"

#include "ElaDoubleSpinBox.h"
#include "ElaComboBox.h"
#include "ElaLineEdit.h"
#include "ElaPushButton.h"
#include "ElaScrollPageArea.h"
#include "ElaText.h"
#include "ElaToggleSwitch.h"
#include "ElaRadioButton.h"
#include "mdnsdiscovery.h"
#include "ElaTheme.h"
#include "ElaDrawerArea.h"
#include "widgets/inputroutingwidget.h"
#include "audioplayer.h"
#include <QAudioDevice>
#include <QMediaDevices>
#include "appconfig.h"
#include "localization.h"
#include "pcsmbcredentials.h"
#include "audiorouter.h"
#include "themecontroller.h"
#include "sessionbus.h"
#include "scrcpy/scrcpyconnection.h"
#include "appwindowmemory.h"
#include "smallwindowcompat.h"
#include "confirmdialog.h"
#include "dangerpushbutton.h"
#include "ElaColorDialog.h"
#include "ElaContentDialog.h"
#include "ElaScrollArea.h"
#include "devicestate.h"
#include "utils.h"
#include "logbus.h"
#include "notify.h"
#include "processcleanup.h"

#include <QClipboard>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGuiApplication>
#include <QHeaderView>
#include <QMessageBox>
#include <QRegularExpression>
#include <QTreeWidget>
#include <QDir>
#include <QHBoxLayout>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontDatabase>
#include <QProcess>
#include <QScrollArea>
#include <QSignalBlocker>
#include <functional>
#include <QSizePolicy>
#include <QVBoxLayout>
#include <utility>


namespace {

QJsonObject editPcStorageNodes(QWidget* parent, const QJsonObject& initial)
{
    QDialog dialog(parent);
    dialog.setWindowTitle(QCoreApplication::translate("rs4a", "节点编辑器"));
    dialog.resize(680, 380);
    auto* layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(UiStyle::CardMargin, UiStyle::CardMargin, UiStyle::CardMargin, UiStyle::CardMargin);
    auto* content = new QHBoxLayout;
    layout->addLayout(content, 1);
    auto* nodes = new QTreeWidget(&dialog);
    nodes->setHeaderLabels({QCoreApplication::translate("rs4a", "节点名"), QCoreApplication::translate("rs4a", "路径")});
    nodes->setRootIsDecorated(false);
    nodes->setUniformRowHeights(true);
    nodes->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    content->addWidget(nodes, 1);
    for (auto it = initial.begin(); it != initial.end(); ++it)
        new QTreeWidgetItem(nodes, {it.key(), QDir::toNativeSeparators(it.value().toString())});

    auto* actions = new QVBoxLayout;
    content->addLayout(actions);
    auto* clear = new ElaPushButton(QCoreApplication::translate("rs4a", "清空"), &dialog);
    auto* edit = new ElaPushButton(QCoreApplication::translate("rs4a", "编辑…"), &dialog);
    auto* add = new ElaPushButton(QCoreApplication::translate("rs4a", "添加…"), &dialog);
    auto* remove = new ElaPushButton(QCoreApplication::translate("rs4a", "删除"), &dialog);
    for (auto* button : {clear, edit, add, remove}) actions->addWidget(button);
    actions->addStretch();

    const auto change = [&](QTreeWidgetItem* item) {
        QDialog form(&dialog);
        form.setWindowTitle(item ? QCoreApplication::translate("rs4a", "编辑节点") : QCoreApplication::translate("rs4a", "添加节点"));
        auto* fields = new QFormLayout(&form);
        auto* name = new ElaLineEdit(&form);
        auto* path = new ElaLineEdit(&form);
        path->setMinimumWidth(300);
        if (item) {
            name->setText(item->text(0));
            path->setText(item->text(1));
        }
        auto* row = new QHBoxLayout;
        auto* browse = new ElaPushButton(QCoreApplication::translate("rs4a", "浏览"), &form);
        row->addWidget(path);
        row->addWidget(browse);
        fields->addRow(QCoreApplication::translate("rs4a", "节点名"), name);
        fields->addRow(QCoreApplication::translate("rs4a", "路径"), row);
        auto* buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &form);
        buttons->button(QDialogButtonBox::Save)->setText(QCoreApplication::translate("rs4a", "保存"));
        buttons->button(QDialogButtonBox::Cancel)->setText(QCoreApplication::translate("rs4a", "取消"));
        fields->addRow(buttons);
        QObject::connect(browse, &ElaPushButton::clicked, &form, [&] {
            const auto folder = QFileDialog::getExistingDirectory(&form, QCoreApplication::translate("rs4a", "选择电脑目录"), path->text());
            if (!folder.isEmpty()) path->setText(QDir::toNativeSeparators(folder));
        });
        QObject::connect(buttons, &QDialogButtonBox::rejected, &form, &QDialog::reject);
        QObject::connect(buttons, &QDialogButtonBox::accepted, &form, [&] {
            const QString key = name->text().trimmed();
            const QString folder = QDir::fromNativeSeparators(path->text().trimmed());
            static const QRegularExpression localDrive(QStringLiteral("^[A-Za-z]:/"));
            static const QRegularExpression invalidName(QStringLiteral(R"([/\\\x00-\x1f])"));
            bool duplicate = false;
            for (int i = 0; i < nodes->topLevelItemCount(); ++i) {
                auto* other = nodes->topLevelItem(i);
                if (other != item && other->text(0) == key) duplicate = true;
            }
            if (key.isEmpty() || key == "." || key == ".." || key.toUtf8().size() > 255
                || key.contains(invalidName) || duplicate || !localDrive.match(folder).hasMatch()
                || !QFileInfo(folder).isDir()) {
                QMessageBox::warning(&form, QCoreApplication::translate("rs4a", "无法保存节点"),
                    QCoreApplication::translate("rs4a", "请输入唯一的目录名和有效的本地磁盘目录。"));
                return;
            }
            if (!item) item = new QTreeWidgetItem(nodes);
            item->setText(0, key);
            item->setText(1, QDir::toNativeSeparators(QDir::cleanPath(folder)));
            nodes->setCurrentItem(item);
            form.accept();
        });
        form.exec();
    };
    const auto updateSelection = [&] {
        edit->setEnabled(nodes->currentItem());
        remove->setEnabled(nodes->currentItem());
        clear->setEnabled(nodes->topLevelItemCount() > 0);
    };
    QObject::connect(nodes, &QTreeWidget::currentItemChanged, &dialog, updateSelection);
    QObject::connect(nodes, &QTreeWidget::itemDoubleClicked, &dialog, change);
    QObject::connect(clear, &ElaPushButton::clicked, &dialog, [&] { nodes->clear(); updateSelection(); });
    QObject::connect(edit, &ElaPushButton::clicked, &dialog, [&] { if (auto* item = nodes->currentItem()) change(item); });
    QObject::connect(add, &ElaPushButton::clicked, &dialog, [&] { change(nullptr); updateSelection(); });
    QObject::connect(remove, &ElaPushButton::clicked, &dialog, [&] { delete nodes->currentItem(); updateSelection(); });
    updateSelection();

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dialog);
    buttons->button(QDialogButtonBox::Save)->setText(QCoreApplication::translate("rs4a", "保存"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QCoreApplication::translate("rs4a", "取消"));
    layout->addWidget(buttons);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (dialog.exec() != QDialog::Accepted) return initial;

    QJsonObject result;
    for (int i = 0; i < nodes->topLevelItemCount(); ++i) {
        const auto* item = nodes->topLevelItem(i);
        result.insert(item->text(0), QDir::fromNativeSeparators(item->text(1)));
    }
    return result;
}

QString currentDeviceSerialForCompat()
{
    const ScrcpyConnection* conn = SessionBus::instance()->connection();
    const QString activeSerial = (conn && conn->isActive()) ? conn->serial() : QString();
    const QString target =
        DeviceState::targetSerial(activeSerial, SessionBus::instance()->selectedSerial());
    if (!target.isEmpty())
    {
        return target;
    }
    const QStringList online = SessionBus::instance()->onlineAdbSerials();
    return online.size() == 1 ? online.first() : QString();
}

void editSmallWindowTargets(QWidget* parent, const QString& serial)
{
    ElaContentDialog dialog(parent);
    dialog.setWindowTitle(QCoreApplication::translate("rs4a", "小窗适配模式列表"));

    auto* body = new QWidget(&dialog);
    auto* layout = new QVBoxLayout(body);
    layout->setContentsMargins(20, 24, 20, 14);
    layout->setSpacing(10);

    auto* titleLabel = new ElaText(
        QCoreApplication::translate("rs4a", "小窗适配模式列表"),
        UiStyle::FontDialogTitle, body);
    titleLabel->setWordWrap(false);
    layout->addWidget(titleLabel);

    auto* addRowLayout = new QHBoxLayout;
    addRowLayout->setSpacing(8);
    auto* addBlank = new ElaPushButton(
        QCoreApplication::translate("rs4a", "增加条目"), body);
    auto* addCurrentId = new ElaPushButton(
        QCoreApplication::translate("rs4a", "增加当前手机 ID"), body);
    auto* addCurrentModel = new ElaPushButton(
        QCoreApplication::translate("rs4a", "增加当前手机机型"), body);
    addRowLayout->addWidget(addBlank);
    addRowLayout->addWidget(addCurrentId);
    addRowLayout->addWidget(addCurrentModel);
    addRowLayout->addStretch();
    layout->addLayout(addRowLayout);

    auto* scroll = new ElaScrollArea(body);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    auto* rowsHost = new QWidget(scroll);
    rowsHost->setObjectName(QStringLiteral("smallWindowTargetRows"));
    rowsHost->setStyleSheet(QStringLiteral("QWidget#smallWindowTargetRows{background:transparent;}"));
    auto* rowsLayout = new QVBoxLayout(rowsHost);
    rowsLayout->setContentsMargins(0, 0, 0, 0);
    rowsLayout->setSpacing(8);
    rowsLayout->addStretch();
    scroll->setWidget(rowsHost);
    layout->addWidget(scroll, 1);

    auto* validationLabel = new ElaText(QString(), UiStyle::FontDescription, body);
    validationLabel->setWordWrap(true);
    validationLabel->setStyleSheet(QStringLiteral("color:#c42b1c;"));
    validationLabel->hide();
    layout->addWidget(validationLabel);

    const QStringList helpCommands{
        QStringLiteral("adb shell settings get secure android_id"),
        QStringLiteral("getprop ro.product.manufacturer"),
        QStringLiteral("getprop ro.product.brand"),
        QStringLiteral("getprop ro.product.model"),
        QStringLiteral("getprop ro.product.name"),
        QStringLiteral("getprop ro.product.device"),
    };
    const auto commandLink = [&helpCommands](int index) {
        return QStringLiteral("<a href=\"copy:%1\">%2</a>")
            .arg(index)
            .arg(helpCommands.at(index).toHtmlEscaped());
    };

    auto* idHelp = new ElaText(
        QCoreApplication::translate(
            "rs4a",
            "设备 ID 可通过 %1 获得，将仅在本地保存，不做他用")
            .arg(commandLink(0)),
        UiStyle::FontDescription, body);
    idHelp->setTextFormat(Qt::RichText);
    idHelp->setWordWrap(true);
    idHelp->setTextInteractionFlags(Qt::LinksAccessibleByMouse | Qt::LinksAccessibleByKeyboard);
    UiStyle::ApplyDetailTextColor(idHelp);
    layout->addWidget(idHelp);

    auto* modelHelp = new ElaText(
        QCoreApplication::translate(
            "rs4a",
            "制造商、品牌、机型、名称和设备以逗号分隔，逗号后不要额外增加空格，"
            "分别可通过 %1、%2、%3、%4、%5 获得，空置某段视为匹配任何值（不允许全空），"
            "如 Microsoft Corporation,Windows,Subsystem for Android(TM),windows_x86_64 "
            "就是省略了最后一个字段的合法型号")
            .arg(commandLink(1), commandLink(2), commandLink(3), commandLink(4), commandLink(5)),
        UiStyle::FontDescription, body);
    modelHelp->setTextFormat(Qt::RichText);
    modelHelp->setWordWrap(true);
    modelHelp->setTextInteractionFlags(Qt::LinksAccessibleByMouse | Qt::LinksAccessibleByKeyboard);
    UiStyle::ApplyDetailTextColor(modelHelp);
    layout->addWidget(modelHelp);

    const auto copyHelpCommand = [&dialog, helpCommands](const QString& link) {
        if (!link.startsWith(QStringLiteral("copy:")))
        {
            return;
        }
        bool ok = false;
        const int index = link.mid(5).toInt(&ok);
        if (!ok || index < 0 || index >= helpCommands.size())
        {
            return;
        }
        const QString command = helpCommands.at(index);
        QGuiApplication::clipboard()->setText(command);
        notifySuccess(&dialog, QCoreApplication::translate("rs4a", "已复制"), command);
    };
    QObject::connect(idHelp, &QLabel::linkActivated, &dialog, copyHelpCommand);
    QObject::connect(modelHelp, &QLabel::linkActivated, &dialog, copyHelpCommand);

    struct RowState
    {
        QWidget* widget{nullptr};
        ElaComboBox* kindCombo{nullptr};
        ElaLineEdit* edit{nullptr};
    };
    QList<RowState> rows;
    std::function<void()> refreshState;

    const auto collectTargets = [&](QVector<SmallWindowCompat::Target>* targets,
                                    QString* errorMessage) {
        targets->clear();
        for (int index = 0; index < rows.size(); ++index)
        {
            const RowState& row = rows.at(index);
            const auto kind =
                static_cast<SmallWindowCompat::Kind>(row.kindCombo->currentData().toInt());
            QString normalized;
            QString error;
            if (!SmallWindowCompat::normalizeValue(kind, row.edit->text(),
                                                   &normalized, &error))
            {
                if (errorMessage)
                {
                    *errorMessage = QCoreApplication::translate(
                        "rs4a", "第 %1 条：%2").arg(index + 1).arg(error);
                }
                return false;
            }
            for (const SmallWindowCompat::Target& existing : *targets)
            {
                if (existing.kind == kind
                    && (kind == SmallWindowCompat::Kind::DeviceId
                            ? existing.value.compare(normalized, Qt::CaseInsensitive) == 0
                            : existing.value == normalized))
                {
                    if (errorMessage)
                    {
                        *errorMessage = QCoreApplication::translate(
                            "rs4a", "存在重复的条目：%1").arg(normalized);
                    }
                    return false;
                }
            }
            targets->append(SmallWindowCompat::Target{0, kind, normalized});
        }
        return true;
    };

    const auto updatePlaceholder = [](ElaComboBox* combo, ElaLineEdit* edit) {
        const auto kind = static_cast<SmallWindowCompat::Kind>(combo->currentData().toInt());
        edit->setPlaceholderText(kind == SmallWindowCompat::Kind::DeviceId
                                     ? QStringLiteral("id")
                                     : QCoreApplication::translate("rs4a", "制造商,品牌,机型,名称,设备"));
    };

    auto addRow = [&](SmallWindowCompat::Kind kind, const QString& value) {
        auto* rowWidget = new QWidget(rowsHost);
        auto* rowLayout = new QHBoxLayout(rowWidget);
        rowLayout->setContentsMargins(0, 0, 0, 0);
        rowLayout->setSpacing(8);

        auto* kindCombo = new ElaComboBox(rowWidget);
        kindCombo->addItem(QCoreApplication::translate("rs4a", "按设备ID"),
                           static_cast<int>(SmallWindowCompat::Kind::DeviceId));
        kindCombo->addItem(QCoreApplication::translate("rs4a", "按型号"),
                           static_cast<int>(SmallWindowCompat::Kind::Model));
        kindCombo->setCurrentIndex(kind == SmallWindowCompat::Kind::DeviceId ? 0 : 1);
        kindCombo->setFixedWidth(112);
        rowLayout->addWidget(kindCombo);

        auto* edit = new ElaLineEdit(rowWidget);
        edit->setText(value);
        edit->setCursorPosition(0);
        updatePlaceholder(kindCombo, edit);
        rowLayout->addWidget(edit, 1);

        auto* remove = new ElaPushButton(
            QCoreApplication::translate("rs4a", "删除"), rowWidget);
        remove->setFixedWidth(64);
        rowLayout->addWidget(remove);

        rowsLayout->insertWidget(rowsLayout->count() - 1, rowWidget);
        rows.append(RowState{rowWidget, kindCombo, edit});

        QObject::connect(kindCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
                         rowWidget, [kindCombo, edit, updatePlaceholder, &refreshState](int) {
                             updatePlaceholder(kindCombo, edit);
                             if (refreshState)
                             {
                                 refreshState();
                             }
                         });
        QObject::connect(edit, &QLineEdit::textChanged, rowWidget,
                         [&refreshState](const QString&) {
                             if (refreshState)
                             {
                                 refreshState();
                             }
                         });
        QObject::connect(remove, &ElaPushButton::clicked, &dialog,
                         [&rows, &rowsLayout, &refreshState, rowWidget] {
                             for (int i = 0; i < rows.size(); ++i)
                             {
                                 if (rows.at(i).widget == rowWidget)
                                 {
                                     rows.removeAt(i);
                                     break;
                                 }
                             }
                             rowsLayout->removeWidget(rowWidget);
                             rowWidget->deleteLater();
                             if (refreshState)
                             {
                                 refreshState();
                             }
                         });
        return edit;
    };

    for (const SmallWindowCompat::Target& target : SmallWindowCompat::listTargets())
    {
        addRow(target.kind, target.value);
    }

    dialog.setCentralWidget(body);
    dialog.setLeftButtonText(QCoreApplication::translate("rs4a", "取消"));
    dialog.setMiddleButtonText(QString());
    dialog.setRightButtonText(QCoreApplication::translate("rs4a", "保存"));
    dialog.resize(760, 580);

    ElaPushButton* saveButton = nullptr;
    for (ElaPushButton* button : dialog.findChildren<ElaPushButton*>())
    {
        if (button->text() == QCoreApplication::translate("rs4a", "保存"))
        {
            saveButton = button;
            break;
        }
    }
    refreshState = [&] {
        QVector<SmallWindowCompat::Target> targets;
        QString error;
        const bool valid = collectTargets(&targets, &error);
        validationLabel->setText(valid ? QString() : error);
        validationLabel->setVisible(!valid);
        if (saveButton)
        {
            saveButton->setEnabled(valid);
        }
    };
    refreshState();

    SmallWindowCompat::DeviceInfo currentInfo;
    bool currentInfoLoaded = false;
    if (serial.isEmpty())
    {
        const QString noDevice = QCoreApplication::translate(
            "rs4a", "请先连接并选择一台设备");
        addCurrentId->setEnabled(false);
        addCurrentModel->setEnabled(false);
        addCurrentId->setToolTip(noDevice);
        addCurrentModel->setToolTip(noDevice);
    }
    else
    {
        addCurrentId->setEnabled(false);
        addCurrentModel->setEnabled(false);
        const QString probing = QCoreApplication::translate("rs4a", "正在读取当前设备信息…");
        addCurrentId->setToolTip(probing);
        addCurrentModel->setToolTip(probing);
        auto* probe = new AdbCommand(&dialog);
        QObject::connect(probe, &AdbCommand::finished, &dialog,
                         [probe, addCurrentId, addCurrentModel, &currentInfo,
                          &currentInfoLoaded](bool ok, const QString& output,
                                              const QString& errorMessage) {
                             if (!ok)
                             {
                                 const QString tip = QCoreApplication::translate(
                                     "rs4a", "读取当前设备信息失败：%1").arg(errorMessage);
                                 addCurrentId->setToolTip(tip);
                                 addCurrentModel->setToolTip(tip);
                                 return;
                             }
                             currentInfo = SmallWindowCompat::parseProbe(output);
                             currentInfoLoaded = !currentInfo.isEmpty();
                             const bool hasId = !currentInfo.androidId.trimmed().isEmpty();
                             const QString modelPattern =
                                 SmallWindowCompat::modelPatternFor(currentInfo);
                             const bool hasModel = !modelPattern
                                                        .split(QLatin1Char(','),
                                                               Qt::KeepEmptyParts)
                                                        .join(QString())
                                                        .isEmpty();
                             addCurrentId->setEnabled(hasId);
                             addCurrentModel->setEnabled(hasModel);
                             addCurrentId->setToolTip(
                                 hasId ? QCoreApplication::translate("rs4a", "添加当前设备的 Android ID")
                                       : QCoreApplication::translate("rs4a", "未读取到设备 ID"));
                             addCurrentModel->setToolTip(
                                 hasModel ? QCoreApplication::translate("rs4a", "添加当前设备的型号字段")
                                          : QCoreApplication::translate("rs4a", "未读取到型号字段"));
                         });
        probe->start({QStringLiteral("-s"), serial, QStringLiteral("shell"),
                      SmallWindowCompat::probeCommand()});
    }

    QObject::connect(addBlank, &ElaPushButton::clicked, &dialog, [&] {
        auto* edit = addRow(SmallWindowCompat::Kind::Model, QString());
        edit->setFocus(Qt::OtherFocusReason);
    });
    QObject::connect(addCurrentId, &ElaPushButton::clicked, &dialog, [&] {
        if (!currentInfoLoaded || currentInfo.androidId.trimmed().isEmpty())
        {
            return;
        }
        auto* edit = addRow(SmallWindowCompat::Kind::DeviceId,
                            currentInfo.androidId.trimmed());
        edit->setFocus(Qt::OtherFocusReason);
    });
    QObject::connect(addCurrentModel, &ElaPushButton::clicked, &dialog, [&] {
        if (!currentInfoLoaded)
        {
            return;
        }
        const QString pattern = SmallWindowCompat::modelPatternFor(currentInfo);
        QString normalized;
        QString error;
        if (!SmallWindowCompat::normalizeValue(SmallWindowCompat::Kind::Model, pattern,
                                               &normalized, &error))
        {
            validationLabel->setText(error);
            validationLabel->setVisible(true);
            return;
        }
        auto* edit = addRow(SmallWindowCompat::Kind::Model, normalized);
        edit->setFocus(Qt::OtherFocusReason);
    });

    if (dialog.exec() != QDialog::Accepted)
    {
        return;
    }
    QVector<SmallWindowCompat::Target> targets;
    QString error;
    if (!collectTargets(&targets, &error) || !SmallWindowCompat::saveTargets(targets))
    {
        notifyError(parent, QCoreApplication::translate("rs4a", "无法保存列表"),
                    error.isEmpty() ? QCoreApplication::translate("rs4a", "写入本地数据库失败")
                                    : error);
    }
}

} // namespace

ElaText* SettingsPage::detailText(const QString& text, QWidget* parent)
{
    auto* label = new ElaText(text, UiStyle::FontDescription, parent);
    UiStyle::ApplyDetailTextColor(label);
    m_detailLabels.append(label);
    return label;
}

DrawerRow::Row SettingsPage::addDrawerRow(ElaDrawerArea* drawer, const QString& title,
                                          const QString& description)
{
    const auto row = DrawerRow::add(drawer, title, description);
    m_detailLabels.append(row.detail);
    return row;
}

SettingsPage::SettingsPage(QWidget* parent)
    : ElaScrollPage(parent)
{
    // 说明文字统一灰色（与投屏页包名同色）；主题切换时按新主题重刷。
    connect(eTheme, &ElaTheme::themeModeChanged, this, [this](ElaThemeType::ThemeMode) {
        for (ElaText* label : m_detailLabels)
        {
            UiStyle::ApplyDetailTextColor(label);
        }
    });

    m_content = new QWidget(this);
    m_content->setWindowTitle(QCoreApplication::translate("rs4a", "设置"));
    m_content->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    auto* root = new QVBoxLayout(m_content);
    root->setContentsMargins(UiStyle::PageMargin, UiStyle::PageMargin, UiStyle::PageMargin, UiStyle::PageMargin);
    root->setSpacing(UiStyle::CardSpacing);

    // ---- 外观 ---------------------------------------------------------------
    //
    // 三选一：跟随系统（默认）/ 深色 / 浅色。
    // 这里只表达"用户想要哪一种"，真正切 eTheme 的是 ThemeController ——
    // 它同时还要处理"系统事件"和"标题栏按钮"两条路径，集中在一处才不会互相打架。
    m_sectionAppearance = new ElaText(QCoreApplication::translate("rs4a", "外观"), UiStyle::FontSectionTitle, m_content);
    m_sectionAppearance->setWordWrap(false);
    UiStyle::ApplySemibold(m_sectionAppearance);
    root->addWidget(m_sectionAppearance);

    const auto languageStatusText = [] {
        return QCoreApplication::translate("rs4a", "当前：%1")
            .arg(Localization::nativeLanguageName(Localization::effectiveLanguage()));
    };

    auto* languageCard = new ElaScrollPageArea(m_content);
    languageCard->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    auto* languageLayout = new QHBoxLayout(languageCard);
    languageLayout->setContentsMargins(UiStyle::CardMargin, UiStyle::CardMargin,
                                       UiStyle::CardMargin, UiStyle::CardMargin);
    languageLayout->setSpacing(UiStyle::DrawerRowSpacing);
    auto* languageIcon = new ElaText(QString(), 18, languageCard);
    languageIcon->setElaIcon(ElaIconType::Globe);
    languageIcon->setFixedSize(24, 24);
    languageIcon->setWordWrap(false);
    languageLayout->addWidget(languageIcon);
    auto* languageTitle = new ElaText(QCoreApplication::translate("rs4a", "语言/Language"),
                                      UiStyle::FontItemTitle, languageCard);
    languageTitle->setWordWrap(false);
    languageLayout->addWidget(languageTitle);
    m_languageCurrent = detailText(languageStatusText(), languageCard);
    m_languageCurrent->setWordWrap(false);
    languageLayout->addWidget(m_languageCurrent);
    languageLayout->addStretch();
    auto* adjustLanguage = new ElaPushButton(QCoreApplication::translate("rs4a", "调整..."), languageCard);
    adjustLanguage->setFixedWidth(96);
    languageLayout->addWidget(adjustLanguage);
    root->addWidget(languageCard);

    connect(adjustLanguage, &ElaPushButton::clicked, this, [this, languageStatusText] {
        ElaContentDialog dialog(this);
        const QString titleText = QCoreApplication::translate("rs4a", "选择语言");
        dialog.setWindowTitle(titleText);

        auto* body = new QWidget(&dialog);
        auto* layout = new QVBoxLayout(body);
        layout->setContentsMargins(20, 24, 20, 14);
        layout->setSpacing(10);

        auto* title = new ElaText(titleText, UiStyle::FontDialogTitle, body);
        title->setWordWrap(false);
        layout->addWidget(title);
        auto* hint = new ElaText(QCoreApplication::translate("rs4a", "切换界面语言后程序将自动重启。"),
                                 UiStyle::FontDescription, body);
        UiStyle::ApplyDetailTextColor(hint);
        hint->setWordWrap(false);
        layout->addWidget(hint);
        layout->addSpacing(4);

        auto* systemRadio = new ElaRadioButton(QCoreApplication::translate("rs4a", "跟随系统"), body);
        auto* chineseRadio = new ElaRadioButton(QCoreApplication::translate("rs4a", "简体中文"), body);
        auto* englishRadio = new ElaRadioButton(QStringLiteral("English"), body);
        switch (AppConfig::language)
        {
        case AppConfig::Language::Chinese:
            chineseRadio->setChecked(true);
            break;
        case AppConfig::Language::English:
            englishRadio->setChecked(true);
            break;
        case AppConfig::Language::System:
            systemRadio->setChecked(true);
            break;
        }
        layout->addWidget(systemRadio);
        layout->addWidget(chineseRadio);
        layout->addWidget(englishRadio);
        layout->addStretch();

        dialog.setCentralWidget(body);
        dialog.setLeftButtonText(QCoreApplication::translate("rs4a", "取消"));
        dialog.setMiddleButtonText(QString());
        dialog.setRightButtonText(QCoreApplication::translate("rs4a", "保存"));

        if (dialog.exec() != QDialog::Accepted)
        {
            return;
        }

        const AppConfig::Language chosen = englishRadio->isChecked() ? AppConfig::Language::English
                                          : chineseRadio->isChecked() ? AppConfig::Language::Chinese
                                                                      : AppConfig::Language::System;
        const AppConfig::Language previousChoice = AppConfig::language;
        const AppConfig::Language before = Localization::effectiveLanguage();
        if (chosen != AppConfig::language)
        {
            AppConfig::language = chosen;
            AppConfig::save();
        }
        if (Localization::effectiveLanguage() != before)
        {
            // 先临时切到目标语言，再用目标语言询问是否重启；取消则恢复原偏好与原界面语言。
            Localization::installTranslators(*QCoreApplication::instance());
            const bool restart = confirmAction(
                this,
                QCoreApplication::translate("rs4a", "切换界面语言"),
                QCoreApplication::translate("rs4a", "将重启 Real Subsystem for Android™，已有的手机连接将断开。"),
                QCoreApplication::translate("rs4a", "确认"));
            if (!restart)
            {
                AppConfig::language = previousChoice;
                AppConfig::save();
                Localization::installTranslators(*QCoreApplication::instance());
                m_languageCurrent->setText(languageStatusText());
                return;
            }
            Localization::requestRestart();
            if (QWidget* top = window())
            {
                top->close();
            }
            return;
        }
        m_languageCurrent->setText(languageStatusText());
    });

    m_drawerAppearance = new ElaDrawerArea(m_content);
    m_drawerAppearance->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    m_drawerAppearance->setHeaderHeight(54);
    auto* appearanceHeader = new QWidget;
    auto* appearanceHeaderLayout = new QHBoxLayout(appearanceHeader);
    appearanceHeaderLayout->setContentsMargins(UiStyle::CardMargin, UiStyle::CardMargin, UiStyle::CardMargin, UiStyle::CardMargin);
    auto* appearanceTitle = new ElaText(QCoreApplication::translate("rs4a", "外观设置"), UiStyle::FontItemTitle, appearanceHeader);
    appearanceTitle->setWordWrap(false);
    appearanceHeaderLayout->addWidget(appearanceTitle);
    appearanceHeaderLayout->addStretch();
    m_drawerAppearance->setDrawerHeader(appearanceHeader);

    auto* appearanceBody = new QWidget;
    auto* appearanceBodyLayout = new QVBoxLayout(appearanceBody);
    appearanceBodyLayout->setContentsMargins(UiStyle::CardMargin, UiStyle::CardMargin, UiStyle::CardMargin, UiStyle::CardMargin);
    appearanceBodyLayout->setSpacing(12);

    // 同一父控件 → QRadioButton 自动互斥，不需要另建 QButtonGroup。
    m_radioThemeSystem = new ElaRadioButton(QCoreApplication::translate("rs4a", "跟随系统"), appearanceBody);
    m_radioThemeDark = new ElaRadioButton(QCoreApplication::translate("rs4a", "深色"), appearanceBody);
    m_radioThemeLight = new ElaRadioButton(QCoreApplication::translate("rs4a", "浅色"), appearanceBody);
    appearanceBodyLayout->addWidget(m_radioThemeSystem);
    appearanceBodyLayout->addWidget(m_radioThemeDark);
    appearanceBodyLayout->addWidget(m_radioThemeLight);

    m_drawerAppearance->addDrawer(appearanceBody);

    // 主题色单独占一个抽屉子项：Ela 会在相邻子项之间画分割线，正好是需求里那条线。
    auto* accentBody = new QWidget;
    auto* accentBodyLayout = new QVBoxLayout(accentBody);
    accentBodyLayout->setContentsMargins(UiStyle::CardMargin, UiStyle::CardMargin,
                                         UiStyle::CardMargin, UiStyle::CardMargin);
    accentBodyLayout->setSpacing(12);
    auto* accentTitle = new ElaText(QCoreApplication::translate("rs4a", "主题色"), UiStyle::FontItemTitle, accentBody);
    accentTitle->setWordWrap(false);
    accentBodyLayout->addWidget(accentTitle);

    m_radioAccentDefault = new ElaRadioButton(QCoreApplication::translate("rs4a", "默认"), accentBody);
    m_radioAccentSystem = new ElaRadioButton(QCoreApplication::translate("rs4a", "跟随系统"), accentBody);
    m_radioAccentCustom = new ElaRadioButton(QCoreApplication::translate("rs4a", "自定义"), accentBody);
    accentBodyLayout->addWidget(m_radioAccentDefault);
    accentBodyLayout->addWidget(m_radioAccentSystem);
    {
        auto* customRow = new QHBoxLayout;
        customRow->setContentsMargins(0, 0, 0, 0);
        customRow->addWidget(m_radioAccentCustom);
        customRow->addStretch();
        m_btAccentChoose = new ElaPushButton(QCoreApplication::translate("rs4a", "选择..."), accentBody);
        m_btAccentChoose->setFixedWidth(96);
        customRow->addWidget(m_btAccentChoose);
        accentBodyLayout->addLayout(customRow);
    }
    m_drawerAppearance->addDrawer(accentBody);
    root->addWidget(m_drawerAppearance);

    // 三个主题色单选共用一个父控件 → 自动互斥。
    const auto syncAccentRadios = [this] {
        const QSignalBlocker blockDefault(m_radioAccentDefault);
        const QSignalBlocker blockSystem(m_radioAccentSystem);
        const QSignalBlocker blockCustom(m_radioAccentCustom);
        m_radioAccentDefault->setChecked(AppConfig::appearanceAccent
                                         == AppConfig::AppearanceAccent::Default);
        m_radioAccentSystem->setChecked(AppConfig::appearanceAccent
                                        == AppConfig::AppearanceAccent::System);
        m_radioAccentCustom->setChecked(AppConfig::appearanceAccent
                                        == AppConfig::AppearanceAccent::Custom);
    };
    syncAccentRadios();
    connect(m_radioAccentDefault, &ElaRadioButton::toggled, this, [](bool checked) {
        if (checked)
        {
            ThemeController::instance()->setAccentPreference(AppConfig::AppearanceAccent::Default);
        }
    });
    connect(m_radioAccentSystem, &ElaRadioButton::toggled, this, [](bool checked) {
        if (checked)
        {
            ThemeController::instance()->setAccentPreference(AppConfig::AppearanceAccent::System);
        }
    });
    connect(m_radioAccentCustom, &ElaRadioButton::toggled, this, [](bool checked) {
        if (checked)
        {
            // 只切到"自定义"：先用上次保存的颜色，要换颜色点右边的“选择...”。
            ThemeController::instance()->setAccentPreference(AppConfig::AppearanceAccent::Custom);
        }
    });
    connect(m_btAccentChoose, &ElaPushButton::clicked, this, [this, syncAccentRadios] {
        ElaColorDialog dialog(this);
        dialog.setWindowTitle(QCoreApplication::translate("rs4a", "选择主题色"));
        dialog.setCurrentColor(QColor::fromString(AppConfig::appearanceAccentCustom));
        connect(&dialog, &ElaColorDialog::colorSelected, this,
                [syncAccentRadios](const QColor& color) {
            if (!color.isValid())
            {
                return;
            }
            ThemeController::instance()->setAccentPreference(
                AppConfig::AppearanceAccent::Custom, color.name(QColor::HexRgb));
            syncAccentRadios();
        });
        dialog.exec();
    });
    connect(ThemeController::instance(), &ThemeController::accentPreferenceChanged, this,
            [syncAccentRadios](AppConfig::AppearanceAccent) { syncAccentRadios(); });

    // 单选 → 偏好。toggled 会连未选中那个也发一次，只认 checked。
    connect(m_radioThemeSystem, &ElaRadioButton::toggled, this, [](bool checked) {
        if (checked)
        {
            ThemeController::instance()->setPreference(AppConfig::AppearanceTheme::System);
        }
    });
    connect(m_radioThemeDark, &ElaRadioButton::toggled, this, [](bool checked) {
        if (checked)
        {
            ThemeController::instance()->setPreference(AppConfig::AppearanceTheme::Dark);
        }
    });
    connect(m_radioThemeLight, &ElaRadioButton::toggled, this, [](bool checked) {
        if (checked)
        {
            ThemeController::instance()->setPreference(AppConfig::AppearanceTheme::Light);
        }
    });

    // 回显：构造时读一次；标题栏按钮改了偏好时由控制器通知过来。
    const auto syncThemeRadios = [this](AppConfig::AppearanceTheme theme) {
        const QSignalBlocker blockSystem(m_radioThemeSystem);
        const QSignalBlocker blockDark(m_radioThemeDark);
        const QSignalBlocker blockLight(m_radioThemeLight);
        m_radioThemeSystem->setChecked(theme == AppConfig::AppearanceTheme::System);
        m_radioThemeDark->setChecked(theme == AppConfig::AppearanceTheme::Dark);
        m_radioThemeLight->setChecked(theme == AppConfig::AppearanceTheme::Light);
    };
    syncThemeRadios(ThemeController::preference());
    connect(ThemeController::instance(), &ThemeController::preferenceChanged, this,
            syncThemeRadios);


    m_adbRestartCommand = new AdbCommand(this);
    m_adbKillCommand = new AdbCommand(this);
    m_adbTaskkill = new QProcess(this);
    connect(m_adbTaskkill, &QProcess::finished, this,
            [this](int exitCode, QProcess::ExitStatus) {
                LogBus::instance()->append(
                    QCoreApplication::translate("rs4a", "taskkill adb.exe 已结束（exit=%1），正在重新启动")
                        .arg(exitCode));
                m_adbRestartCommand->start({QStringLiteral("start-server")});
            });

    // 试跑 `adb version`。用它而不是 `adb devices`：version 不碰 server，
    // 不会像 devices 那样在 server 没起来时顺手把它拉起来。
    m_adbPathProbe = new QProcess(this);
    connect(m_adbPathProbe, &QProcess::finished, this,
            [this](int exitCode, QProcess::ExitStatus status) {
                m_btTestAdb->setEnabled(true);
                const QString out = QString::fromLocal8Bit(m_adbPathProbe->readAllStandardOutput());
                const QString err = QString::fromLocal8Bit(m_adbPathProbe->readAllStandardError());
                const QString versionLine = out.trimmed().section(QLatin1Char('\n'), 0, 0).trimmed();
                if (status == QProcess::NormalExit && exitCode == 0)
                {
                    notifySuccess(this, QCoreApplication::translate("rs4a", "adb 可用"),
                                  versionLine.isEmpty() ? AppConfig::adbPath : versionLine);
                    LogBus::instance()->append(
                        QCoreApplication::translate("rs4a", "adb 测试通过：%1%2")
                            .arg(AppConfig::adbPath,
                                 versionLine.isEmpty() ? QString() : QStringLiteral("（%1）").arg(versionLine)));
                }
                else
                {
                    const QString reason = err.trimmed().isEmpty()
                        ? QCoreApplication::translate("rs4a", "退出码 %1").arg(exitCode)
                        : err.trimmed();
                    notifyError(this, QCoreApplication::translate("rs4a", "adb 不可用"), reason);
                    LogBus::instance()->append(
                        LogLevel::Error,
                        QCoreApplication::translate("rs4a", "adb 测试失败：%1（%2）").arg(AppConfig::adbPath, reason));
                }
            });
    connect(m_adbPathProbe, &QProcess::errorOccurred, this,
            [this](QProcess::ProcessError error) {
                // FailedToStart 不会再有 finished()，必须在这里收尾，否则按钮永远灰着。
                if (error != QProcess::FailedToStart)
                {
                    return;
                }
                m_btTestAdb->setEnabled(true);
                const QString reason = QCoreApplication::translate("rs4a", "无法启动：%1").arg(m_adbPathProbe->errorString());
                notifyError(this, QCoreApplication::translate("rs4a", "adb 不可用"), reason);
                LogBus::instance()->append(
                    LogLevel::Error,
                    QCoreApplication::translate("rs4a", "adb 测试失败：%1（%2）").arg(AppConfig::adbPath, reason));
            });
    connect(m_adbRestartCommand, &AdbCommand::finished, this,
            [this](bool ok, const QString&, const QString& errorMessage) {
                m_btRequestAdbRestart->setEnabled(true);
                m_btKillAdbServer->setEnabled(true);
                if (ok)
                {
                    notifySuccess(this,
                                  QCoreApplication::translate("rs4a", "adb 服务已启动"),
                                  QCoreApplication::translate("rs4a", "adb start-server 已完成。"));
                    LogBus::instance()->append(
                        QCoreApplication::translate("rs4a", "adb start-server 已完成"));
                }
                else
                {
                    notifyError(this,
                                QCoreApplication::translate("rs4a", "启动 adb 服务失败"),
                                errorMessage);
                    LogBus::instance()->append(
                        LogLevel::Error,
                        QCoreApplication::translate("rs4a", "adb start-server 失败：%1").arg(errorMessage));
                }
            });

    connect(m_adbKillCommand, &AdbCommand::finished, this,
            [this](bool ok, const QString&, const QString& errorMessage) {
                if (!ok)
                {
                    m_btRequestAdbRestart->setEnabled(true);
                    m_btKillAdbServer->setEnabled(true);
                    notifyError(this,
                                QCoreApplication::translate("rs4a", "杀死 adb 服务失败"),
                                errorMessage);
                    LogBus::instance()->append(
                        LogLevel::Error,
                        QCoreApplication::translate("rs4a", "adb kill-server 失败：%1").arg(errorMessage));
                    return;
                }

                LogBus::instance()->append(
                    QCoreApplication::translate("rs4a", "adb kill-server 已完成，正在重新启动"));
                m_adbRestartCommand->start({QStringLiteral("start-server")});
            });

    m_sectionPicture = new ElaText(QCoreApplication::translate("rs4a", "画面调节"), UiStyle::FontSectionTitle, m_content);
    m_sectionPicture->setWordWrap(false);
    UiStyle::ApplySemibold(m_sectionPicture);
    root->addWidget(m_sectionPicture);

    auto* videoCard = new ElaScrollPageArea(m_content);
    videoCard->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    auto* videoLayout = new QHBoxLayout(videoCard);
    // 卡片外层统一 12 的边距；内层文本布局不再加边距（否则左侧会双倍缩进、
    // 右侧控件又按默认边距贴边，和别的卡片对不齐）。
    videoLayout->setContentsMargins(UiStyle::CardMargin, UiStyle::CardMargin, UiStyle::CardMargin, UiStyle::CardMargin);
    auto* videoText = new QWidget(videoCard);
    videoText->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    auto* videoTextLayout = new QVBoxLayout(videoText);
    videoTextLayout->setContentsMargins(0, 0, 0, 0);
    auto* videoTitle = new ElaText(QCoreApplication::translate("rs4a", "视频码率上限"), UiStyle::FontItemTitle, videoText);
    videoTitle->setWordWrap(false);
    videoTextLayout->addWidget(videoTitle);
    auto* videoDescription = detailText(QCoreApplication::translate("rs4a", "过高的码率可能导致设备端握手失败"), videoText);
    videoDescription->setWordWrap(false);
    videoDescription->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    videoTextLayout->addWidget(videoDescription);
    videoLayout->addWidget(videoText);
    videoLayout->addStretch();
    auto* bitrateUnit = new ElaText(QStringLiteral("Mbps"), UiStyle::FontDescription, videoCard);
    bitrateUnit->setWordWrap(false);
    videoLayout->addWidget(bitrateUnit);
    m_numBitRate = new ElaDoubleSpinBox(videoCard);
    m_numBitRate->setRange(1.0, 50.0);
    m_numBitRate->setDecimals(1);
    m_numBitRate->setSingleStep(1.0);
    m_numBitRate->setValue(AppConfig::videoBitRateMbps);
    videoLayout->addWidget(m_numBitRate);
    root->addWidget(videoCard);

    auto* fpsCard = new ElaScrollPageArea(m_content);
    fpsCard->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    auto* fpsLayout = new QHBoxLayout(fpsCard);
    fpsLayout->setContentsMargins(UiStyle::CardMargin, UiStyle::CardMargin, UiStyle::CardMargin, UiStyle::CardMargin);
    auto* fpsTitle = new ElaText(QCoreApplication::translate("rs4a", "采集帧率上限"), UiStyle::FontItemTitle, fpsCard);
    fpsTitle->setWordWrap(false);
    fpsLayout->addWidget(fpsTitle);
    fpsLayout->addStretch();
    auto* fpsUnit = new ElaText(QCoreApplication::translate("rs4a", "fps，0 不限制"), UiStyle::FontDescription, fpsCard);
    fpsUnit->setWordWrap(false);
    fpsLayout->addWidget(fpsUnit);
    m_numMaxFps = new ElaDoubleSpinBox(fpsCard);
    m_numMaxFps->setRange(0.0, 120.0);
    m_numMaxFps->setDecimals(0);
    m_numMaxFps->setSingleStep(10.0);
    m_numMaxFps->setValue(AppConfig::maxFps);
    fpsLayout->addWidget(m_numMaxFps);
    root->addWidget(fpsCard);

    auto* sizeCard = new ElaScrollPageArea(m_content);
    sizeCard->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    auto* sizeLayout = new QHBoxLayout(sizeCard);
    sizeLayout->setContentsMargins(UiStyle::CardMargin, UiStyle::CardMargin, UiStyle::CardMargin, UiStyle::CardMargin);
    auto* sizeTitle = new ElaText(QCoreApplication::translate("rs4a", "采集最长边"), UiStyle::FontItemTitle, sizeCard);
    sizeTitle->setWordWrap(false);
    sizeLayout->addWidget(sizeTitle);
    sizeLayout->addStretch();
    auto* sizeUnit = new ElaText(QCoreApplication::translate("rs4a", "px，0 不限制"), UiStyle::FontDescription, sizeCard);
    sizeUnit->setWordWrap(false);
    sizeLayout->addWidget(sizeUnit);
    m_numMaxSize = new ElaDoubleSpinBox(sizeCard);
    m_numMaxSize->setRange(0.0, 4000.0);
    m_numMaxSize->setDecimals(0);
    m_numMaxSize->setSingleStep(100.0);
    m_numMaxSize->setValue(AppConfig::maxSize);
    sizeLayout->addWidget(m_numMaxSize);
    root->addWidget(sizeCard);

    m_sectionScreen = new ElaText(QCoreApplication::translate("rs4a", "投屏与设备"), UiStyle::FontSectionTitle, m_content);
    m_sectionScreen->setWordWrap(false);
    UiStyle::ApplySemibold(m_sectionScreen);
    root->addWidget(m_sectionScreen);

    auto* clipboardCard = new ElaScrollPageArea(m_content);
    clipboardCard->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    auto* clipboardLayout = new QHBoxLayout(clipboardCard);
    clipboardLayout->setContentsMargins(UiStyle::CardMargin, UiStyle::CardMargin, UiStyle::CardMargin, UiStyle::CardMargin);
    auto* clipboardText = new QWidget(clipboardCard);
    clipboardText->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    auto* clipboardTextLayout = new QVBoxLayout(clipboardText);
    clipboardTextLayout->setContentsMargins(0, 0, 0, 0);
    clipboardTextLayout->setSpacing(UiStyle::TitleDescSpacing);
    auto* clipboardTitle = new ElaText(QCoreApplication::translate("rs4a", "剪贴板共享"), UiStyle::FontItemTitle, clipboardText);
    clipboardTitle->setWordWrap(false);
    clipboardTextLayout->addWidget(clipboardTitle);
    auto* clipboardDescription =
        detailText(QCoreApplication::translate("rs4a", "电脑与 Android 双向同步"), clipboardText);
    clipboardDescription->setWordWrap(false);
    clipboardDescription->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    clipboardTextLayout->addWidget(clipboardDescription);
    clipboardLayout->addWidget(clipboardText);
    clipboardLayout->addStretch();
    m_swClipboardSync = new ElaToggleSwitch(clipboardCard);
    m_swClipboardSync->setIsToggled(AppConfig::clipboardSync);
    clipboardLayout->addWidget(m_swClipboardSync);
    root->addWidget(clipboardCard);

    const auto addFilesystemToggle = [this, root](const QString& title,
                                                  const QString& description,
                                                  bool& setting, bool pcStorage = false) {
        auto* card = new ElaScrollPageArea(m_content);
        card->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
        auto* layout = new QHBoxLayout(card);
        layout->setContentsMargins(UiStyle::CardMargin, UiStyle::CardMargin,
                                   UiStyle::CardMargin, UiStyle::CardMargin);

        auto* text = new QWidget(card);
        auto* textLayout = new QVBoxLayout(text);
        textLayout->setContentsMargins(0, 0, 0, 0);
        textLayout->setSpacing(UiStyle::TitleDescSpacing);
        auto* titleLabel = new ElaText(title, UiStyle::FontItemTitle, text);
        titleLabel->setWordWrap(false);
        textLayout->addWidget(titleLabel);
        textLayout->addWidget(detailText(description, text));
        layout->addWidget(text, 1);

        auto* toggle = new ElaToggleSwitch(card);
        toggle->setIsToggled(setting);
        layout->addWidget(toggle);
        connect(toggle, &ElaToggleSwitch::toggled, this, [this, &setting, pcStorage](bool checked) {
            setting = checked;
            AppConfig::save();
            if (pcStorage) emit pcStorageNodesChanged();
            else emit filesystemPreferencesChanged();
        });
        root->addWidget(card);
        return toggle;
    };
    addFilesystemToggle(QCoreApplication::translate("rs4a", "手机通知同步"),
        QCoreApplication::translate("rs4a", "将所选设备的通知同步到电脑；首次载入静默显示，过滤常驻服务通知。"),
        AppConfig::notificationSync);
    addFilesystemToggle(QCoreApplication::translate("rs4a", "通知同步使用 Root"),
        QCoreApplication::translate("rs4a", "读取完整通知对象，并以原始通知动作打开对应页面。需要设备授予 Root。"),
        AppConfig::notificationRoot);
    auto* notificationFilterCard = new ElaScrollPageArea(m_content);
    auto* notificationFilterLayout = new QHBoxLayout(notificationFilterCard);
    notificationFilterLayout->setContentsMargins(UiStyle::CardMargin,UiStyle::CardMargin,UiStyle::CardMargin,UiStyle::CardMargin);
    notificationFilterLayout->addWidget(new ElaText(QCoreApplication::translate("rs4a", "通知排除应用"),UiStyle::FontItemTitle,notificationFilterCard));
    auto* notificationFilter = new ElaLineEdit(notificationFilterCard);
    notificationFilterLayout->addWidget(notificationFilter,1);
    notificationFilter->setPlaceholderText(QCoreApplication::translate("rs4a", "不接收通知的包名，以逗号分隔"));
    notificationFilter->setText(AppConfig::notificationExcludedPackages);
    connect(notificationFilter, &QLineEdit::editingFinished, this, [notificationFilter] {
        QStringList packages;
        for(const auto& p:notificationFilter->text().split(',',Qt::SkipEmptyParts))packages<<p.trimmed();
        AppConfig::notificationExcludedPackages=packages.join(',');AppConfig::save();
    });
    root->addWidget(notificationFilterCard);
    m_swFilesystemAutoMount = addFilesystemToggle(QCoreApplication::translate("rs4a", "自动挂载手机文件系统"),
                                                  QCoreApplication::translate("rs4a", "所选设备在线后自动挂载"),
                                                  AppConfig::filesystemAutoMount);


    auto* inputDrawer = new ElaDrawerArea(m_content);
    inputDrawer->setHeaderHeight(54);
    auto* inputHeader = new QWidget(inputDrawer);
    auto* inputHeaderLayout = new QHBoxLayout(inputHeader);
    inputHeaderLayout->setContentsMargins(UiStyle::CardMargin, UiStyle::DrawerRowMarginV,
                                         UiStyle::CardMargin, UiStyle::DrawerRowMarginV);
    auto* inputTitle = new ElaText(QCoreApplication::translate("rs4a", "指针输入映射"), inputHeader);
    inputTitle->setTextPixelSize(UiStyle::FontItemTitle);
    inputTitle->setWordWrap(false);
    inputHeaderLayout->addWidget(inputTitle);
    inputHeaderLayout->addStretch();
    auto* resetInput = new ElaPushButton(QCoreApplication::translate("rs4a", "恢复默认"), inputHeader);
    inputHeaderLayout->addWidget(resetInput);
    inputDrawer->setDrawerHeader(inputHeader);
    auto* inputBody = new QWidget(inputDrawer);
    auto* inputLayout = new QVBoxLayout(inputBody);
    inputLayout->setContentsMargins(UiStyle::CardMargin, UiStyle::CardMargin,
                                    UiStyle::CardMargin, UiStyle::CardMargin);
    inputLayout->setSpacing(UiStyle::CardSpacing);
    auto* inputHint = new ElaText(QCoreApplication::translate("rs4a", "点击端口或拖线连接。每个输入最多一个去向，修改立即生效。"), inputBody);
    inputHint->setTextPixelSize(UiStyle::FontDescription);
    inputHint->setWordWrap(true);
    inputLayout->addWidget(inputHint);
    auto* inputRouting = new InputRoutingUi::InputRoutingWidget(inputBody);
    inputRouting->setTargets(AppConfig::inputTargets);
    inputLayout->addWidget(inputRouting);
    auto* routeHint = new ElaText(QCoreApplication::translate("rs4a", "黄色虚线表示能力缺失，可悬停或轻点查看详情。右键连线可断开；再次连接同一对端口也可断开。\n多个输入连接到鼠标或笔时，先按下的输入持有该指针，抬起后释放。"), inputBody);
    routeHint->setTextPixelSize(UiStyle::FontDescription);
    routeHint->setWordWrap(true);
    inputLayout->addWidget(routeHint);
    inputRouting->onChanged = [inputRouting] {
        AppConfig::inputTargets = inputRouting->targets();
        AppConfig::save();
        emit SessionBus::instance()->inputRoutingChanged();
    };
    connect(resetInput, &ElaPushButton::clicked, inputRouting, &InputRoutingUi::InputRoutingWidget::reset);
    inputDrawer->addDrawer(inputBody);
    root->addWidget(inputDrawer);

    auto* windowsKeyCard = new ElaScrollPageArea(m_content);
    windowsKeyCard->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    auto* windowsKeyLayout = new QHBoxLayout(windowsKeyCard);
    windowsKeyLayout->setContentsMargins(UiStyle::CardMargin, UiStyle::CardMargin,
                                         UiStyle::CardMargin, UiStyle::CardMargin);
    auto* windowsKeyText = new QWidget(windowsKeyCard);
    windowsKeyText->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    auto* windowsKeyTextLayout = new QVBoxLayout(windowsKeyText);
    windowsKeyTextLayout->setContentsMargins(0, 0, 0, 0);
    windowsKeyTextLayout->setSpacing(UiStyle::TitleDescSpacing);
    auto* windowsKeyTitle = new ElaText(QCoreApplication::translate("rs4a", "Windows 键透传"),
                                        UiStyle::FontItemTitle, windowsKeyText);
    windowsKeyTitle->setWordWrap(false);
    windowsKeyTextLayout->addWidget(windowsKeyTitle);
    auto* windowsKeyDescription = detailText(
        QCoreApplication::translate(
            "rs4a", "禁用：Windows 键保留给本机；仅全屏：仅在投屏全屏时转发给设备；始终：投屏窗口聚焦时始终转发，并拦截本机开始菜单。"),
        windowsKeyText);
    windowsKeyDescription->setWordWrap(true);
    windowsKeyDescription->setMinimumWidth(0);
    windowsKeyDescription->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    windowsKeyTextLayout->addWidget(windowsKeyDescription);
    windowsKeyLayout->addWidget(windowsKeyText, 1);
    auto* windowsKeyCombo = new ElaComboBox(windowsKeyCard);
    windowsKeyCombo->setObjectName(QStringLiteral("WindowsKeyPassthroughCombo"));
    windowsKeyCombo->setMinimumWidth(140);
    windowsKeyCombo->addItem(QCoreApplication::translate("rs4a", "禁用"),
                             int(AppConfig::WindowsKeyPassthrough::Disabled));
    windowsKeyCombo->addItem(QCoreApplication::translate("rs4a", "仅全屏"),
                             int(AppConfig::WindowsKeyPassthrough::FullscreenOnly));
    windowsKeyCombo->addItem(QCoreApplication::translate("rs4a", "始终"),
                             int(AppConfig::WindowsKeyPassthrough::Always));
    windowsKeyCombo->setCurrentIndex(
        windowsKeyCombo->findData(int(AppConfig::windowsKeyPassthrough)));
    windowsKeyLayout->addWidget(windowsKeyCombo);
    connect(windowsKeyCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [windowsKeyCombo](int) {
                AppConfig::windowsKeyPassthrough =
                    static_cast<AppConfig::WindowsKeyPassthrough>(
                        windowsKeyCombo->currentData().toInt());
                AppConfig::save();
            });
    root->addWidget(windowsKeyCard);

    auto* audioDrawer = new ElaDrawerArea(m_content);
    audioDrawer->setHeaderHeight(54);
    auto* audioHeader = new QWidget(audioDrawer);
    auto* audioHeaderLayout = new QHBoxLayout(audioHeader);
    audioHeaderLayout->setContentsMargins(UiStyle::CardMargin, UiStyle::DrawerRowMarginV,
                                         UiStyle::CardMargin, UiStyle::DrawerRowMarginV);
    auto* audioTitle = new ElaText(QCoreApplication::translate("rs4a", "音频路由"), audioHeader);
    audioTitle->setTextPixelSize(UiStyle::FontItemTitle);
    audioTitle->setWordWrap(false);
    audioHeaderLayout->addWidget(audioTitle);
    audioHeaderLayout->addStretch();
    auto* resetAudio = new ElaPushButton(QCoreApplication::translate("rs4a", "恢复默认"), audioHeader);
    audioHeaderLayout->addWidget(resetAudio);
    audioDrawer->setDrawerHeader(audioHeader);
    auto* audioBody = new QWidget(audioDrawer);
    auto* audioLayout = new QVBoxLayout(audioBody);
    audioLayout->setContentsMargins(UiStyle::CardMargin, UiStyle::CardMargin, UiStyle::CardMargin, UiStyle::CardMargin);
    audioLayout->setSpacing(UiStyle::CardSpacing);
    auto* audioHint = new ElaText(QCoreApplication::translate("rs4a", "允许一对多。Android 输出遵循系统选择；默认主屏保留在 Android，虚拟屏转发到本机。"), audioBody);
    audioHint->setTextPixelSize(UiStyle::FontDescription);
    audioHint->setWordWrap(true);
    audioLayout->addWidget(audioHint);
    auto* audioRouting = new InputRoutingUi::InputRoutingWidget(audioBody, InputRoutingUi::InputRoutingWidget::Policy::MultiTarget);
    audioRouting->leftTitle = QCoreApplication::translate("rs4a", "Android 来源");
    audioRouting->rightTitle = QCoreApplication::translate("rs4a", "播放去向");
    audioRouting->sourceNames = QStringList{QCoreApplication::translate("rs4a", "主屏幕"), QCoreApplication::translate("rs4a", "虚拟屏"), QCoreApplication::translate("rs4a", "耳机")};
    audioRouting->destinationNames = QStringList{QCoreApplication::translate("rs4a", "安卓设备"), QCoreApplication::translate("rs4a", "本机")};
    audioRouting->sourceInfo[2] = QCoreApplication::translate("rs4a", "仅限主屏幕。\nAndroid 当前通过耳机播放的媒体声音。\n系统使用耳机时，主屏声音按此行路由；其余情况按主屏幕行路由。");
    audioRouting->setMasks(AppConfig::audioRoutes);
    audioRouting->describe = [](int from, int to) {
        QString result = to == 0 ? QCoreApplication::translate("rs4a", "在 Android 系统当前选择的媒体设备上播放。")
            : QCoreApplication::translate("rs4a", "在 Windows 系统默认音频设备上播放。");
        if (from == 1) result += QCoreApplication::translate("rs4a", "\n按应用 UID 采集，相同 UID 的虚拟屏共享音源。");
        if (from == 0) result += QCoreApplication::translate("rs4a", "\n系统使用耳机时，主屏声音按耳机行路由。");
        if (from == 2) result += QCoreApplication::translate("rs4a", "\n仅限主屏幕。系统使用耳机时，此行决定主屏声音的播放去向。");
        if (to != 0) result += QCoreApplication::translate("rs4a", "\n多个来源在本机混音，同一音源只播放一次。应用的音频采集策略决定其声音能否转发。");
        return result;
    };
    audioRouting->isWarning = [](int, int) { return false; };
    audioLayout->addWidget(audioRouting);
    auto* audioStatus = new ElaText(AudioRouter::instance()->statusText(), audioBody);
    audioStatus->setTextPixelSize(UiStyle::FontDescription); audioStatus->setWordWrap(true);
    audioLayout->addWidget(audioStatus);
    audioRouting->onChanged = [audioRouting] {
        AppConfig::audioRoutes = audioRouting->masks(); AppConfig::save(); AudioRouter::instance()->refresh();
    };
    connect(resetAudio, &ElaPushButton::clicked, audioRouting, [audioRouting] {
        audioRouting->setMasks({1, 2, 1}); audioRouting->onChanged();
    });
    connect(AudioRouter::instance(), &AudioRouter::stateChanged, audioRouting, [audioRouting, audioStatus] {
        audioStatus->setText(AudioRouter::instance()->statusText()); audioRouting->update();
    });
    audioDrawer->addDrawer(audioBody);
    auto volumeRow = addDrawerRow(audioDrawer, QCoreApplication::translate("rs4a", "同步系统音量"),
        QCoreApplication::translate("rs4a", "本机播放跟随 Android 媒体音量；关闭后按 100% 基准播放。播放器自身音量仍有效。"));
    auto* syncVolume = new ElaToggleSwitch(volumeRow.widget);
    syncVolume->setIsToggled(AppConfig::syncSystemVolume);
    volumeRow.layout->addWidget(syncVolume);
    connect(syncVolume, &ElaToggleSwitch::toggled, this, [](bool checked) {
        AppConfig::syncSystemVolume = checked;
        AppConfig::save();
        AudioRouter::instance()->refresh();
    });
    auto retryAudio = addDrawerRow(audioDrawer, QCoreApplication::translate("rs4a", "重新检测输出"), QCoreApplication::translate("rs4a", "输出失败或设备重新连接后重试"));
    auto* retryAudioButton = new ElaPushButton(QCoreApplication::translate("rs4a", "刷新"), retryAudio.widget);
    retryAudio.layout->addWidget(retryAudioButton);
    connect(retryAudioButton, &ElaPushButton::clicked, this, [] { AudioPlayer::instance()->retryOutputs(); });
    root->addWidget(audioDrawer);

    auto* pcStorageDrawer = new ElaDrawerArea(m_content);
    pcStorageDrawer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    pcStorageDrawer->setHeaderHeight(54);
    auto* pcStorageHeader = new QWidget;
    pcStorageHeader->setAttribute(Qt::WA_TransparentForMouseEvents);
    auto* pcStorageHeaderLayout = new QHBoxLayout(pcStorageHeader);
    pcStorageHeaderLayout->setContentsMargins(UiStyle::CardMargin, UiStyle::DrawerRowMarginV,
                                              UiStyle::CardMargin, UiStyle::DrawerRowMarginV);
    auto* pcStorageTitle = new ElaText(QCoreApplication::translate("rs4a", "电脑文件系统共享设置"),
                                       UiStyle::FontItemTitle, pcStorageHeader);
    pcStorageTitle->setWordWrap(false);
    pcStorageHeaderLayout->addWidget(pcStorageTitle);
    pcStorageDrawer->setDrawerHeader(pcStorageHeader);
    root->addWidget(pcStorageDrawer);

    // 和别的抽屉行共用同一套排版（标题 + 预留的说明行），行高与基线才一致。
    const auto addPcStorageRow = [this, pcStorageDrawer](const QString& title,
                                                         const QString& description) {
        const auto row = addDrawerRow(pcStorageDrawer, title, description);
        return std::make_pair(row.widget, row.layout);
    };
    auto [autoBody, autoRow] = addPcStorageRow(QCoreApplication::translate("rs4a", "自动挂载"), {});
    auto* autoMount = new ElaToggleSwitch(autoBody);
    autoMount->setIsToggled(AppConfig::pcStorageAutoMount);
    autoMount->setToolTip(QCoreApplication::translate("rs4a", "设备上线时按当前模式启动 SMB 转发或挂载模拟磁盘"));
    autoRow->addWidget(autoMount);
    connect(autoMount, &ElaToggleSwitch::toggled, this, [this](bool enabled) {
        AppConfig::pcStorageAutoMount = enabled;
        AppConfig::save();
        emit pcStorageNodesChanged();
    });

    auto [editBody, editRow] = addPcStorageRow(QCoreApplication::translate("rs4a", "编辑节点"), QCoreApplication::translate("rs4a", "设置挂载路径"));
    auto* pcStorageEdit = new ElaPushButton(QCoreApplication::translate("rs4a", "打开编辑窗口"), editBody);
    editRow->addWidget(pcStorageEdit);

    auto [modeBody, modeRow] = addPcStorageRow(QCoreApplication::translate("rs4a", "默认模式"),
        QCoreApplication::translate("rs4a", "SMB 转发需要支持 SMB 的文件管理器，模拟磁盘需要 Root，可由系统文件管理器识别。"));
    auto* defaultSmb = new ElaRadioButton(QCoreApplication::translate("rs4a", "SMB 转发"), modeBody);
    auto* defaultDisk = new ElaRadioButton(QCoreApplication::translate("rs4a", "模拟磁盘"), modeBody);
    defaultSmb->setChecked(!AppConfig::pcStorageDefaultDiskMode);
    defaultDisk->setChecked(AppConfig::pcStorageDefaultDiskMode);
    modeRow->addWidget(defaultSmb);
    modeRow->addWidget(defaultDisk);
    connect(defaultDisk, &ElaRadioButton::toggled, this, [](bool checked) {
        AppConfig::pcStorageDefaultDiskMode = checked;
        AppConfig::save();
    });
    connect(pcStorageEdit, &ElaPushButton::clicked, this, [this] {
        const auto nodes = editPcStorageNodes(this, AppConfig::pcStorageNodes);
        if (nodes == AppConfig::pcStorageNodes) return;
        AppConfig::pcStorageNodes = nodes;
        AppConfig::save();
        emit pcStorageNodesChanged();
    });

    auto* smbBody = new QWidget;
    auto* smbLayout = new QVBoxLayout(smbBody);
    smbLayout->setContentsMargins(UiStyle::CardMargin, UiStyle::ListRowMarginV,
                                  UiStyle::CardMargin, UiStyle::ListRowMarginV);
    smbLayout->setSpacing(UiStyle::DrawerRowSpacing);
    auto* smbTitle = new ElaText(QCoreApplication::translate("rs4a", "SMB 登录凭据"), UiStyle::FontItemTitle, smbBody);
    smbTitle->setWordWrap(false);
    smbLayout->addWidget(smbTitle);
    const auto addSmbMode = [this, smbBody, smbLayout](const QString& mode, const QString& label,
                                                    const QString& description) {
        auto* option = new QVBoxLayout;
        option->setSpacing(UiStyle::TitleDescSpacing);
        auto* row = new QHBoxLayout;
        row->setSpacing(UiStyle::DrawerRowSpacing);
        auto* radio = new ElaRadioButton(label, smbBody);
        radio->setChecked(AppConfig::pcSmbAuthMode == mode);
        row->addWidget(radio);
        row->addStretch();
        option->addLayout(row);
        auto* detail = detailText(description, smbBody);
        detail->setWordWrap(true);
        option->addWidget(detail);
        smbLayout->addLayout(option);
        connect(radio, &ElaRadioButton::toggled, this, [this, mode](bool checked) {
            if (!checked) return;
            AppConfig::pcSmbAuthMode = mode;
            AppConfig::save();
            emit pcSmbCredentialsChanged();
        });
        return row;
    };
    addSmbMode("windows", QCoreApplication::translate("rs4a", "使用 Windows 账户和密码"),
               QCoreApplication::translate("rs4a", "请注意不是！不是！不是！PIN！"));
    auto* fixedMode = addSmbMode("fixed", QCoreApplication::translate("rs4a", "设置一个固定凭据"),
                                QCoreApplication::translate("rs4a", "保存后不可再次查看，请妥善保管"));
    auto* editCredentials = new ElaPushButton(QCoreApplication::translate("rs4a", "修改"), smbBody);
    fixedMode->addWidget(editCredentials);
    addSmbMode("random", QCoreApplication::translate("rs4a", "每次随机密码"),
               QCoreApplication::translate("rs4a", "真的有人会有闲心输入这么长吗……"));
    pcStorageDrawer->addDrawer(smbBody);
    connect(editCredentials, &ElaPushButton::clicked, this, [this] {
        const auto existing = PcSmbCredentials::load();
        QDialog dialog(this);
        dialog.setWindowTitle(QCoreApplication::translate("rs4a", "修改 SMB 凭据"));
        auto* fields = new QFormLayout(&dialog);
        auto* username = new ElaLineEdit(&dialog);
        auto* password = new ElaLineEdit(&dialog);
        username->setText(existing.username.isEmpty() ? QStringLiteral("rs4a") : existing.username);
        username->setMaxLength(255);
        password->setEchoMode(QLineEdit::Password);
        password->setPlaceholderText(existing.password.isEmpty() ? QCoreApplication::translate("rs4a", "输入密码")
                                                                 : QCoreApplication::translate("rs4a", "留空则保留现有密码"));
        fields->addRow(QCoreApplication::translate("rs4a", "用户名"), username);
        fields->addRow(QCoreApplication::translate("rs4a", "密码"), password);
        auto* buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dialog);
        buttons->button(QDialogButtonBox::Save)->setText(QCoreApplication::translate("rs4a", "保存"));
        buttons->button(QDialogButtonBox::Cancel)->setText(QCoreApplication::translate("rs4a", "取消"));
        fields->addRow(buttons);
        connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
        connect(buttons, &QDialogButtonBox::accepted, &dialog, [&] {
            const auto user = username->text().trimmed();
            const auto secret = password->text().isEmpty() ? existing.password : password->text();
            if (user.isEmpty() || user.contains(QRegularExpression(QStringLiteral(R"([/\\@])"))) || secret.isEmpty()) {
                QMessageBox::warning(&dialog, QCoreApplication::translate("rs4a", "无法保存凭据"),
                    QCoreApplication::translate("rs4a", "请输入不含域的用户名。首次保存时需要填写密码。"));
                return;
            }
            if (existing.username == user && existing.password == secret) {
                dialog.reject();
                return;
            }
            if (!PcSmbCredentials::save({user, secret})) {
                QMessageBox::warning(&dialog, QCoreApplication::translate("rs4a", "无法保存凭据"),
                    QCoreApplication::translate("rs4a", "Windows 凭据管理器无法保存此凭据。"));
                return;
            }
            dialog.accept();
        });
        if (dialog.exec() == QDialog::Accepted && AppConfig::pcSmbAuthMode == "fixed")
            emit pcSmbCredentialsChanged();
    });

    // ---- 兼容性 -------------------------------------------------------------
    //
    // 这里的开关都是"某些设备/系统上不这么设就用不了"的兜底，不是常规功能：
    //   · CPU 渲染：GPU 驱动兼容性
    //   · 阻止软键盘弹出：注册 UHID 硬件键盘 + 服务端改 show_ime_with_hard_keyboard
    //   · 强制使用 sndcpy：sndcpy 默认只对 Android 10 生效，别的版本想用要显式开
    // 条目多而且平时都不开，按用途分进几个抽屉；分区标题保留，作为各组之间的分界。
    m_sectionCompat = new ElaText(QCoreApplication::translate("rs4a", "兼容性"), UiStyle::FontSectionTitle, m_content);
    m_sectionCompat->setWordWrap(false);
    UiStyle::ApplySemibold(m_sectionCompat);
    root->addWidget(m_sectionCompat);

    const auto addSettingsDrawer = [this, root](const QString& title) {
        auto* drawer = new ElaDrawerArea(m_content);
        drawer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
        drawer->setHeaderHeight(54);
        auto* header = new QWidget;
        auto* headerLayout = new QHBoxLayout(header);
        headerLayout->setContentsMargins(UiStyle::CardMargin, UiStyle::CardMargin,
                                         UiStyle::CardMargin, UiStyle::CardMargin);
        auto* titleLabel = new ElaText(title, UiStyle::FontItemTitle, header);
        titleLabel->setWordWrap(false);
        headerLayout->addWidget(titleLabel);
        headerLayout->addStretch();
        drawer->setDrawerHeader(header);
        root->addWidget(drawer);
        return drawer;
    };

    // 电脑文件系统：SMB 2.1 只读 + 提权终端能不能看到映射盘符
    auto* compatFilesystem = addSettingsDrawer(QCoreApplication::translate("rs4a", "电脑文件系统"));
    {
        const auto row = addDrawerRow(
            compatFilesystem, QCoreApplication::translate("rs4a", "为 SMB 2.1 提供只读访问支持"),
            QCoreApplication::translate("rs4a", "针对电脑文件系统挂载。安全起见不提供明文读写，如需要请自行架设 SMB 2.1 服务器。"));
        auto* smb21 = new ElaToggleSwitch(row.widget);
        smb21->setIsToggled(AppConfig::pcSmb21ReadOnly);
        row.layout->addWidget(smb21);
        connect(smb21, &ElaToggleSwitch::toggled, this, [this](bool checked) {
            AppConfig::pcSmb21ReadOnly = checked;
            AppConfig::save();
            emit pcStorageNodesChanged();
        });
    }
    {
        // EnableLinkedConnections 决定"UAC 提升的进程能不能共用当前用户映射的网络驱动器"。
        // Windows 只在登录时读它，所以改完必须注销或重启 —— 文案里要写清楚。
        const auto row = addDrawerRow(compatFilesystem,
                                      QCoreApplication::translate("rs4a", "切换 EnableLinkedConnections 状态"),
                                      linkedConnectionsText());
        m_linkedConnectionsDescription = row.detail;
        m_btLinkedConnections = new ElaPushButton(QCoreApplication::translate("rs4a", "切换"), row.widget);
        row.layout->addWidget(m_btLinkedConnections);
        connect(m_btLinkedConnections, &ElaPushButton::clicked, this,
                &SettingsPage::toggleLinkedConnections);
    }
    connect(&m_linkedConnections, &LinkedConnections::finished, this,
            [this](bool success, bool declined, const QString& error) {
                m_btLinkedConnections->setEnabled(true);
                m_btLinkedConnections->setText(QCoreApplication::translate("rs4a", "切换"));
                updateLinkedConnectionsState();
                if (success) {
                    notifySuccess(this, QCoreApplication::translate("rs4a", "EnableLinkedConnections 已切换"),
                                  QCoreApplication::translate("rs4a", "注销或重启后生效。"));
                } else if (declined) {
                    notifyWarning(this, QCoreApplication::translate("rs4a", "已取消管理员授权"),
                                  QCoreApplication::translate("rs4a", "系统设置没有改变。"));
                } else {
                    notifyError(this, QCoreApplication::translate("rs4a", "无法切换 EnableLinkedConnections"), error);
                }
            });

    // 投屏与窗口：渲染路径 + 应用自建窗口的补窗行为
    auto* compatMirror = addSettingsDrawer(QCoreApplication::translate("rs4a", "投屏与窗口"));
    {
        const auto row = addDrawerRow(
            compatMirror, QCoreApplication::translate("rs4a", "在编码器受限的情况下降低分辨率"),
            QCoreApplication::translate("rs4a", "如果编码器无法完整编码目标分辨率，则保持比例降低分辨率重试。关闭则以彼时最大支持编码渲染，可能不会遵循本机窗口比例。"));
        m_swPreserveDisplayOnEncoderLimit = new ElaToggleSwitch(row.widget);
        m_swPreserveDisplayOnEncoderLimit->setIsToggled(AppConfig::preserveDisplayOnEncoderLimit);
        m_swPreserveDisplayOnEncoderLimit->setToolTip(
            QCoreApplication::translate("rs4a", "开启：保留目标虚拟屏布局，仅等比降低视频流分辨率。下次打开投屏窗口生效。"));
        row.layout->addWidget(m_swPreserveDisplayOnEncoderLimit);
        connect(m_swPreserveDisplayOnEncoderLimit, &ElaToggleSwitch::toggled, this, [](bool checked) {
            AppConfig::preserveDisplayOnEncoderLimit = checked;
            AppConfig::save();
        });
    }
    {
        const auto row = addDrawerRow(compatMirror, QCoreApplication::translate("rs4a", "CPU 解码与渲染"),
                                      QCoreApplication::translate("rs4a", "关闭时优先硬件解码并使用 GPU 渲染；开启时使用 CPU。下次打开投屏窗口生效。"));
        m_swGpuRendering = new ElaToggleSwitch(row.widget);
        m_swGpuRendering->setIsToggled(!AppConfig::gpuRendering);
        m_swGpuRendering->setToolTip(
            QCoreApplication::translate("rs4a", "默认关闭：优先 D3D11VA 硬件解码，使用 GPU 渲染；硬解不可用时使用软件解码。\n开启：使用 CPU 软件解码与渲染。下次打开投屏窗口生效。"));
        row.layout->addWidget(m_swGpuRendering);
    }
    {
        const auto row = addDrawerRow(
            compatMirror, QCoreApplication::translate("rs4a", "尝试响应窗口创建功能"),
            QCoreApplication::translate("rs4a", "响应微信小程序、Edge 新窗口的创建，若存在问题可关闭。关闭后会在同一窗口打开。"));
        m_swSyncWindowCreation = new ElaToggleSwitch(row.widget);
        m_swSyncWindowCreation->setIsToggled(AppConfig::syncWindowCreation);
        m_swSyncWindowCreation->setToolTip(
            QCoreApplication::translate("rs4a", "开启：应用自己新开窗口时，桌面上补一路对应的投屏窗口。\n"
                           "关闭：新窗口仍在原来那个投屏窗口里显示。"));
        row.layout->addWidget(m_swSyncWindowCreation);
    }

    // 小窗适配模式：与普通设置行相同的卡片样式。
    {
        auto* card = new ElaScrollPageArea(m_content);
        card->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
        auto* layout = new QHBoxLayout(card);
        layout->setContentsMargins(UiStyle::CardMargin, UiStyle::CardMargin,
                                   UiStyle::CardMargin, UiStyle::CardMargin);

        auto* text = new QWidget(card);
        auto* textLayout = new QVBoxLayout(text);
        textLayout->setContentsMargins(0, 0, 0, 0);
        textLayout->setSpacing(UiStyle::TitleDescSpacing);
        auto* title = new ElaText(
            QCoreApplication::translate("rs4a", "为设备单独启用小窗适配模式"),
            UiStyle::FontItemTitle, text);
        title->setWordWrap(false);
        textLayout->addWidget(title);
        textLayout->addWidget(detailText(
            QCoreApplication::translate("rs4a", "观测到程序以小窗模式打开或大小调整异常请尝试"),
            text));
        layout->addWidget(text, 1);

        auto* editTargets = new ElaPushButton(
            QCoreApplication::translate("rs4a", "编辑列表"), card);
        layout->addWidget(editTargets);
        root->addWidget(card);

        connect(editTargets, &ElaPushButton::clicked, this, [this] {
            editSmallWindowTargets(this, currentDeviceSerialForCompat());
            SessionBus::instance()->notifySmallWindowCompatChanged();
        });
    }

    // 输入与键盘：软键盘抑制 + 本机输入法转发
    auto* compatInput = addSettingsDrawer(QCoreApplication::translate("rs4a", "输入与键盘"));
    {
        const auto row = addDrawerRow(compatInput, QCoreApplication::translate("rs4a", "阻止软键盘弹出"),
                                      QCoreApplication::translate("rs4a", "避免遮挡界面"));
        m_swPreventSoftKeyboard = new ElaToggleSwitch(row.widget);
        m_swPreventSoftKeyboard->setIsToggled(AppConfig::preventSoftKeyboard);
        m_swPreventSoftKeyboard->setToolTip(
            QCoreApplication::translate("rs4a", "开启：投屏时向设备注册一个 UHID 硬件键盘（系统眼里就是一把真键盘，"
                           "走设备自己的键位布局），桌面窗口有焦点时输入框不再弹出软键盘。\n"
                           "窗口失焦（比如切到应用窗口）或退出投屏时会注销这把键盘，输入法恢复。\n"
                           "关闭：继续使用系统 SDK 键盘注入，软键盘照常弹出。"));
        row.layout->addWidget(m_swPreventSoftKeyboard);
    }
    {
        const auto row = addDrawerRow(compatInput, QCoreApplication::translate("rs4a", "使用更强的阻止策略"),
                                      QCoreApplication::translate("rs4a", "有连接时直接禁用输入法。"));
        // 它是“阻止软键盘弹出”的子功能：整体缩进标题和说明，右侧控件位置不变。
        row.layout->insertSpacing(0, 20);
        m_swDisableImeOnConnect = new ElaToggleSwitch(row.widget);
        m_swDisableImeOnConnect->setObjectName(QStringLiteral("DisableImeOnConnectSwitch"));
        m_swDisableImeOnConnect->setIsToggled(AppConfig::disableImeOnConnect);
        m_swDisableImeOnConnect->setEnabled(AppConfig::preventSoftKeyboard);
        m_swDisableImeOnConnect->setToolTip(
            QCoreApplication::translate("rs4a", "开启：设备有活动连接时临时禁用全部 Android 输入法，断开或关闭后恢复原来的输入法配置。"));
        row.layout->addWidget(m_swDisableImeOnConnect);
    }
    {
        const auto row = addDrawerRow(compatInput, QCoreApplication::translate("rs4a", "传递本机输入法"),
                                      QCoreApplication::translate("rs4a", "关闭后在虚拟屏中只能打英文"));
        auto* forwardLocalIme = new ElaToggleSwitch(row.widget);
        forwardLocalIme->setIsToggled(AppConfig::forwardLocalIme);
        row.layout->addWidget(forwardLocalIme);
        connect(forwardLocalIme, &ElaToggleSwitch::toggled, this, [](bool checked) {
            AppConfig::forwardLocalIme = checked;
            AppConfig::save();
            SessionBus::instance()->notifyForwardLocalImeChanged();
        });
    }
    {
        const auto row = addDrawerRow(compatInput, QCoreApplication::translate("rs4a", "在打字时暂停按键映射"),
                                      QCoreApplication::translate("rs4a", "输入文字时不触发映射"));
        m_swKeymapPause = new ElaToggleSwitch(row.widget);
        m_swKeymapPause->setIsToggled(AppConfig::keymapPauseOnEditing);
        m_swKeymapPause->setToolTip(QCoreApplication::translate(
            "rs4a", "默认开启：Android 焦点落在可编辑文本框，或本机输入法正在组字时，"
                    "暂停按键映射并释放映射触点，让普通键盘和输入法正常输入。\n"
                    "退出编辑后，仍按住的映射键需先松开再恢复映射。\n"
                    "关闭：输入文字时按键映射仍然生效，可能截获要输入的按键。"));
        row.layout->addWidget(m_swKeymapPause);
    }

    {
        auto row = addDrawerRow(compatInput, QCoreApplication::translate("rs4a", "使用 Root 启动受限快捷方式"),
            QCoreApplication::translate("rs4a", "Shell 和辅助 APK 无法启动时允许使用 su，需要 Root 授权，仅作用于快捷方式。"));
        auto* toggle = new ElaToggleSwitch(row.widget);
        toggle->setIsToggled(AppConfig::rootShortcutLaunch);
        row.layout->addWidget(toggle);
        connect(toggle, &ElaToggleSwitch::toggled, this, [](bool enabled) {
            AppConfig::rootShortcutLaunch = enabled; AppConfig::save();
        });
    }

    // 声音：采集后端与采集范围
    auto* compatAudio = addSettingsDrawer(QCoreApplication::translate("rs4a", "声音"));
    {
        const auto row = addDrawerRow(compatAudio, QCoreApplication::translate("rs4a", "强制使用sndcpy"),
                                      QCoreApplication::translate("rs4a", "sndcpy默认只对Android 10生效"));
        m_swForceSndcpy = new ElaToggleSwitch(row.widget);
        m_swForceSndcpy->setIsToggled(AppConfig::audioBackend == AppConfig::AudioBackend::Sndcpy);
        m_swForceSndcpy->setToolTip(
            QCoreApplication::translate("rs4a", "开启：Android 11+ 也用 sndcpy 转发声音（需要设备上授权“录制/投放”）。\n"
                           "关闭：按 Android 版本自动选择 —— 11+ 用 scrcpy 自带音频，10 用 sndcpy。\n"
                           "下次启动投屏生效。"));
        row.layout->addWidget(m_swForceSndcpy);
    }
    {
        const auto row = addDrawerRow(compatAudio, QCoreApplication::translate("rs4a", "强制混合所有音频输出"),
                                      QCoreApplication::translate("rs4a", "调试用：不按应用过滤，采集所有应用的声音"));
        m_swForceMixAudio = new ElaToggleSwitch(row.widget);
        m_swForceMixAudio->setIsToggled(AppConfig::forceMixAudio);
        m_swForceMixAudio->setToolTip(
            QCoreApplication::translate("rs4a", "开启：任何窗口都抓取设备全部音频（等同 Android 13 以下的回退行为）。\n"
                           "关闭：应用窗口只抓它自己的应用，桌面窗口抓全部。"));
        row.layout->addWidget(m_swForceMixAudio);
    }
    root->removeWidget(compatFilesystem);
    root->addWidget(compatFilesystem);

    m_sectionData = new ElaText(QCoreApplication::translate("rs4a", "数据与诊断"), UiStyle::FontSectionTitle, m_content);
    m_sectionData->setWordWrap(false);
    UiStyle::ApplySemibold(m_sectionData);
    root->addWidget(m_sectionData);
    // 写入限制：三个开关管的是同一件事（能不能改电脑/手机上的文件、能不能动链接），
    // 所以收进一个抽屉，别在页面上分三张卡。
    auto* fsAccessDrawer = addSettingsDrawer(QCoreApplication::translate("rs4a", "文件系统写入"));
    {
        const auto row = addDrawerRow(fsAccessDrawer, QCoreApplication::translate("rs4a", "只读的电脑文件系统"),
                                      QCoreApplication::translate("rs4a", "防止通过模拟磁盘修改电脑文件"));
        auto* readOnlyPc = new ElaToggleSwitch(row.widget);
        readOnlyPc->setIsToggled(AppConfig::pcStorageReadOnly);
        row.layout->addWidget(readOnlyPc);
        connect(readOnlyPc, &ElaToggleSwitch::toggled, this, [this](bool checked) {
            AppConfig::pcStorageReadOnly = checked;
            AppConfig::save();
            emit pcStorageNodesChanged();
        });
    }
    {
        const auto row = addDrawerRow(fsAccessDrawer, QCoreApplication::translate("rs4a", "只读的手机文件系统"),
                                      QCoreApplication::translate("rs4a", "防止意外更改"));
        m_swFilesystemReadOnly = new ElaToggleSwitch(row.widget);
        m_swFilesystemReadOnly->setIsToggled(AppConfig::filesystemReadOnly);
        row.layout->addWidget(m_swFilesystemReadOnly);
        connect(m_swFilesystemReadOnly, &ElaToggleSwitch::toggled, this, [this](bool checked) {
            AppConfig::filesystemReadOnly = checked;
            AppConfig::save();
            emit filesystemPreferencesChanged();
        });
    }
    {
        const auto row = addDrawerRow(fsAccessDrawer, QCoreApplication::translate("rs4a", "开启命名空间写入"),
                                      QCoreApplication::translate("rs4a", "允许创建、删除、改名和修改链接。关闭后只能修改已有文件内容"));
        m_swFilesystemNamespaceWrite = new ElaToggleSwitch(row.widget);
        m_swFilesystemNamespaceWrite->setIsToggled(AppConfig::filesystemNamespaceWrite);
        row.layout->addWidget(m_swFilesystemNamespaceWrite);
        connect(m_swFilesystemNamespaceWrite, &ElaToggleSwitch::toggled, this, [this](bool checked) {
            AppConfig::filesystemNamespaceWrite = checked;
            AppConfig::save();
            emit filesystemPreferencesChanged();
        });
    }

    m_drawerDebug = new ElaDrawerArea(m_content);
    m_drawerDebug->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    m_drawerDebug->setHeaderHeight(54);
    auto* debugHeader = new QWidget;
    auto* debugHeaderLayout = new QHBoxLayout(debugHeader);
    debugHeaderLayout->setContentsMargins(UiStyle::CardMargin, UiStyle::CardMargin, UiStyle::CardMargin, UiStyle::CardMargin);
    auto* debugTitle = new ElaText(QCoreApplication::translate("rs4a", "调试日志"), UiStyle::FontItemTitle, debugHeader);
    debugTitle->setWordWrap(false);
    debugHeaderLayout->addWidget(debugTitle);
    debugHeaderLayout->addStretch();
    m_drawerDebug->setDrawerHeader(debugHeader);

    auto* debugBody = new QWidget;
    auto* debugBodyLayout = new QHBoxLayout(debugBody);
    debugBodyLayout->setContentsMargins(UiStyle::CardMargin, UiStyle::CardMargin, UiStyle::CardMargin, UiStyle::CardMargin);
    auto* debugText = new QWidget(debugBody);
    debugText->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    auto* debugTextLayout = new QVBoxLayout(debugText);
    debugTextLayout->setContentsMargins(0, 0, 0, 0);
    debugTextLayout->setSpacing(UiStyle::TitleDescSpacing);
    auto* debugFrameTitle = new ElaText(QStringLiteral("D_FRAME_PERFORMANCE"), UiStyle::FontItemTitle, debugText);
    debugFrameTitle->setWordWrap(false);
    debugTextLayout->addWidget(debugFrameTitle);
    auto* debugDescription =
        detailText(QCoreApplication::translate("rs4a", "显示帧合成性能"), debugText);
    debugDescription->setWordWrap(false);
    debugDescription->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    debugTextLayout->addWidget(debugDescription);
    debugBodyLayout->addWidget(debugText);
    debugBodyLayout->addStretch();
    m_swFramePerformanceLog = new ElaToggleSwitch(debugBody);
    m_swFramePerformanceLog->setIsToggled(AppConfig::framePerformanceLog);
    m_swFramePerformanceLog->setToolTip(
        QCoreApplication::translate("rs4a", "开启后在程序日志中显示网络收包、解码提交、FFmpeg 耗时和帧间隔。"));
    debugBodyLayout->addWidget(m_swFramePerformanceLog);
    m_drawerDebug->addDrawer(debugBody);

    auto* activityEventBody = new QWidget;
    auto* activityEventLayout = new QHBoxLayout(activityEventBody);
    activityEventLayout->setContentsMargins(UiStyle::CardMargin, UiStyle::CardMargin, UiStyle::CardMargin, UiStyle::CardMargin);
    auto* activityEventText = new QWidget(activityEventBody);
    activityEventText->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    auto* activityEventTextLayout = new QVBoxLayout(activityEventText);
    activityEventTextLayout->setContentsMargins(0, 0, 0, 0);
    activityEventTextLayout->setSpacing(UiStyle::TitleDescSpacing);
    auto* activityEventTitle = new ElaText(QStringLiteral("D_ACTIVITY_EVENT"), UiStyle::FontItemTitle, activityEventText);
    activityEventTitle->setWordWrap(false);
    activityEventTextLayout->addWidget(activityEventTitle);
    auto* activityEventDescription =
        detailText(QCoreApplication::translate("rs4a", "虚拟屏 Activity / 任务栈生命周期事件"), activityEventText);
    activityEventDescription->setWordWrap(false);
    activityEventTextLayout->addWidget(activityEventDescription);
    activityEventLayout->addWidget(activityEventText);
    activityEventLayout->addStretch();
    m_swActivityEventLog = new ElaToggleSwitch(activityEventBody);
    m_swActivityEventLog->setIsToggled(AppConfig::activityEventLog);
    m_swActivityEventLog->setToolTip(
        QCoreApplication::translate("rs4a", "开启后在程序日志中显示任务栈回调、目标任务快照、display 移除和窗口结束原因。"));
    activityEventLayout->addWidget(m_swActivityEventLog);
    m_drawerDebug->addDrawer(activityEventBody);

    auto* imeLogBody = new QWidget;
    auto* imeLogLayout = new QHBoxLayout(imeLogBody);
    imeLogLayout->setContentsMargins(UiStyle::CardMargin, UiStyle::CardMargin, UiStyle::CardMargin, UiStyle::CardMargin);
    auto* imeLogText = new QWidget(imeLogBody);
    imeLogText->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    auto* imeLogTextLayout = new QVBoxLayout(imeLogText);
    imeLogTextLayout->setContentsMargins(0, 0, 0, 0);
    imeLogTextLayout->setSpacing(UiStyle::TitleDescSpacing);
    auto* imeLogTitle = new ElaText(QStringLiteral("D_IME"), UiStyle::FontItemTitle, imeLogText);
    imeLogTitle->setWordWrap(false);
    imeLogTextLayout->addWidget(imeLogTitle);
    auto* imeLogDescription =
        detailText(QCoreApplication::translate("rs4a", "输入法桥：焦点查询 / 回包 / 写文本"), imeLogText);
    imeLogDescription->setWordWrap(false);
    imeLogTextLayout->addWidget(imeLogDescription);
    imeLogLayout->addWidget(imeLogText);
    imeLogLayout->addStretch();
    m_swImeLog = new ElaToggleSwitch(imeLogBody);
    m_swImeLog->setIsToggled(AppConfig::imeDebugLog);
    m_swImeLog->setToolTip(
        QCoreApplication::translate("rs4a", "开启后在程序日志中显示 D_IME：焦点查询结果、回包、浮框和写文本失败。\n"
                       "设备端日志同样即时生效（走 SET_DEBUG 控制消息）。"));
    imeLogLayout->addWidget(m_swImeLog);
    m_drawerDebug->addDrawer(imeLogBody);

    auto* audioLogBody = new QWidget;
    auto* audioLogLayout = new QHBoxLayout(audioLogBody);
    audioLogLayout->setContentsMargins(UiStyle::CardMargin, UiStyle::CardMargin, UiStyle::CardMargin, UiStyle::CardMargin);
    auto* audioLogText = new QWidget(audioLogBody);
    audioLogText->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    auto* audioLogTextLayout = new QVBoxLayout(audioLogText);
    audioLogTextLayout->setContentsMargins(0, 0, 0, 0);
    audioLogTextLayout->setSpacing(UiStyle::TitleDescSpacing);
    auto* audioLogTitle = new ElaText(QStringLiteral("D_AUDIO"), UiStyle::FontItemTitle, audioLogText);
    audioLogTitle->setWordWrap(false);
    audioLogTextLayout->addWidget(audioLogTitle);
    auto* audioLogDescription =
        detailText(QCoreApplication::translate("rs4a", "音频管线：采集目标 / 开关 / UID"), audioLogText);
    audioLogDescription->setWordWrap(false);
    audioLogTextLayout->addWidget(audioLogDescription);
    audioLogLayout->addWidget(audioLogText);
    audioLogLayout->addStretch();
    m_swAudioLog = new ElaToggleSwitch(audioLogBody);
    m_swAudioLog->setIsToggled(AppConfig::audioDebugLog);
    m_swAudioLog->setToolTip(
        QCoreApplication::translate("rs4a", "开启后在程序日志中显示 D_AUDIO：采集开关、目标应用、UID 和 AudioPolicy。\n"
                       "设备端日志同样即时生效（走 SET_DEBUG 控制消息）。"));
    audioLogLayout->addWidget(m_swAudioLog);
    m_drawerDebug->addDrawer(audioLogBody);

    auto* deviceLogBody = new QWidget;
    auto* deviceLogLayout = new QHBoxLayout(deviceLogBody);
    deviceLogLayout->setContentsMargins(UiStyle::CardMargin, UiStyle::CardMargin, UiStyle::CardMargin, UiStyle::CardMargin);
    auto* deviceLogText = new QWidget(deviceLogBody);
    deviceLogText->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    auto* deviceLogTextLayout = new QVBoxLayout(deviceLogText);
    deviceLogTextLayout->setContentsMargins(0, 0, 0, 0);
    deviceLogTextLayout->setSpacing(UiStyle::TitleDescSpacing);
    auto* deviceLogTitle = new ElaText(QStringLiteral("D_DEVICE"), UiStyle::FontItemTitle, deviceLogText);
    deviceLogTitle->setWordWrap(false);
    deviceLogTextLayout->addWidget(deviceLogTitle);
    auto* deviceLogDescription =
        detailText(QCoreApplication::translate("rs4a", "设备树变化 / get-state 结果"), deviceLogText);
    deviceLogDescription->setWordWrap(false);
    deviceLogTextLayout->addWidget(deviceLogDescription);
    deviceLogLayout->addWidget(deviceLogText);
    deviceLogLayout->addStretch();
    m_swDeviceLog = new ElaToggleSwitch(deviceLogBody);
    m_swDeviceLog->setIsToggled(AppConfig::deviceDebugLog);
    m_swDeviceLog->setToolTip(
        QCoreApplication::translate("rs4a", "开启后记录 USB 设备树变化，以及每次 `adb get-state` 的检查结果。"));
    deviceLogLayout->addWidget(m_swDeviceLog);
    m_drawerDebug->addDrawer(deviceLogBody);
    m_drawerWindowMemory = new ElaDrawerArea(m_content);
    m_drawerWindowMemory->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    m_drawerWindowMemory->setHeaderHeight(54);
    auto* memoryHeader = new QWidget;
    auto* memoryHeaderLayout = new QHBoxLayout(memoryHeader);
    memoryHeaderLayout->setContentsMargins(UiStyle::CardMargin, UiStyle::CardMargin, UiStyle::CardMargin, UiStyle::CardMargin);
    auto* memoryTitle = new ElaText(QCoreApplication::translate("rs4a", "窗口尺寸记忆"), UiStyle::FontItemTitle, memoryHeader);
    memoryTitle->setWordWrap(false);
    memoryHeaderLayout->addWidget(memoryTitle);
    memoryHeaderLayout->addStretch();
    m_drawerWindowMemory->setDrawerHeader(memoryHeader);

    auto* memoryBody = new QWidget;
    auto* memoryLayout = new QHBoxLayout(memoryBody);
    memoryLayout->setContentsMargins(UiStyle::CardMargin, UiStyle::CardMargin, UiStyle::CardMargin, UiStyle::CardMargin);
    auto* memoryText = new QWidget(memoryBody);
    auto* memoryTextLayout = new QVBoxLayout(memoryText);
    memoryTextLayout->setContentsMargins(0, 0, 0, 0);
    memoryTextLayout->setSpacing(UiStyle::TitleDescSpacing);
    auto* clearMemoryTitle = new ElaText(QCoreApplication::translate("rs4a", "清除设备的所有窗口尺寸记忆"),
                                         UiStyle::FontItemTitle, memoryText);
    clearMemoryTitle->setWordWrap(true);
    clearMemoryTitle->setMinimumWidth(0);
    memoryTextLayout->addWidget(clearMemoryTitle);
    memoryTextLayout->addWidget(
        detailText(QCoreApplication::translate("rs4a", "每个设备与应用窗口的尺寸会保存到本地 SQLite"), memoryText));
    memoryLayout->addWidget(memoryText, 1);

    m_comboWindowMemorySerial = new ElaComboBox(memoryBody);
    m_comboWindowMemorySerial->setMinimumWidth(220);
    m_comboWindowMemorySerial->addItem(QCoreApplication::translate("rs4a", "请选择设备"));
    m_comboWindowMemorySerial->addItems(AppWindowMemory::serials());
    memoryLayout->addWidget(m_comboWindowMemorySerial);

    m_btRefreshWindowMemory =
        new ElaPushButton(QCoreApplication::translate("rs4a", "刷新"), memoryBody);
    m_btRefreshWindowMemory->setToolTip(QCoreApplication::translate("rs4a", "刷新设备列表"));
    m_btRefreshWindowMemory->setAccessibleName(QCoreApplication::translate("rs4a", "刷新设备列表"));
    m_btRefreshWindowMemory->setFixedWidth(38);
    const QString iconFamily = []() {
        const QStringList candidates{
            QStringLiteral("Segoe Fluent Icons"),
            QStringLiteral("Segoe MDL2 Assets"),
        };
        for (const QString& family : candidates)
        {
            if (QFontDatabase::families().contains(family, Qt::CaseInsensitive))
            {
                return family;
            }
        }
        return QString();
    }();
    if (!iconFamily.isEmpty())
    {
        QFont iconFont(iconFamily);
        iconFont.setPixelSize(15);
        m_btRefreshWindowMemory->setFont(iconFont);
        m_btRefreshWindowMemory->setText(QString(QChar(0xE72C)));
    }
    memoryLayout->addWidget(m_btRefreshWindowMemory);

    m_btClearWindowMemory = new ElaPushButton(QCoreApplication::translate("rs4a", "清除"), memoryBody);
    memoryLayout->addWidget(m_btClearWindowMemory);
    m_btClearAllWindowMemory =
        new DangerPushButton(QCoreApplication::translate("rs4a", "全部清除"), memoryBody);
    memoryLayout->addWidget(m_btClearAllWindowMemory);
    m_drawerWindowMemory->addDrawer(memoryBody);
    root->addWidget(m_drawerWindowMemory);

    auto* adbDrawer = new ElaDrawerArea(m_content);
    adbDrawer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    adbDrawer->setHeaderHeight(54);
    auto* adbHeader = new QWidget;
    auto* adbHeaderLayout = new QHBoxLayout(adbHeader);
    adbHeaderLayout->setContentsMargins(UiStyle::CardMargin, UiStyle::CardMargin, UiStyle::CardMargin, UiStyle::CardMargin);
    auto* adbTitle = new ElaText(QCoreApplication::translate("rs4a", "adb 设置"), UiStyle::FontItemTitle, adbHeader);
    adbTitle->setWordWrap(false);
    adbHeaderLayout->addWidget(adbTitle);
    adbHeaderLayout->addStretch();
    adbDrawer->setDrawerHeader(adbHeader);

    auto* pathBody = new QWidget;
    auto* pathBodyLayout = new QVBoxLayout(pathBody);
    pathBodyLayout->setContentsMargins(UiStyle::CardMargin, UiStyle::CardMargin, UiStyle::CardMargin, UiStyle::CardMargin);
    pathBodyLayout->setSpacing(6);

    auto* pathRow = new QWidget(pathBody);
    auto* pathRowLayout = new QHBoxLayout(pathRow);
    pathRowLayout->setContentsMargins(0, 0, 0, 0);
    pathRowLayout->setSpacing(8);
    auto* pathLabel = new ElaText(QCoreApplication::translate("rs4a", "指定 adb"), UiStyle::FontItemTitle, pathRow);
    pathLabel->setWordWrap(false);
    pathRowLayout->addWidget(pathLabel);

    m_editAdbPath = new ElaLineEdit(pathRow);
    m_editAdbPath->setPlaceholderText(QCoreApplication::translate("rs4a", "文件夹和exe均可..."));
    m_editAdbPath->setText(AppConfig::adbPath);
    pathRowLayout->addWidget(m_editAdbPath, 1);

    m_btBrowseAdb = new ElaPushButton(QCoreApplication::translate("rs4a", "浏览..."), pathRow);
    m_btBrowseAdb->setFixedWidth(80);
    pathRowLayout->addWidget(m_btBrowseAdb);

    m_btTestAdb = new ElaPushButton(QCoreApplication::translate("rs4a", "测试"), pathRow);
    m_btTestAdb->setFixedWidth(64);
    pathRowLayout->addWidget(m_btTestAdb);
    pathBodyLayout->addWidget(pathRow);

    // 一句话说明留空/PATH 的语义，免得用户以为非要填绝对路径。
    auto* pathHint = detailText(
        QCoreApplication::translate("rs4a", "留空或只写 adb.exe 时按 PATH 查找；填文件夹会自动补上 adb.exe"),
        pathBody);
    pathHint->setWordWrap(true);
    pathHint->setMinimumWidth(0);
    pathBodyLayout->addWidget(pathHint);

    adbDrawer->addDrawer(pathBody);

    {
        const auto row = addDrawerRow(adbDrawer, QCoreApplication::translate("rs4a", "请求重启 adb 服务"),
                                      QCoreApplication::translate("rs4a", "先执行 adb kill-server，再执行 adb start-server"));
        m_btRequestAdbRestart = new ElaPushButton(QCoreApplication::translate("rs4a", "执行"), row.widget);
        m_btRequestAdbRestart->setFixedWidth(64);
        row.layout->addWidget(m_btRequestAdbRestart);
    }

    {
        const auto row = addDrawerRow(
            adbDrawer, QCoreApplication::translate("rs4a", "杀死所有 adb 服务并重启"),
            QCoreApplication::translate("rs4a", "执行 taskkill /F /T /IM adb.exe 后重新拉起 start-server"));
        m_btKillAdbServer = new DangerPushButton(QCoreApplication::translate("rs4a", "执行"), row.widget);
        m_btKillAdbServer->setFixedWidth(64);
        row.layout->addWidget(m_btKillAdbServer);
    }

    root->addWidget(adbDrawer);
    root->addWidget(m_drawerDebug);

    // 分区标题的颜色写在 stylesheet 里，不跟主题自动变 —— 三个一起在这里刷新。
    updateSectionTitleColors();
    connect(eTheme, &ElaTheme::themeModeChanged, this,
            [this](ElaThemeType::ThemeMode) { updateSectionTitleColors(); });

    root->addStretch();
    addCentralWidget(m_content);
    setPageTitlePixelSize(UiStyle::FontPageTitle);

    connect(m_numBitRate, &ElaDoubleSpinBox::valueChanged, this, [](double value) {
        AppConfig::videoBitRateMbps = value;
        AppConfig::save();
    });
    connect(m_numMaxFps, &ElaDoubleSpinBox::valueChanged, this, [](double value) {
        AppConfig::maxFps = value;
        AppConfig::save();
    });
    connect(m_numMaxSize, &ElaDoubleSpinBox::valueChanged, this, [](double value) {
        AppConfig::maxSize = qRound(value);
        AppConfig::save();
    });
    connect(m_swGpuRendering, &ElaToggleSwitch::toggled, this, [](bool checked) {
        AppConfig::gpuRendering = !checked;
        AppConfig::save();
    });
    connect(m_swPreventSoftKeyboard, &ElaToggleSwitch::toggled, this, [this](bool checked) {
        SessionBus::instance()->setPreventSoftKeyboard(checked);
        if (m_swDisableImeOnConnect)
        {
            m_swDisableImeOnConnect->setEnabled(checked);
        }
    });
    connect(m_swDisableImeOnConnect, &ElaToggleSwitch::toggled, this, [](bool checked) {
        SessionBus::instance()->setDisableImeOnConnect(checked);
    });
    connect(m_swKeymapPause, &ElaToggleSwitch::toggled, this, [](bool checked) {
        AppConfig::keymapPauseOnEditing = checked;
        AppConfig::save();
        SessionBus::instance()->notifyKeymapPauseChanged();
    });
    connect(m_swSyncWindowCreation, &ElaToggleSwitch::toggled, this, [](bool checked) {
        AppConfig::syncWindowCreation = checked;
        AppConfig::save();
    });
    connect(m_swFramePerformanceLog, &ElaToggleSwitch::toggled, this, [](bool checked) {
        AppConfig::saveDebugSetting(AppConfig::framePerformanceLog, checked);
    });
    connect(m_swActivityEventLog, &ElaToggleSwitch::toggled, this, [](bool checked) {
        AppConfig::saveDebugSetting(AppConfig::activityEventLog, checked);
        if (ScrcpyConnection* conn = SessionBus::instance()->connection())
        {
            conn->setActivityEventDebug(checked);
        }
    });
    connect(m_swImeLog, &ElaToggleSwitch::toggled, this, [](bool checked) {
        AppConfig::saveDebugSetting(AppConfig::imeDebugLog, checked);
        SessionBus::instance()->notifyScrcpyDebugLogsChanged();
    });
    connect(m_swAudioLog, &ElaToggleSwitch::toggled, this, [](bool checked) {
        AppConfig::saveDebugSetting(AppConfig::audioDebugLog, checked);
        SessionBus::instance()->notifyScrcpyDebugLogsChanged();
    });
    connect(m_swDeviceLog, &ElaToggleSwitch::toggled, this, [](bool checked) {
        AppConfig::saveDebugSetting(AppConfig::deviceDebugLog, checked);
    });
    connect(m_swClipboardSync, &ElaToggleSwitch::toggled, this, [](bool checked) {
        AppConfig::clipboardSync = checked;
        AppConfig::save();
        if (ScrcpyConnection* conn = SessionBus::instance()->connection())
        {
            conn->setClipboardSyncEnabled(checked);
        }
    });
    connect(m_swForceSndcpy, &ElaToggleSwitch::toggled, this, [](bool checked) {
        AppConfig::audioBackend =
            checked ? AppConfig::AudioBackend::Sndcpy : AppConfig::AudioBackend::Auto;
        AppConfig::save();
    });
    connect(m_swForceMixAudio, &ElaToggleSwitch::toggled, this, [](bool checked) {
        AppConfig::forceMixAudio = checked;
        AppConfig::save();
        // 立即生效：重算当前采集目标（下一次窗口开关时应用）。
        AudioRouter::instance()->refresh();
    });
    connect(m_btRefreshWindowMemory, &ElaPushButton::clicked, this, [this]() {
        const QString current = m_comboWindowMemorySerial->currentText();
        m_comboWindowMemorySerial->clear();
        m_comboWindowMemorySerial->addItem(QCoreApplication::translate("rs4a", "请选择设备"));
        m_comboWindowMemorySerial->addItems(AppWindowMemory::serials());
        const int index = m_comboWindowMemorySerial->findText(current);
        m_comboWindowMemorySerial->setCurrentIndex(index > 0 ? index : 0);
    });
    connect(m_btClearWindowMemory, &ElaPushButton::clicked, this, [this]() {
        if (m_comboWindowMemorySerial->currentIndex() <= 0)
        {
            return;
        }
        const QString serial =
            m_comboWindowMemorySerial->currentText().trimmed();
        if (serial.isEmpty())
        {
            return;
        }
        if (!confirmAction(this,
                           QCoreApplication::translate("rs4a", "清除窗口尺寸记忆"),
                           QCoreApplication::translate("rs4a", "清除设备 %1 的所有应用窗口尺寸记忆？").arg(serial),
                           QCoreApplication::translate("rs4a", "清除")))
        {
            return;
        }
        if (AppWindowMemory::clearSerial(serial))
        {
            m_comboWindowMemorySerial->removeItem(
                m_comboWindowMemorySerial->currentIndex());
        }
    });
    connect(m_btClearAllWindowMemory, &ElaPushButton::clicked, this, [this]() {
        if (!confirmAction(this,
                           QCoreApplication::translate("rs4a", "全部清除窗口尺寸记忆"),
                           QCoreApplication::translate("rs4a", "清除所有设备保存的应用窗口尺寸？此操作不可撤销。"),
                           QCoreApplication::translate("rs4a", "全部清除")))
        {
            return;
        }
        if (!AppWindowMemory::clearAll())
        {
            return;
        }
        m_comboWindowMemorySerial->clear();
        m_comboWindowMemorySerial->addItem(QCoreApplication::translate("rs4a", "请选择设备"));
    });

    connect(m_btRequestAdbRestart, &ElaPushButton::clicked, this, [this]() {
        showAdbRestartConfirm(false);
    });

    connect(m_btKillAdbServer, &ElaPushButton::clicked, this, [this]() {
        showAdbRestartConfirm(true);
    });

    // 输入框失去焦点 / 按回车时就把路径落定：用户改完不必再去找“测试”。
    connect(m_editAdbPath, &ElaLineEdit::editingFinished, this, [this]() { commitAdbPath(); });
    connect(m_btBrowseAdb, &ElaPushButton::clicked, this, &SettingsPage::browseAdbPath);
    connect(m_btTestAdb, &ElaPushButton::clicked, this, &SettingsPage::testAdbPath);
}

void SettingsPage::updateLinkedConnectionsState()
{
    if (!m_linkedConnectionsDescription) return;
    m_linkedConnectionsDescription->setText(linkedConnectionsText());
}

QString SettingsPage::linkedConnectionsText() const
{
    return QCoreApplication::translate("rs4a", "当前状态：%1。开启后，在 UAC 提升的命令行也可以访问挂载的磁盘，"
                          "但会大大降低安全性。切换状态重启/注销后生效。")
        .arg(LinkedConnections::isEnabled() ? QCoreApplication::translate("rs4a", "已开启") : QCoreApplication::translate("rs4a", "已关闭"));
}

void SettingsPage::toggleLinkedConnections()
{
    if (m_linkedConnections.isBusy()) return;
    const bool enable = !LinkedConnections::isEnabled();
    if (!confirmAction(this, QCoreApplication::translate("rs4a", "切换 EnableLinkedConnections 状态"),
                       enable ? QCoreApplication::translate("rs4a", "开启后，任何 UAC 提升的进程都能读到当前用户映射的网络驱动器，安全性明显降低。\n"
                                               "继续将请求管理员权限修改系统设置，注销或重启后生效。")
                              : QCoreApplication::translate("rs4a", "关闭后，UAC 提升的进程将看不到当前用户映射的网络驱动器。\n"
                                               "继续将请求管理员权限修改系统设置，注销或重启后生效。"),
                       QCoreApplication::translate("rs4a", "继续"))) {
        return;
    }

    m_btLinkedConnections->setEnabled(false);
    m_btLinkedConnections->setText(QCoreApplication::translate("rs4a", "等待授权…"));
    m_linkedConnections.requestSetEnabled(enable);
}

QString SettingsPage::commitAdbPath()
{
    // 空输入 = 回到默认（PATH 里的 adb.exe），而不是存一个空串。
    const QString raw = m_editAdbPath->text().trimmed().isEmpty()
                            ? QStringLiteral("adb.exe")
                            : m_editAdbPath->text();
    const QString resolved = Utils::resolveAdbExecutable(raw);
    if (resolved.isEmpty())
    {
        return QString();
    }

    // 把规则化结果写回输入框：用户能直接看到"最终会用哪个文件"，
    // 例如填了文件夹会变成 …\platform-tools\adb.exe。
    if (m_editAdbPath->text() != resolved)
    {
        m_editAdbPath->setText(resolved);
    }
    AppConfig::adbPath = resolved;
    AppConfig::save();
    return resolved;
}

SettingsPage::~SettingsPage()
{
    for (QProcess* process : {m_adbPathProbe, m_adbTaskkill})
    {
        process->disconnect(this);
        ProcessCleanup::stop(*process);
    }
}

void SettingsPage::syncFilesystemPreferences()
{
    const QSignalBlocker blockAutoMount(m_swFilesystemAutoMount);
    const QSignalBlocker blockReadOnly(m_swFilesystemReadOnly);
    const QSignalBlocker blockNamespace(m_swFilesystemNamespaceWrite);
    m_swFilesystemAutoMount->setIsToggled(AppConfig::filesystemAutoMount);
    m_swFilesystemReadOnly->setIsToggled(AppConfig::filesystemReadOnly);
    m_swFilesystemNamespaceWrite->setIsToggled(AppConfig::filesystemNamespaceWrite);
}

void SettingsPage::updateSectionTitleColors()
{
    for (ElaText* label : {m_sectionPicture, m_sectionScreen, m_sectionCompat, m_sectionAppearance,
                           m_sectionData})
    {
        if (label)
        {
            UiStyle::ApplyDetailTextColor(label);
        }
    }
}

void SettingsPage::browseAdbPath()
{
    // 选文件而不是文件夹：这里只认 adb.exe，选目录还得再猜是哪个 exe。
    // （输入框本身仍接受文件夹 —— 手输/粘贴时由 resolveAdbExecutable 补 adb.exe。）
    const QString resolved = Utils::resolveAdbExecutable(m_editAdbPath->text());
    const QString startDir = QFileInfo(resolved).absolutePath();

    const QString file = QFileDialog::getOpenFileName(
        this,
        QCoreApplication::translate("rs4a", "选择 adb.exe"),
        startDir,
        QStringLiteral("adb.exe (adb.exe)"));
    if (file.isEmpty())
    {
        return;
    }

    // 过滤器只是"看得到什么"，用户在文件名框里直接敲路径就能绕过它，
    // 所以再判一次 —— 指定一个别名叫 adb 的可执行文件没有意义。
    if (QFileInfo(file).fileName().compare(QStringLiteral("adb.exe"), Qt::CaseInsensitive) != 0)
    {
        notifyError(this, QCoreApplication::translate("rs4a", "只能选择 adb.exe"),
                    QCoreApplication::translate("rs4a", "请选择 adb.exe 本身，而不是其它可执行文件。"));
        return;
    }

    m_editAdbPath->setText(QDir::toNativeSeparators(QFileInfo(file).absoluteFilePath()));
    commitAdbPath();
}

void SettingsPage::testAdbPath()
{
    if (m_adbPathProbe->state() != QProcess::NotRunning)
    {
        return;
    }

    const QString resolved = commitAdbPath();
    if (resolved.isEmpty())
    {
        notifyError(this, QCoreApplication::translate("rs4a", "adb 路径无效"), QCoreApplication::translate("rs4a", "请填写文件夹或 adb 可执行文件。"));
        return;
    }

    m_btTestAdb->setEnabled(false);
    m_adbPathProbe->setProgram(resolved);
    m_adbPathProbe->setArguments({QStringLiteral("version")});
    m_adbPathProbe->start();
}

void SettingsPage::showAdbRestartConfirm(bool kill)
{
    if (m_adbRestartCommand->isRunning() || m_adbKillCommand->isRunning())
    {
        return;
    }

    m_pendingKillAdbServer = kill;

    // 无线连接列表直接取 HomePage 最近一次 `adb devices -l` 的结果（SessionBus 缓存）。
    // 确认框不现场扫设备：那既拖慢弹窗，也会在 server 没起来时把它顺带拉起来 ——
    // 用户还没点确认，adb 进程就先重启了一次。
    m_wirelessSerials.clear();
    for (const QString& serial : SessionBus::instance()->adbSerials())
    {
        if (serial.contains(QLatin1Char(':')) || MdnsDiscovery::isAdbMdnsSerial(serial))
        {
            m_wirelessSerials.append(serial);
        }
    }

    m_btRequestAdbRestart->setEnabled(false);
    m_btKillAdbServer->setEnabled(false);

    QString message = m_pendingKillAdbServer
        ? QCoreApplication::translate("rs4a", "将杀死当前 adb 服务进程并重新启动。")
        : QCoreApplication::translate("rs4a", "将请求 adb 服务重新启动。");
    if (!m_wirelessSerials.isEmpty())
    {
        message += QCoreApplication::translate("rs4a", "\n\n请注意以下无线连接将中断：\n");
        message += m_wirelessSerials.join(QLatin1Char('\n'));
    }

    const bool accepted = confirmAction(
        this,
        m_pendingKillAdbServer
            ? QCoreApplication::translate("rs4a", "杀死并重启 adb 服务")
            : QCoreApplication::translate("rs4a", "重启 adb 服务"),
        message,
        m_pendingKillAdbServer
            ? QCoreApplication::translate("rs4a", "杀死并重启")
            : QCoreApplication::translate("rs4a", "执行"));
    if (!accepted)
    {
        m_btRequestAdbRestart->setEnabled(true);
        m_btKillAdbServer->setEnabled(true);
        return;
    }

    if (m_pendingKillAdbServer)
    {
        m_btKillAdbServer->setEnabled(false);
        m_adbTaskkill->setProgram(QStringLiteral("taskkill"));
        m_adbTaskkill->setArguments({
            QStringLiteral("/F"),
            QStringLiteral("/T"),
            QStringLiteral("/IM"),
            QStringLiteral("adb.exe")
        });
        m_adbTaskkill->start();
    }
    else
    {
        m_btRequestAdbRestart->setEnabled(false);
        m_adbKillCommand->start({QStringLiteral("kill-server")});
    }
}
