// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "logpage.h"
#include <QCoreApplication>
#include "bandwidth.h"
#include "bandwidthchart.h"
#include "sessionbus.h"
#include "utils.h"

#include <QClipboard>
#include <QFontDatabase>
#include <QFileDialog>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QPlainTextEdit>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QSizePolicy>
#include <QThreadPool>
#include <QTimer>
#include <QVBoxLayout>

#include <chrono>
#include <memory>

#include "ElaPushButton.h"
#include "ElaCheckBox.h"
#include "ElaLineEdit.h"
#include "ElaPlainTextEdit.h"
#include "ElaScrollPageArea.h"
#include "ElaText.h"
#include "ElaTheme.h"
#include "ui_logpage.h"
#include "uistyle.h"

namespace {

/// 各级别在浅 / 深色下的文字色。
///
/// Info 走主题的 BasicText，随主题自动变；Warn / Error 用 Windows 11 的
/// 语义色（浅色下取深色字，深色下取浅色字），因为 Ela 主题色板里没有
/// 语义状态色，只有 Primary 系列。Success 借用主题强调色。
QColor levelColor(ElaThemeType::ThemeMode mode, LogLevel level)
{
    const bool dark = (mode == ElaThemeType::Dark);
    switch (level)
    {
    case LogLevel::Success:
        return ElaThemeColor(mode, PrimaryNormal);
    case LogLevel::Warn:
        return dark ? QColor(0xFF, 0xB9, 0x00) : QColor(0x8A, 0x53, 0x00);
    case LogLevel::Error:
        return dark ? QColor(0xFF, 0x99, 0xA4) : QColor(0xC4, 0x2B, 0x1C);
    case LogLevel::Info:
        break;
    }
    return ElaThemeColor(mode, BasicText);
}

/// 时间戳用弱化的颜色，避免抢走正文注意力。
QColor stampColor(ElaThemeType::ThemeMode mode)
{
    return ElaThemeColor(mode, BasicTextCategory);
}

QString escapeHtml(const QString& text)
{
    QString out = text.toHtmlEscaped();
    // 日志行理论上都是单行，但真出现换行时别让 HTML 把它吃掉。
    out.replace(QLatin1Char('\n'), QStringLiteral("<br>"));
    return out;
}

} // namespace

LogPage::LogPage(QWidget* parent)
    : ElaScrollPage(parent)
    , ui(new Ui::LogPageContent)
{
    m_content = new QWidget(this);
    ui->setupUi(m_content);
    addCentralWidget(m_content);
    setPageTitlePixelSize(UiStyle::FontPageTitle);

    // ElaScrollPageArea 的构造函数里写死了 setFixedHeight(75)，而 .ui 的
    // setupUi() 在其后执行，所以取消大小限制必须放在 .ui 里做（见 logpage.ui）。
    // 但"把多出来的竖直空间给日志卡片"布局属性表达不了，只能在这儿设。
    ui->layRoot->setStretchFactor(ui->cardLog, 1);
    ui->cardLog->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Expanding);

    initResources();
    initLogView();
    initFileSync();
    initConnections();
}

