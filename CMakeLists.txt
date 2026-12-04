cmake_minimum_required(VERSION 3.24)

file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" _default_version LIMIT_COUNT 1)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION")
if(NOT DEFINED FNT_CREATOR_VERSION)
    set(FNT_CREATOR_VERSION "${_default_version}")
endif()
if(NOT FNT_CREATOR_VERSION MATCHES "^(0|[1-9][0-9]*)\\.(0|[1-9][0-9]*)\\.(0|[1-9][0-9]*)$")
    message(FATAL_ERROR "Invalid FNT_CREATOR_VERSION: ${FNT_CREATOR_VERSION}")
endif()
project(fnt_creator VERSION ${FNT_CREATOR_VERSION} LANGUAGES C CXX)
configure_file(cmake/Version.h.in generated/Version.h @ONLY)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# 预编译 skia 使用静态 CRT (/MT, Release)，所有目标必须一致，Debug 也不能用 /MTd
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")

set(OutBinDir ${CMAKE_BINARY_DIR}/Bin)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${OutBinDir}/$<CONFIG>")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${OutBinDir}/$<CONFIG>")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${OutBinDir}/$<CONFIG>")
set(CMAKE_VS_DEBUGGER_WORKING_DIRECTORY "${OutBinDir}/$<CONFIG>")

# ---- 第三方库 ----
# asyncplusplus 的 cmake_minimum_required 太旧，CMake 4 需要这个才能配置
set(CMAKE_POLICY_VERSION_MINIMUM 3.5)

# glfw
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
# 使用上面设置的 CMAKE_MSVC_RUNTIME_LIBRARY，而不是 glfw 自己的设置
set(USE_MSVC_RUNTIME_LIBRARY_DLL ON CACHE BOOL "" FORCE)
# Linux 默认只编译 X11 后端（Wayland 桌面通过 XWayland 运行），需要时可 -DGLFW_BUILD_WAYLAND=ON
set(GLFW_BUILD_WAYLAND OFF CACHE BOOL "Build support for Wayland")
add_subdirectory(3rd/glfw)

# asyncplusplus 编译为静态库，生成的程序不依赖额外的动态库
set(BUILD_SHARED_LIBS OFF)
add_subdirectory(3rd/asyncplusplus)
# asyncplusplus 在非 MSVC 下硬编码了 -std=c++11，但 task.h 已改为使用 C++17 的 std::invoke_result_t
get_target_property(_async_opts Async++ COMPILE_OPTIONS)
if(_async_opts)
    list(REMOVE_ITEM _async_opts -std=c++11)
    set_target_properties(Async++ PROPERTIES COMPILE_OPTIONS "${_async_opts}")
endif()

# skia（构建时自动下载预编译包）
include(cmake/Skia.cmake)

# ---- vendors ----
set(VENDORS_SOURCES
    3rd/glad/src/glad.c
    3rd/imgui/imgui.cpp
    3rd/imgui/imgui_demo.cpp
    3rd/imgui/imgui_draw.cpp
    3rd/imgui/imgui_tables.cpp
    3rd/imgui/imgui_widgets.cpp
    3rd/imgui/backends/imgui_impl_glfw.cpp
    3rd/imgui/backends/imgui_impl_opengl3.cpp
    3rd/imgui/misc/cpp/imgui_stdlib.cpp
)
source_group("vendors" FILES ${VENDORS_SOURCES})

############################################# fnt_creator #############################################
set(APP_NAME fnt_creator)

