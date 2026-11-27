#pragma once

#include <QObject>
#include <QString>

#include <functional>
#include <memory>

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

    // 仅做本地 SDK 初始化，不进行网络登录。dataDir 必须可写且每个账号
    // 独立；deviceId 可以为空（SDK 会自动生成并保存一个）。
    void initialize(const QString &appKey, const QString &dataDir, const QString &deviceId = QString());

    // 密码登录；useToken 为 true 时使用 Token 登录。
    void login(const QString &username, const QString &credential, bool useToken = false);
    void logout();

    // 向指定用户（recipient，用户名）发送单聊文本消息。
    void sendText(const QString &recipient, const QString &text);

    // 应用级数据根目录（~/Library/Application Support/<应用名>）。每个账号
    // 在它下面使用独立的子目录。
    static QString dataRoot();

    // 登录页流程：先确保 SDK 已初始化（数据目录取自 dataRoot() + 用户名），
    // 再执行对应操作。结果通过 loginFinished / accountCreated 信号返回。
    void loginWithPassword(const QString &appKey, const QString &username, const QString &password);
    void createAccount(const QString &appKey, const QString &username, const QString &password);

    // 关闭进程级 SDK 客户端（不可逆），由析构函数调用。
    // close() 是阻塞调用：可能等待 Core 的网络超时。
    void close();

signals:
    // 成功时 error 为空。
    void initialized(const QString &error);
    void loginFinished(bool ok, const QString &error);
    void logoutFinished(const QString &error);
    void accountCreated(bool ok, const QString &error);
    void connectionStateChanged(int state, const QString &detail);
    void sessionEnded(const QString &detail);
    void messageReceived(const QString &from, const QString &to, int chatType,
                         const QString &summary, qint64 timestampMs);
    void textSent(const QString &recipient, const QString &messageId, const QString &error);

private:
    class Listener;

    // 按需初始化 SDK，然后调用 next(error)；SDK 就绪时 error 为空。
    // 数据目录取 dataRoot()/<userKey>。
    void ensureInitialized(const QString &appKey, const QString &userKey,
                           std::function<void(const QString &error)> next);

    std::unique_ptr<Listener> m_listener;
    bool m_initializeCalled = false;
    bool m_initialized = false;
    bool m_loggedIn = false;
    QString m_initializedAppKey;
};
