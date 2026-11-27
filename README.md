# EMClient Qt Demo（环信桌面 C++ SDK 集成示例）

Qt 6 Widgets 桌面应用，集成环信 EMClient Desktop C++ SDK（macOS arm64）。
界面模仿 [easemob-demo-vue3](https://github.com/Easemob-Community/easemob-demo-vue3) Web 版风格。

当前已实现：

- **登录页**（[loginwindow.cpp](loginwindow.cpp)）：深蓝紫渐变背景 + 右上紫色光晕、
  白色 Logo、左侧主视觉插画、右侧玻璃拟态卡片（圆角、shimmer 线、渐变标题）。
  表单为 App Key + 用户名 + 密码，服务条款勾选校验。Web 版的手机号 + 短信验证码依赖
  其自有后端，桌面 SDK 无此能力，故按 SDK 能力改为用户名密码体系。
  **App Key 由客户输入并持久化到本地**（QSettings，macOS 为
  `~/Library/Preferences/com.easemob.easemob-demo-qt.plist`，启动时打印该路径），
  下次启动或退出登录回到登录页时自动回显；后续登录均使用本地保存的 App Key。
- **主页面**（[mainwindow.cpp](mainwindow.cpp)）：按 Web 版实际截图还原的 PC 布局——左侧 60px
  图标导航栏（头像+在线点、消息、通讯录、设置占位、退出登录），右侧灰底上并排「会话列表」
  与「聊天」两张白色圆角卡片。
  - 会话列表：标题 + ⊕ 发起单聊、筛选 chip（全部/未读/单聊/群组）、会话搜索框、单聊彩色首字
    头像、群聊紫色「群」头像、未读红点、选中浅蓝底、群聊预览带发送者（「黄总: …」）。
  - 聊天区：会话头部（名称 + 在线状态 + ⋯ 菜单）、居中时间分隔条（间隔 5 分钟以上才显示）、
    对方左侧灰气泡/自己右侧蓝气泡且均带头像、群聊显示发送者、Enter 发送 / Shift+Enter 换行、
    「对方正在输入…」提示（TypingBegin/TypingEnd）、发送失败红字标注、空状态与网页版一致。
  - 输入区工具条（对齐 Web 版）：**表情**（弹出面板插入 Unicode 表情）、**图片**、**视频**、
    **文件**、**语音**（选本地文件发送，桌面端暂未接入录音）。图片按 220px 等比显示，
  **GIF 用 QMovie 播放动画**（按文件内容探测动画格式，不依赖扩展名/is_gif 标记）；文件/视频/
  语音渲染为「图标 + 名称 + 大小/时长」卡片。**收到图片先显示「下载中…」占位卡片**，
  等附件下载成功的回调到达后再展示缩略图/原图；下载失败时回退显示已有缩略图，没有缩略图则
  显示「点击重试」，可手动重新下载。
  - 消息右键菜单：自己发送的消息可**撤回**，文本消息可**复制**；对方撤回后自动刷新。
  - **接收附件**：收到的图片/视频/语音/文件若本地没有文件，会自动下载（图片/视频下缩略图，
    文件/语音下完整文件），完成后自动刷新显示；点击图片或卡片用系统默认程序打开本地文件，
    未下载时点击会重新发起下载（失败后不会自动重试，避免死循环）。
  - 通讯录：好友列表（本地优先），点击好友直接发起单聊；设置页暂为占位。
  **会话列表与好友列表均采用「本地优先」**：先读本地数据库，本地为空时才请求服务器
  （服务器会话按页拉取，最多 5 页；好友一次性拉取全部）。

## 目录

| 文件 | 作用 |
| --- | --- |
| [CMakeLists.txt](CMakeLists.txt) | Qt + SDK 的构建配置，SDK 私有库打包进 .app |
| [emclientmanager.h](emclientmanager.h) / [emclientmanager.cpp](emclientmanager.cpp) | SDK 的 Qt 封装：在 GUI 线程派发回调；会话/好友/消息/附件/撤回接口 |
| [loginwindow.h](loginwindow.h) / [loginwindow.cpp](loginwindow.cpp) | 登录页（仿 Web 版样式），App Key 本地持久化 |
| [mainwindow.h](mainwindow.h) / [mainwindow.cpp](mainwindow.cpp) | 主窗口外壳：导航栏、页面栈，以及面板与 SDK 之间的协调 |
| [conversationpanel.h](conversationpanel.h) / [conversationpanel.cpp](conversationpanel.cpp) | 会话列表：筛选 chip、搜索、会话行与未读红点 |
| [chatpanel.h](chatpanel.h) / [chatpanel.cpp](chatpanel.cpp) | 聊天区：头部、消息渲染（文本/图片/附件卡片/时间分隔条）、消息操作 |
| [composerwidget.h](composerwidget.h) / [composerwidget.cpp](composerwidget.cpp) | 输入区：工具条（表情/图片/视频/文件/语音）、自动增高输入框 |
| [contactspanel.h](contactspanel.h) / [contactspanel.cpp](contactspanel.cpp) | 通讯录页：好友列表 |
| [uihelpers.h](uihelpers.h) / [uihelpers.cpp](uihelpers.cpp) | 共用工具：着色图标、头像、时间/大小格式化、气泡测量、可点击控件 |
| [appstyle.h](appstyle.h) | 全局 QSS（色值与 Web 版对齐） |
| [resources/login/](resources/login/) | 从 Web 版仓库复用的 Logo / 标题 SVG 与主视觉插画 |
| [resources/icons/](resources/icons/) | 主界面导航与输入区图标（运行时按状态着色） |

## 代码结构

主界面按功能拆分为独立组件，`MainWindow` 只做壳与协调：

- `ConversationPanel`、`ChatPanel`、`ComposerWidget`、`ContactsPanel` 是纯界面组件，
  不直接访问 SDK，通过信号把「发送 / 撤回 / 下载 / 刷新 / 退出登录」等意图交给 `MainWindow`；
- `MainWindow` 负责把它们与 `EmClientManager` 连接起来，并维护当前会话、未读清除、
  附件下载去重与失败重试等状态；
- `UiHelper` 提供图标着色、头像、时间/大小格式化、气泡测量与可点击控件；`appstyle.h` 统一 QSS。

## 页面流转

`main.cpp` 启动 `LoginWindow`；登录成功后创建并显示 `MainWindow`，隐藏登录页；
退出登录关闭 `MainWindow` 并回到登录页（`prepareForRelogin()` 回显本地保存的 App Key）。
`EmClientManager` 为两者共享：登录页调用 `loginWithPassword()` 时会先用
`~/Library/Application Support/com.easemob.qt.easemob-demo-qt/<用户名>` 作为数据目录
自动完成 SDK 初始化（设备 ID 留空，由 SDK 生成保存），再执行登录。
注意：SDK 的 `Client` 是进程内单例且 `close()` 不可逆，因此 App Key 在首次初始化后
即被绑定，更换 App Key 需要重启应用（界面会给出提示）。

主页面的数据流：`fetchConversations()` / `fetchContacts()` 都是**本地优先**——先查本地
数据库（`get_conversations` / `get_all_contacts`），本地为空时才请求服务器
（`fetch_conversations` 分页，`fetch_all_contacts_from_server` 一次性）；`on_conversation_list_updated`
监听回调触发 `conversationListChanged` 让界面重新拉取，好友变化由 `ContactListener` 触发
`contactsChanged`。打开会话时 `fetchMessages()` 加载本地历史，`markConversationRead()` 清未读；
发送走 `sendText` / `sendImage` / `sendVideo` / `sendFile` / `sendVoice`（会话 ID + 会话类型），
结果统一由 `messageSent` 回传（成功仅表示 Core 发送完成，不代表对方已收到）；
撤回走 `recallMessage`，结果由 `recalled` 回传。

调试截图：`EM_SHOT=/tmp/shot.png ./easemob-demo-qt` 会把登录页渲染保存为 PNG 后退出。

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

启动后直接进入登录页：在第一个输入框填写自己的 App Key（形如 `yourorg#yourapp`，
也可用环境变量 `EMCLIENT_APP_KEY` 预填），再输入用户名密码登录。App Key 会在点击登录时
保存到本地设置文件，下次启动或退出登录后自动回显；数据目录按用户名自动派生，
设备 ID 留空由 SDK 生成保存。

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
