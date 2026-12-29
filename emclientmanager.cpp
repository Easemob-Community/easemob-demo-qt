#include "emclientmanager.h"

#include <emclient/client.h>

#include <QFileInfo>
#include <QMetaObject>

#include <functional>
#include <string>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace {

// SDK 交换的是 UTF-8 的 std::string；Qt 的 std::string 转换同样使用 UTF-8。
QString toQt(const std::string &value)
{
    return QString::fromStdString(value);
}

std::string toSdk(const QString &value)
{
    return value.toStdString();
}

QString formatError(const emclient::Error &error)
{
    if (!error)
        return QString();
    return QStringLiteral("code=%1, core=%2, %3")
        .arg(static_cast<int>(error.code))
        .arg(error.native_code)
        .arg(toQt(error.message));
}

QString connectionStateName(int state)
{
    switch (static_cast<emclient::ConnectionState>(state)) {
    case emclient::ConnectionState::disconnected:
        return QStringLiteral("未连接");
    case emclient::ConnectionState::connecting:
        return QStringLiteral("连接中");
    case emclient::ConnectionState::connected:
        return QStringLiteral("已连接");
    }
    return QStringLiteral("未知(%1)").arg(state);
}

QString chatTypeName(int type)
{
    switch (static_cast<emclient::ChatType>(type)) {
    case emclient::ChatType::single:
        return QStringLiteral("单聊");
    case emclient::ChatType::group:
        return QStringLiteral("群聊");
    case emclient::ChatType::chatroom:
        return QStringLiteral("聊天室");
    }
    return QStringLiteral("会话(%1)").arg(type);
}

QString summarizeBody(const emclient::Message &message)
{
    return std::visit(
        [&message](const auto &body) -> QString {
            using T = std::decay_t<decltype(body)>;
            if constexpr (std::is_same_v<T, emclient::TextBody>)
                return toQt(body.text);
            else if constexpr (std::is_same_v<T, emclient::ImageBody>)
                return QStringLiteral("[图片] ");
            else if constexpr (std::is_same_v<T, emclient::VideoBody>)
                return QStringLiteral("[视频] ");
            else if constexpr (std::is_same_v<T, emclient::VoiceBody>)
                return QStringLiteral("[语音] ");
            else if constexpr (std::is_same_v<T, emclient::FileBody>)
                // 文件消息在会话预览里带上文件名，便于区分。
                return QStringLiteral("[文件] ")
                       + (body.file.display_name.empty()
                              ? QFileInfo(toQt(body.file.local_path)).fileName()
                              : toQt(body.file.display_name));
            else if constexpr (std::is_same_v<T, emclient::LocationBody>)
                return QStringLiteral("[位置] ") + toQt(body.address);
            else if constexpr (std::is_same_v<T, emclient::CommandBody>)
                return QStringLiteral("[命令] ") + toQt(body.action);
            else if constexpr (std::is_same_v<T, emclient::CustomBody>)
                return QStringLiteral("[自定义] ") + toQt(body.event);
            else if constexpr (std::is_same_v<T, emclient::CombinedBody>)
                return QStringLiteral("[合并消息] ") + toQt(body.title);
            else
                return message.text.empty() ? QStringLiteral("[空消息]") : toQt(message.text);
        },
        message.body);
}

// 把 SDK 会话转换为界面层快照。
static ConversationInfo toConversationInfo(const emclient::Conversation &conversation)
{
    ConversationInfo info;
    info.id = toQt(conversation.id);
    info.chatType = static_cast<int>(conversation.type);
    info.unreadCount = conversation.unread_count;
    info.pinned = conversation.pinned;
    if (conversation.latest_message) {
        const emclient::Message &latest = *conversation.latest_message;
        info.lastTimestampMs = static_cast<qint64>(latest.timestamp_ms);
        info.lastFrom = toQt(latest.from);
        // 「正在输入」命令不作为最新消息预览显示，界面会沿用上一条真实消息。
        if (const auto *command = std::get_if<emclient::CommandBody>(&latest.body);
            command && (command->action == "TypingBegin" || command->action == "TypingEnd")) {
            info.lastMessage.clear();
            info.lastFrom.clear();
        } else {
            info.lastMessage = summarizeBody(latest);
        }
    }
    return info;
}

