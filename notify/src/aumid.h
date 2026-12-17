// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

// =============================================================================
//  未打包的 Win32 程序必须有“注册过的”AppUserModelID，Toast 才会认领，否则
//  通知根本不显示。正规做法是建一个带 System.AppUserModel.ID 属性的开始菜单
//  快捷方式；更省事的是直接写注册表：
//      HKCU\Software\Classes\AppUserModelId\<id>   DisplayName / IconUri
//  这里用后者 —— helper 是随程序分发的私有 exe，不需要在开始菜单露面。
//  每个手机应用用自己的 id（`RealSubsystem4Android.<包名>`）：Action Center 按
//  AUMID 分组，头部显示的就是这条 DisplayName，用户一眼能看出通知来自哪个 App。
// =============================================================================
#pragma once

#include <windows.h>

#include <string>
#include <vector>

// displayName 是通知设置 / Action Center 里显示的名字；iconUri 为空则不写 IconUri。
// 失败不致命（可能别人已经注册过同名 ID）。
HRESULT registerAppUserModelId(const std::wstring& appUserModelId, const std::wstring& displayName,
                               const std::wstring& iconUri);

// 列出 prefix 开头的所有已注册 id：启动时按它把上次残留的通知清干净。
std::vector<std::wstring> listAppUserModelIds(const std::wstring& prefix);
