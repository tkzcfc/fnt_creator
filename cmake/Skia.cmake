# 下载并配置预编译的 Skia (JetBrains skia-pack, Skia milestone 116)
# https://github.com/JetBrains/skia-pack/releases
#
# 默认在配置阶段自动下载对应平台的 Release 包。
# 离线或使用自己编译的 skia 时，可以指定解压后的目录:
#   cmake -DSKIA_DIR=/path/to/skia ..
# 该目录需包含 include/ 和 out/Release-<os>-<arch>/

include(FetchContent)

set(SKIA_VERSION "m116-47d3027-1" CACHE STRING "skia-pack release tag")
set(SKIA_DIR "" CACHE PATH "已解压的 skia-pack 目录（留空则自动下载）")

# ---- 平台/架构 ----
if(WIN32)
    set(_skia_os windows)
elseif(APPLE)
    set(_skia_os macos)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set(_skia_os linux)
else()
    message(FATAL_ERROR "Unsupported platform: ${CMAKE_SYSTEM_NAME}")
endif()

if(MSVC AND CMAKE_CXX_COMPILER_ARCHITECTURE_ID)
    set(_skia_proc "${CMAKE_CXX_COMPILER_ARCHITECTURE_ID}")
elseif(APPLE AND CMAKE_OSX_ARCHITECTURES)
    list(LENGTH CMAKE_OSX_ARCHITECTURES _n)
    if(_n GREATER 1)
        message(FATAL_ERROR "skia-pack 不提供 universal 包，请只指定一个 CMAKE_OSX_ARCHITECTURES (x86_64 或 arm64)")
    endif()
    set(_skia_proc "${CMAKE_OSX_ARCHITECTURES}")
else()
    set(_skia_proc "${CMAKE_SYSTEM_PROCESSOR}")
endif()
string(TOLOWER "${_skia_proc}" _skia_proc)
if(_skia_proc MATCHES "^(x86_64|amd64|x64)$")
    set(_skia_arch x64)
elseif(_skia_proc MATCHES "^(aarch64|arm64)$")
    set(_skia_arch arm64)
else()
    message(FATAL_ERROR "Unsupported architecture: ${_skia_proc}")
endif()

set(_skia_platform "${_skia_os}-Release-${_skia_arch}")

# ---- 下载 ----
if(NOT SKIA_DIR)
    # SHA256 of Skia-${SKIA_VERSION}-<platform>.zip
    set(_skia_hash_windows-Release-x64   e4b0d2b31e989486fc045d7c794b166d426c327eac0639ae38c90e787ff654f5)
    set(_skia_hash_windows-Release-arm64 54e3ca53af62cbed5004274cf14908b7da6230a435d1a0967889b4f19ce6e317)
    set(_skia_hash_linux-Release-x64     87ed0dd75e91592a4a9ea57816b45eb840ff653b539fa907e67640b241ff33a8)
    set(_skia_hash_linux-Release-arm64   e1b7c8f891979afc91a39d137b478d910a19df5ac750fc26141259e1b8b0c194)
    set(_skia_hash_macos-Release-x64     22f6e4048b6b805083f271b444634f3d8c31a9e4f0d3f3eead9f631c33831e06)
    set(_skia_hash_macos-Release-arm64   7afa86bd5eeda5d5a73352184da7f9d9f8bdedad27112a339d0b0e649ffa73bf)

    set(_skia_url "https://github.com/JetBrains/skia-pack/releases/download/${SKIA_VERSION}/Skia-${SKIA_VERSION}-${_skia_platform}.zip")
    if(SKIA_VERSION STREQUAL "m116-47d3027-1")
        set(_skia_hash URL_HASH SHA256=${_skia_hash_${_skia_platform}})
    else()
        set(_skia_hash "")
    endif()

    message(STATUS "Skia: ${_skia_url}")
    FetchContent_Declare(skia_pack
        URL ${_skia_url}
        ${_skia_hash}
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    )
    FetchContent_GetProperties(skia_pack)
    if(NOT skia_pack_POPULATED)
        if(POLICY CMP0169)
            cmake_policy(SET CMP0169 OLD) # 允许单独调用 FetchContent_Populate
        endif()
        FetchContent_Populate(skia_pack)
    endif()
    set(SKIA_DIR "${skia_pack_SOURCE_DIR}")
