#include "mainwindow.h"

#include <QApplication>
#include <QAbstractScrollArea>
#include <QScrollBar>
#include <QCommandLineParser>
#include <QIcon>
#include <QLibraryInfo>
#include <QLocale>
#include <QSize>
#include <QTranslator>
#include <QAbstractButton>
#include <QFocusFrame>
#include <QKeyEvent>
#include <QPainter>
#include <QPointer>
#include <QTimer>

#include "ElaApplication.h"
#include "ElaActionCommander.h"
#include "ElaDrawerArea.h"
#include "ElaToggleSwitch.h"
#include "appconfig.h"
#include "logbus.h"
#include "scrcpy/scrcpyconnection.h"
#include "themecontroller.h"

namespace {

class RoundedFocusFrame final : public QFocusFrame
{
public:
    explicit RoundedFocusFrame(QWidget* parent) : QFocusFrame(parent) {}

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(palette().color(QPalette::WindowText), 2));
        painter.drawRoundedRect(QRectF(rect()).adjusted(1, 1, -1, -1), 4, 4);
    }
};

class KeyboardNavigation final : public QObject
{
public:
    explicit KeyboardNavigation(QObject* parent) : QObject(parent)
    {
        qApp->installEventFilter(this);
        connect(qApp, &QApplication::focusChanged, this, [this](QWidget*, QWidget* widget) {
            if (!widget) {
                if (m_frame) m_frame->hide();
                return;
            }
            if (!m_frame) m_frame = new RoundedFocusFrame(widget);
            m_frame->setWidget(widget);
            m_frame->setVisible(m_keyboard);
        });
    }

protected:
    bool eventFilter(QObject* watched, QEvent* event) override
    {
        auto* page = qobject_cast<QWidget*>(watched);
        if (page && event->type() == QEvent::Show &&
            page->property("focusFirstDrawerOnShow").toBool()) {
            QPointer<QWidget> guardedPage(page);
            QTimer::singleShot(0, page, [guardedPage]() {
                if (!guardedPage || !guardedPage->isVisible()) return;
                QWidget* first = nullptr;
                for (auto* child : guardedPage->findChildren<QWidget*>()) {
                    if (!child->isVisible() || !child->isEnabled() ||
                        !(child->focusPolicy() & Qt::TabFocus) || child->focusProxy()) continue;
                    if (qobject_cast<QAbstractScrollArea*>(child) ||
                        qobject_cast<QScrollBar*>(child)) continue;
                    const QPoint pos = child->mapTo(guardedPage, QPoint());
                    const QPoint best = first ? first->mapTo(guardedPage, QPoint()) : QPoint();
                    if (!first || pos.y() < best.y() ||
                        (pos.y() == best.y() && pos.x() < best.x())) first = child;
                }
                if (first) first->setFocus(Qt::TabFocusReason);
            });
        }
        auto* drawer = qobject_cast<ElaDrawerArea*>(watched);
        auto* toggle = qobject_cast<ElaToggleSwitch*>(watched);
        if (toggle && event->type() == QEvent::Polish) {
            toggle->setFocusPolicy(Qt::StrongFocus);
        }
        if (drawer && event->type() == QEvent::Polish) {
            drawer->setFocusPolicy(Qt::StrongFocus);
        }
        if (event->type() == QEvent::MouseButtonPress) {
            m_keyboard = false;
            if (m_frame) m_frame->hide();
        } else if (event->type() == QEvent::KeyPress) {
            auto* key = static_cast<QKeyEvent*>(event);
            if (key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter ||
                key->key() == Qt::Key_Space) {
                m_keyboard = true;
                if (QWidget* focused = QApplication::focusWidget()) {
                    if (!m_frame) m_frame = new RoundedFocusFrame(focused);
                    m_frame->setWidget(focused);
                    m_frame->show();
                }
            }
            if (toggle && toggle->hasFocus() && toggle->isEnabled() &&
                key->modifiers() == Qt::NoModifier &&
                (key->key() == Qt::Key_Space || key->key() == Qt::Key_Return ||
                 key->key() == Qt::Key_Enter)) {
                if (!key->isAutoRepeat()) toggle->setIsToggled(!toggle->getIsToggled());
                return true;
            }
            if (drawer && drawer->hasFocus() && drawer->isEnabled() &&
                key->modifiers() == Qt::NoModifier &&
                (key->key() == Qt::Key_Space || key->key() == Qt::Key_Return ||
                 key->key() == Qt::Key_Enter)) {
                if (!key->isAutoRepeat()) {
                    if (drawer->getIsExpand()) drawer->collapse();
                    else drawer->expand();
                }
                return true;
            }
            if ((key->key() == Qt::Key_Tab || key->key() == Qt::Key_Backtab) &&
                !(key->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier))) {
                m_keyboard = true;
                if (m_frame) m_frame->show();
                auto* source = qobject_cast<QWidget*>(watched);
                if (source) {
                    QWidget* start = QApplication::focusWidget();
                    if (!start || start->window() != source->window()) start = source;
                    const bool backward = key->key() == Qt::Key_Backtab ||
                        key->modifiers().testFlag(Qt::ShiftModifier);
                    QWidget* next = start;
                    do {
                        next = backward ? next->previousInFocusChain() : next->nextInFocusChain();
                        if (next->window() == source->window() && next->isVisible() &&
                            next->isEnabled() && (next->focusPolicy() & Qt::TabFocus) &&
                            !next->focusProxy()) {
                            next->setFocus(backward ? Qt::BacktabFocusReason : Qt::TabFocusReason);
                            return true;
                        }
                    } while (next != start);
                }
            }
            auto* button = qobject_cast<QAbstractButton*>(watched);
            if (button && !button->property("teachingTipTarget").toBool() &&
                button->hasFocus() && button->isEnabled() &&
                (key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter) &&
                key->modifiers() == Qt::NoModifier) {
                if (!key->isAutoRepeat()) button->click();
                return true;
            }
        }
        return QObject::eventFilter(watched, event);
    }