void LogPage::initResources()
{
    auto* resourceTitle = new ElaText(QCoreApplication::translate("rs4a", "资源占用"), UiStyle::FontSectionTitle, m_content);
    resourceTitle->setWordWrap(false);
    UiStyle::ApplySemibold(resourceTitle);
    ui->layRoot->insertWidget(0, resourceTitle);

    auto* row = new QHBoxLayout;
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(UiStyle::CardSpacing);
    const auto addChart = [this, row](const QString& name, ElaText*& rate, ElaText*& detail) {
        auto* card = new ElaScrollPageArea(m_content);
        card->setMinimumHeight(0);
        card->setMaximumHeight(QWIDGETSIZE_MAX);
        auto* layout = new QVBoxLayout(card);
        layout->setContentsMargins(UiStyle::CardMargin, UiStyle::CardMargin,
                                   UiStyle::CardMargin, UiStyle::CardMargin);
        layout->setSpacing(UiStyle::TitleDescSpacing);
        auto* header = new QHBoxLayout;
        auto* title = new ElaText(name, UiStyle::FontItemTitle, card);
        title->setWordWrap(false);
        UiStyle::ApplySemibold(title);
        header->addWidget(title);
        header->addStretch();
        rate = new ElaText(QStringLiteral("0 bps"), UiStyle::FontItemTitle, card);
        rate->setWordWrap(false);
        header->addWidget(rate);
        layout->addLayout(header);
        detail = new ElaText(card);
        detail->setTextPixelSize(UiStyle::FontDescription);
        detail->setWordWrap(false);
        UiStyle::ApplyDetailTextColor(detail);
        layout->addWidget(detail);
        auto* chart = new BandwidthChart(card);
        chart->setAccessibleName(name + QCoreApplication::translate("rs4a", "近 60 秒吞吐量"));
        layout->addWidget(chart);
        row->addWidget(card, 1);
        connect(eTheme, &ElaTheme::themeModeChanged, card, [chart, detail]() {
            UiStyle::ApplyDetailTextColor(detail);
            chart->update();
        });
        return chart;
    };
    m_usbChart = addChart(QStringLiteral("USB"), m_usbRate, m_usbDetail);
    m_usbDetail->setText(QCoreApplication::translate("rs4a", "未连接 USB 设备"));
    ElaText* networkDetail = nullptr;
    m_networkChart = addChart(QCoreApplication::translate("rs4a", "网络"), m_networkRate, networkDetail);
    networkDetail->setText(QCoreApplication::translate("rs4a", "RSA 投屏、音频、控制和 SMB"));
    ui->layRoot->insertLayout(1, row);

    auto* logTitle = new ElaText(QCoreApplication::translate("rs4a", "程序日志"), UiStyle::FontSectionTitle, m_content);
    logTitle->setWordWrap(false);
    UiStyle::ApplySemibold(logTitle);
    ui->layRoot->insertWidget(2, logTitle);
    const auto updateSectionColors = [resourceTitle, logTitle]() {
        UiStyle::ApplyDetailTextColor(resourceTitle);
        UiStyle::ApplyDetailTextColor(logTitle);
    };
    updateSectionColors();
    connect(eTheme, &ElaTheme::themeModeChanged, this, updateSectionColors);

    m_usbProbe = new AdbCommand(this);
    connect(m_usbProbe, &AdbCommand::finished, this, [this](bool ok, const QString& output) {
        if (ok) {
            m_androidSpeed = usbLinkSpeedFromAndroid(output);
        }
    });
    m_sampleClock.start();
    auto* timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, &LogPage::sampleBandwidth);
    timer->start(1000);
}

void LogPage::updateUsbProbe(const QString& serial, qint64 now)
{
    if (serial != m_usbSerial) {
        m_usbSerial = serial;
        m_usbProbe->cancel();
        m_hostSpeed = {};
        m_androidSpeed = {};
        m_usbChart->clear();
        m_nextUsbProbeMs = 0;
    }
    using namespace std::chrono_literals;
    if (m_hostProbe.valid() && m_hostProbe.wait_for(0ms) == std::future_status::ready) {
        const UsbLinkSpeed speed = m_hostProbe.get();
        if (m_hostProbeSerial == m_usbSerial) {
            m_hostSpeed = speed;
        } else {
            m_nextUsbProbeMs = 0;
        }
    }
    if (serial.isEmpty() || now < m_nextUsbProbeMs) {
        return;
    }
    m_nextUsbProbeMs = now + 30000;
    if (!m_hostProbe.valid()) {
        m_hostProbeSerial = serial;
        const auto task = std::make_shared<std::packaged_task<UsbLinkSpeed()>>(
            [serial]() { return queryHostUsbLinkSpeed(serial); });
        m_hostProbe = task->get_future();
        QThreadPool::globalInstance()->start([task]() { (*task)(); });
    }
    m_usbProbe->start({QStringLiteral("-s"), serial, QStringLiteral("shell"),
                       QStringLiteral("for p in /sys/class/udc/*/current_speed; "
                                      "do if test -r \"$p\"; then cat \"$p\"; fi; done")},
                      3000);
}

void LogPage::sampleBandwidth()
{
    const qint64 now = m_sampleClock.elapsed();
    const qint64 interval = now - m_lastSampleMs;
    if (interval <= 0) {
        return;
    }
    m_lastSampleMs = now;
    const auto sample = Bandwidth::takeSample(SessionBus::instance()->selectedSerial());
    updateUsbProbe(sample.usbSerial, now);
    const double usbRate = sample.usbBytes * 8000.0 / interval;
    const double networkRate = sample.networkBytes * 8000.0 / interval;
    const auto speed = m_hostSpeed.bitsPerSecond > 0 ? m_hostSpeed : m_androidSpeed;
    m_usbChart->setCapacity(speed.lowerBound ? 0 : speed.bitsPerSecond);
    m_usbChart->addSample(now / 1000.0, usbRate);
    m_networkChart->addSample(now / 1000.0, networkRate);
    m_usbRate->setText(BandwidthChart::rateText(usbRate));
    m_networkRate->setText(BandwidthChart::rateText(networkRate));

    if (sample.usbSerial.isEmpty()) {
        m_usbDetail->setText(sample.multipleUsbDevices ? QCoreApplication::translate("rs4a", "请选择要监测的 USB 设备")
                                                     : QCoreApplication::translate("rs4a", "未连接 USB 设备"));
    } else if (speed.bitsPerSecond <= 0) {
        m_usbDetail->setText(QCoreApplication::translate("rs4a", "协商速率未知 · 仅显示吞吐量"));
    } else if (speed.lowerBound) {
        m_usbDetail->setText(QCoreApplication::translate("rs4a", "协商速率至少 %1").arg(BandwidthChart::rateText(speed.bitsPerSecond)));
    } else {
        m_usbDetail->setText(QCoreApplication::translate("rs4a", "协商 %1 · 约 %2%")
                                .arg(BandwidthChart::rateText(speed.bitsPerSecond),
                                     QString::number(100 * usbRate / speed.bitsPerSecond, 'f', 2)));
    }
}

