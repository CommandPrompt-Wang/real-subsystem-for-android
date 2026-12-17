// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

// =============================================================================
//  通知 helper 的 JSON 协议解析测试
//
//  rs4a-notify 的入参是自家协议（一层扁平对象、值全是字符串），解析器手写在
//  notify/src/json.cpp。这里钉住四件事：
//    1. 正常字段原样取出；
//    2. 转义：\" \\ \n \t \uXXXX，含中文和代理对（emoji）；
//    3. 空白容忍；
//    4. 坏输入必须报错 —— 静默丢字段比报错更难查。
// =============================================================================
#include <cstdio>
#include <map>
#include <string>

#include "json.h"

namespace {

int g_failures = 0;
int g_checks = 0;

void check(bool ok, const std::string& what)
{
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL %s\n", what.c_str());
    }
}

void expectField(const std::string& line, const std::string& key, const std::string& expected)
{
    std::map<std::string, std::string> fields;
    std::string error;
    const bool parsed = parseJsonObject(line, &fields, &error);
    if (!parsed) {
        check(false, "parse " + line + " -> error " + error);
        return;
    }
    const auto it = fields.find(key);
    if (it == fields.end()) {
        check(false, "parse " + line + " -> missing key " + key);
        return;
    }
    check(it->second == expected,
          "parse " + line + " -> " + key + " = [" + it->second + "], want [" + expected + "]");
}

void expectCount(const std::string& line, size_t expected)
{
    std::map<std::string, std::string> fields;
    std::string error;
    if (!parseJsonObject(line, &fields, &error)) {
        check(false, "parse " + line + " -> error " + error);
        return;
    }
    check(fields.size() == expected, "parse " + line + " -> " + std::to_string(fields.size()) +
                                         " fields, want " + std::to_string(expected));
}

void expectError(const std::string& line)
{
    std::map<std::string, std::string> fields;
    std::string error;
    check(!parseJsonObject(line, &fields, &error) && !error.empty(),
          "parse " + line + " -> expected an error, got fields");
}

}  // namespace

int main()
{
    // 1. 真实协议
    expectField(R"({"op":"show","group":"com.tencent.mm","tag":"0|com.tencent.mm|1"})", "op",
                "show");
    expectField(R"({"op":"show","group":"com.tencent.mm","tag":"0|com.tencent.mm|1"})", "tag",
                "0|com.tencent.mm|1");
    expectField(R"({"icon":"C:\\icons\\wechat.png"})", "icon", "C:\\icons\\wechat.png");
    expectCount(R"({"op":"quit"})", 1);

    // 2. 转义
    expectField(R"({"body":"a\"b\\c\nd\te"})", "body", "a\"b\\c\nd\te");
    expectField(R"({"title":"\u4f60\u597d"})", "title", "\xe4\xbd\xa0\xe5\xa5\xbd");   // 你好
    expectField(R"({"body":"\ud83d\ude00"})", "body", "\xf0\x9f\x98\x80");             // 😀
    expectField(R"({"body":"/slash"})", "body", "/slash");

    // 3. 空白
    expectCount(R"(  {  "op" : "hide" ,  "tag" : "x"  }  )", 2);
    expectField(R"({ "op" : "hide" , "tag" : "x" })", "op", "hide");
    expectCount("{}", 0);

    // 4. 坏输入
    expectError(R"({"op":1})");
    expectError(R"({"op":"show"}x)");
    expectError(R"({"op":"show")");
    expectError(R"({"op":"sh}ow})");
    expectError(R"({"op":"bad\q"})");
    expectError(R"({"op":"\ud83d"})");
    expectError("");
    expectError("[]");

    if (g_failures == 0) {
        std::printf("RESULT=OK (%d checks)\n", g_checks);
        return 0;
    }
    std::printf("RESULT=FAILURES=%d/%d\n", g_failures, g_checks);
    return 1;
}