private:
    QPointer<QFocusFrame> m_frame;
    bool m_keyboard = false;
};

// 提供多种尺寸供 Qt 按 DPI 选择；项目未链接 Qt::Svg。
QIcon loadAppIcon()
{
    QIcon icon;
    const int sizes[] = {16, 32, 48, 64, 256, 1024};
    for (const int px : sizes) {
        icon.addFile(QStringLiteral(":/appicon/%1.png").arg(px), QSize(px, px));
    }
    return icon;
}

} // namespace

int main(int argc, char *argv[])
{
    QApplication a(argc, argv);
    QCommandLineParser parser;
    parser.addHelpOption();
    const QCommandLineOption logOption(QStringLiteral("log"), QStringLiteral("同步写入程序日志。"),
                                      QStringLiteral("path"));
    const QCommandLineOption debugOption(QStringLiteral("debug"),
                                        QStringLiteral("临时开启逗号分隔的调试日志，例如 D_IME,D_DEVICE。"),
                                        QStringLiteral("names"));
    parser.addOption(logOption);
    parser.addOption(debugOption);
    parser.process(a);
    AppConfig::load();
    if (parser.isSet(debugOption))
    {
        const QString error = AppConfig::applyDebugOverrides(parser.value(debugOption));
        if (!error.isEmpty())
        {
            LogBus::instance()->append(LogLevel::Warn, error);
        }
    }
    if (parser.isSet(logOption))
    {
        const QString error = LogBus::instance()->startFileSync(parser.value(logOption));
        if (!error.isEmpty())
        {
            LogBus::instance()->append(LogLevel::Error, QStringLiteral("无法同步写入日志（%1）").arg(error));
        }
    }

    // ElaAppBar 在构造时读取窗口图标，必须先设置。
    QApplication::setWindowIcon(loadAppIcon());

    eApp->init();
    ElaActionCommander::getInstance()->setIsMessageDisplayEnable(false);
    KeyboardNavigation keyboardNavigation(&a);

    // ElaWindow 构造时应用此模式；Win10 及以下需使用 Normal。
    eApp->setWindowDisplayMode(ElaApplicationType::Mica);

    // 在创建窗口前应用主题，避免首帧使用默认浅色。
    ThemeController::instance()->initialize();

    QTranslator translator;
    QTranslator qtBaseTranslator;
    QTranslator qtMergedTranslator;
    const QStringList uiLanguages = QLocale::system().uiLanguages();
    QString activeLocale;
    for (const QString &locale : uiLanguages) {
        activeLocale = QLocale(locale).name();
        const QString baseName = "rs4a_" + activeLocale;
        if (translator.load(":/i18n/" + baseName)) {
            a.installTranslator(&translator);
            break;
        }
    }
    if (activeLocale.isEmpty()) {
        activeLocale = QLocale().name();
    }

    // Qt 控件翻译在开发树中为 qtbase_*.qm，部署后可能合并为 qt_*.qm。
    const QString qtTranslationsPath = QLibraryInfo::path(QLibraryInfo::TranslationsPath);
    if (!qtBaseTranslator.load(QStringLiteral("qtbase_") + activeLocale, qtTranslationsPath)
        || qtBaseTranslator.isEmpty()) {
        (void)qtMergedTranslator.load(QStringLiteral("qt_") + activeLocale, qtTranslationsPath);
    }
    if (!qtBaseTranslator.isEmpty()) {
        a.installTranslator(&qtBaseTranslator);
    } else if (!qtMergedTranslator.isEmpty()) {
        a.installTranslator(&qtMergedTranslator);
    }

    int result = 0;
    {
        MainWindow w;
        w.show();

        // 窗口显示后重新应用主题：之前的 DWM/Mica 更新可能因窗口尚未创建而丢失。
        ThemeController::instance()->reapplyAfterShow();
        result = a.exec();
    }
    ScrcpyConnection::waitForTunnelCleanup();
    LogBus::instance()->stopFileSync();
    return result;
}