LogPage::~LogPage()
{
    // LogBus 是全局单例，活得比本页久；不断开的话它会在本页销毁后
    // 往已析构的 ui 上派发，直接崩。
    if (auto* bus = LogBus::instance())
    {
        bus->disconnect(this);
    }
    delete ui;
}

void LogPage::initLogView()
{
    // 内部滚动交给 QPlainTextEdit 自己，外层 ElaScrollPage 的滚动条就不该出现
    // ——日志区高度是固定的，内容再长也在文本框里滚。
    ui->editLog->setReadOnly(true);
    // 长行按文本框宽度折行（NoWrap 会让长日志只能横向滚动，很难读）。
    ui->editLog->setLineWrapMode(QPlainTextEdit::WidgetWidth);
    ui->editLog->setFrameShape(QFrame::NoFrame);

    // 状态文字（“就绪。”/“已复制…”/“已清空。”）不折行，并占满左侧剩余宽度：
    // ElaText 默认 setWordWrap(true)，中文可在任意字间断行，窄一点就会断成两行。
    ui->lbLogHint->setWordWrap(false);
    ui->lbLogHint->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);

    QFont mono = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    mono.setPixelSize(12);
    ui->editLog->setFont(mono);

    // 让文本框自己的环形裁剪与 LogBus 的上限一致，两边不会漂移。
    ui->editLog->setMaximumBlockCount(LogBus::instance()->maxEntries());
    ui->editLog->setMinimumHeight(220);

    applyTheme();

    // 先把总线上已有的日志铺出来 —— 本页可能是连接之后才第一次打开的。
    const QList<LogEntry> existing = LogBus::instance()->entries();
    for (const LogEntry& e : existing)
    {
        ui->editLog->appendHtml(formatEntry(e));
    }
}

void LogPage::initFileSync()
{
    auto* row = new QHBoxLayout;
    row->setSpacing(UiStyle::DrawerRowSpacing);
    m_syncLogs = new ElaCheckBox(ui->cardLog);
    m_syncLogs->setText(QCoreApplication::translate("rs4a", "同步写入"));
    m_logPath = new ElaLineEdit(ui->cardLog);
    m_logPath->setAccessibleName(QCoreApplication::translate("rs4a", "日志文件路径"));
    auto* browse = new ElaPushButton(QCoreApplication::translate("rs4a", "浏览"), ui->cardLog);
    row->addWidget(m_syncLogs);
    row->addWidget(m_logPath, 1);
    row->addWidget(browse);
    ui->layLog->addLayout(row);
    auto* detail = new ElaText(QCoreApplication::translate("rs4a", "使用 --log <path> 可在启动时指定"),
                               UiStyle::FontDescription, ui->cardLog);
    detail->setWordWrap(false);
    UiStyle::ApplyDetailTextColor(detail);
    ui->layLog->addWidget(detail);
    connect(eTheme, &ElaTheme::themeModeChanged, detail, [detail]() {
        UiStyle::ApplyDetailTextColor(detail);
    });

    auto* bus = LogBus::instance();
    m_logPath->setText(bus->syncedFilePath());
    m_syncLogs->setChecked(!bus->syncedFilePath().isEmpty());
    connect(m_syncLogs, &ElaCheckBox::toggled, this, &LogPage::updateFileSync);
    connect(m_logPath, &ElaLineEdit::editingFinished, this, [this]() {
        if (m_syncLogs->isChecked()) {
            updateFileSync();
        }
    });
    connect(browse, &ElaPushButton::clicked, this, [this]() {
        const QString path = QFileDialog::getSaveFileName(
            this, QCoreApplication::translate("rs4a", "选择日志文件"), m_logPath->text(),
            QCoreApplication::translate("rs4a", "日志文件 (*.log *.txt);;所有文件 (*)"), nullptr,
            QFileDialog::DontConfirmOverwrite);
        if (!path.isEmpty()) {
            m_logPath->setText(path);
            if (m_syncLogs->isChecked()) {
                updateFileSync();
            }
        }
    });
    connect(bus, &LogBus::fileSyncFailed, this, &LogPage::showFileSyncError);
}

