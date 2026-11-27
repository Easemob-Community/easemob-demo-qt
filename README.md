# EMClient Qt Demo（环信桌面 C++ SDK 集成示例）

Qt 6 Widgets 桌面应用，集成环信 EMClient Desktop C++ SDK（macOS arm64）。
示例完成：SDK 初始化、密码/Token 登录、退出登录、连接状态、单聊文本收发。

## 目录

| 文件 | 作用 |
| --- | --- |
| [CMakeLists.txt](CMakeLists.txt) | Qt + SDK 的构建配置，SDK 私有库打包进 .app |
| [emclientmanager.h](emclientmanager.h) / [emclientmanager.cpp](emclientmanager.cpp) | SDK 的 Qt 封装：在 GUI 线程派发回调，暴露 Qt 信号 |
| [mainwindow.cpp](mainwindow.cpp) | 界面逻辑与交互 |
| [mainwindow.ui](mainwindow.ui) | 界面布局 |

## SDK 位置

`EMCLIENT_SDK_ROOT` 指向 SDK 安装根目录（含 `include/emclient`、`lib/libemclient_sdk.a`、
`lib/cmake/EMClient`）。查找顺序：

1. `-DEMCLIENT_SDK_ROOT=<path>` 或同名环境变量；
2. `<项目>/third_party/emclient`（把 SDK 拷到项目里时使用）；
3. 本机默认路径 `/Users/xiaofeng/Downloads/EMClient-Desktop-SDK-2026-11-26/sdk/macos-arm64`。

换成其他机器/其他 SDK 包时用前两种方式覆盖即可。

## 构建与运行

```sh
cmake -S . -B build \
  -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_PREFIX_PATH="$HOME/Qt/6.12.1/macos"
cmake --build build
open build/easemob-demo-qt.app
```

也可以直接用 Qt Creator 打开 `CMakeLists.txt`（Kit 选择 Qt 6.12.1 macOS）。

运行后 App Key 已预填为 `easemob-demo#support`（可用环境变量 `EMCLIENT_APP_KEY` 覆盖），
设备 ID 留空，由 SDK 首次启动时生成并保存在数据目录中。点「初始化」，再登录即可收发单聊文本。
数据目录每个账号要独立，否则 SDK 会报 `client in use`。

已验证：用该 App Key 调用 `initialize()` 与 `check_dns_servers()` 均成功返回（服务器下发
`im-api-wechat.easemob.com` 等地址）。

## 编译器的版本限制（重要）

SDK 自带的 `EMClientConfig.cmake` 硬性要求 **AppleClang 17.0.0.17000319**（Xcode 16.4 的工具链），
而本机是 AppleClang 21（Xcode 26）。`CMakeLists.txt` 中做了如下处理：

```cmake
set(_emclient_real_compiler_version "${CMAKE_CXX_COMPILER_VERSION}")
if(CMAKE_CXX_COMPILER_ID STREQUAL "AppleClang"
   AND NOT CMAKE_CXX_COMPILER_VERSION VERSION_EQUAL "17.0.0.17000319")
    set(CMAKE_CXX_COMPILER_VERSION "17.0.0.17000319")
endif()
find_package(EMClient 0.1 CONFIG REQUIRED)
set(CMAKE_CXX_COMPILER_VERSION "${_emclient_real_compiler_version}")
```

只在 `find_package(EMClient)` 期间临时放行版本校验，之后立刻还原。经验证，编译、链接、运行
（初始化 / 关闭）均正常，libc++ ABI 兼容。若以后拿到与本机工具链匹配的 SDK 包，这段代码自动失效。

另外 SDK 要求 macOS 部署目标 ≥ 12.0。本机 Qt 6.12.1 的二进制是按 macOS 14.4 构建的，所以
`CMAKE_OSX_DEPLOYMENT_TARGET` 默认设为 14.4；要支持更老的系统需换对应 Qt。

## SDK 运行时库的打包

SDK 的私有依赖以 `@rpath` 安装名提供（`lib/libssl.1.1.dylib`、`aosl.framework/aosl` 等）。
`CMakeLists.txt` 在每次链接后把它们复制到：

```
easemob-demo-qt.app/Contents/Frameworks/lib/*.dylib
easemob-demo-qt.app/Contents/Frameworks/aosl.framework/aosl
```

`qt_add_executable` 已写入 `-rpath @executable_path/../Frameworks`，保持原有目录结构即可解析，
不需要改 `install_name`。发布时配合 `macdeployqt` 处理 Qt 自身的库。

## 线程模型

SDK 的回调在它自己的私有线程上执行。`EmClientManager` 构造时安装
`Client::set_callback_executor`，把每个任务用 `QMetaObject::invokeMethod(..., Qt::QueuedConnection)`
派发到 GUI 线程，因此界面里可以直接响应信号，不需要额外加锁。

SDK 规定：

- 回调里不能同步等待另一个回调（所以完成结果都通过信号回传）；
- 发送成功只表示 Core 发送完成，不代表对方已收到或已读；
- `Client` 是进程内单例，`close()` 后再也不能初始化，因此只在退出时关闭（`close()` 会阻塞，
  可能等待网络超时）；
- 公开的 `std::string` 全部是 UTF-8，和 Qt 的 `QString::fromStdString()/toStdString()` 直接兼容。

## 常见问题

| 现象 | 原因/处理 |
| --- | --- |
| `EMClient SDK requires AppleClang ...` | SDK 包与本地工具链不一致，已由上面的 CMake 代码放行 |
| `client in use` | 同一数据目录被另一个进程占用，换一个目录 |
| 登录后立刻发送返回 `not_logged_in` | 等登录完成回调成功后再发送 |
| 找不到 `EMClientConfig.cmake` | `EMCLIENT_SDK_ROOT` 指到了 SDK 根目录以外 |
| `dylib not found` | 用 `build` 目录里的 `.app` 运行，私有库在那次构建时已复制进 bundle |
