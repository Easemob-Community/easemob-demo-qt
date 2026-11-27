#include "emclientmanager.h"

#include <emclient/client.h>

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
                return QStringLiteral("[文件] ");
            else if constexpr (std::is_same_v<T, emclient::LocationBody>)
                return QStringLiteral("[位置] ");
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

} // 匿名命名空间结束

// 接收 SDK 事件。由于安装了 Client::set_callback_executor，这里的每个重写
// 函数都运行在拥有 EmClientManager 的 Qt 线程上，因此在此处发射管理器的
// 信号属于直接的（同线程）信号发射。
class EmClientManager::Listener final : public emclient::ConnectionListener,
                                        public emclient::ChatListener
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

    void on_messages_received(const std::vector<emclient::Message> &messages) override
    {
        for (const auto &message : messages) {
            emit m_owner->messageReceived(toQt(message.from), toQt(message.to),
                                          static_cast<int>(message.chat_type),
                                          summarizeBody(message),
                                          static_cast<qint64>(message.timestamp_ms));
        }
    }

    void on_commands_received(const std::vector<emclient::Message> &messages) override
    {
        for (const auto &message : messages) {
            emit m_owner->messageReceived(toQt(message.from), toQt(message.to),
                                          static_cast<int>(message.chat_type),
                                          summarizeBody(message),
                                          static_cast<qint64>(message.timestamp_ms));
        }
    }

private:
    EmClientManager *m_owner;
};

EmClientManager::EmClientManager(QObject *parent)
    : QObject(parent)
{
    m_listener = std::make_unique<Listener>(this);

    auto &client = emclient::Client::instance();
    // 把监听器事件和操作回调路由到本对象所在线程（GUI 线程），
    // 而不是 SDK 内部的回调线程。
    client.set_callback_executor([this](std::function<void()> task) {
        QMetaObject::invokeMethod(this, std::move(task), Qt::QueuedConnection);
    });
    client.add_connection_listener(m_listener.get());
    client.chat_manager().add_listener(m_listener.get());
}

EmClientManager::~EmClientManager()
{
    auto &client = emclient::Client::instance();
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

void EmClientManager::sendText(const QString &recipient, const QString &text)
{
    emclient::Client::instance().chat_manager().send_text(
        toSdk(recipient), toSdk(text),
        [this, recipient](emclient::Error error, emclient::Message sent) {
            emit textSent(recipient, toQt(sent.id), formatError(error));
        });
}

QString EmClientManager::dataRoot()
{
    return QString::fromStdString(
        emclient::default_data_directory("com.easemob.qt.easemob-demo-qt"));
}

void EmClientManager::ensureInitialized(const QString &appKey, const QString &userKey,
                                        std::function<void(const QString &)> next)
{
    if (m_initialized) {
        // SDK 客户端是进程级单例，且 close() 不可逆，因此初始化后 App Key
        // 即被固定；更换 App Key 需要重启应用。
        if (!m_initializedAppKey.isEmpty() && m_initializedAppKey != appKey) {
            next(QStringLiteral("App Key 已绑定为 %1，更换 App Key 请重启应用")
                     .arg(m_initializedAppKey));
            return;
        }
        next(QString());
        return;
    }
    const QString root = dataRoot();
    if (root.isEmpty()) {
        next(QStringLiteral("无法获取应用数据目录"));
        return;
    }
    initialize(appKey, root + QLatin1Char('/') + userKey);

    // 将后续操作串接到一次性的 initialized 结果上。
    auto conn = std::make_shared<QMetaObject::Connection>();
    *conn = connect(this, &EmClientManager::initialized, this,
                    [conn, next = std::move(next)](const QString &error) mutable {
                        QObject::disconnect(*conn);
                        next(error);
                    });
}

void EmClientManager::loginWithPassword(const QString &appKey, const QString &username,
                                        const QString &password)
{
    ensureInitialized(appKey, username, [this, username, password](const QString &error) {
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
    ensureInitialized(appKey, username, [this, username, password](const QString &error) {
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