void LogPage::updateFileSync()
{
    auto* bus = LogBus::instance();
    if (!m_syncLogs->isChecked()) {
        bus->stopFileSync();
        return;
    }
    const QString error = bus->startFileSync(m_logPath->text());
    if (!error.isEmpty()) {
        showFileSyncError(error);
    }
}

void LogPage::showFileSyncError(const QString& reason)
{
    LogBus::instance()->stopFileSync();
    const QSignalBlocker blocker(m_syncLogs);
    m_syncLogs->setChecked(false);
    ui->lbLogHint->setText(QCoreApplication::translate("rs4a", "日志同步失败"));
    LogBus::instance()->append(LogLevel::Error, QCoreApplication::translate("rs4a", "日志同步失败（%1）").arg(reason));
}

void LogPage::initConnections()
{
    LogBus* bus = LogBus::instance();
    connect(bus, &LogBus::appended, this, &LogPage::onAppended);
    connect(bus, &LogBus::cleared, this, &LogPage::onCleared);

    connect(ui->btClear, &ElaPushButton::clicked, this, &LogPage::onClearClicked);
    connect(ui->btCopyAll, &ElaPushButton::clicked, this, &LogPage::onCopyAllClicked);

    connect(eTheme, &ElaTheme::themeModeChanged, this, [this](ElaThemeType::ThemeMode) {
        applyTheme();
        QScrollBar* bar = ui->editLog->verticalScrollBar();
        const int scroll = bar->value();
        const bool follow = scroll >= bar->maximum();
        const QTextCursor selection = ui->editLog->textCursor();
        const int anchor = selection.anchor();
        const int position = selection.position();
        ui->editLog->setUpdatesEnabled(false);
        ui->editLog->clear();
        const auto entries = LogBus::instance()->entries();
        for (const auto& entry : entries)
        {
            ui->editLog->appendHtml(formatEntry(entry));
        }
        QTextCursor cursor = ui->editLog->textCursor();
        const int last = ui->editLog->document()->characterCount() - 1;
        cursor.setPosition(qMin(anchor, last));
        cursor.setPosition(qMin(position, last), QTextCursor::KeepAnchor);
        ui->editLog->setTextCursor(cursor);
        bar->setValue(follow ? bar->maximum() : scroll);
        ui->editLog->setUpdatesEnabled(true);
    });
}

void LogPage::applyTheme()
{
    const ElaThemeType::ThemeMode mode = eTheme->getThemeMode();
    const QColor bg = ElaThemeColor(mode, BasicBaseDeep);
    const QColor fg = ElaThemeColor(mode, BasicText);
    const QColor border = ElaThemeColor(mode, BasicBorder);

    // ElaPlainTextEdit 继承 QPlainTextEdit，maximumBlockCount / appendHtml 这些都在；
    // 换成它只是为了右键菜单和滚动条走 Ela（中文 + 图标 + ElaScrollBar），
    // 外观仍然由下面这张样式表定，所以背景/边框/内边距和原来一致。
    ui->editLog->setStyleSheet(
        QStringLiteral("ElaPlainTextEdit{background-color:%1;color:%2;border:1px solid %3;"
                       "border-radius:4px;padding:6px;selection-background-color:%4;}")
            .arg(bg.name(), fg.name(), border.name(),
                 ElaThemeColor(mode, PrimaryNormal).name()));
}

QString LogPage::formatEntry(const LogEntry& entry) const
{
    const ElaThemeType::ThemeMode mode = eTheme->getThemeMode();
    return QStringLiteral("<span style=\"color:%1\">[%2]</span> <span style=\"color:%3\">%4</span>")
        .arg(stampColor(mode).name(),
             entry.time.toString(QStringLiteral("HH:mm:ss")),
             levelColor(mode, entry.level).name(),
             escapeHtml(entry.text));
}

void LogPage::onAppended(const LogEntry& entry)
{
    // 用户往上翻看历史时不要把视图强行拽到底 —— 只有本来就在底部才跟随。
    QScrollBar* bar = ui->editLog->verticalScrollBar();
    const bool follow = (bar->value() >= bar->maximum());

    ui->editLog->appendHtml(formatEntry(entry));

    if (follow)
    {
        bar->setValue(bar->maximum());
    }
}

void LogPage::onCleared()
{
    ui->editLog->clear();
}

void LogPage::onCopyAllClicked()
{
    QGuiApplication::clipboard()->setText(LogBus::instance()->toPlainText());
    ui->lbLogHint->setText(QCoreApplication::translate("rs4a", "已复制 %1 条到剪贴板。")
                               .arg(LogBus::instance()->entries().size()));
}

void LogPage::onClearClicked()
{
    LogBus::instance()->clear();
    ui->lbLogHint->setText(QCoreApplication::translate("rs4a", "已清空。"));
}
