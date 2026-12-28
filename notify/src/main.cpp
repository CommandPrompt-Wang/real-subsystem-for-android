// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

// =============================================================================
//  rs4a-notify：Windows 通知 helper
//
//  为什么是独立进程：
//    rs4a 主程序用 llvm-mingw 编译，拿不到 C++/WinRT 的投影，而“按 tag/group
//    原地更新”“按 tag 撤回”“按包名整组清掉”这些能力只有 WinRT 的
//    ToastNotification 有 —— Qt 的 QSystemTrayIcon::showMessage 做不到。
//    与其把一堆裸 COM 调用塞进 GUI 进程，不如让这个小 exe 常驻，用一条管道说话。
//
//  常驻而不是“一条命令一个进程”：
//    Hide 必须拿当初 Show 出去的那个 ToastNotification 对象，对象跟着进程活；
//    顺带省掉每条通知的进程启动开销。
//
//  协议：stdin 一行一条 JSON，stdout 一行一条回复，都是 UTF-8、\n 结尾。
//    {"op":"show","group":"com.tencent.mm","tag":"0|com.tencent.mm|1","title":"…",
//     "body":"…","source":"微信","icon":"C:\\icons\\wechat.png","silent":"true"}
//    {"op":"hide","group":"com.tencent.mm","tag":"0|com.tencent.mm|1"}
//    {"op":"clear","group":"com.tencent.mm"}
//    {"op":"status"}                            -> {"ok":true,"setting":"enabled","live":2}
//    {"op":"quit"}
//  回复：{"ok":true} 或 {"ok":false,"error":"…"}
//  setting 是 ToastNotifier.Setting：系统里关掉了本程序的通知时 Show 会静默失效，
//  调用方（设置页）据此提示用户。
//
//  group 用包名、tag 用手机通知的 key：同 group+tag 再 show 一次就是原地更新。
//  source 是应用名，icon 是应用图标 PNG —— 这两个决定 Action Center 里怎么标注来源
//  （每个包一个 AUMID，头部显示 source + icon；正文里再加一行 attribution 小字兜底）。
//  silent 为 "true" 时只进通知中心、不弹横幅不响铃（首次全量同步用它），
//  比开系统免打扰干净：免打扰会影响别的应用的通知，这个只作用于本程序这一条。
// =============================================================================
#include <fcntl.h>
#include <io.h>

#include <cstdio>
#include <iostream>
#include <map>
#include <mutex>
#include <string>

#include "json.h"
#include "toast.h"
#include "winrt.h"

namespace {
std::mutex outputMutex;

constexpr wchar_t kAppUserModelId[] = L"RealSubsystem4Android";

std::string field(const std::map<std::string, std::string>& fields, const char* name)
{
    const auto it = fields.find(name);
    return it == fields.end() ? std::string() : it->second;
}

std::string escapeJson(const std::string& text)
{
    std::string out;
    out.reserve(text.size() + 8);
    for (const char c : text) {
        switch (c) {
        case '"':
            out.append("\\\"");
            break;
        case '\\':
            out.append("\\\\");
            break;
        case '\n':
            out.append("\\n");
            break;
        case '\r':
            out.append("\\r");
            break;
        case '\t':
            out.append("\\t");
            break;
        default:
            if (static_cast<unsigned char>(c) < 0x20) {
                char buffer[8];
                std::snprintf(buffer, sizeof(buffer), "\\u%04x", static_cast<unsigned char>(c));
                out.append(buffer);
            } else {
                out.push_back(c);
            }
            break;
        }
    }
    return out;
}

void respond(bool ok, const std::string& error = std::string())
{
    std::lock_guard<std::mutex> lock(outputMutex);
    if (ok) {
        std::cout << "{\"ok\":true}\n";
    } else {
        std::cout << "{\"ok\":false,\"error\":\"" << escapeJson(error) << "\"}\n";
    }
    std::cout.flush();
}

// NotificationSetting 的枚举值，名字写成字符串，方便调用方直接展示。
const char* settingName(INT32 setting)
{
    switch (setting) {
    case 0:
        return "enabled";
    case 1:
        return "disabledForApplication";
    case 2:
        return "disabledForUser";
    case 3:
        return "disabledByGroupPolicy";
    case 4:
        return "disabledByManifest";
    default:
        return "unknown";
    }
}

void respondStatus(const char* setting, size_t live)
{
    std::lock_guard<std::mutex> lock(outputMutex);
    std::cout << "{\"ok\":true,\"setting\":\"" << setting << "\",\"live\":" << live << "}\n";
    std::cout.flush();
}

}  // namespace

int main()
{
    // 管道里传的是 UTF-8 字节，别让 CRT 做 \n -> \r\n 的转换。
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);

    ToastNotifier notifier;
    const HRESULT initResult = notifier.initialize(kAppUserModelId);
    if (FAILED(initResult)) {
        std::fprintf(stderr, "init failed: %s\n", winrt::formatHresult(initResult).c_str());
        return 1;
    }

    notifier.activated=[](const std::string& group,const std::string& tag){
        std::lock_guard<std::mutex> lock(outputMutex);
        std::cout<<"{\"event\":\"activated\",\"group\":\""<<escapeJson(group)
                 <<"\",\"tag\":\""<<escapeJson(tag)<<"\"}\n";
        std::cout.flush();
    };
    std::string line;
    while (std::getline(std::cin, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (line.empty()) {
            continue;
        }

        std::map<std::string, std::string> fields;
        std::string error;
        if (!parseJsonObject(line, &fields, &error)) {
            respond(false, "bad json: " + error);
            continue;
        }

        const std::string op = field(fields, "op");
        if (op == "quit") {
            respond(true);
            break;
        }
        if (op == "show") {
            ToastRequest request;
            request.group = field(fields, "group");
            request.tag = field(fields, "tag");
            request.title = field(fields, "title");
            request.body = field(fields, "body");
            request.source = field(fields, "source");
            request.iconPath = field(fields, "icon");
            // 解析器只认字符串值（协议是自家定的），所以布尔用 "true" 传。
            request.silent = field(fields, "silent") == "true";
            if (request.title.empty() && request.body.empty()) {
                respond(false, "title and body are both empty");
                continue;
            }
            const HRESULT hr = notifier.show(request);
            if (FAILED(hr)) {
                respond(false, "show: " + winrt::formatHresult(hr));
            } else {
                respond(true);
            }
            continue;
        }
        if (op == "hide") {
            const HRESULT hr = notifier.hide(field(fields, "group"), field(fields, "tag"));
            if (FAILED(hr)) {
                respond(false, "hide: " + winrt::formatHresult(hr));
            } else {
                respond(true);
            }
            continue;
        }
        if (op == "clear") {
            notifier.clearGroup(field(fields, "group"));
            respond(true);
            continue;
        }
        if (op == "status") {
            INT32 setting = 0;
            const HRESULT hr = notifier.setting(&setting);
            if (FAILED(hr)) {
                respond(false, "status: " + winrt::formatHresult(hr));
            } else {
                respondStatus(settingName(setting), notifier.liveCount());
            }
            continue;
        }
        respond(false, "unknown op '" + op + "'");
    }
    return 0;
}