// 把 SDK 好友转换为界面层快照。
static ContactInfo toContactInfo(const emclient::Contact &contact)
{
    ContactInfo info;
    info.username = toQt(contact.username);
    info.remark = toQt(contact.remark);
    return info;
}

} // 匿名命名空间结束

// 把 SDK 消息转换为界面层使用的快照结构。
static ChatMessage toChatMessage(const emclient::Message &message)
{
    ChatMessage result;
    result.id = toQt(message.id);
    // conversation_id 由 Core 填充；个别本地构造的消息可能为空，按收发方向兜底。
    if (!message.conversation_id.empty())
        result.conversationId = toQt(message.conversation_id);
    else
        result.conversationId = toQt(message.direction == emclient::MessageDirection::outgoing
                                         ? message.to
                                         : message.from);
    result.from = toQt(message.from);
    result.chatType = static_cast<int>(message.chat_type);
    result.timestampMs = static_cast<qint64>(message.timestamp_ms);
    result.outgoing = message.direction == emclient::MessageDirection::outgoing;

    // 记录消息体类型与附件信息，界面据此选择不同的气泡样式。
    std::visit(
        [&result, &message](const auto &body) {
            using T = std::decay_t<decltype(body)>;
            if constexpr (std::is_same_v<T, emclient::TextBody>) {
                result.kind = QStringLiteral("text");
                result.text = toQt(body.text);
            } else if constexpr (std::is_same_v<T, emclient::ImageBody>) {
                result.kind = QStringLiteral("image");
                result.imageWidth = qRound(body.size.width);
                result.imageHeight = qRound(body.size.height);
                // 本地还没有文件时，用远端消息里的显示名判断是否为 GIF。
                const QString displayName = toQt(body.file.display_name);
                const bool gif = body.is_gif
                                 || displayName.endsWith(QLatin1String(".gif"),
                                                         Qt::CaseInsensitive);
                result.isGif = gif;
                // 取路径策略：
                // - 发送的消息：直接展示本地原图（发送时文件就在本机）；
                // - 接收的消息：优先展示缩略图（列表加载快、省流量）；
                // - GIF 例外：缩略图是静态图，必须拿到原图才能播放动画，
                //   因此 GIF 始终原图优先。
                const auto pickOriginal = [&] {
                    result.localPath = toQt(body.file.local_path);
                    result.localIsThumbnail = false;
                };
                const auto pickThumbnail = [&] {
                    result.localPath = toQt(body.thumbnail.local_path);
                    result.localIsThumbnail = true;
                };
                if (!body.file.local_path.empty()
                    && (result.outgoing || gif || body.thumbnail.local_path.empty())) {
                    pickOriginal();
                } else if (!body.thumbnail.local_path.empty()) {
                    pickThumbnail();
                } else {
                    result.localPath.clear();
                    result.localIsThumbnail = false;
                }
                result.fileName = !result.localPath.isEmpty()
                                      ? QFileInfo(result.localPath).fileName()
                                      : displayName;
                result.fileSize = body.file.file_size;
                result.text = QStringLiteral("[图片]");
            } else if constexpr (std::is_same_v<T, emclient::VideoBody>) {
                result.kind = QStringLiteral("video");
                result.durationSeconds = body.duration_seconds;
                result.imageWidth = qRound(body.size.width);
                result.imageHeight = qRound(body.size.height);
                result.localPath = toQt(body.thumbnail.local_path.empty()
                                            ? body.file.local_path
                                            : body.thumbnail.local_path);
                result.fileName = QFileInfo(result.localPath).fileName();
                result.fileSize = body.file.file_size;
                result.text = QStringLiteral("[视频]");
            } else if constexpr (std::is_same_v<T, emclient::VoiceBody>) {
                result.kind = QStringLiteral("voice");
                result.durationSeconds = body.duration_seconds;
                result.localPath = toQt(body.file.local_path);
                result.fileName = QFileInfo(result.localPath).fileName();
                result.fileSize = body.file.file_size;
                result.text = QStringLiteral("[语音]");
            } else if constexpr (std::is_same_v<T, emclient::FileBody>) {
                result.kind = QStringLiteral("file");
                result.localPath = toQt(body.file.local_path);
                result.fileName = body.file.display_name.empty()
                                      ? QFileInfo(result.localPath).fileName()
                                      : toQt(body.file.display_name);
                result.fileSize = body.file.file_size;
                result.text = QStringLiteral("[文件] ") + result.fileName;
            } else if constexpr (std::is_same_v<T, emclient::LocationBody>) {
                result.kind = QStringLiteral("location");
                result.text = body.address.empty() ? QStringLiteral("[位置]")
                                                   : QStringLiteral("[位置] ") + toQt(body.address);
            } else if constexpr (std::is_same_v<T, emclient::CommandBody>) {
                result.kind = QStringLiteral("command");
                result.commandAction = toQt(body.action);
                result.text = QStringLiteral("[命令] ") + toQt(body.action);
            } else if constexpr (std::is_same_v<T, emclient::CustomBody>) {
                result.kind = QStringLiteral("custom");
                result.text = QStringLiteral("[自定义] ") + toQt(body.event);
            } else if constexpr (std::is_same_v<T, emclient::CombinedBody>) {
                result.kind = QStringLiteral("combined");
                result.text = QStringLiteral("[合并消息] ") + toQt(body.title);
            } else {
                result.kind = QStringLiteral("text");
                result.text = message.text.empty() ? QStringLiteral("[空消息]")
                                                   : toQt(message.text);
            }
        },
        message.body);
    return result;
}