endif()

set(_skia_lib_dir "${SKIA_DIR}/out/Release-${_skia_os}-${_skia_arch}")
if(NOT EXISTS "${SKIA_DIR}/include/core/SkCanvas.h" OR NOT EXISTS "${_skia_lib_dir}")
    message(FATAL_ERROR "Invalid SKIA_DIR: ${SKIA_DIR} (需要 include/ 和 out/Release-${_skia_os}-${_skia_arch}/)")
endif()
message(STATUS "Skia dir: ${SKIA_DIR}")

# ---- 目标 ----
if(WIN32)
    set(_p "")
    set(_s ".lib")
else()
    set(_p "lib")
    set(_s ".a")
endif()

# skia 及其依赖的第三方静态库（顺序：使用者在前）
set(_skia_libs)
foreach(_name skia freetype2 harfbuzz png jpeg webp webp_sse41 expat wuffs skcms zlib dng_sdk piex)
    foreach(_cand "${_p}${_name}${_s}" "lib${_name}${_s}")
        if(EXISTS "${_skia_lib_dir}/${_cand}")
            list(APPEND _skia_libs "${_skia_lib_dir}/${_cand}")
            break()
        endif()
    endforeach()
endforeach()

add_library(skia INTERFACE)
# 作为 SYSTEM 头文件引入，避免 skia 头文件产生编译警告
target_include_directories(skia SYSTEM INTERFACE "${SKIA_DIR}")

# 必须与预编译库编译时的公共宏保持一致，否则结构体布局可能不同
target_compile_definitions(skia INTERFACE
    SK_RELEASE      # 预编译包是 Release，Debug 构建时也不能定义 SK_DEBUG
    SK_GANESH
    SK_GL
)
if(_skia_os STREQUAL "linux")
    target_compile_definitions(skia INTERFACE SK_R32_SHIFT=16)
    if(_skia_arch STREQUAL "arm64")
        # linux arm64 包使用 skia_gl_standard="gles"
        target_compile_definitions(skia INTERFACE SK_ASSUME_GL_ES=1)
    endif()
elseif(_skia_os STREQUAL "macos")
    target_compile_definitions(skia INTERFACE SK_ASSUME_GL=1 SK_METAL)
elseif(_skia_os STREQUAL "windows")
    # SK_DIRECT3D 会让 GrBackendSurface.h 包含 d3d12.h（进而包含 windows.h）
    target_compile_definitions(skia INTERFACE SK_DIRECT3D NOMINMAX WIN32_LEAN_AND_MEAN)
endif()

if(_skia_os STREQUAL "linux")
    find_package(Fontconfig REQUIRED)
    find_package(OpenGL REQUIRED)
    find_package(Threads REQUIRED)
    string(REPLACE ";" "," _skia_libs_csv "${_skia_libs}")
    target_link_libraries(skia INTERFACE
        "$<LINK_GROUP:RESCAN,${_skia_libs_csv}>"
        Fontconfig::Fontconfig OpenGL::GL Threads::Threads ${CMAKE_DL_LIBS})
elseif(_skia_os STREQUAL "macos")
    target_link_libraries(skia INTERFACE ${_skia_libs}
        "-framework AppKit" "-framework ApplicationServices"
        "-framework CoreFoundation" "-framework CoreGraphics" "-framework CoreText"
        "-framework Foundation" "-framework Metal" "-framework OpenGL" "-framework QuartzCore")
else()
    target_link_libraries(skia INTERFACE ${_skia_libs}
        opengl32 gdi32 user32 ole32 oleaut32 fontsub usp10 d3d12 dxgi d3dcompiler)
endif()
