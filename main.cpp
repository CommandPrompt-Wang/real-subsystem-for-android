#include "mainwindow.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QIcon>
#include <QLibraryInfo>
#include <QLocale>
#include <QSize>
#include <QTranslator>

#include "ElaApplication.h"
#include "appconfig.h"
#include "logbus.h"
#include "themecontroller.h"

namespace {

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
    LogBus::instance()->stopFileSync();
    return result;
}