// 接收 SDK 事件。由于安装了 Client::set_callback_executor，这里的每个重写
// 函数都运行在拥有 EmClientManager 的 Qt 线程上，因此在此处发射管理器的
// 信号属于直接的（同线程）信号发射。
class EmClientManager::Listener final : public emclient::ConnectionListener,
                                        public emclient::ChatListener,
                                        public emclient::ContactListener
{
public:
    explicit Listener(EmClientManager *owner) : m_owner(owner) {}

    void on_connection_changed(emclient::ConnectionState state,
                               const emclient::Error &error) override
    {
        const bool sessionEnded = state == emclient::ConnectionState::disconnected
                                  && error.code == emclient::ErrorCode::not_logged_in;
        if (sessionEnded)
            m_owner->m_loggedIn = false;

        emit m_owner->connectionStateChanged(static_cast<int>(state), formatError(error));
        if (sessionEnded)
            emit m_owner->sessionEnded(formatError(error));
    }

    void on_logout(const emclient::Error &error) override
    {
        // 服务器（而非本客户端）结束会话时收到此回调。
        m_owner->m_loggedIn = false;
        emit m_owner->sessionEnded(formatError(error));
    }

    // SDK 在 initialize 期间用上次持久化的凭据自动登录，完成后回调这里。
    void on_auto_login_completed(const emclient::Error &error) override
    {
        m_owner->m_loggedIn = !error;
        emit m_owner->autoLoginFinished(!error, formatError(error));
    }

    void on_messages_received(const std::vector<emclient::Message> &messages) override
    {
        for (const auto &message : messages) {
            // 输出收到的消息 ID，便于和附件下载日志对照排查。
            qInfo("[message] 收到消息 id=%s from=%s",
                  message.id.c_str(), message.from.c_str());
            emit m_owner->messageReceived(toChatMessage(message));
        }
    }

    void on_commands_received(const std::vector<emclient::Message> &messages) override
    {
        for (const auto &message : messages)
            emit m_owner->messageReceived(toChatMessage(message));
    }

    // 本地会话列表发生变化（新消息、会话更新等），通知界面重新拉取。
    void on_conversation_list_updated(const std::vector<emclient::Conversation> &) override
    {
        emit m_owner->conversationListChanged();
    }

    // 有人撤回了消息，界面需要重新加载当前会话。
    void on_messages_recalled(const std::vector<emclient::RecallNotice> &) override
    {
        emit m_owner->messagesChanged();
    }

    // 附件下载/上传状态变化（例如收到的图片缩略图下载完成），刷新当前会话。
    void on_message_attachment_status_changed(const emclient::Message &,
                                               const emclient::Error &) override
    {
        emit m_owner->attachmentStatusChanged();
    }

    // ===== 好友关系变化 =====
    void on_contact_added(const std::string &) override
    {
        emit m_owner->contactsChanged();
    }

    void on_contact_deleted(const std::string &) override
    {
        emit m_owner->contactsChanged();
    }

    void on_contact_invited(const std::string &, const std::string &) override
    {
        emit m_owner->contactsChanged();
    }

    void on_friend_request_accepted(const std::string &) override
    {
        emit m_owner->contactsChanged();
    }

private:
    EmClientManager *m_owner;
};

