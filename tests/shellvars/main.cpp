// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include <QCoreApplication>
#include <QFile>
#include <QTextStream>

#include "pcpathvars.h"

namespace {

int g_failures = 0;

void check(bool ok, const char* what, int line)
{
    if (!ok)
    {
        ++g_failures;
        QTextStream(stderr) << "FAIL line " << line << ": " << what << '\n';
    }
}

#define CHECK(cond) check((cond), #cond, __LINE__)

} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);

    using PcpathVars::Mapping;
    using PcpathVars::render;

    {
        const auto result = render(QStringLiteral("/storage/01D38CCE-19E8-4D24-9BA1-E357A52A7D8F"),
                                   {{QStringLiteral("F:/"), QStringLiteral("f")},
                                    {QStringLiteral("C:/"), QStringLiteral("c")},
                                    {QStringLiteral("D:/"), QStringLiteral("d")},
                                    {QStringLiteral("E:/"), QStringLiteral("e")}});
        CHECK(result.ok);
        CHECK(result.content
              == QStringLiteral("RS4A_PCPATH_VOLUME=/storage/01D38CCE-19E8-4D24-9BA1-E357A52A7D8F\n"
                                "RS4A_PCPATH_MAP='c:\tc\n"
                                "d:\td\n"
                                "e:\te\n"
                                "f:\tf'\n"));
    }

    {
        const auto result = render(QStringLiteral("/storage/u/"),
                                   {{QStringLiteral("C:\\"), QStringLiteral("root")},
                                    {QStringLiteral("D:/Work"), QStringLiteral("work")}});
        CHECK(result.ok);
        CHECK(result.content
              == QStringLiteral("RS4A_PCPATH_VOLUME=/storage/u\n"
                                "RS4A_PCPATH_MAP='d:/work\twork\n"
                                "c:\troot'\n"));
    }

    {
        const auto result = render(QStringLiteral("/storage/u"),
                                   {{QStringLiteral("C:\\Users\\Me\\..\\Shared\\"),
                                     QStringLiteral("share")},
                                    {QStringLiteral("c:/"), QStringLiteral("c")}});
        CHECK(result.ok);
        CHECK(result.content.contains(QStringLiteral("c:/users/shared\tshare")));
        CHECK(result.content.contains(QStringLiteral("c:\tc")));
        CHECK(result.content.indexOf(QStringLiteral("c:/users/shared")) < result.content.indexOf(QStringLiteral("c:\tc")));
    }

    {
        const auto result = render(QStringLiteral("/storage/u"),
                                   {{QStringLiteral("C:/"), QStringLiteral("one")},
                                    {QStringLiteral("c:\\"), QStringLiteral("two")}});
        CHECK(!result.ok);
        CHECK(!result.error.isEmpty());
    }

    {
        const auto result = render(QStringLiteral("/storage/u"),
                                   {{QStringLiteral("C:/"), QStringLiteral("c")},
                                    {QStringLiteral("c:\\"), QStringLiteral("c")}});
        CHECK(result.ok);
        CHECK(result.content.count(QStringLiteral("c:")) == 1);
    }

    {
        CHECK(!render(QStringLiteral("/storage/u"),
                      {{QStringLiteral("C:/../x"), QStringLiteral("x")}}).ok);
        CHECK(!render(QStringLiteral("/storage/u"),
                      {{QStringLiteral("C:/a/../../x"), QStringLiteral("x")}}).ok);
        CHECK(!render(QStringLiteral("/storage/u"),
                      {{QStringLiteral("relative/path"), QStringLiteral("x")}}).ok);
        CHECK(!render(QStringLiteral("/storage/u"),
                      {{QStringLiteral("C:/"), QStringLiteral("../x")}}).ok);
        CHECK(!render(QStringLiteral("/storage/u"),
                      {{QStringLiteral("C:/"), QStringLiteral("a/b")}}).ok);
        CHECK(!render(QStringLiteral("storage/u"),
                      {{QStringLiteral("C:/"), QStringLiteral("c")}}).ok);
        CHECK(!render(QStringLiteral("/storage/u"), {}).ok);
    }

    {
        const auto result = render(QStringLiteral("/storage/u"),
                                   {{QStringLiteral("C:/O'Brien"), QStringLiteral("o'brien")}});
        CHECK(result.ok);
        CHECK(result.content.contains(QStringLiteral("'c:/o'\\''brien\to'\\''brien'")));
    }

    {
        QFile resource(QStringLiteral(":/shell/env_win.rc"));
        CHECK(resource.open(QIODevice::ReadOnly));
        const QByteArray content = resource.readAll();
        CHECK(content.contains("# ======== Banner ========"));
        CHECK(content.contains("Now you are in Android shell (%s)"));
        CHECK(content.contains("Use 'pcpath' to convert paths from pc to Android mounted directories."));
        CHECK(content.contains("RS4A_NOBANNER"));
        CHECK(content.contains("RS4A_SELFNAME"));
        CHECK(content.contains("pcpath()"));
        CHECK(content.contains("rs4a-copy()"));
        CHECK(content.contains("--copy"));
        CHECK(!content.contains('\r'));
        CHECK(!content.startsWith("\xEF\xBB\xBF"));
    }

    if (g_failures != 0)
    {
        QTextStream(stderr) << "FAILED " << g_failures << '\n';
        return 1;
    }
    QTextStream(stdout) << "RESULT=OK\n";
    return 0;
}
