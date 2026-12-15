cmake_minimum_required(VERSION 3.24)

# EMClient 桌面 SDK 要求 macOS >= 12.0。下面的默认值与本机安装的 Qt 6.12
# 二进制包匹配（该包基于 macOS 14.4 构建）；只有在换用支持更老系统的 Qt
# 构建时才调低它。
if(APPLE AND NOT DEFINED CMAKE_OSX_DEPLOYMENT_TARGET)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "14.4" CACHE STRING "Minimum macOS deployment target")
endif()

project(easemob-demo-qt LANGUAGES CXX)

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Widgets Svg)
find_package(Threads REQUIRED)

qt_standard_project_setup()

# ---------------------------------------------------------------------------
# EMClient 桌面 C++ SDK（macOS arm64 包）
# ---------------------------------------------------------------------------
# EMCLIENT_SDK_ROOT 必须指向 SDK 安装根目录，即包含 include/emclient、
# lib/libemclient_sdk.a 和 lib/cmake/EMClient 的目录。
#
# 解析顺序：
#   1. 命令行传入 -DEMCLIENT_SDK_ROOT=<路径>，或在环境中导出 EMCLIENT_SDK_ROOT。
#   2. <项目>/sdk/macos-arm64（项目内置 SDK，默认使用）。
#   3. <项目>/third_party/emclient（旧位置，兼容保留）。
# ---------------------------------------------------------------------------
if(NOT EMCLIENT_SDK_ROOT AND DEFINED ENV{EMCLIENT_SDK_ROOT})
    set(EMCLIENT_SDK_ROOT "$ENV{EMCLIENT_SDK_ROOT}")