file(GLOB APP_SOURCES CONFIGURE_DEPENDS
    apps/fnt_creator/*.h
    apps/fnt_creator/*.cpp
)

add_executable(${APP_NAME} ${APP_SOURCES} ${VENDORS_SOURCES})

# 输入、剪贴板和字体图集统一使用完整 Unicode 码点（包括 Emoji）。
target_compile_definitions(${APP_NAME} PRIVATE IMGUI_USE_WCHAR32)

target_include_directories(${APP_NAME} PRIVATE
    "${CMAKE_CURRENT_BINARY_DIR}/generated"
    3rd/glad/include/
    3rd/glm/
    3rd/stb/
    3rd/imgui/
    3rd/imgui/backends/
    3rd/imgui/misc/cpp/
)

target_link_libraries(${APP_NAME} PRIVATE glfw skia Async++)

if(MSVC)
    target_compile_options(${APP_NAME} PRIVATE /W4 /utf-8)
else()
    target_compile_options(${APP_NAME} PRIVATE -Wall -Wextra)
endif()

set_target_properties(${APP_NAME} PROPERTIES
    FOLDER "apps"
)

# 可编辑的预设示例及用户预设：二进制目录下的 resources/presets/
add_custom_command(TARGET ${APP_NAME} POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${CMAKE_CURRENT_SOURCE_DIR}/resources/presets
        $<TARGET_FILE_DIR:${APP_NAME}>/resources/presets
)

# Editor UI language resources. Add a JSON file under resources/locales/ to
# make it available from the packaged executable without changing C++ code.
add_custom_command(TARGET ${APP_NAME} POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${CMAKE_CURRENT_SOURCE_DIR}/resources/locales
        $<TARGET_FILE_DIR:${APP_NAME}>/locales
)

option(FNT_CREATOR_BUILD_TESTS "Build headless editor and font regression tests" OFF)
if(FNT_CREATOR_BUILD_TESTS)
    enable_testing()
    # JSON Unicode decoding is independent of Skia and GUI dependencies.
    add_executable(fnt_json_unicode_tests tools/test_json_unicode.cpp)
    target_include_directories(fnt_json_unicode_tests PRIVATE apps/fnt_creator)
    if(MSVC)
        target_compile_options(fnt_json_unicode_tests PRIVATE /utf-8)
    endif()
    add_test(NAME json_unicode COMMAND fnt_json_unicode_tests)

    add_executable(fnt_unicode_tests
        tools/test_unicode_input.cpp
        apps/fnt_creator/UiFont.cpp
        3rd/imgui/imgui.cpp
        3rd/imgui/imgui_draw.cpp
        3rd/imgui/imgui_tables.cpp
        3rd/imgui/imgui_widgets.cpp
        3rd/imgui/misc/cpp/imgui_stdlib.cpp
    )
    target_include_directories(fnt_unicode_tests PRIVATE
        apps/fnt_creator 3rd/imgui 3rd/imgui/misc/cpp)
    target_compile_definitions(fnt_unicode_tests PRIVATE IMGUI_USE_WCHAR32)
    target_link_libraries(fnt_unicode_tests PRIVATE skia)
    if(MSVC)
        target_compile_options(fnt_unicode_tests PRIVATE /utf-8)
    endif()
    add_test(NAME unicode_input COMMAND fnt_unicode_tests)

    add_executable(fnt_effect_composer_tests
        tools/test_effect_composer.cpp
        apps/fnt_creator/EffectComposer.cpp
    )
    target_include_directories(fnt_effect_composer_tests PRIVATE apps/fnt_creator)
    target_link_libraries(fnt_effect_composer_tests PRIVATE skia)
    if(MSVC)
        target_compile_options(fnt_effect_composer_tests PRIVATE /utf-8)
    endif()
    add_test(NAME effect_composer COMMAND fnt_effect_composer_tests)

    add_executable(fnt_effect_preset_tests
        tools/test_effect_preset.cpp
        apps/fnt_creator/BuiltinPresets.cpp
    )
    target_include_directories(fnt_effect_preset_tests PRIVATE apps/fnt_creator)
    target_link_libraries(fnt_effect_preset_tests PRIVATE skia)
    if(MSVC)
        target_compile_options(fnt_effect_preset_tests PRIVATE /utf-8)
    endif()
    add_test(NAME effect_preset COMMAND fnt_effect_preset_tests)

    add_executable(fnt_label_preview_tests
        tools/test_label_preview.cpp
        apps/fnt_creator/LabelPreview.cpp
    )
    target_include_directories(fnt_label_preview_tests PRIVATE apps/fnt_creator)
    if(MSVC)
        target_compile_options(fnt_label_preview_tests PRIVATE /utf-8)
    endif()
    add_test(NAME label_preview COMMAND fnt_label_preview_tests)

    add_executable(fnt_export_order_tests
        tools/test_export_order.cpp
        apps/fnt_creator/FntGen.cpp
        apps/fnt_creator/FontResolver.cpp
        apps/fnt_creator/TextSource.cpp
        apps/fnt_creator/Utils.cpp
        apps/fnt_creator/Clock.cpp
        3rd/glad/src/glad.c
    )
    target_include_directories(fnt_export_order_tests PRIVATE
        apps/fnt_creator 3rd/glad/include)
    target_link_libraries(fnt_export_order_tests PRIVATE glfw skia)
    if(MSVC)
        target_compile_options(fnt_export_order_tests PRIVATE /utf-8)
    endif()
    add_test(NAME export_order COMMAND fnt_export_order_tests
        ${CMAKE_CURRENT_SOURCE_DIR}/example/montserrat_bold.ttf)

    add_executable(fnt_text_source_tests
        tools/test_text_sources.cpp
        apps/fnt_creator/FntGen.cpp
        apps/fnt_creator/FontResolver.cpp
        apps/fnt_creator/TextSource.cpp
        apps/fnt_creator/Utils.cpp
        apps/fnt_creator/Clock.cpp
        3rd/glad/src/glad.c
    )
    target_include_directories(fnt_text_source_tests PRIVATE
        apps/fnt_creator 3rd/glad/include)
    target_link_libraries(fnt_text_source_tests PRIVATE glfw skia)
    if(MSVC)
        target_compile_options(fnt_text_source_tests PRIVATE /utf-8)
    endif()
    add_test(NAME text_sources COMMAND fnt_text_source_tests
        ${CMAKE_CURRENT_SOURCE_DIR}/example/montserrat_bold.ttf)

    add_executable(fnt_font_tools_tests
        tools/test_font_tools.cpp
        apps/fnt_creator/FontTools.cpp
        apps/fnt_creator/FontResolver.cpp
        apps/fnt_creator/FntGen.cpp
        apps/fnt_creator/TextSource.cpp
        apps/fnt_creator/Utils.cpp
        apps/fnt_creator/Clock.cpp
        3rd/glad/src/glad.c
    )
    target_include_directories(fnt_font_tools_tests PRIVATE
        apps/fnt_creator 3rd/glad/include)
    target_link_libraries(fnt_font_tools_tests PRIVATE glfw skia)
    if(MSVC)
        target_compile_options(fnt_font_tools_tests PRIVATE /utf-8)
    endif()
    add_test(NAME font_tools COMMAND fnt_font_tools_tests
        ${CMAKE_CURRENT_SOURCE_DIR}/example/montserrat_bold.ttf)

    add_executable(fnt_extra_tools_tests tools/test_extra_tools.cpp)
    target_include_directories(fnt_extra_tools_tests PRIVATE apps/fnt_creator)
    if(MSVC)
        target_compile_options(fnt_extra_tools_tests PRIVATE /utf-8)
    endif()
    add_test(NAME extra_tools COMMAND fnt_extra_tools_tests)

    add_executable(fnt_project_diagnostics_tests
        tools/test_project_diagnostics.cpp
        apps/fnt_creator/ProjectDiagnostics.cpp
        apps/fnt_creator/FontResolver.cpp
        apps/fnt_creator/TextSource.cpp
        apps/fnt_creator/Utils.cpp
        apps/fnt_creator/FntGen.cpp
        apps/fnt_creator/Clock.cpp
        3rd/glad/src/glad.c
    )
    target_include_directories(fnt_project_diagnostics_tests PRIVATE
        apps/fnt_creator 3rd/glad/include)
    target_link_libraries(fnt_project_diagnostics_tests PRIVATE glfw skia)
    if(MSVC)
        target_compile_options(fnt_project_diagnostics_tests PRIVATE /utf-8)
    endif()
    add_test(NAME project_diagnostics COMMAND fnt_project_diagnostics_tests
        ${CMAKE_CURRENT_SOURCE_DIR}/example/montserrat_bold.ttf)

    find_package(Python3 COMPONENTS Interpreter QUIET)
    if(Python3_Interpreter_FOUND)
        add_test(NAME release_pipeline
            COMMAND ${Python3_EXECUTABLE} -m unittest discover -s ${CMAKE_CURRENT_SOURCE_DIR}/tools -p test_release.py)
        set_tests_properties(release_pipeline PROPERTIES ENVIRONMENT "PYTHONDONTWRITEBYTECODE=1")
        add_test(NAME text_source_cli
            COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/test_text_source_cli.py
                $<TARGET_FILE:fnt_creator>)
        set_tests_properties(text_source_cli PROPERTIES ENVIRONMENT "PYTHONDONTWRITEBYTECODE=1")
        add_test(NAME examples
            COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/test_examples.py
                $<TARGET_FILE:fnt_creator>)
        set_tests_properties(examples PROPERTIES
            ENVIRONMENT "PYTHONDONTWRITEBYTECODE=1" TIMEOUT 180)
        add_test(NAME effect_presets
            COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/test_effect_presets.py)
        set_tests_properties(effect_presets PROPERTIES ENVIRONMENT "PYTHONDONTWRITEBYTECODE=1")
    endif()
endif()
