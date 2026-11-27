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

// The SDK exchanges UTF-8 std::string; Qt's std::string conversions are UTF-8 too.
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

} // namespace

// Receives SDK events. With Client::set_callback_executor installed, every
// override runs on the Qt thread that owns EmClientManager, so emitting the
// manager's signals here is a direct (same-thread) signal emission.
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
        // Delivered when the server (not this client) ends the session.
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
    // Route listener events and operation callbacks onto this object's thread
    // (the GUI thread) instead of the SDK's private callback thread.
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

void EmClientManager::close()
{
    if (!m_initializeCalled)
        return;
    emclient::Client::instance().close();
    m_initialized = false;
    m_loggedIn = false;
}
