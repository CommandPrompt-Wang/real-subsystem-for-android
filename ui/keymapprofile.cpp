// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "keymapprofile.h"

#include <QCoreApplication>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonDocument>
#include <QJsonValue>
#include <QKeySequence>
#include <QSaveFile>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QUuid>
#include <QVariant>
#include <QDebug>

namespace {

double normalizedCoord(const QJsonValue& value, double fallback)
{
    if (!value.isDouble())
    {
        return fallback;
    }
    return qBound(0.0, value.toDouble(), 1.0);
}

void removeKnown(QJsonObject& obj, const char* key)
{
    obj.remove(QLatin1String(key));
}

} // namespace

namespace KeymapKeys {
namespace {

const QHash<QString, QString>& keyAliases()
{
    static const QHash<QString, QString> aliases{
        {QStringLiteral("lbutton"), QStringLiteral("LButton")},
        {QStringLiteral("leftbutton"), QStringLiteral("LButton")},
        {QStringLiteral("mouseleft"), QStringLiteral("LButton")},
        {QStringLiteral("leftmouse"), QStringLiteral("LButton")},
        {QStringLiteral("mouse1"), QStringLiteral("LButton")},
        {QStringLiteral("rbutton"), QStringLiteral("RButton")},
        {QStringLiteral("rightbutton"), QStringLiteral("RButton")},
        {QStringLiteral("mouseright"), QStringLiteral("RButton")},
        {QStringLiteral("rightmouse"), QStringLiteral("RButton")},
        {QStringLiteral("mouse2"), QStringLiteral("RButton")},
        {QStringLiteral("mbutton"), QStringLiteral("MButton")},
        {QStringLiteral("middlebutton"), QStringLiteral("MButton")},
        {QStringLiteral("mousemiddle"), QStringLiteral("MButton")},
        {QStringLiteral("mouse3"), QStringLiteral("MButton")},
        {QStringLiteral("xbutton1"), QStringLiteral("XButton1")},
        {QStringLiteral("mouseback"), QStringLiteral("XButton1")},
        {QStringLiteral("backmouse"), QStringLiteral("XButton1")},
        {QStringLiteral("sideback"), QStringLiteral("XButton1")},
        {QStringLiteral("mouse4"), QStringLiteral("XButton1")},
        {QStringLiteral("xbutton2"), QStringLiteral("XButton2")},
        {QStringLiteral("mouseforward"), QStringLiteral("XButton2")},
        {QStringLiteral("forwardmouse"), QStringLiteral("XButton2")},
        {QStringLiteral("sideforward"), QStringLiteral("XButton2")},
        {QStringLiteral("mouse5"), QStringLiteral("XButton2")},
        {QStringLiteral("wheelup"), QStringLiteral("WheelUp")},
        {QStringLiteral("mwheelup"), QStringLiteral("WheelUp")},
        {QStringLiteral("scrollup"), QStringLiteral("WheelUp")},
        {QStringLiteral("wheeldown"), QStringLiteral("WheelDown")},
        {QStringLiteral("mwheeldown"), QStringLiteral("WheelDown")},
        {QStringLiteral("scrolldown"), QStringLiteral("WheelDown")},
        {QStringLiteral("wheelleft"), QStringLiteral("WheelLeft")},
        {QStringLiteral("mwheelleft"), QStringLiteral("WheelLeft")},
        {QStringLiteral("scrollleft"), QStringLiteral("WheelLeft")},
        {QStringLiteral("wheelright"), QStringLiteral("WheelRight")},
        {QStringLiteral("mwheelright"), QStringLiteral("WheelRight")},
        {QStringLiteral("scrollright"), QStringLiteral("WheelRight")},
        {QStringLiteral("backspace"), QStringLiteral("Backspace")},
        {QStringLiteral("tab"), QStringLiteral("Tab")},
        {QStringLiteral("enter"), QStringLiteral("Enter")},
        {QStringLiteral("return"), QStringLiteral("Enter")},
        {QStringLiteral("shift"), QStringLiteral("Shift")},
        {QStringLiteral("ctrl"), QStringLiteral("Ctrl")},
        {QStringLiteral("control"), QStringLiteral("Ctrl")},
        {QStringLiteral("alt"), QStringLiteral("Alt")},
        {QStringLiteral("meta"), QStringLiteral("Win")},
        {QStringLiteral("win"), QStringLiteral("Win")},
        {QStringLiteral("windows"), QStringLiteral("Win")},
        {QStringLiteral("super"), QStringLiteral("Win")},
        {QStringLiteral("cmd"), QStringLiteral("Win")},
        {QStringLiteral("lwin"), QStringLiteral("Win")},
        {QStringLiteral("rwin"), QStringLiteral("Win")},
        {QStringLiteral("lshift"), QStringLiteral("LShift")},
        {QStringLiteral("rshift"), QStringLiteral("RShift")},
        {QStringLiteral("lctrl"), QStringLiteral("LCtrl")},
        {QStringLiteral("leftctrl"), QStringLiteral("LCtrl")},
        {QStringLiteral("rctrl"), QStringLiteral("RCtrl")},
        {QStringLiteral("rightctrl"), QStringLiteral("RCtrl")},
        {QStringLiteral("lalt"), QStringLiteral("LAlt")},
        {QStringLiteral("ralt"), QStringLiteral("RAlt")},
        {QStringLiteral("pause"), QStringLiteral("Pause")},
        {QStringLiteral("capslock"), QStringLiteral("CapsLock")},
        {QStringLiteral("escape"), QStringLiteral("Escape")},
        {QStringLiteral("esc"), QStringLiteral("Escape")},
        {QStringLiteral("space"), QStringLiteral("Space")},
        {QStringLiteral("spacebar"), QStringLiteral("Space")},
        {QStringLiteral("pageup"), QStringLiteral("PageUp")},
        {QStringLiteral("pgup"), QStringLiteral("PageUp")},
        {QStringLiteral("pagedown"), QStringLiteral("PageDown")},
        {QStringLiteral("pgdn"), QStringLiteral("PageDown")},
        {QStringLiteral("end"), QStringLiteral("End")},
        {QStringLiteral("home"), QStringLiteral("Home")},
        {QStringLiteral("left"), QStringLiteral("Left")},
        {QStringLiteral("up"), QStringLiteral("Up")},
        {QStringLiteral("right"), QStringLiteral("Right")},
        {QStringLiteral("down"), QStringLiteral("Down")},
        {QStringLiteral("insert"), QStringLiteral("Insert")},
        {QStringLiteral("ins"), QStringLiteral("Insert")},
        {QStringLiteral("delete"), QStringLiteral("Delete")},
        {QStringLiteral("del"), QStringLiteral("Delete")},
        {QStringLiteral("numlock"), QStringLiteral("NumLock")},
        {QStringLiteral("scrolllock"), QStringLiteral("ScrollLock")},
        {QStringLiteral("printscreen"), QStringLiteral("PrintScreen")},
        {QStringLiteral("menu"), QStringLiteral("Menu")},
        {QStringLiteral("apps"), QStringLiteral("Menu")},
        {QStringLiteral("semicolon"), QStringLiteral("Semicolon")},
        {QStringLiteral(";"), QStringLiteral("Semicolon")},
        {QStringLiteral("equals"), QStringLiteral("Equals")},
        {QStringLiteral("equal"), QStringLiteral("Equals")},
        {QStringLiteral("="), QStringLiteral("Equals")},
        {QStringLiteral("!"), QStringLiteral("1")},
        {QStringLiteral("exclam"), QStringLiteral("1")},
        {QStringLiteral("@"), QStringLiteral("2")},
        {QStringLiteral("at"), QStringLiteral("2")},
        {QStringLiteral("#"), QStringLiteral("3")},
        {QStringLiteral("numbersign"), QStringLiteral("3")},
        {QStringLiteral("$"), QStringLiteral("4")},
        {QStringLiteral("dollar"), QStringLiteral("4")},
        {QStringLiteral("%"), QStringLiteral("5")},
        {QStringLiteral("percent"), QStringLiteral("5")},
        {QStringLiteral("^"), QStringLiteral("6")},
        {QStringLiteral("asciicircum"), QStringLiteral("6")},
        {QStringLiteral("&"), QStringLiteral("7")},
        {QStringLiteral("ampersand"), QStringLiteral("7")},
        {QStringLiteral("*"), QStringLiteral("8")},
        {QStringLiteral("asterisk"), QStringLiteral("8")},
        {QStringLiteral("("), QStringLiteral("9")},
        {QStringLiteral("parenleft"), QStringLiteral("9")},
        {QStringLiteral(")"), QStringLiteral("0")},
        {QStringLiteral("parenright"), QStringLiteral("0")},
        {QStringLiteral("_"), QStringLiteral("Minus")},
        {QStringLiteral("underscore"), QStringLiteral("Minus")},
        {QStringLiteral("plus"), QStringLiteral("Equals")},
        {QStringLiteral("+"), QStringLiteral("Equals")},
        {QStringLiteral("{"), QStringLiteral("LBracket")},
        {QStringLiteral("braceleft"), QStringLiteral("LBracket")},
        {QStringLiteral("}"), QStringLiteral("RBracket")},
        {QStringLiteral("braceright"), QStringLiteral("RBracket")},
        {QStringLiteral("|"), QStringLiteral("Backslash")},
        {QStringLiteral("bar"), QStringLiteral("Backslash")},
        {QStringLiteral(":"), QStringLiteral("Semicolon")},
        {QStringLiteral("colon"), QStringLiteral("Semicolon")},
        {QStringLiteral("\""), QStringLiteral("Quote")},
        {QStringLiteral("quotedbl"), QStringLiteral("Quote")},
        {QStringLiteral("~"), QStringLiteral("Grave")},
        {QStringLiteral("asciitilde"), QStringLiteral("Grave")},
        {QStringLiteral("<"), QStringLiteral("Comma")},
        {QStringLiteral("less"), QStringLiteral("Comma")},
        {QStringLiteral(">"), QStringLiteral("Period")},
        {QStringLiteral("greater"), QStringLiteral("Period")},
        {QStringLiteral("?"), QStringLiteral("Slash")},
        {QStringLiteral("question"), QStringLiteral("Slash")},
        {QStringLiteral("comma"), QStringLiteral("Comma")},
        {QStringLiteral(","), QStringLiteral("Comma")},
        {QStringLiteral("minus"), QStringLiteral("Minus")},
        {QStringLiteral("-"), QStringLiteral("Minus")},
        {QStringLiteral("period"), QStringLiteral("Period")},
        {QStringLiteral("."), QStringLiteral("Period")},
        {QStringLiteral("slash"), QStringLiteral("Slash")},
        {QStringLiteral("/"), QStringLiteral("Slash")},
        {QStringLiteral("grave"), QStringLiteral("Grave")},
        {QStringLiteral("`"), QStringLiteral("Grave")},
        {QStringLiteral("lbracket"), QStringLiteral("LBracket")},
        {QStringLiteral("["), QStringLiteral("LBracket")},
        {QStringLiteral("backslash"), QStringLiteral("Backslash")},
        {QStringLiteral("\\"), QStringLiteral("Backslash")},
        {QStringLiteral("rbracket"), QStringLiteral("RBracket")},
        {QStringLiteral("]"), QStringLiteral("RBracket")},
        {QStringLiteral("quote"), QStringLiteral("Quote")},
        {QStringLiteral("apostrophe"), QStringLiteral("Quote")},
        {QStringLiteral("'"), QStringLiteral("Quote")},
        {QStringLiteral("multiply"), QStringLiteral("Multiply")},
        {QStringLiteral("add"), QStringLiteral("Add")},
        {QStringLiteral("subtract"), QStringLiteral("Subtract")},
        {QStringLiteral("decimal"), QStringLiteral("Decimal")},
        {QStringLiteral("divide"), QStringLiteral("Divide")},
    };
    return aliases;
}

QString canonicalKeyToken(const QString& raw)
{
    const QString trimmed = raw.trimmed();
    if (trimmed.isEmpty())
    {
        return {};
    }
    if (trimmed.size() == 1)
    {
        const QChar ch = trimmed.at(0).toUpper();
        if ((ch >= QLatin1Char('A') && ch <= QLatin1Char('Z'))
            || (ch >= QLatin1Char('0') && ch <= QLatin1Char('9')))
        {
            return QString(ch);
        }
    }
    if (trimmed.size() >= 2 && trimmed.size() <= 3
        && (trimmed.at(0) == QLatin1Char('F') || trimmed.at(0) == QLatin1Char('f')))
    {
        bool ok = false;
        const int number = trimmed.mid(1).toInt(&ok);
        if (ok && number >= 1 && number <= 24)
        {
            return QStringLiteral("F%1").arg(number);
        }
    }
    const QString lower = trimmed.toLower();
    const auto alias = keyAliases().constFind(lower);
    if (alias != keyAliases().constEnd())
    {
        return alias.value();
    }
    if (lower.startsWith(QStringLiteral("numpad")) && lower.size() == 7
        && lower.at(6).isDigit())
    {
        return QStringLiteral("Numpad") + lower.at(6);
    }
    return trimmed;
}

bool isMouseOrWheelToken(const QString& token)
{
    return token == QLatin1String("LButton") || token == QLatin1String("RButton")
        || token == QLatin1String("MButton") || token == QLatin1String("XButton1")
        || token == QLatin1String("XButton2") || token.startsWith(QLatin1String("Wheel"));
}

bool isModifierToken(const QString& token)
{
    return token == QLatin1String("Ctrl") || token == QLatin1String("Shift")
        || token == QLatin1String("Alt") || token == QLatin1String("Win");
}

unsigned modifierTokenMask(const QString& raw)
{
    const QString lower = raw.trimmed().toLower();
    if (lower == QLatin1String("ctrl") || lower == QLatin1String("control"))
    {
        return ModCtrl;
    }
    if (lower == QLatin1String("shift"))
    {
        return ModShift;
    }
    if (lower == QLatin1String("alt"))
    {
        return ModAlt;
    }
    if (lower == QLatin1String("win") || lower == QLatin1String("windows")
        || lower == QLatin1String("meta") || lower == QLatin1String("super")
        || lower == QLatin1String("cmd"))
    {
        return ModWin;
    }
    return 0;
}

QString buildChord(const QString& keyToken, unsigned mask)
{
    if (keyToken.isEmpty() || isModifierToken(keyToken))
    {
        return keyToken;
    }
    QStringList prefix;
    if (mask & ModCtrl) prefix.append(QStringLiteral("Ctrl"));
    if (mask & ModAlt) prefix.append(QStringLiteral("Alt"));
    if (mask & ModShift) prefix.append(QStringLiteral("Shift"));
    if (mask & ModWin) prefix.append(QStringLiteral("Win"));
    if (prefix.isEmpty())
    {
        return keyToken;
    }
    return prefix.join(QLatin1Char('+')) + QLatin1Char('+') + keyToken;
}

} // namespace

QString nameForQtKey(int key)
{
    if (key >= Qt::Key_A && key <= Qt::Key_Z)
    {
        return QString(QChar(QLatin1Char('A').unicode() + (key - Qt::Key_A)));
    }
    if (key >= Qt::Key_0 && key <= Qt::Key_9)
    {
        return QString::number(key - Qt::Key_0);
    }
    if (key >= Qt::Key_F1 && key <= Qt::Key_F24)
    {
        return QStringLiteral("F%1").arg(key - Qt::Key_F1 + 1);
    }
    switch (key)
    {
    case Qt::Key_Space: return QStringLiteral("Space");
    case Qt::Key_Return:
    case Qt::Key_Enter: return QStringLiteral("Enter");
    case Qt::Key_Tab: return QStringLiteral("Tab");
    case Qt::Key_Backspace: return QStringLiteral("Backspace");
    case Qt::Key_Escape: return QStringLiteral("Escape");
    case Qt::Key_Delete: return QStringLiteral("Delete");
    case Qt::Key_Insert: return QStringLiteral("Insert");
    case Qt::Key_Home: return QStringLiteral("Home");
    case Qt::Key_End: return QStringLiteral("End");
    case Qt::Key_PageUp: return QStringLiteral("PageUp");
    case Qt::Key_PageDown: return QStringLiteral("PageDown");
    case Qt::Key_Up: return QStringLiteral("Up");
    case Qt::Key_Down: return QStringLiteral("Down");
    case Qt::Key_Left: return QStringLiteral("Left");
    case Qt::Key_Right: return QStringLiteral("Right");
    case Qt::Key_Shift: return QStringLiteral("Shift");
    case Qt::Key_Control: return QStringLiteral("Ctrl");
    case Qt::Key_Alt: return QStringLiteral("Alt");
    case Qt::Key_Meta: return QStringLiteral("Win");
    case Qt::Key_Minus: return QStringLiteral("Minus");
    case Qt::Key_Equal: return QStringLiteral("Equals");
    case Qt::Key_Plus: return QStringLiteral("Plus");
    case Qt::Key_BracketLeft: return QStringLiteral("LBracket");
    case Qt::Key_BracketRight: return QStringLiteral("RBracket");
    case Qt::Key_Backslash: return QStringLiteral("Backslash");
    case Qt::Key_Semicolon: return QStringLiteral("Semicolon");
    case Qt::Key_Apostrophe: return QStringLiteral("Quote");
    case Qt::Key_QuoteLeft: return QStringLiteral("Grave");
    case Qt::Key_Comma: return QStringLiteral("Comma");
    case Qt::Key_Period: return QStringLiteral("Period");
    case Qt::Key_Slash: return QStringLiteral("Slash");
    case Qt::Key_CapsLock: return QStringLiteral("CapsLock");
    case Qt::Key_NumLock: return QStringLiteral("NumLock");
    case Qt::Key_ScrollLock: return QStringLiteral("ScrollLock");
    case Qt::Key_Pause: return QStringLiteral("Pause");
    case Qt::Key_Print: return QStringLiteral("PrintScreen");
    case Qt::Key_Menu: return QStringLiteral("Menu");
    default: break;
    }
    const QString sequence = QKeySequence(key).toString(QKeySequence::PortableText);
    if (!sequence.isEmpty())
    {
        return sequence;
    }
    return QString();
}

QString canonical(const QString& name)
{
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty())
    {
        return {};
    }
    const QStringList parts = trimmed.split(QLatin1Char('+'), Qt::KeepEmptyParts);
    if (parts.size() == 1)
    {
        return canonicalKeyToken(parts.first());
    }
    unsigned mask = 0;
    for (int i = 0; i + 1 < parts.size(); ++i)
    {
        const unsigned bit = modifierTokenMask(parts.at(i));
        if (!bit)
        {
            return canonicalKeyToken(trimmed);
        }
        mask |= bit;
    }
    const QString keyToken = canonicalKeyToken(parts.last());
    if (keyToken.isEmpty())
    {
        return {};
    }
    return buildChord(keyToken, mask);
}

