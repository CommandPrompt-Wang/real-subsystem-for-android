// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "uhidtouchscreen.h"
#include "displayrotation.h"
#include "scrcpyprotocol.h"

#include <QCoreApplication>
#include <QDebug>

#define CHECK(x) do { if (!(x)) { qCritical() << __LINE__ << #x; return 1; } } while (false)

namespace {

quint16 readU16Le(const QByteArray& data, int offset)
{
    return quint16(quint8(data[offset])) | (quint16(quint8(data[offset + 1])) << 8);
}

int scaled(int value, int extent)
{
    return int((qint64(value) * 32767 + (extent - 1) / 2) / (extent - 1));
}

int scaledSpan(int value, int span)
{
    return span <= 0 ? 0 : int((qint64(value) * 32767 + span / 2) / span);
}

} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);

    // UHID 创建消息：id、VID/PID、名称、描述符长度与内容按 scrcpy 线格式排列。
    {
        const QByteArray descriptor = ScrcpyProtocol::hidTouchscreenReportDescriptor();
        CHECK(!descriptor.isEmpty());
        const QByteArray message = ScrcpyProtocol::uhidCreateTouchscreenMessage();
        CHECK(quint8(message[0]) == ScrcpyProtocol::kControlMsgTypeUhidCreate);
        CHECK((quint16(quint8(message[1])) << 8 | quint8(message[2]))
              == ScrcpyProtocol::kHidTouchscreenId);
        const int nameLength = quint8(message[7]);
        CHECK(nameLength > 0 && nameLength < 127);
        const int descLength = (quint8(message[8 + nameLength]) << 8)
            | quint8(message[9 + nameLength]);
        CHECK(descLength == descriptor.size());
        CHECK(message.mid(8, nameLength) == QByteArrayLiteral("RSA Virtual Touchscreen"));
        CHECK(message.mid(10 + nameLength) == descriptor);
        // 描述符包含 Digitizers/Touch Screen、10 个 Contact Identifier 与 Contact Count。
        CHECK(descriptor.contains(QByteArray::fromHex("050d0904a101")));
        int contactIds = 0;
        for (int i = 0; i + 1 < descriptor.size(); ++i)
        {
            if (quint8(descriptor[i]) == 0x09 && quint8(descriptor[i + 1]) == 0x51)
            {
                ++contactIds;
            }
        }
        CHECK(contactIds == UhidTouchscreen::kMaxContacts);
    }

    // 输入/销毁消息格式。
    {
        const QByteArray report(UhidTouchscreen::kReportSize, '\x11');
        const QByteArray input = ScrcpyProtocol::uhidTouchscreenInputMessage(report);
        CHECK(quint8(input[0]) == ScrcpyProtocol::kControlMsgTypeUhidInput);
        CHECK((quint16(quint8(input[1])) << 8 | quint8(input[2]))
              == ScrcpyProtocol::kHidTouchscreenId);
        CHECK(((quint8(input[3]) << 8) | quint8(input[4])) == report.size());
        CHECK(input.mid(5) == report);
        const QByteArray destroy = ScrcpyProtocol::uhidDestroyTouchscreenMessage();
        CHECK(destroy.size() == 3);
        CHECK(quint8(destroy[0]) == ScrcpyProtocol::kControlMsgTypeUhidDestroy);
        CHECK((quint16(quint8(destroy[1])) << 8 | quint8(destroy[2]))
              == ScrcpyProtocol::kHidTouchscreenId);
    }

    // 触点编码：固定 10 槽、Count=10、16 位小端坐标、未按下 tip=0；Contact Identifier 始终等于槽位。
    {
        UhidTouchscreen touch;
        CHECK(!touch.hasActiveContacts());
        const QSize frame(400, 200);
        const QByteArray first = touch.update(0, 1000, QPoint(100, 50), frame);
        CHECK(first.size() == UhidTouchscreen::kReportSize);
        CHECK(quint8(first[0]) == UhidTouchscreen::kMaxContacts);
        CHECK(quint8(first[1]) == 1 && quint8(first[2]) == 0);
        CHECK(readU16Le(first, 3) == scaled(100, frame.width()));
        CHECK(readU16Le(first, 5) == scaled(50, frame.height()));
        CHECK(quint8(first[1 + 6]) == 0); // 第二槽未按下
        CHECK(touch.hasActiveContacts());

        const QByteArray second = touch.update(0, 2000, QPoint(300, 150), frame);
        CHECK(quint8(second[1 + 6]) == 1 && quint8(second[2 + 6]) == 1);
        CHECK(readU16Le(second, 3 + 6) == scaled(300, frame.width()));
        CHECK(readU16Le(second, 5 + 6) == scaled(150, frame.height()));
        CHECK(quint8(second[1]) == 1 && quint8(second[2]) == 0); // 第一触点保持

        const QByteArray moved = touch.update(2, 1000, QPoint(0, 199), frame);
        CHECK(readU16Le(moved, 3) == 0);
        CHECK(readU16Le(moved, 5) == 32767);
        CHECK(quint8(moved[1]) == 1 && quint8(moved[1 + 6]) == 1);

        const QByteArray released = touch.update(1, 1000, QPoint(), frame);
        CHECK(quint8(released[1]) == 0 && quint8(released[1 + 6]) == 1);
        // 抬起报告必须继续携带该槽位的 Contact Identifier，否则内核无法释放对应触点。
        CHECK(quint8(released[2]) == 0 && quint8(released[2 + 6]) == 1);
        CHECK(touch.update(1, 1000, QPoint(), frame).isEmpty());
        const QByteArray all = touch.releaseAll();
        CHECK(all.size() == UhidTouchscreen::kReportSize);
        CHECK(quint8(all[1 + 6]) == 0);
        CHECK(!touch.hasActiveContacts());
        CHECK(touch.releaseAll().isEmpty());
        const QByteArray empty = touch.update(2, 9999, QPoint(10, 10), frame);
        CHECK(empty.isEmpty());
        // 槽位复用时仍使用同一个固定 Contact Identifier；内核会为新一次按下分配新的 tracking ID。
        const QByteArray again = touch.update(0, 1000, QPoint(100, 50), frame);
        CHECK(quint8(again[1]) == 1 && quint8(again[2]) == 0);
    }

    // 显示旋转：报告里写设备自然方向的原始坐标，由 Android 按 viewport 旋转映射回逻辑画面。
    // 输入逻辑点 (100,50)（画面 400x200）；旋转 1/3 时原始 X/Y 轴互换，2 时两轴反向。
    {
        const QSize frame(400, 200);
        const int spanX = frame.width() - 1;
        const int spanY = frame.height() - 1;
        const QPoint point(100, 50);
        struct RotationCase { int rotation; quint16 rawX; quint16 rawY; };
        const QList<RotationCase> cases{
            {0, quint16(scaledSpan(point.x(), spanX)), quint16(scaledSpan(point.y(), spanY))},
            {1, quint16(scaledSpan(spanY - point.y(), spanY)),
                quint16(scaledSpan(point.x(), spanX))},
            {2, quint16(scaledSpan(spanX - point.x(), spanX)),
                quint16(scaledSpan(spanY - point.y(), spanY))},
            {3, quint16(scaledSpan(point.y(), spanY)),
                quint16(scaledSpan(spanX - point.x(), spanX))},
        };
        for (const RotationCase& item : cases)
        {
            UhidTouchscreen touch;
            touch.setDisplayRotation(item.rotation);
            CHECK(touch.displayRotation() == item.rotation);
            const QByteArray report = touch.update(0, 1, point, frame);
            CHECK(report.size() == UhidTouchscreen::kReportSize);
            CHECK(quint8(report[1]) == 1 && quint8(report[2]) == 0);
            CHECK(readU16Le(report, 3) == item.rawX);
            CHECK(readU16Le(report, 5) == item.rawY);
        }
        UhidTouchscreen normalized;
        normalized.setDisplayRotation(5);
        CHECK(normalized.displayRotation() == 1);
        normalized.setDisplayRotation(-1);
        CHECK(normalized.displayRotation() == 3);
    }

    // 解析默认显示旋转：其他显示可能排在前面且旋转为 0，不能误取第一条匹配。
    {
        const QString dump = QStringLiteral(
            "WINDOW MANAGER DISPLAY CONTENTS (dumpsys window displays)\n"
            "  Display: mDisplayId=22\n"
            "  overrideConfig={1.0 winConfig={ mBounds=Rect(0, 0 - 3200, 2000) "
            "mDisplayRotation=ROTATION_0 mRotation=ROTATION_0}}\n"
            "  DisplayRotation\n"
            "    mRotation=0 mDeferredRotationPauseCount=0\n"
            "  Display: mDisplayId=0 (organized)\n"
            "  overrideConfig={1.0 winConfig={ mBounds=Rect(0, 0 - 3200, 2000) "
            "mDisplayRotation=ROTATION_270 mRotation=ROTATION_270}}\n"
            "  DisplayRotation\n"
            "    mRotation=3 mDeferredRotationPauseCount=0\n"
            "    WindowOrientationListener\n"
            "      mCurrentRotation=ROTATION_270\n");
        CHECK(parseDisplayRotation(dump) == 3);
        CHECK(parseDisplayRotation(QStringLiteral("  Display: mDisplayId=0\n"
                                                  "  DisplayRotation\n"
                                                  "    mRotation=1\n")) == 1);
        CHECK(parseDisplayRotation(QStringLiteral("  Display: mDisplayId=0\n"
                                                  "  mDisplayRotation=ROTATION_180\n")) == 2);
        CHECK(parseDisplayRotation(QStringLiteral("  Display: mDisplayId=22\n"
                                                  "    mRotation=0\n")) == -1);
        // WSA 的 dumpsys 会把 display 0 的标题接在其他字段后面，不能要求行首匹配。
        CHECK(parseDisplayRotation(QStringLiteral(
                  "  Display: mDisplayId=266\n"
                  "    mRotation=0\n"
                  "  mInputMethodWindow=null  Display: mDisplayId=0 (organized)\n"
                  "    overrideConfig={1.0 winConfig={ mDisplayRotation=ROTATION_270 }}\n")) == 3);
        CHECK(parseDisplayRotation(QString()) == -1);
    }

    // 最多 10 个并发触点；释放后槽位可复用。
    {
        UhidTouchscreen touch;
        const QSize frame(100, 100);
        for (int i = 0; i < UhidTouchscreen::kMaxContacts; ++i)
        {
            CHECK(!touch.update(0, quint64(100 + i), QPoint(i, i), frame).isEmpty());
        }
        CHECK(touch.update(0, 999, QPoint(1, 1), frame).isEmpty());
        CHECK(!touch.update(1, 105, QPoint(), frame).isEmpty());
        const QByteArray reused = touch.update(0, 999, QPoint(10, 10), frame);
        CHECK(!reused.isEmpty());
        CHECK(quint8(reused[1 + 5 * 6]) == 1);
        CHECK(quint8(reused[2 + 5 * 6]) == 5);
    }

    return 0;
}
