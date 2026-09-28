#include "mainwindow.h"

#include <QApplication>
#include <QLocale>
#include <QTranslator>

#include "ElaApplication.h"

int main(int argc, char *argv[])
{
    QApplication a(argc, argv);

    // 初始化 ElaWidgetTools：主题、字体与 ElaApplication 单例。
    // 只要用到任何 Ela 控件（ElaPushButton / ElaWindow / ...）就必须先调用，
    // 否则控件取不到正确的主题色与字号。
    eApp->init();

    QTranslator translator;
    const QStringList uiLanguages = QLocale::system().uiLanguages();
    for (const QString &locale : uiLanguages) {
        const QString baseName = "RealSubsystem4Android_" + QLocale(locale).name();
        if (translator.load(":/i18n/" + baseName)) {
            a.installTranslator(&translator);
            break;
        }
    }
    MainWindow w;
    w.show();
    return a.exec();
}
