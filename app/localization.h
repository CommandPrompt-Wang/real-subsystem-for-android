// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#pragma once

#include "appconfig.h"

#include <QString>

class QCoreApplication;

namespace Localization {

/// 按配置与系统语言解析出的实际界面语言（英语或简体中文）。
AppConfig::Language effectiveLanguage();

/// 对应的 Qt 区域名，用于加载 Qt 自带控件翻译。
QString localeName(AppConfig::Language language);

/// 语言自身名称：简体中文 / English。用于设置页状态展示。
QString nativeLanguageName(AppConfig::Language language);

/// 按当前 AppConfig::language 安装或切换应用与 Qt 自带翻译器。
/// 可重复调用：例如切换语言前先临时切到目标语言，取消后再切回原语言。
void installTranslators(QCoreApplication& app);

/// 修改界面语言后请求以新语言重新启动程序。
bool restartRequested();
void requestRestart();

} // namespace Localization
