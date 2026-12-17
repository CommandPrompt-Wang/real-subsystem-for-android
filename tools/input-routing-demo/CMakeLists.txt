# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 CommandPrompt-Wang

project(input_routing_demo LANGUAGES CXX)

add_executable(input_routing_demo EXCLUDE_FROM_ALL main.cpp ../../ui/widgets/elateachingtip.cpp)
target_include_directories(input_routing_demo PRIVATE ../.. ../../ui)
target_link_libraries(input_routing_demo PRIVATE Qt6::Widgets ElaWidgetTools)
if(WIN32)
    target_link_libraries(input_routing_demo PRIVATE dwmapi)
endif()
set_target_properties(input_routing_demo PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
