#pragma once

#include <QList>
#include <QMetaType>
#include <QObject>
#include <QString>

#include <functional>
#include <memory>

// 一条聊天消息的界面层快照（由 emclient::Message 转换而来）。
struct ChatMessage {
    QString id;             // 消息 ID
    QString conversationId; // 所属会话 ID（单聊即对方用户名）
    QString from;           // 发送者用户名
    int chatType = 0;       // 0 单聊 / 1 群聊 / 2 聊天室（emclient::ChatType）
    // 消息体类型：text / image / video / voice / file / location /
    // command / custom / combined。
    QString kind = QStringLiteral("text");
    QString text;           // 文本内容；非文本消息为摘要
    QString commandAction;  // 命令消息的 action（如 TypingBegin）
    // ===== 附件信息（图片/视频/语音/文件） =====
    QString localPath;      // 本地路径（图片优先取缩略图路径）
    QString fileName;       // 附件显示名
    qint64 fileSize = -1;   // 附件大小（字节），-1 表示未知
    int imageWidth = 0;     // 图片/视频宽度
    int imageHeight = 0;    // 图片/视频高度
    int durationSeconds = 0;// 语音/视频时长（秒）
    bool isGif = false;     // 图片消息是否为 GIF（需要下载原图才能播放动画）
    bool localIsThumbnail = false; // 当前 localPath 是否只是缩略图（原图尚未下载）
    qint64 timestampMs = 0; // 消息时间戳（毫秒）
    bool outgoing = false;  // 是否本人发出
};

// 一个会话的界面层快照（由 emclient::Conversation 转换而来）。
struct ConversationInfo {
    QString id;                // 会话 ID
    int chatType = 0;          // 0 单聊 / 1 群聊 / 2 聊天室
    int unreadCount = 0;       // 未读消息数
    bool pinned = false;       // 是否置顶
    QString lastMessage;       // 最新一条消息的摘要
    QString lastFrom;          // 最新一条消息的发送者（群聊预览用）
    qint64 lastTimestampMs = 0;// 最新消息时间戳（毫秒）
};

// 一个好友的界面层快照（由 emclient::Contact 转换而来）。
struct ContactInfo {
    QString username;          // 用户名（好友 ID）
    QString remark;            // 本地备注，可能为空

    // 展示名称：有备注用备注，否则用用户名。
    QString displayName() const { return remark.isEmpty() ? username : remark; }
};

Q_DECLARE_METATYPE(ChatMessage)
Q_DECLARE_METATYPE(ConversationInfo)
Q_DECLARE_METATYPE(ContactInfo)

// 对 EMClient 桌面 C++ SDK（emclient::Client）的轻量 Qt 封装。
//
// SDK 在自己内部的线程上投递监听器事件和操作完成回调。本类安装了基于
// QMetaObject 的回调执行器，使下面的每个信号都在拥有本对象的线程
// （通常是 GUI 线程）上发射，因此可以直接操作界面控件。
class EmClientManager : public QObject
{
    Q_OBJECT

public:
    explicit EmClientManager(QObject *parent = nullptr);
    ~EmClientManager() override;

    bool isInitialized() const { return m_initialized; }
    bool isLoggedIn() const { return m_loggedIn; }

    // 仅做本地 SDK 初始化，不进行显式登录。Config::auto_login 默认开启：
    // SDK 会用上次登录持久化在 dataDir 中的凭据，在初始化期间自动登录，
    // 结果通过 initialized / autoLoginFinished 返回。
    // dataDir 必须可写且在多次启动之间保持稳定（自动登录凭据保存在其中），
    // 直接使用 dataRoot() 即可，不要再按账号分子目录。
    void initialize(const QString &appKey, const QString &dataDir, const QString &deviceId = QString());

    // 密码登录；useToken 为 true 时使用 Token 登录。
    void login(const QString &username, const QString &credential, bool useToken = false);
    void logout();

    // 应用级数据根目录（~/Library/Application Support/<应用名>）。每个账号
    // 在它下面使用独立的子目录。
    static QString dataRoot();

    // 登录页流程：先确保 SDK 已初始化（数据目录固定为 dataRoot()），
    // 再执行对应操作。结果通过 loginFinished / accountCreated 信号返回。
    void loginWithPassword(const QString &appKey, const QString &username, const QString &password);
    void createAccount(const QString &appKey, const QString &username, const QString &password);

    // 当前登录用户名；未登录时为空。
    QString currentUser() const;

    // ===== 主页（会话 / 好友 / 消息）接口，均为异步，结果通过信号返回 =====

    // 拉取会话列表：优先读本地数据库；本地为空时才请求服务器
    // （服务器按页拉取，最多 kMaxServerPages 页）。结果通过 conversationsLoaded 返回。
    void fetchConversations();

    // 拉取好友列表：优先读本地数据库；本地为空时才请求服务器。
    // 结果通过 contactsLoaded 返回。
    void fetchContacts();