unsigned modifierMask(Qt::KeyboardModifiers modifiers)
{
    unsigned mask = 0;
    if (modifiers & Qt::ControlModifier) mask |= ModCtrl;
    if (modifiers & Qt::AltModifier) mask |= ModAlt;
    if (modifiers & Qt::ShiftModifier) mask |= ModShift;
    if (modifiers & Qt::MetaModifier) mask |= ModWin;
    return mask;
}

QString withModifiers(const QString& keyName, Qt::KeyboardModifiers modifiers)
{
    const QString keyToken = canonicalKeyToken(keyName);
    if (keyToken.isEmpty())
    {
        return {};
    }
    if (isModifierToken(keyToken))
    {
        return keyToken;
    }
    return buildChord(keyToken, modifierMask(modifiers));
}

QString mouseButtonName(Qt::MouseButton button)
{
    switch (button)
    {
    case Qt::LeftButton: return QStringLiteral("LButton");
    case Qt::RightButton: return QStringLiteral("RButton");
    case Qt::MiddleButton: return QStringLiteral("MButton");
    case Qt::BackButton: return QStringLiteral("XButton1");
    case Qt::ForwardButton: return QStringLiteral("XButton2");
    default: return {};
    }
}

QString wheelName(int angleX, int angleY)
{
    if (qAbs(angleY) >= qAbs(angleX) && angleY != 0)
    {
        return angleY > 0 ? QStringLiteral("WheelUp") : QStringLiteral("WheelDown");
    }
    if (angleX != 0)
    {
        return angleX > 0 ? QStringLiteral("WheelRight") : QStringLiteral("WheelLeft");
    }
    return {};
}

