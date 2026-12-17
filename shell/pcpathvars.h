// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#pragma once

#include <QJsonObject>
#include <QList>
#include <QString>

/// 生成 env_win.rc 读取的 pcpath 变量文件。
///
/// 格式与 Python 原型保持一致：只定义
/// RS4A_PCPATH_VOLUME 和 RS4A_PCPATH_MAP，UTF-8、LF、无 BOM。
namespace PcpathVars {

struct Mapping
{
    QString windowsPrefix;
    QString node;
};

struct Result
{
    bool ok{false};
    QString content;
    QString error;
};

/// 把模拟磁盘节点表（节点名 -> Windows 目录）转成生成器输入。
QList<Mapping> mappingsFromNodes(const QJsonObject& nodes);

/// 生成变量文件内容；校验失败时 ok=false，error 可直接展示给用户。
Result render(const QString& volume, const QList<Mapping>& mappings);

} // namespace PcpathVars
