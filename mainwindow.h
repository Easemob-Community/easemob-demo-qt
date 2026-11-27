#pragma once

#include "emclientmanager.h" // ChatMessage / ConversationInfo / ContactInfo

#include <QMainWindow>
#include <QHash>
#include <QSet>
#include <QStringList>

class ChatPanel;
class ContactsPanel;
class ConversationPanel;
class QLabel;
class QStackedWidget;
class QTimer;
class QToolButton;

// 主窗口：只负责整体布局（左侧导航 + 右侧页面栈）与各面板之间的
// 数据/事件协调；会话列表、聊天区、通讯录分别由独立组件实现。
class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    // manager 由调用方持有（与登录窗口共享），本窗口不接管其生命周期。
    explicit MainWindow(EmClientManager *client, QWidget *parent = nullptr);
    ~MainWindow() override;

private slots:
    void openConversation(const ConversationInfo &info);
    void onConversationsLoaded(const QList<ConversationInfo> &conversations);
    void onConversationListChanged();
    void onContactsLoaded(const QList<ContactInfo> &contacts);
    void onContactsChanged();
    void onMessagesLoaded(const QString &conversationId, const QList<ChatMessage> &messages);
    void onMessageReceived(const ChatMessage &message);
    void onMessageSent(const QString &conversationId, const QString &messageId,
                       const QString &error);
    void onRecalled(const QString &error);
    void onMessagesChanged();
    void onAttachmentDownloaded(const QString &messageId, const QString &error);
    void onAttachmentStatusChanged();
    void onConnectionStateChanged(int state, const QString &detail);
    void onSessionEnded(const QString &detail);

private:
    QWidget *buildNavRail();
    void switchNav(int index);

    void openSingleChatWith(const QString &username);
    void startNewConversation();

    // 附件下载（autoRequest=false 表示用户手动点击，允许重试失败项）。
    void requestAttachmentDownload(const QString &messageId, bool thumbnail,
                                   const QString &kind, bool autoRequest);
    void reloadCurrentMessages();
    void logout();

    EmClientManager *m_client;

    QList<ConversationInfo> m_conversations; // 含手动新建、尚未落库的会话
    QStringList m_extraConversationIds;      // 手动发起、SDK 尚未落库的会话 ID
    QString m_currentConversationId;
    int m_currentChatType = 0;
    bool m_contactsRequested = false;
    bool m_loggingOut = false;
    int m_connectionState = 2;

    QSet<QString> m_downloading;    // 已发起下载的消息 ID
    QSet<QString> m_downloadFailed; // 下载失败的消息 ID（避免自动重试死循环）
    QHash<QString, bool> m_downloadFlags;  // 消息 ID → 最近一次请求是否只要缩略图
    QHash<QString, int> m_downloadRetries; // 消息 ID → busy 重试次数
    QHash<QString, qint64> m_downloadStartedMs; // 消息 ID → 下载开始时间（防重复点击）
    QHash<QString, QString> m_downloadKinds;    // 消息 ID → 附件类型（image/file/…）
    QSet<QString> m_thumbFallbackTried;         // 已尝试过「原图失败→改下缩略图」的消息

    QStackedWidget *m_pageStack = nullptr;
    QToolButton *m_chatNavButton = nullptr;
    QToolButton *m_contactsNavButton = nullptr;
    ConversationPanel *m_conversationPanel = nullptr;
    ChatPanel *m_chatPanel = nullptr;
    ContactsPanel *m_contactsPanel = nullptr;
    QTimer *m_refreshTimer = nullptr; // 附件状态变化后的刷新防抖
};