bool matches(const QString& bound, const QString& pressed)
{
    if (bound.isEmpty() || pressed.isEmpty())
    {
        return false;
    }
    return canonical(bound).compare(canonical(pressed), Qt::CaseInsensitive) == 0;
}

} // namespace KeymapKeys

void KeymapControl::syncMetricsFromNormalized(double frameWidth, double frameHeight)
{
    const auto syncPosition = [](KeymapMetric& metric, double normalized, double extent) {
        if (!metric.explicitValue)
        {
            return;
        }
        const bool fromEnd = metric.value < 0.0;
        if (metric.unit == KeymapMetric::Unit::Pixel)
        {
            metric.value = fromEnd ? -(1.0 - normalized) * extent : normalized * extent;
        }
        else
        {
            metric.value = fromEnd ? -(1.0 - normalized) * 100.0 : normalized * 100.0;
        }
    };
    syncPosition(xMetric, x, frameWidth);
    syncPosition(yMetric, y, frameHeight);
    syncPosition(toXMetric, toX, frameWidth);
    syncPosition(toYMetric, toY, frameHeight);
    if (radiusMetric.explicitValue)
    {
        radiusMetric.value = radiusMetric.unit == KeymapMetric::Unit::Pixel
            ? radius * frameHeight
            : radius * 100.0;
    }
}

