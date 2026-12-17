// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

// =============================================================================
//  图标行流解析测试
//
//  覆盖 AppIconStream 的四类行为：
//    1. 正常一轮：帧头/帧尾、图标条数、日志行不能把负载吃掉；
//    2. 分片：QProcess 的 readAll 边界与行边界无关，半行必须留住、凑齐才算一条；
//    3. 脏数据：坏 base64、缺包名、不是 PNG —— 只丢那一条，不能连累后面的；
//    4. 旧 jar：只有一行 "Unknown server option"，调用方要能据此立刻收工。
//
//  纯 Qt Core、不碰真机 —— 与 tests/scrcpy_parser 同一套思路：手搓字节流。
// =============================================================================
#include <QByteArray>
#include <QDebug>
#include <QStringConverter>
#include <QTextStream>

#include <cstdio>

#include "appiconstream.h"

namespace {

int g_failures = 0;
int g_checks = 0;

/// 同 tests/appconfig：不让 Qt 把输出转投 OutputDebugString，重定向到文件才看得见。
void messageHandler(QtMsgType type, const QMessageLogContext&, const QString& msg)
{
    const bool toErr = (type == QtWarningMsg || type == QtCriticalMsg || type == QtFatalMsg);
    QTextStream ts(toErr ? stderr : stdout);
    ts.setEncoding(QStringConverter::Utf8);
    ts << msg << Qt::endl;
}

void check(bool ok, const char* what, int line)
{
    ++g_checks;
    if (!ok)
    {
        ++g_failures;
        qWarning("  FAIL  第 %d 行: %s", line, what);
    }
}

#define CHECK(cond) check((cond), #cond, __LINE__)
#define CHECK_EQ(a, b) check((a) == (b), #a " == " #b, __LINE__)

/// 造一个"看起来像 PNG"的字节串：解析器只验 8 字节文件头，不真解码。
QByteArray makePng(const QByteArray& payload = QByteArrayLiteral("payload"))
{
    static const char signature[] = "\x89PNG\r\n\x1a\n";
    return QByteArray(signature, 8) + payload;
}

QByteArray iconLine(const char* package, const QByteArray& png)
{
    return QByteArray("APP_ICON ") + package + ' ' + png.toBase64() + '\n';
}

/// 一轮完整会话（不含 CRLF）。
QByteArray session(int iconCount)
{
    QByteArray out = "[server] INFO: Device: [Xiaomi] Redmi\n"
                     "[server] INFO: Exporting app icons...\n"
                     "APP_ICONS_BEGIN 192\n";
    for (int i = 0; i < iconCount; ++i)
    {
        out += iconLine(qPrintable(QStringLiteral("com.example.app%1").arg(i)),
                        makePng(QByteArray::number(i)));
    }
    out += "APP_ICONS_END " + QByteArray::number(iconCount) + "\n"
           "[server] INFO: Exported " + QByteArray::number(iconCount) + " app icons\n";
    return out;
}

// -----------------------------------------------------------------------------
//  1) 完整一轮
// -----------------------------------------------------------------------------
void testWholeSession()
{
    qInfo("[1] 完整一轮");

    AppIconStream stream;
    stream.feed(session(3));

    CHECK_EQ(stream.declaredSize(), 192);
    CHECK_EQ(stream.declaredCount(), 3);
    CHECK_EQ(stream.droppedCount(), 0);
    CHECK_EQ(stream.pendingBytes(), 0);

    const QList<AppIconStream::Icon> icons = stream.takeIcons();
    CHECK_EQ(icons.size(), 3);
    if (icons.size() == 3)
    {
        CHECK(icons.at(0).package == QStringLiteral("com.example.app0"));
        CHECK(icons.at(2).package == QStringLiteral("com.example.app2"));
        CHECK(icons.at(0).png == makePng(QByteArrayLiteral("0")));
    }

    // takeIcons() 取走之后队列必须清空，不能重复吐。
    CHECK(stream.takeIcons().isEmpty());
}

// -----------------------------------------------------------------------------
//  2) 分片：故意在 base64 中间切开
// -----------------------------------------------------------------------------
void testSplitChunks()
{
    qInfo("[2] 分片到达");

    const QByteArray data = session(2);
    AppIconStream stream;

    // 先喂 1/3：大概率停在某一行的中间。
    const int first = data.size() / 3;
    stream.feed(data.left(first));
    CHECK(stream.takeIcons().isEmpty()); // 一条都还没凑齐
    CHECK(stream.pendingBytes() > 0);
    CHECK_EQ(stream.declaredCount(), -1); // 帧尾还没到

    // 再喂到 2/3，最后补齐。
    stream.feed(data.mid(first, first));
    stream.feed(data.mid(first * 2));

    CHECK_EQ(stream.declaredCount(), 2);
    CHECK_EQ(stream.pendingBytes(), 0);
    const QList<AppIconStream::Icon> icons = stream.takeIcons();
    CHECK_EQ(icons.size(), 2);
    if (icons.size() == 2)
    {
        CHECK(icons.at(0).png == makePng(QByteArrayLiteral("0")));
        CHECK(icons.at(1).png == makePng(QByteArrayLiteral("1")));
    }

    // 逐字节喂一遍：最坏情况的切分。
    AppIconStream byteStream;
    for (const char ch : data)
    {
        byteStream.feed(QByteArray(1, ch));
    }
    CHECK_EQ(byteStream.takeIcons().size(), 2);
}

// -----------------------------------------------------------------------------
//  3) CRLF 与夹杂日志
// -----------------------------------------------------------------------------
void testCrlfAndLogNoise()
{
    qInfo("[3] CRLF + 夹杂日志");

    QByteArray data = session(1);
    data.replace("\n", "\r\n");

    AppIconStream stream;
    stream.feed(data);
    const QList<AppIconStream::Icon> icons = stream.takeIcons();
    CHECK_EQ(icons.size(), 1);
    if (icons.size() == 1)
    {
        CHECK(icons.at(0).package == QStringLiteral("com.example.app0"));
        // 行尾的 \r 若被带进 base64，解出来就不是原 PNG 了。
        CHECK(icons.at(0).png == makePng(QByteArrayLiteral("0")));
    }
    CHECK_EQ(stream.droppedCount(), 0);
}

// -----------------------------------------------------------------------------
//  4) 脏数据：只丢坏的那一条
// -----------------------------------------------------------------------------
void testMalformedLines()
{
    qInfo("[4] 脏数据");

    AppIconStream stream;
    // 缺包名
    stream.feed(QByteArray("APP_ICON \n"));
    // 缺负载
    stream.feed(QByteArray("APP_ICON com.a\n"));
    // base64 是垃圾 / 解出来不是 PNG
    stream.feed(QByteArray("APP_ICON com.b !!!!\n"));
    stream.feed(QByteArray("APP_ICON com.c ") + QByteArray("aGVsbG8=") + '\n'); // "hello"
    // 空 base64
    stream.feed(QByteArray("APP_ICON com.d \n"));

    CHECK_EQ(stream.droppedCount(), 5);
    CHECK(stream.takeIcons().isEmpty());

    // 坏的后面跟着好的，必须照常解析。
    stream.feed(iconLine("com.good", makePng()));
    const QList<AppIconStream::Icon> icons = stream.takeIcons();
    CHECK_EQ(icons.size(), 1);
    if (icons.size() == 1)
    {
        CHECK(icons.at(0).package == QStringLiteral("com.good"));
    }
    CHECK_EQ(stream.droppedCount(), 5);
}

// -----------------------------------------------------------------------------
//  5) 旧 jar：Unknown server option
// -----------------------------------------------------------------------------
void testUnknownOption()
{
    qInfo("[5] 旧 jar 不支持");

    AppIconStream stream;
    stream.feed(QByteArray("[server] WARN: Unknown server option: app_icons\n"));
    CHECK(stream.sawUnknownOption());
    CHECK_EQ(stream.declaredCount(), -1); // 永远等不到帧尾 —— 调用方要据此收工
    CHECK(stream.takeIcons().isEmpty());
}

// -----------------------------------------------------------------------------
//  6) 服务端错误行
// -----------------------------------------------------------------------------
void testServerError()
{
    qInfo("[6] 服务端错误行");

    AppIconStream stream;
    stream.feed(QByteArray("[server] ERROR: Cannot list apps\n"));
    CHECK(stream.sawError());
    CHECK(stream.lastErrorLine().contains(QStringLiteral("Cannot list apps")));

    // 普通 INFO 不算错误。
    AppIconStream info;
    info.feed(QByteArray("[server] INFO: Exporting app icons...\n"));
    CHECK(!info.sawError());
    CHECK(info.lastErrorLine().isEmpty());
}

// -----------------------------------------------------------------------------
//  7) 同名包：解析器只负责按到达顺序吐出，覆盖策略留给上层
// -----------------------------------------------------------------------------
void testDuplicatePackage()
{
    qInfo("[7] 同名包");

    AppIconStream stream;
    stream.feed(iconLine("com.dup", makePng(QByteArrayLiteral("old"))));
    stream.feed(iconLine("com.dup", makePng(QByteArrayLiteral("new"))));

    const QList<AppIconStream::Icon> icons = stream.takeIcons();
    CHECK_EQ(icons.size(), 2);
    if (icons.size() == 2)
    {
        CHECK(icons.at(0).png == makePng(QByteArrayLiteral("old")));
        CHECK(icons.at(1).png == makePng(QByteArrayLiteral("new")));
    }
}

} // namespace

int main()
{
    qInstallMessageHandler(messageHandler);

    qInfo("图标行流解析测试");
    testWholeSession();
    testSplitChunks();
    testCrlfAndLogNoise();
    testMalformedLines();
    testUnknownOption();
    testServerError();
    testDuplicatePackage();

    qInfo().noquote() << QStringLiteral("%1 项断言，%2 项失败")
                             .arg(g_checks)
                             .arg(g_failures);
    qInfo().noquote() << (g_failures == 0 ? QStringLiteral("RESULT=OK")
                                          : QStringLiteral("RESULT=FAIL"));
    return g_failures == 0 ? 0 : 1;
}