EmClientManager::EmClientManager(QObject *parent)
    : QObject(parent)
{
    // 信号参数涉及自定义类型；当前都在 GUI 线程内直接投递，
    // 注册元类型是为了跨线程（队列连接）场景也能安全使用。
    qRegisterMetaType<ChatMessage>("ChatMessage");
    qRegisterMetaType<ConversationInfo>("ConversationInfo");
    qRegisterMetaType<ContactInfo>("ContactInfo");
    qRegisterMetaType<QList<ChatMessage>>("QList<ChatMessage>");
    qRegisterMetaType<QList<ConversationInfo>>("QList<ConversationInfo>");
    qRegisterMetaType<QList<ContactInfo>>("QList<ContactInfo>");

    m_listener = std::make_unique<Listener>(this);

    auto &client = emclient::Client::instance();
    // 把监听器事件和操作回调路由到本对象所在线程（GUI 线程），
    // 而不是 SDK 内部的回调线程。
    client.set_callback_executor([this](std::function<void()> task) {
        QMetaObject::invokeMethod(this, std::move(task), Qt::QueuedConnection);
    });
    client.add_connection_listener(m_listener.get());
    client.chat_manager().add_listener(m_listener.get());
    client.contact_manager().add_listener(m_listener.get());
}

EmClientManager::~EmClientManager()
{
    auto &client = emclient::Client::instance();
    client.contact_manager().remove_listener(m_listener.get());
    client.chat_manager().remove_listener(m_listener.get());
    client.remove_connection_listener(m_listener.get());
    client.set_callback_executor(nullptr);
    close();
}

void EmClientManager::initialize(const QString &appKey, const QString &dataDir,
                                 const QString &deviceId)
{
    m_initializeCalled = true;
    m_initializedAppKey = appKey;

    emclient::Config config;
    config.app_key = toSdk(appKey);
    config.data_directory = toSdk(dataDir);
    config.device_id = toSdk(deviceId);
    config.enable_console_log = true;
    config.log_level = emclient::LogLevel::debug;
    // 自动登录：初始化期间用上次登录持久化在数据目录里的凭据直接登录，
    // 成功后无需再经过登录页（结果见 on_auto_login_completed）。
    config.auto_login = true;
    emclient::Client::instance().initialize(std::move(config), [this](emclient::Error error) {
        m_initialized = !error;
        emit initialized(formatError(error));
    });
}

void EmClientManager::login(const QString &username, const QString &credential, bool useToken)
{
    auto done = [this](emclient::Error error) {
        m_loggedIn = !error;
        emit loginFinished(!error, formatError(error));
    };

    auto &client = emclient::Client::instance();
    if (useToken)
        client.login_token(toSdk(username), toSdk(credential), std::move(done));
    else
        client.login_password(toSdk(username), toSdk(credential), std::move(done));
}