QString KeymapControl::typeName(Type type)
{
    switch (type)
    {
    case Type::Tap: return QStringLiteral("tap");
    case Type::Swipe: return QStringLiteral("swipe");
    case Type::Joystick: return QStringLiteral("joystick");
    case Type::Look: return QStringLiteral("look");
    }
    return QStringLiteral("tap");
}

bool KeymapControl::typeFromName(const QString& name, Type* type)
{
    if (!type)
    {
        return false;
    }
    if (name == QLatin1String("tap"))
    {
        *type = Type::Tap;
        return true;
    }
    if (name == QLatin1String("swipe"))
    {
        *type = Type::Swipe;
        return true;
    }
    if (name == QLatin1String("joystick"))
    {
        *type = Type::Joystick;
        return true;
    }
    if (name == QLatin1String("look"))
    {
        *type = Type::Look;
        return true;
    }
    return false;
}

QString KeymapControl::displayName(Type type)
{
    switch (type)
    {
    case Type::Tap: return QCoreApplication::translate("rs4a", "点按");
    case Type::Swipe: return QCoreApplication::translate("rs4a", "滑动");
    case Type::Joystick: return QCoreApplication::translate("rs4a", "摇杆");
    case Type::Look: return QCoreApplication::translate("rs4a", "视角");
    }
    return QCoreApplication::translate("rs4a", "点按");
}

