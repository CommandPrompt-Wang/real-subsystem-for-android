// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#pragma once
#include <array>

namespace AudioRouting {
// Headphones select a source row; they do not add destinations to the main row.
inline int mainRoute(const std::array<int, 3>& routes, bool headsetActive) {
    return routes[headsetActive ? 2 : 0];
}
}