void EmClientManager::logout()
{
    emclient::Client::instance().logout([this](emclient::Error error) {
        m_loggedIn = false;
        emit logoutFinished(formatError(error));
    });
}

QString EmClientManager::currentUser() const
{
    return toQt(emclient::Client::instance().current_user());
}

void EmClientManager::fetchConversations()
{
    // 本地优先：直接读本地数据库。本地有数据就不再访问服务器。
    emclient::Client::instance().chat_manager().get_conversations(
        [this](emclient::Error error, std::vector<emclient::Conversation> conversations) {
            if (!error && !conversations.empty()) {
                QList<ConversationInfo> list;
                list.reserve(static_cast<qsizetype>(conversations.size()));
                for (const auto &conversation : conversations)
                    list.append(toConversationInfo(conversation));
                emit conversationsLoaded(list);
                return;
            }
            // 本地没有会话：改从服务器拉取（分页）。
            fetchServerConversations(QString(), 0,
                                     std::make_shared<QList<ConversationInfo>>());
        });
}

void EmClientManager::fetchServerConversations(const QString &cursor, int page,
                                               std::shared_ptr<QList<ConversationInfo>> accumulated)
{
    emclient::Client::instance().chat_manager().fetch_conversations(
        false, toSdk(cursor), 20,
        [this, page, accumulated](emclient::Error error, emclient::ConversationPage result) {
            if (!error) {
                accumulated->reserve(accumulated->size()
                                     + static_cast<qsizetype>(result.items.size()));
                for (const auto &conversation : result.items)
                    accumulated->append(toConversationInfo(conversation));
            }

            // cursor 非空且未超过页数上限时继续翻页。
            const bool hasMore = !error && !result.cursor.empty()
                                 && page + 1 < kMaxServerPages;
            if (hasMore) {
                fetchServerConversations(toQt(result.cursor), page + 1, accumulated);
                return;
            }
            emit conversationsLoaded(*accumulated);
        });
}

void EmClientManager::fetchContacts()
{
    // 本地优先：读取本地好友（含备注）。本地有数据就不再访问服务器。
    emclient::Client::instance().contact_manager().get_all_contacts(
        [this](emclient::Error error, std::vector<emclient::Contact> contacts) {
            if (!error && !contacts.empty()) {
                QList<ContactInfo> list;
                list.reserve(static_cast<qsizetype>(contacts.size()));
                for (const auto &contact : contacts)
                    list.append(toContactInfo(contact));
                emit contactsLoaded(list);
                return;
            }
            // 本地没有好友：改从服务器拉取。
            fetchServerContacts();
        });
}

void EmClientManager::fetchServerContacts()
{
    emclient::Client::instance().contact_manager().fetch_all_contacts_from_server(
        [this](emclient::Error, std::vector<emclient::Contact> contacts) {
            QList<ContactInfo> list;
            list.reserve(static_cast<qsizetype>(contacts.size()));
            for (const auto &contact : contacts)
                list.append(toContactInfo(contact));
            emit contactsLoaded(list);
        });
}

void EmClientManager::fetchMessages(const QString &conversationId, int chatType, int count)
{
    emclient::MessageQuery query;
    query.count = count;
    query.direction = emclient::HistoryDirection::older;
    query.timestamp_ms = -1; // 从最新一条消息往前取
    emclient::Client::instance().chat_manager().load_local_messages(
        toSdk(conversationId), static_cast<emclient::ChatType>(chatType), query,
        [this, conversationId](emclient::Error, std::vector<emclient::Message> messages) {
            QList<ChatMessage> list;
            list.reserve(static_cast<qsizetype>(messages.size()));
            for (const auto &message : messages)
                list.append(toChatMessage(message));
            emit messagesLoaded(conversationId, list);
        });
}