QString KeymapControl::keySummary() const
{
    if (type == Type::Joystick)
    {
        if (keys.isEmpty())
        {
            return QCoreApplication::translate("rs4a", "未绑定");
        }
        bool singleChars = true;
        for (const QString& k : keys)
        {
            if (k.size() != 1)
            {
                singleChars = false;
                break;
            }
        }
        return singleChars ? keys.join(QString()) : keys.join(QStringLiteral("/"));
    }
    if (type == Type::Look && key.isEmpty())
    {
        return QCoreApplication::translate("rs4a", "视角");
    }
    return key.isEmpty() ? QCoreApplication::translate("rs4a", "未绑定") : key;
}

QJsonObject KeymapControl::toJson() const
{
    QJsonObject obj = extraFields;
    obj.insert(QStringLiteral("type"), typeName(type));
    obj.insert(QStringLiteral("x"), x);
    obj.insert(QStringLiteral("y"), y);
    if (type == Type::Tap || type == Type::Swipe || (type == Type::Look && !key.isEmpty()))
    {
        obj.insert(QStringLiteral("key"), key);
    }
    if (type == Type::Joystick)
    {
        QJsonArray array;
        for (const QString& k : keys)
        {
            array.append(k);
        }
        obj.insert(QStringLiteral("keys"), array);
    }
    if (type == Type::Tap || type == Type::Joystick || type == Type::Look)
    {
        obj.insert(QStringLiteral("radius"), radius);
    }
    if (type == Type::Look)
    {
        obj.insert(QStringLiteral("sensitivity"), sensitivity);
    }
    if (type == Type::Swipe)
    {
        obj.insert(QStringLiteral("toX"), toX);
        obj.insert(QStringLiteral("toY"), toY);
        obj.insert(QStringLiteral("duration"), duration);
    }
    else if (type == Type::Tap && duration > 0)
    {
        obj.insert(QStringLiteral("duration"), duration);
    }
    if (opacity < 0.999)
    {
        obj.insert(QStringLiteral("opacity"), opacity);
    }
    if (!showHint)
    {
        obj.insert(QStringLiteral("showHint"), false);
    }
    QJsonObject units;
    const auto putUnit = [&units](const char* name, const KeymapMetric& metric,
                                  bool allowFromEnd) {
        if (!metric.explicitValue)
        {
            return;
        }
        const bool nonDefault = metric.unit == KeymapMetric::Unit::Pixel
            || (allowFromEnd && metric.value < 0.0);
        if (!nonDefault)
        {
            return;
        }
        QJsonObject entry;
        entry.insert(QStringLiteral("unit"),
                     metric.unit == KeymapMetric::Unit::Pixel
                         ? QStringLiteral("px")
                         : QStringLiteral("%"));
        entry.insert(QStringLiteral("value"), metric.value);
        units.insert(QLatin1String(name), entry);
    };
    putUnit("x", xMetric, true);
    putUnit("y", yMetric, true);
    putUnit("toX", toXMetric, true);
    putUnit("toY", toYMetric, true);
    putUnit("radius", radiusMetric, false);
    if (!units.isEmpty())
    {
        obj.insert(QStringLiteral("rs4aUnits"), units);
    }
    if (gesture.isValid())
    {
        QJsonObject meta;
        meta.insert(QStringLiteral("kind"), gesture.kind);
        meta.insert(QStringLiteral("group"), gesture.group);
        meta.insert(QStringLiteral("finger"), gesture.finger);
        obj.insert(QStringLiteral("rs4aGesture"), meta);
    }
    if (type == Type::Look && lookWheelMode != LookWheelMode::None)
    {
        obj.insert(QStringLiteral("rs4aWheel"),
                   lookWheelMode == LookWheelMode::Zoom ? QStringLiteral("zoom")
                                                        : QStringLiteral("look"));
    }
    if (fireKey)
    {
        obj.insert(QStringLiteral("rs4aFire"), true);
    }
    if (unlockMouse)
    {
        obj.insert(QStringLiteral("rs4aUnlockMouse"), true);
    }
    return obj;
}

