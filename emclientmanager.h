#pragma once

#include <QObject>
#include <QString>

#include <memory>

// Thin Qt wrapper around the EMClient Desktop C++ SDK (emclient::Client).
//
// The SDK delivers listener events and operation completions on its own
// private thread. This class installs a QMetaObject-based callback executor
// so every signal below is emitted on the thread that owns this object
// (normally the GUI thread), which makes it safe to touch widgets directly.
class EmClientManager : public QObject
{
    Q_OBJECT

public:
    explicit EmClientManager(QObject *parent = nullptr);
    ~EmClientManager() override;

    bool isInitialized() const { return m_initialized; }
    bool isLoggedIn() const { return m_loggedIn; }

    // Local SDK setup only, no network login. dataDir must be writable and
    // unique per account; deviceId may be empty (SDK generates and stores one).
    void initialize(const QString &appKey, const QString &dataDir, const QString &deviceId = QString());

    // Password login, or token login when useToken is true.
    void login(const QString &username, const QString &credential, bool useToken = false);
    void logout();

    // Sends a single-chat text message to recipient (username).
    void sendText(const QString &recipient, const QString &text);

    // Terminal shutdown of the process-wide SDK client. Called by the destructor.
    // close() is blocking: it may wait for a Core network timeout.
    void close();

signals:
    // error is empty on success.
    void initialized(const QString &error);
    void loginFinished(bool ok, const QString &error);
    void logoutFinished(const QString &error);
    void connectionStateChanged(int state, const QString &detail);
    void sessionEnded(const QString &detail);
    void messageReceived(const QString &from, const QString &to, int chatType,
                         const QString &summary, qint64 timestampMs);
    void textSent(const QString &recipient, const QString &messageId, const QString &error);

private:
    class Listener;

    std::unique_ptr<Listener> m_listener;
    bool m_initializeCalled = false;
    bool m_initialized = false;
    bool m_loggedIn = false;
};
