cmake_minimum_required(VERSION 3.24)

# The EMClient Desktop SDK requires macOS >= 12.0. The default below matches
# the Qt 6.12 binaries installed on this machine (built for macOS 14.4); lower
# it only together with a Qt build that supports that older system.
if(APPLE AND NOT DEFINED CMAKE_OSX_DEPLOYMENT_TARGET)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "14.4" CACHE STRING "Minimum macOS deployment target")
endif()

project(easemob-demo-qt LANGUAGES CXX)

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Widgets)
find_package(Threads REQUIRED)

qt_standard_project_setup()

# ---------------------------------------------------------------------------
# EMClient Desktop C++ SDK (macOS arm64 package)
# ---------------------------------------------------------------------------
# EMCLIENT_SDK_ROOT must point at the SDK install root, i.e. the directory that
# contains include/emclient, lib/libemclient_sdk.a and lib/cmake/EMClient.
#
# Resolution order:
#   1. -DEMCLIENT_SDK_ROOT=<path> on the command line, or EMCLIENT_SDK_ROOT
#      exported in the environment.
#   2. <project>/third_party/emclient (vendor the SDK here if you prefer).
#   3. The path below (developer machine default).
# ---------------------------------------------------------------------------
if(NOT EMCLIENT_SDK_ROOT AND DEFINED ENV{EMCLIENT_SDK_ROOT})
    set(EMCLIENT_SDK_ROOT "$ENV{EMCLIENT_SDK_ROOT}")
endif()
if(NOT EMCLIENT_SDK_ROOT)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/emclient/lib/cmake/EMClient/EMClientConfig.cmake")
        set(EMCLIENT_SDK_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/third_party/emclient")
    else()
        set(EMCLIENT_SDK_ROOT "/Users/xiaofeng/Downloads/EMClient-Desktop-SDK-2026-11-26/sdk/macos-arm64")
    endif()
endif()
set(EMCLIENT_SDK_ROOT "${EMCLIENT_SDK_ROOT}" CACHE PATH "EMClient Desktop C++ SDK install root")

if(NOT EXISTS "${EMCLIENT_SDK_ROOT}/lib/cmake/EMClient/EMClientConfig.cmake")
    message(FATAL_ERROR
        "EMClient SDK not found at '${EMCLIENT_SDK_ROOT}'.\n"
        "Pass -DEMCLIENT_SDK_ROOT=<sdk-root> or place the SDK in third_party/emclient.")
endif()

list(PREPEND CMAKE_PREFIX_PATH "${EMCLIENT_SDK_ROOT}")

# The shipped EMClientConfig.cmake pins the exact AppleClang build the package
# was produced with (AppleClang 17.0.0.17000319). Newer AppleClang releases are
# ABI compatible for libc++/C++17, so relax the guard for the duration of
# find_package() only. If a package matching the local toolchain is available,
# prefer it and this block becomes a no-op.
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
    mainwindow.cpp
    mainwindow.h
    mainwindow.ui
    emclientmanager.cpp
    emclientmanager.h
)

target_compile_features(easemob-demo-qt PRIVATE cxx_std_17)
set_target_properties(easemob-demo-qt PROPERTIES CXX_EXTENSIONS OFF)

target_link_libraries(easemob-demo-qt
    PRIVATE
        Qt::Core
        Qt::Widgets
        EMClient::SDK
        Threads::Threads
)

# The SDK ships private dylibs with @rpath install names (lib/libssl.1.1.dylib,
# aosl.framework/aosl, ...). Copy them into the .app bundle so a built bundle
# runs even without the SDK checkout present. qt_add_executable already adds
# the "@executable_path/../Frameworks" rpath, so the layout below resolves.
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