bool KeymapControl::fromJson(const QJsonObject& input, KeymapControl* out)
{
    if (!out)
    {
        return false;
    }
    const QString typeText = input.value(QStringLiteral("type")).toString();
    Type parsedType = Type::Tap;
    if (!typeFromName(typeText, &parsedType))
    {
        return false;
    }

    KeymapControl control;
    control.type = parsedType;
    control.x = normalizedCoord(input.value(QStringLiteral("x")), 0.5);
    control.y = normalizedCoord(input.value(QStringLiteral("y")), 0.5);
    control.toX = normalizedCoord(input.value(QStringLiteral("toX")), control.x);
    control.toY = normalizedCoord(input.value(QStringLiteral("toY")), control.y);
    const int defaultDuration = parsedType == Type::Tap ? 0 : 150;
    control.duration = qBound(0, input.value(QStringLiteral("duration")).toInt(defaultDuration), 10000);
    double defaultRadius = 0.14;
    if (parsedType == Type::Tap)
    {
        defaultRadius = 0.045;
    }
    else if (parsedType == Type::Look)
    {
        defaultRadius = 0.22;
    }
    control.radius = qBound(0.01, input.value(QStringLiteral("radius")).toDouble(defaultRadius), 1.0);
    control.sensitivity = qBound(0.05, input.value(QStringLiteral("sensitivity")).toDouble(1.0), 20.0);
    control.opacity = qBound(0.01, input.value(QStringLiteral("opacity")).toDouble(1.0), 1.0);
    control.showHint = input.value(QStringLiteral("showHint")).toBool(true);
    const QJsonObject units = input.value(QStringLiteral("rs4aUnits")).toObject();
    const auto readUnit = [&units](const char* name, KeymapMetric& metric) {
        const QJsonValue value = units.value(QLatin1String(name));
        if (!value.isObject())
        {
            return;
        }
        const QJsonObject entry = value.toObject();
        if (!entry.value(QStringLiteral("value")).isDouble())
        {
            return;
        }
        metric.unit = entry.value(QStringLiteral("unit")).toString() == QLatin1String("px")
            ? KeymapMetric::Unit::Pixel
            : KeymapMetric::Unit::Percent;
        metric.value = entry.value(QStringLiteral("value")).toDouble();
        metric.explicitValue = true;
    };
    readUnit("x", control.xMetric);
    readUnit("y", control.yMetric);
    readUnit("toX", control.toXMetric);
    readUnit("toY", control.toYMetric);
    readUnit("radius", control.radiusMetric);
    control.key = input.value(QStringLiteral("key")).toString();
    if (input.value(QStringLiteral("keys")).isArray())
    {
        const QJsonArray array = input.value(QStringLiteral("keys")).toArray();
        for (const QJsonValue& value : array)
        {
            if (value.isString())
            {
                control.keys.append(value.toString());
            }
        }
    }
    const QJsonObject gesture = input.value(QStringLiteral("rs4aGesture")).toObject();
    control.gesture.kind = gesture.value(QStringLiteral("kind")).toString();
    control.gesture.group = gesture.value(QStringLiteral("group")).toString();
    control.gesture.finger = gesture.value(QStringLiteral("finger")).toInt(-1);
    if (!control.gesture.isValid())
    {
        control.gesture = KeymapGestureMeta{};
    }
    control.lookWheelMode = LookWheelMode::None;
    if (parsedType == Type::Look)
    {
        const QString wheel = input.value(QStringLiteral("rs4aWheel")).toString();
        if (wheel == QLatin1String("zoom") || wheel == QLatin1String("zoomInOut"))
        {
            control.lookWheelMode = LookWheelMode::Zoom;
        }
        else if (wheel == QLatin1String("look") || wheel == QLatin1String("lookUpDown"))
        {
            control.lookWheelMode = LookWheelMode::LookUpDown;
        }
    }
    control.fireKey = input.value(QStringLiteral("rs4aFire")).toBool(false);
    control.unlockMouse = input.value(QStringLiteral("rs4aUnlockMouse")).toBool(false);

    control.extraFields = input;
    removeKnown(control.extraFields, "type");
    removeKnown(control.extraFields, "x");
    removeKnown(control.extraFields, "y");
    removeKnown(control.extraFields, "key");
    removeKnown(control.extraFields, "keys");
    removeKnown(control.extraFields, "toX");
    removeKnown(control.extraFields, "toY");
    removeKnown(control.extraFields, "duration");
    removeKnown(control.extraFields, "radius");
    removeKnown(control.extraFields, "sensitivity");
    removeKnown(control.extraFields, "opacity");
    removeKnown(control.extraFields, "showHint");
    removeKnown(control.extraFields, "rs4aUnits");
    removeKnown(control.extraFields, "rs4aGesture");
    removeKnown(control.extraFields, "rs4aWheel");
    removeKnown(control.extraFields, "rs4aFire");
    removeKnown(control.extraFields, "rs4aUnlockMouse");

    *out = control;
    return true;
}

QJsonObject KeymapProfile::toJson() const
{
    QJsonObject obj = extraFields;
    obj.insert(QStringLiteral("package"), package);
    obj.insert(QStringLiteral("toggle"), toggle);
    if (!freeCursor.isEmpty())
    {
        obj.insert(QStringLiteral("freeCursor"), freeCursor);
    }
    obj.insert(QStringLiteral("freeCursorMode"),
               freeCursorMode == FreeCursorMode::Toggle ? QStringLiteral("toggle")
                                                        : QStringLiteral("hold"));
    if (disableImeOnMouseLock)
    {
        obj.insert(QStringLiteral("rs4aDisableImeOnMouseLock"), true);
    }
    obj.insert(QStringLiteral("hints"), hints);

    QJsonArray array;
    for (const KeymapControl& control : controls)
    {
        array.append(control.toJson());
    }
    for (const QJsonValue& value : preservedControls)
    {
        array.append(value);
    }
    obj.insert(QStringLiteral("controls"), array);
    return obj;
}

KeymapProfile KeymapProfile::fromJson(const QJsonObject& input)
{
    KeymapProfile profile;
    profile.package = input.value(QStringLiteral("package")).toString();
    profile.toggle = input.value(QStringLiteral("toggle")).toString(profile.toggle);
    profile.freeCursor = input.value(QStringLiteral("freeCursor")).toString().trimmed();
    profile.freeCursorMode =
        input.value(QStringLiteral("freeCursorMode")).toString().compare(
            QLatin1String("toggle"), Qt::CaseInsensitive) == 0
            ? FreeCursorMode::Toggle
            : FreeCursorMode::Hold;
    profile.disableImeOnMouseLock =
        input.value(QStringLiteral("rs4aDisableImeOnMouseLock")).toBool(false);
    // enabled 属于窗口绑定，不进入配置内容。
    profile.hints = input.value(QStringLiteral("hints")).toBool(true);

    const QJsonArray array = input.value(QStringLiteral("controls")).toArray();
    for (const QJsonValue& value : array)
    {
        if (!value.isObject())
        {
            continue;
        }
        KeymapControl control;
        if (KeymapControl::fromJson(value.toObject(), &control))
        {
            profile.controls.append(control);
        }
        else
        {
            profile.preservedControls.append(value);
        }
    }

    profile.extraFields = input;
    removeKnown(profile.extraFields, "package");
    removeKnown(profile.extraFields, "toggle");
    removeKnown(profile.extraFields, "freeCursor");
    removeKnown(profile.extraFields, "freeCursorMode");
    removeKnown(profile.extraFields, "rs4aDisableImeOnMouseLock");
    removeKnown(profile.extraFields, "enabled");
    removeKnown(profile.extraFields, "hints");
    removeKnown(profile.extraFields, "controls");
    return profile;
}