    // 拉取会话最近 count 条本地消息（从最新一条往前取），
    // 结果通过 messagesLoaded 返回。
    void fetchMessages(const QString &conversationId, int chatType, int count = 50);

    // 清除会话未读数并发送已读回执；无需关心结果。
    void markConversationRead(const QString &conversationId, int chatType);

    // 发送文本消息；chatType 决定单聊 / 群聊 / 聊天室。
    // 最终结果通过 messageSent 返回（成功仅表示 Core 发送完成）。
    void sendText(const QString &conversationId, int chatType, const QString &text);

    // ===== 附件消息（对齐 Web 版输入框工具条的能力） =====
    // 发送图片，width/height 为原图尺寸（用于接收端排版）。
    void sendImage(const QString &conversationId, int chatType, const QString &path,
                   int width, int height);
    // 发送文件，displayName 为空时使用文件名，fileSize 传 -1 表示未知。
    void sendFile(const QString &conversationId, int chatType, const QString &path,
                  const QString &displayName, qint64 fileSize);
    // 发送视频（本地文件）。
    void sendVideo(const QString &conversationId, int chatType, const QString &path,
                   int durationSeconds = 0);
    // 发送语音（本地音频文件），durationSeconds 未知时传 0。
    void sendVoice(const QString &conversationId, int chatType, const QString &path,
                   int durationSeconds = 0);

    // 撤回消息（仅自己发送、且已在本地落库的消息可撤回）。
    // 结果通过 recalled 返回，成功时界面应重新加载消息。
    void recallMessage(const QString &messageId);

    // 下载消息附件（图片传 thumbnail=true 只下缩略图，文件/语音/视频传 false）。
    // 完成后 Core 会把本地路径写回消息，结果通过 attachmentDownloaded 返回。
    void downloadAttachment(const QString &messageId, bool thumbnail);

    // 关闭进程级 SDK 客户端（不可逆），由析构函数调用。
    // close() 是阻塞调用：可能等待 Core 的网络超时。
    void close();

signals:
    // 成功时 error 为空。
    void initialized(const QString &error);
    // SDK 初始化期间自动登录（Config::auto_login）的结果；
    // 仅当上次登录的凭据仍有效时 ok 为 true。
    void autoLoginFinished(bool ok, const QString &error);
    void loginFinished(bool ok, const QString &error);
    void logoutFinished(const QString &error);
    void accountCreated(bool ok, const QString &error);
    void connectionStateChanged(int state, const QString &detail);
    void sessionEnded(const QString &detail);

    // ===== 主页相关信号 =====
    // fetchConversations 的结果。
    void conversationsLoaded(const QList<ConversationInfo> &conversations);
    // SDK 通知本地会话列表发生变化（新消息、会话更新等），界面应重新拉取。
    void conversationListChanged();
    // fetchContacts 的结果。
    void contactsLoaded(const QList<ContactInfo> &contacts);
    // 好友关系发生变化（添加/删除/被同意等），界面应重新拉取。
    void contactsChanged();
    // fetchMessages 的结果。
    void messagesLoaded(const QString &conversationId, const QList<ChatMessage> &messages);
    // 收到新消息（普通消息与命令消息都会转成该结构）。
    void messageReceived(const ChatMessage &message);
    // 发送（文本 / 图片 / 视频 / 语音 / 文件）的最终结果；
    // 成功时 error 为空，messageId 为 Core 分配的消息 ID。
    void messageSent(const QString &conversationId, const QString &messageId, const QString &error);
    // 撤回结果；成功时 error 为空。
    void recalled(const QString &error);
    // 消息内容发生变化（例如对方撤回了消息），界面应重新加载当前会话。
    void messagesChanged();
    // 附件下载结果；成功时 error 为空。
    void attachmentDownloaded(const QString &messageId, const QString &error);
    // 附件状态变化（下载/上传完成、失败等），界面应刷新当前会话。
    void attachmentStatusChanged();

private:
    class Listener;

    // 会话列表本地为空时的兜底：按页从服务器拉取，再通过 conversationsLoaded 返回。
    // accumulated 跨页累积结果，cursor 为空表示从第一页开始。
    void fetchServerConversations(const QString &cursor, int page,
                                  std::shared_ptr<QList<ConversationInfo>> accumulated);
    // 好友列表本地为空时的兜底：一次性从服务器拉取全部好友。
    void fetchServerContacts();

    // 按需初始化 SDK，然后调用 next(error)；SDK 就绪时 error 为空。
    // 数据目录固定为 dataRoot()（见 initialize 的说明）。
    void ensureInitialized(const QString &appKey,
                           std::function<void(const QString &error)> next);

    // 服务器会话分页最多拉取的页数（每页 20 条），避免异常情况下无限翻页。
    static constexpr int kMaxServerPages = 5;

    std::unique_ptr<Listener> m_listener;
    bool m_initializeCalled = false;
    bool m_initialized = false;
    bool m_loggedIn = false;
    QString m_initializedAppKey;
};