void EmClientManager::markConversationRead(const QString &conversationId, int chatType)
{
    emclient::Client::instance().chat_manager().mark_conversation_read(
        toSdk(conversationId), static_cast<emclient::ChatType>(chatType),
        [](emclient::Error) {
            // 结果无需处理：SDK 仅确认 Core 接受了已读变更。
        });
}

void EmClientManager::sendText(const QString &conversationId, int chatType, const QString &text)
{
    emclient::Client::instance().chat_manager().send_text(
        toSdk(conversationId), toSdk(text), static_cast<emclient::ChatType>(chatType),
        [this, conversationId](emclient::Error error, emclient::Message sent) {
            emit messageSent(conversationId, toQt(sent.id), formatError(error));
        });
}

void EmClientManager::sendImage(const QString &conversationId, int chatType,
                                const QString &path, int width, int height)
{
    emclient::Message message;
    message.to = toSdk(conversationId);
    message.chat_type = static_cast<emclient::ChatType>(chatType);
    emclient::ImageBody body;
    body.file.local_path = toSdk(path);
    // 记录原始文件名并标记 GIF，接收端据此决定下载原图并播放动画。
    body.file.display_name = toSdk(QFileInfo(path).fileName());
    body.is_gif = path.endsWith(QLatin1String(".gif"), Qt::CaseInsensitive);
    body.size.width = width;
    body.size.height = height;
    message.body = std::move(body);

    emclient::Client::instance().chat_manager().send_message(
        std::move(message),
        [this, conversationId](emclient::Error error, emclient::Message sent) {
            emit messageSent(conversationId, toQt(sent.id), formatError(error));
        });
}

void EmClientManager::sendFile(const QString &conversationId, int chatType,
                               const QString &path, const QString &displayName, qint64 fileSize)
{
    emclient::Message message;
    message.to = toSdk(conversationId);
    message.chat_type = static_cast<emclient::ChatType>(chatType);
    emclient::FileBody body;
    body.file.local_path = toSdk(path);
    body.file.display_name = toSdk(displayName);
    body.file.file_size = fileSize;
    message.body = std::move(body);

    emclient::Client::instance().chat_manager().send_message(
        std::move(message),
        [this, conversationId](emclient::Error error, emclient::Message sent) {
            emit messageSent(conversationId, toQt(sent.id), formatError(error));
        });
}

void EmClientManager::sendVideo(const QString &conversationId, int chatType,
                                const QString &path, int durationSeconds)
{
    emclient::Message message;
    message.to = toSdk(conversationId);
    message.chat_type = static_cast<emclient::ChatType>(chatType);
    emclient::VideoBody body;
    body.file.local_path = toSdk(path);
    body.duration_seconds = durationSeconds;
    message.body = std::move(body);

    emclient::Client::instance().chat_manager().send_message(
        std::move(message),
        [this, conversationId](emclient::Error error, emclient::Message sent) {
            emit messageSent(conversationId, toQt(sent.id), formatError(error));
        });
}

void EmClientManager::sendVoice(const QString &conversationId, int chatType,
                                const QString &path, int durationSeconds)
{
    emclient::Message message;
    message.to = toSdk(conversationId);
    message.chat_type = static_cast<emclient::ChatType>(chatType);
    emclient::VoiceBody body;
    body.file.local_path = toSdk(path);
    body.duration_seconds = durationSeconds;
    message.body = std::move(body);

    emclient::Client::instance().chat_manager().send_message(
        std::move(message),
        [this, conversationId](emclient::Error error, emclient::Message sent) {
            emit messageSent(conversationId, toQt(sent.id), formatError(error));
        });
}

void EmClientManager::recallMessage(const QString &messageId)
{
    emclient::Client::instance().chat_manager().recall_message(
        toSdk(messageId), [this](emclient::Error error) {
            emit recalled(formatError(error));
        });
}