QString KeymapProfile::directoryPath()
{
    QString base = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    if (base.isEmpty())
    {
        base = QDir::homePath() + QStringLiteral("/.rs4a");
    }
    return QDir(base).filePath(QStringLiteral("keymaps"));
}

QString KeymapProfile::databasePath()
{
    QString base = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    if (base.isEmpty())
    {
        base = QDir::homePath() + QStringLiteral("/.rs4a");
    }
    return QDir(base).filePath(QStringLiteral("keymaps.sqlite3"));
}

QString KeymapProfile::desktopTarget()
{
    return QStringLiteral("DESKTOP");
}

QString KeymapProfile::normalizeTarget(const QString& targetKey)
{
    if (targetKey.isEmpty()
        || targetKey.compare(QStringLiteral("DESKTOP"), Qt::CaseInsensitive) == 0)
    {
        return desktopTarget();
    }
    return targetKey;
}

namespace {

class KeymapDatabase
{
public:
    KeymapDatabase()
        : m_connectionName(QStringLiteral("keymap_store_%1")
                               .arg(QUuid::createUuid().toString(QUuid::WithoutBraces)))
    {
        m_db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), m_connectionName);
        const QString path = KeymapProfile::databasePath();
        QDir().mkpath(QFileInfo(path).absolutePath());
        m_db.setDatabaseName(path);
        if (!m_db.open())
        {
            qWarning() << "keymap store: open SQLite failed:" << path
                       << m_db.lastError().text();
            return;
        }
        if (!ensureSchema())
        {
            qWarning() << "keymap store: initialize schema failed:" << path;
            m_db.close();
            return;
        }
        m_open = true;
    }

    ~KeymapDatabase()
    {
        if (m_db.isOpen())
        {
            m_db.close();
        }
        m_db = QSqlDatabase();
        QSqlDatabase::removeDatabase(m_connectionName);
    }

    bool isOpen() const { return m_open; }
    QSqlDatabase database() const { return m_db; }

    bool profileExists(const QString& name)
    {
        QSqlQuery query(m_db);
        query.prepare(QStringLiteral("SELECT 1 FROM profiles WHERE name=? LIMIT 1"));
        query.addBindValue(name);
        return query.exec() && query.next();
    }

private:
    bool ensureSchema()
    {
        QSqlQuery query(m_db);
        return query.exec(QStringLiteral("PRAGMA foreign_keys=ON"))
            && query.exec(QStringLiteral(
                "CREATE TABLE IF NOT EXISTS profiles("
                "name TEXT PRIMARY KEY,"
                "content TEXT NOT NULL,"
                "updated_at INTEGER NOT NULL)"))
            && query.exec(QStringLiteral(
                "CREATE TABLE IF NOT EXISTS bindings("
                "target TEXT PRIMARY KEY,"
                "profile_name TEXT NOT NULL,"
                "enabled INTEGER NOT NULL DEFAULT 0,"
                "updated_at INTEGER NOT NULL,"
                "FOREIGN KEY(profile_name) REFERENCES profiles(name) ON DELETE CASCADE)"));
    }

    QString m_connectionName;
    QSqlDatabase m_db;
    bool m_open = false;
};

} // namespace

QStringList KeymapProfile::profileNames()
{
    KeymapDatabase db;
    if (!db.isOpen())
    {
        return {};
    }
    QStringList names;
    QSqlQuery query(db.database());
    if (!query.exec(QStringLiteral("SELECT name FROM profiles ORDER BY name COLLATE NOCASE")))
    {
        return names;
    }
    while (query.next())
    {
        names.append(query.value(0).toString());
    }
    return names;
}

bool KeymapProfile::exists(const QString& profileKey)
{
    if (profileKey.isEmpty())
    {
        return false;
    }
    KeymapDatabase db;
    return db.isOpen() && db.profileExists(profileKey);
}

bool KeymapProfile::remove(const QString& profileKey)
{
    if (profileKey.isEmpty())
    {
        return false;
    }
    KeymapDatabase db;
    if (!db.isOpen() || !db.database().transaction())
    {
        return false;
    }
    QSqlQuery query(db.database());
    query.prepare(QStringLiteral("DELETE FROM bindings WHERE profile_name=?"));
    query.addBindValue(profileKey);
    if (!query.exec())
    {
        db.database().rollback();
        return false;
    }
    query.prepare(QStringLiteral("DELETE FROM profiles WHERE name=?"));
    query.addBindValue(profileKey);
    if (!query.exec() || !db.database().commit())
    {
        db.database().rollback();
        return false;
    }
    return true;
}

bool KeymapProfile::clearAll()
{
    KeymapDatabase db;
    if (!db.isOpen() || !db.database().transaction())
    {
        return false;
    }
    QSqlQuery query(db.database());
    if (!query.exec(QStringLiteral("DELETE FROM bindings"))
        || !query.exec(QStringLiteral("DELETE FROM profiles"))
        || !db.database().commit())
    {
        db.database().rollback();
        return false;
    }
    return true;
}

KeymapProfile KeymapProfile::load(const QString& profileKey)
{
    KeymapProfile profile;
    profile.package = profileKey;
    KeymapDatabase db;
    if (!db.isOpen())
    {
        return profile;
    }
    QSqlQuery query(db.database());
    query.prepare(QStringLiteral("SELECT content FROM profiles WHERE name=?"));
    query.addBindValue(profileKey);
    if (!query.exec() || !query.next())
    {
        return profile;
    }
    QJsonParseError parseError{};
    const QJsonDocument document =
        QJsonDocument::fromJson(query.value(0).toString().toUtf8(), &parseError);
    if (parseError.error == QJsonParseError::NoError && document.isObject())
    {
        profile = fromJson(document.object());
    }
    if (profile.package.isEmpty())
    {
        profile.package = profileKey;
    }
    return profile;
}