endif()
if(NOT EMCLIENT_SDK_ROOT)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/sdk/macos-arm64/lib/cmake/EMClient/EMClientConfig.cmake")
        set(EMCLIENT_SDK_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/sdk/macos-arm64")
    elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/emclient/lib/cmake/EMClient/EMClientConfig.cmake")
        set(EMCLIENT_SDK_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/third_party/emclient")
    endif()
endif()
set(EMCLIENT_SDK_ROOT "${EMCLIENT_SDK_ROOT}" CACHE PATH "EMClient Desktop C++ SDK install root")

if(NOT EXISTS "${EMCLIENT_SDK_ROOT}/lib/cmake/EMClient/EMClientConfig.cmake")
    message(FATAL_ERROR
        "EMClient SDK not found at '${EMCLIENT_SDK_ROOT}'.\n"
        "Pass -DEMCLIENT_SDK_ROOT=<sdk-root> or place the SDK in third_party/emclient.")
endif()

list(PREPEND CMAKE_PREFIX_PATH "${EMCLIENT_SDK_ROOT}")

# 随包附带的 EMClientConfig.cmake 锁定了打包时使用的具体 AppleClang 版本
# （AppleClang 17.0.0.17000319）。更新的 AppleClang 版本在 libc++/C++17 上
# 是 ABI 兼容的，因此仅在 find_package() 期间临时放宽该限制。如果存在与本地
# 工具链匹配的包，优先使用它，此段代码就成为空操作。
set(_emclient_real_compiler_version "${CMAKE_CXX_COMPILER_VERSION}")
if(CMAKE_CXX_COMPILER_ID STREQUAL "AppleClang"
   AND NOT CMAKE_CXX_COMPILER_VERSION VERSION_EQUAL "17.0.0.17000319")
    message(STATUS "EMClient SDK: allowing AppleClang ${CMAKE_CXX_COMPILER_VERSION} "
                   "(the package pins AppleClang 17.0.0.17000319)")
    set(CMAKE_CXX_COMPILER_VERSION "17.0.0.17000319")
endif()
find_package(EMClient 0.1 CONFIG REQUIRED)
set(CMAKE_CXX_COMPILER_VERSION "${_emclient_real_compiler_version}")
unset(_emclient_real_compiler_version)

qt_add_executable(easemob-demo-qt
    WIN32 MACOSX_BUNDLE
    main.cpp
    loginwindow.cpp
    loginwindow.h
    mainwindow.cpp
    mainwindow.h
    conversationpanel.cpp
    conversationpanel.h
    chatpanel.cpp
    chatpanel.h
    composerwidget.cpp
    composerwidget.h
    contactspanel.cpp
    contactspanel.h
    uihelpers.cpp
    uihelpers.h
    appstyle.h
    emclientmanager.cpp
    emclientmanager.h
)

# 登录页资源（logo.svg / title.svg / hero.png / check.svg）。BASE 保留磁盘上的
# 相对路径，因此资源以 :/login/resources/login/... 的形式解析。
qt_add_resources(easemob-demo-qt "login_assets"
    PREFIX "/login"
    BASE "${CMAKE_CURRENT_SOURCE_DIR}"
    FILES
        resources/login/logo.svg
        resources/login/title.svg
        resources/login/hero.png
        resources/login/check.svg
)

# 主界面导航与状态图标（黑色描边 SVG，运行时按选中态重新着色）。
qt_add_resources(easemob-demo-qt "ui_icons"
    PREFIX "/icons"
    BASE "${CMAKE_CURRENT_SOURCE_DIR}"
    FILES
        resources/icons/chat.svg
        resources/icons/contacts.svg
        resources/icons/settings.svg
        resources/icons/logout.svg
        resources/icons/empty_chat.svg
        resources/icons/emoji.svg
        resources/icons/image.svg
        resources/icons/video.svg
        resources/icons/file.svg
        resources/icons/mic.svg
)

target_compile_features(easemob-demo-qt PRIVATE cxx_std_17)
set_target_properties(easemob-demo-qt PROPERTIES CXX_EXTENSIONS OFF)

target_link_libraries(easemob-demo-qt
    PRIVATE
        Qt::Core
        Qt::Widgets
        Qt::Svg
        EMClient::SDK
        Threads::Threads
)

# SDK 附带的私有动态库使用 @rpath 安装名（lib/libssl.1.1.dylib、
# aosl.framework/aosl 等）。把它们拷进 .app 包，使构建出的应用在没有 SDK
# 检出目录的机器上也能运行。qt_add_executable 已经添加了
# "@executable_path/../Frameworks" rpath，因此下面的目录布局可以直接解析。
if(APPLE AND EMCLIENT_SDK_ROOT)
    set(_emclient_private_dir "${EMCLIENT_SDK_ROOT}/lib/emclient/private")
    if(EXISTS "${_emclient_private_dir}")
        add_custom_command(TARGET easemob-demo-qt POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_directory
                    "${_emclient_private_dir}/lib"
                    "$<TARGET_BUNDLE_CONTENT_DIR:easemob-demo-qt>/Frameworks/lib"
            COMMAND ${CMAKE_COMMAND} -E copy_directory
                    "${_emclient_private_dir}/aosl.framework"
                    "$<TARGET_BUNDLE_CONTENT_DIR:easemob-demo-qt>/Frameworks/aosl.framework"
            COMMENT "Bundling EMClient runtime libraries into the app bundle"
            VERBATIM)
    endif()
endif()

# macOS 的「文件与文件夹」隐私授权（TCC）按应用代码签名识别。CMake 默认给
# arm64 打的是 ad-hoc 签名，每次构建签名都会变化，系统会把它当成新应用，
# 导致「允许访问下载文件夹」等授权失效、反复弹窗。
# 设置 MACOS_CODE_SIGN_IDENTITY（例如 "Developer ID Application: xxx" 或钥匙串
# 里自签名证书的名称）后，构建结束会用它重新签名，授权即可跨构建保留：
#   cmake -S . -B build -DMACOS_CODE_SIGN_IDENTITY="Easemob Dev"
set(MACOS_CODE_SIGN_IDENTITY "" CACHE STRING
    "macOS 代码签名标识；留空则使用 CMake 默认的 ad-hoc 签名（每次构建会重置系统授权）")
if(APPLE AND MACOS_CODE_SIGN_IDENTITY)
    add_custom_command(TARGET easemob-demo-qt POST_BUILD
        COMMAND codesign --force --deep --sign "${MACOS_CODE_SIGN_IDENTITY}"
                "$<TARGET_BUNDLE_DIR:easemob-demo-qt>"
        COMMENT "Signing app bundle with: ${MACOS_CODE_SIGN_IDENTITY}"
        VERBATIM)
endif()

install(TARGETS easemob-demo-qt
    BUNDLE DESTINATION .
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
)

qt_generate_deploy_app_script(
    TARGET easemob-demo-qt
    OUTPUT_SCRIPT deploy_script
    NO_UNSUPPORTED_PLATFORM_ERROR
)
install(SCRIPT ${deploy_script})