void EmClientManager::downloadAttachment(const QString &messageId, bool thumbnail)
{
    qInfo("[attachment] 请求下载 id=%s thumbnail=%d", qUtf8Printable(messageId), thumbnail ? 1 : 0);
    emclient::Client::instance().chat_manager().download_message_attachment(
        toSdk(messageId), thumbnail,
        // 进度回调传一个真实函数而不是空 std::function：避免包装层无条件
        // 调用空回调导致任务中断、完成回调永远不返回。
        [](int) {},
        [this, messageId](emclient::Error error, emclient::Message message) {
            if (error) {
                qWarning("[attachment] 下载失败 id=%s: code=%d core=%d %s",
                         qUtf8Printable(messageId), static_cast<int>(error.code),
                         error.native_code, error.message.c_str());
            } else {
                // 下载成功后输出附件落盘的本地路径，便于确认文件实际保存位置。
                const ChatMessage converted = toChatMessage(message);
                qInfo("[attachment] 下载完成 id=%s localPath=%s",
                      qUtf8Printable(messageId),
                      qUtf8Printable(converted.localPath.isEmpty()
                                         ? QStringLiteral("(空)")
                                         : converted.localPath));
            }
            emit attachmentDownloaded(messageId, formatError(error));
        });
}

QString EmClientManager::dataRoot()
{
    return QString::fromStdString(
        emclient::default_data_directory("com.easemob.qt.easemob-demo-qt"));
}

void EmClientManager::ensureInitialized(const QString &appKey,
                                        std::function<void(const QString &)> next)
{
    const auto verifyAppKey = [this, appKey](const QString &error) -> QString {
        // SDK 客户端是进程级单例，且 close() 不可逆，因此初始化后 App Key
        // 即被固定；更换 App Key 需要重启应用。
        if (error.isEmpty() && !m_initializedAppKey.isEmpty()
            && m_initializedAppKey != appKey)
            return QStringLiteral("App Key 已绑定为 %1，更换 App Key 请重启应用")
                .arg(m_initializedAppKey);
        return error;
    };

    if (m_initialized) {
        next(verifyAppKey(QString()));
        return;
    }

    if (!m_initializeCalled) {
        const QString root = dataRoot();
        if (root.isEmpty()) {
            next(QStringLiteral("无法获取应用数据目录"));
            return;
        }
        // 数据目录固定为应用级目录：SDK 把自动登录凭据持久化在这里，
        // 且 close() 后不能再重新初始化，按账号分目录会让换账号后的
        // 下一次启动丢失自动登录凭据。
        initialize(appKey, root);
    }

    // 将后续操作串接到一次性的 initialized 结果上。启动时的初始化可能仍在
    // 进行中（m_initializeCalled 但尚未 initialized），此时不再重复调用
    // initialize，只等待同一个结果。
    auto conn = std::make_shared<QMetaObject::Connection>();
    *conn = connect(this, &EmClientManager::initialized, this,
                    [conn, verifyAppKey, next = std::move(next)](const QString &error) mutable {
                        QObject::disconnect(*conn);
                        next(verifyAppKey(error));
                    });
}

void EmClientManager::loginWithPassword(const QString &appKey, const QString &username,
                                        const QString &password)
{
    // 正常路径下 SDK 已在应用启动时初始化（并可能已自动登录）；
    // 这里只在首次运行（本地无 App Key、未做启动初始化）时按需补初始化。
    ensureInitialized(appKey, [this, username, password](const QString &error) {
        if (!error.isEmpty()) {
            emit loginFinished(false, error);
            return;
        }
        login(username, password, false);
    });
}

void EmClientManager::createAccount(const QString &appKey, const QString &username,
                                    const QString &password)
{
    ensureInitialized(appKey, [this, username, password](const QString &error) {
        if (!error.isEmpty()) {
            emit accountCreated(false, error);
            return;
        }
        emclient::Client::instance().create_account(
            toSdk(username), toSdk(password), [this](emclient::Error result) {
                emit accountCreated(!result, formatError(result));
            });
    });
}

void EmClientManager::close()
{
    if (!m_initializeCalled)
        return;
    emclient::Client::instance().close();
    m_initialized = false;
    m_loggedIn = false;
}
