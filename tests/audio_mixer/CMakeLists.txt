# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 CommandPrompt-Wang

project(audio_mixer_test LANGUAGES CXX)
add_executable(audio_mixer_test main.cpp)
target_include_directories(audio_mixer_test PRIVATE ../..)
target_link_libraries(audio_mixer_test PRIVATE Qt6::Core)
set_target_properties(audio_mixer_test PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
add_test(NAME audio_mixer COMMAND audio_mixer_test)

add_executable(audio_output_probe EXCLUDE_FROM_ALL output.cpp ../../audio/audioplayer.cpp ../../app/logbus.cpp)
target_include_directories(audio_output_probe PRIVATE ../.. ../../app)
target_link_libraries(audio_output_probe PRIVATE Qt6::Core Qt6::Multimedia)
set_target_properties(audio_output_probe PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
