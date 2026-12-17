// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "localization.h"

#include <QCoreApplication>
#include <QLibraryInfo>
#include <QLocale>
#include <QTranslator>

namespace {

bool g_restartRequested = false;
QTranslator* g_appTranslator = nullptr;
QTranslator* g_qtBaseTranslator = nullptr;
QTranslator* g_qtMergedTranslator = nullptr;

void removeInstalledTranslators(QCoreApplication& app)
{
    if (g_appTranslator)
    {
        app.removeTranslator(g_appTranslator);
        delete g_appTranslator;
        g_appTranslator = nullptr;
    }
    if (g_qtBaseTranslator)
    {
        app.removeTranslator(g_qtBaseTranslator);
        delete g_qtBaseTranslator;
        g_qtBaseTranslator = nullptr;
    }
    if (g_qtMergedTranslator)
    {
        app.removeTranslator(g_qtMergedTranslator);
        delete g_qtMergedTranslator;
        g_qtMergedTranslator = nullptr;
    }
}

} // namespace

namespace Localization {

AppConfig::Language effectiveLanguage()
{
    if (AppConfig::language != AppConfig::Language::System)
    {
        return AppConfig::language;
    }

    const QStringList uiLanguages = QLocale::system().uiLanguages();
    for (const QString& tag : uiLanguages)
    {
        const QLocale locale(tag);
        if (locale.language() == QLocale::English)
        {
            return AppConfig::Language::English;
        }
        if (locale.language() == QLocale::Chinese)
        {
            return AppConfig::Language::Chinese;
        }
    }
    // 目前只提供简体中文和英文；其它系统语言回退到源语言中文。
    return QLocale().language() == QLocale::English ? AppConfig::Language::English
                                                     : AppConfig::Language::Chinese;
}

QString localeName(AppConfig::Language language)
{
    return language == AppConfig::Language::English ? QStringLiteral("en")
                                                     : QStringLiteral("zh_CN");
}

QString nativeLanguageName(AppConfig::Language language)
{
    return language == AppConfig::Language::English ? QStringLiteral("English")
                                                     : QStringLiteral("简体中文");
}

void installTranslators(QCoreApplication& app)
{
    removeInstalledTranslators(app);

    const AppConfig::Language language = effectiveLanguage();
    const QString locale = localeName(language);

    // 中文是源语言，默认不装应用翻译器；英文由 rs4a_en.qm 提供。
    if (language == AppConfig::Language::English)
    {
        auto* translator = new QTranslator(&app);
        if (translator->load(QStringLiteral(":/i18n/rs4a_en")) && !translator->isEmpty())
        {
            g_appTranslator = translator;
            app.installTranslator(g_appTranslator);
        }
        else
        {
            delete translator;
        }
    }

    // Qt 控件翻译在开发树中为 qtbase_*.qm，部署后可能合并为 qt_*.qm。
    const QString qtTranslationsPath = QLibraryInfo::path(QLibraryInfo::TranslationsPath);
    auto* qtBase = new QTranslator(&app);
    if (qtBase->load(QStringLiteral("qtbase_") + locale, qtTranslationsPath) && !qtBase->isEmpty())
    {
        g_qtBaseTranslator = qtBase;
        app.installTranslator(g_qtBaseTranslator);
        return;
    }
    delete qtBase;

    auto* qtMerged = new QTranslator(&app);
    if (qtMerged->load(QStringLiteral("qt_") + locale, qtTranslationsPath) && !qtMerged->isEmpty())
    {
        g_qtMergedTranslator = qtMerged;
        app.installTranslator(g_qtMergedTranslator);
        return;
    }
    delete qtMerged;
}

bool restartRequested()
{
    return g_restartRequested;
}

void requestRestart()
{
    g_restartRequested = true;
}

} // namespace Localization