KeymapProfile KeymapProfile::loadFromFile(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
    {
        return {};
    }
    QJsonParseError error{};
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &error);
    if (error.error != QJsonParseError::NoError || !document.isObject())
    {
        return {};
    }
    return fromJson(document.object());
}

bool KeymapProfile::saveToFile(const QString& path) const
{
    const QFileInfo info(path);
    if (info.absolutePath().isEmpty() || !QDir().mkpath(info.absolutePath()))
    {
        return false;
    }
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
    {
        return false;
    }
    const QByteArray data = QJsonDocument(toJson()).toJson(QJsonDocument::Indented);
    if (file.write(data) != data.size())
    {
        file.cancelWriting();
        return false;
    }
    return file.commit();
}

bool KeymapProfile::save(const QString& profileKey) const
{
    if (profileKey.isEmpty())
    {
        return false;
    }
    KeymapProfile copy = *this;
    if (copy.package.isEmpty())
    {
        copy.package = profileKey;
    }
    const QByteArray content =
        QJsonDocument(copy.toJson()).toJson(QJsonDocument::Compact);
    KeymapDatabase db;
    if (!db.isOpen())
    {
        return false;
    }
    QSqlQuery query(db.database());
    query.prepare(QStringLiteral(
        "INSERT INTO profiles(name, content, updated_at) "
        "VALUES(?, ?, strftime('%s','now')) "
        "ON CONFLICT(name) DO UPDATE SET "
        "content=excluded.content, updated_at=excluded.updated_at"));
    query.addBindValue(profileKey);
    query.addBindValue(QString::fromUtf8(content));
    if (!query.exec())
    {
        qWarning() << "keymap store: save failed:" << query.lastError().text();
        return false;
    }
    return true;
}

KeymapBinding KeymapProfile::bindingForTarget(const QString& targetKey)
{
    KeymapBinding binding;
    binding.target = normalizeTarget(targetKey);
    KeymapDatabase db;
    if (!db.isOpen())
    {
        binding.profileKey = binding.target;
        return binding;
    }
    QSqlQuery query(db.database());
    query.prepare(QStringLiteral(
        "SELECT b.profile_name, b.enabled FROM bindings b "
        "JOIN profiles p ON p.name=b.profile_name WHERE b.target=?"));
    query.addBindValue(binding.target);
    if (query.exec() && query.next())
    {
        binding.profileKey = query.value(0).toString();
        binding.enabled = query.value(1).toInt() != 0;
        return binding;
    }
    binding.profileKey = binding.target;
    return binding;
}

QString KeymapProfile::profileKeyForTarget(const QString& targetKey)
{
    return bindingForTarget(targetKey).profileKey;
}

bool KeymapProfile::assignProfileToTarget(const QString& targetKey, const QString& profileKey)
{
    const QString target = normalizeTarget(targetKey);
    KeymapDatabase db;
    if (!db.isOpen())
    {
        return false;
    }
    if (profileKey.isEmpty())
    {
        QSqlQuery removeQuery(db.database());
        removeQuery.prepare(QStringLiteral("DELETE FROM bindings WHERE target=?"));
        removeQuery.addBindValue(target);
        return removeQuery.exec();
    }
    if (!db.profileExists(profileKey))
    {
        return false;
    }
    QSqlQuery query(db.database());
    query.prepare(QStringLiteral(
        "INSERT INTO bindings(target, profile_name, enabled, updated_at) "
        "VALUES(?, ?, 0, strftime('%s','now')) "
        "ON CONFLICT(target) DO UPDATE SET "
        "profile_name=excluded.profile_name, updated_at=excluded.updated_at"));
    query.addBindValue(target);
    query.addBindValue(profileKey);
    return query.exec();
}

bool KeymapProfile::setTargetEnabled(const QString& targetKey, bool enabled)
{
    const QString target = normalizeTarget(targetKey);
    KeymapDatabase db;
    if (!db.isOpen())
    {
        return false;
    }
    QString profileName;
    bool hasBinding = false;
    {
        QSqlQuery query(db.database());
        query.prepare(QStringLiteral("SELECT profile_name FROM bindings WHERE target=?"));
        query.addBindValue(target);
        if (query.exec() && query.next())
        {
            QString storedName = query.value(0).toString();
            if (db.profileExists(storedName))
            {
                profileName = storedName;
                hasBinding = true;
            }
        }
    }
    if (!hasBinding)
    {
        profileName = target;
        if (!db.profileExists(profileName))
        {
            if (!enabled)
            {
                return true;
            }
            return false;
        }
    }
    if (!enabled && !hasBinding)
    {
        return true;
    }
    QSqlQuery query(db.database());
    if (enabled)
    {
        query.prepare(QStringLiteral(
            "INSERT INTO bindings(target, profile_name, enabled, updated_at) "
            "VALUES(?, ?, 1, strftime('%s','now')) "
            "ON CONFLICT(target) DO UPDATE SET "
            "profile_name=excluded.profile_name, enabled=1, "
            "updated_at=excluded.updated_at"));
    }
    else
    {
        query.prepare(QStringLiteral(
            "UPDATE bindings SET enabled=0, updated_at=strftime('%s','now') WHERE target=?"));
    }
    if (enabled)
    {
        query.addBindValue(target);
        query.addBindValue(profileName);
    }
    else
    {
        query.addBindValue(target);
    }
    return query.exec();
}

KeymapProfile KeymapProfile::loadForTarget(const QString& targetKey)
{
    const KeymapBinding binding = bindingForTarget(targetKey);
    KeymapProfile profile = load(binding.profileKey);
    profile.enabled = binding.enabled;
    return profile;
}
