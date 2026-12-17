// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#ifndef EXECEXCEPTION_H
#define EXECEXCEPTION_H

#include <QByteArray>
#include <QString>

#include <exception>

/**
 * 外部命令（QProcess 调出去的 adb.exe）失败的原因分类。
 *
 * 为什么要分类而不是只丢一句错误串：**调用方能采取的补救动作不同**。
 *   FailedToStart → 环境/路径问题，重试无意义，得让用户去改配置
 *   Timeout       → 多半是设备没响应，可以直接重试
 *   CrashExit     → 进程被信号打死，重试通常无效，要看设备侧
 *   NonZeroExit   → 命令拒绝执行（参数错、没权限），看 stderr
 *   Rejected      → 进程正常退出、退出码也是 0，但命令自己在输出里报失败
 *
 * Rejected 这一类是照着 adb 的坏毛病留的：`adb connect` 连不上时照样返回 0，
 * 只在 stdout 里写 "failed to connect to ..."。只判退出码会把失败当成功。
 */
enum class ExecError
{
    FailedToStart,
    Timeout,
    CrashExit,
    NonZeroExit,
    Rejected,
};

/**
 * 外部命令失败。
 *
 * what() 返回 UTF-8 的完整描述（含 stderr），message() 返回同一份的 QString。
 * 两个都给是因为 what() 是 std::exception 的要求（日志/调试器用），
 * 而界面要显示中文得用 QString。
 *
 * ⚠️ 按值抛、按 const& 捕获即可：类里只有值成员，没有裸指针。
 */
class ExecException : public std::exception
{
public:
    /// stderrText 必须是**已经解码好**的文本 —— 解码策略归调用方（见 execDecodeOutput）。
    /// 这里不收原始字节，是为了不让编码问题渗进异常类型本身。
    ExecException(ExecError error,
                  QString program,
                  QString detail,
                  int exitCode = 0,
                  QString stderrText = QString());

    ExecError error() const noexcept { return m_error; }

    /// 出问题的程序（就是 AppConfig::adbPath 当时的取值）。
    const QString& program() const noexcept { return m_program; }

    /// 补充说明：等待了多少毫秒、退出码是多少、adb 自己说了什么。
    const QString& detail() const noexcept { return m_detail; }

    /// 进程的 stderr 原文（可能为空）。保留原文是为了让日志能贴给用户看。
    const QString& stderrText() const noexcept { return m_stderrText; }

    /// 正常退出时的退出码；未正常退出时为 0。
    int exitCode() const noexcept { return m_exitCode; }

    QString message() const;

    const char* what() const noexcept override;

private:
    ExecError m_error;
    QString m_program;
    QString m_detail;
    QString m_stderrText;
    int m_exitCode = 0;

    /// what() 必须返回一个活到异常对象析构的指针，所以描述串在这里缓存成 UTF-8。
    QByteArray m_utf8;
};

/// ExecError 的中文标签，用于日志与提示语。
QString execErrorLabel(ExecError error);

/// 把外部命令的输出字节解码成字符串。
///
/// ⚠️ adb.exe 在 Windows 上输出的是 **UTF-8**，不是系统 ANSI 代码页。
/// 实测 `adb connect 127.0.0.1:1` 的报错，字节是
///   ... 20 E7 94 B1 E4 BA 8E E7 9B AE ...   （"由于目标…" 的 UTF-8）
/// 而 QString::fromLocal8Bit() 在本机（GBK/936）会解成
///   "... 鐢变簬鐩爣 ..."
/// 这类乱码只在报错文本含非 ASCII 时出现，很容易被误判成显示问题。
///
/// 但不能反过来无条件按 UTF-8 解：第三方重新打包的旧 adb 可能真的走 ANSI。
/// 所以严格解一次 UTF-8，出现非法字节再退回本地 8 位编码。
/// 纯 ASCII 时两条路结果一致，这个判断只影响非 ASCII 输出。
QString execDecodeOutput(const QByteArray& raw);

#endif // EXECEXCEPTION_H
