// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

// =============================================================================
//  协议用的极简 JSON 解析
//
//  helper 的输入是自家定的、形状固定的一层扁平对象，值全是字符串：
//      {"op":"show","group":"com.tencent.mm","tag":"0|com.tencent.mm|1","title":"…"}
//  为此引一个 JSON 库（或者把 Qt 拖进来）都不划算，所以这里只实现这一种形状：
//    * 对象、字符串、冒号、逗号；值只能是字符串；
//    * 支持 \" \\ \/ \b \f \n \r \t \uXXXX（含代理对）；
//    * 遇到别的形状一律报错 —— 宁可让协议方改，也不要静默丢字段。
// =============================================================================
#pragma once

#include <map>
#include <string>

// 解析成功返回 true。失败时 *error 给出“第几个字节 + 原因”。
bool parseJsonObject(const std::string& text, std::map<std::string, std::string>* fields,
                     std::string* error);
