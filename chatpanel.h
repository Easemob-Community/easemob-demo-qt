#pragma once

#include "emclientmanager.h" // ChatMessage

#include <QFrame>
#include <QSet>
#include <QString>

class ComposerWidget;
class QLabel;
class QListWidget;
class QPushButton;
class QStackedWidget;
class QTimer;

// 聊天区：会话头部（名称/状态/更多菜单）、消息列表（文本/图片/附件卡片、
// 时间分隔条、正在输入提示）与底部输入区。界面层不直接访问 SDK，
// 发送、撤回、下载等动作通过信号交给 MainWindow 处理。
class ChatPanel : public QFrame
{
    Q_OBJECT

public:
    explicit ChatPanel(QWidget *parent = nullptr);

    // 当前登录用户（用于自己消息的头像）。
    void setCurrentUser(const QString &user);

    // 打开一个会话：更新头部、清空消息区并切到聊天页。
    void openConversation(const QString &id, int chatType, const QString &title);
    QString conversationId() const { return m_conversationId; }
    int chatType() const { return m_chatType; }

    // 连接状态联动「在线 / 离线」。
    void setOnline(bool online);

    // 渲染历史消息（内部过滤「正在输入」命令并插入时间分隔条）。
    void showMessages(const QList<ChatMessage> &messages);
    // 追加一条消息（新消息或本地乐观回显）。
    void appendMessage(const ChatMessage &message);

    // 对方正在输入提示。
    void setTypingVisible(bool visible);

    // 附件下载结果（图片）：成功后再展示缩略图/原图；失败则允许回退显示缩略图。
    void onAttachmentDownloadFinished(const QString &messageId, bool ok);

    // 标记最后一条自己发送的消息为「发送失败」。
    void markLastSendFailed();

signals:
    void sendText(const QString &text);
    void sendAttachment(const QString &kind, const QString &path);
    void recallRequested(const QString &messageId);
    void refreshRequested();
    void logoutRequested();
    // 渲染时发现附件没有本地文件，请求自动下载。
    void attachmentDownloadRequested(const QString &messageId, bool thumbnail,
                                     const QString &kind);
    // 用户点击了尚未下载的附件，允许重试失败过的下载。
    void attachmentRetryRequested(const QString &messageId, bool thumbnail,
                                  const QString &kind);

private:
    QWidget *buildEmptyPage();
    QWidget *buildChatContent();
    void buildHeader(QWidget *chatContent);

    void sendCurrentInput();
    void handleComposerAttachment(const QString &kind, const QString &path);

    QWidget *makeMessageRow(const ChatMessage &message);
    QWidget *buildMessageContent(const ChatMessage &message);
    QWidget *makeTextBubble(const ChatMessage &message);
    QWidget *makeImageContent(const ChatMessage &message);
    // 图片占位卡片（未下载 / 不在应用目录）：点击触发下载或打开。
    QWidget *makeImagePlaceholder(const ChatMessage &message, const QString &subtitle);
    QWidget *makeAttachmentCard(const ChatMessage &message);
    QWidget *makeTimeSeparator(const QString &text);
    void appendTimeSeparatorIfNeeded(qint64 timestampMs);
    void showMessageMenu(const QPoint &position);
    void openAttachment(const ChatMessage &message);

    QString m_currentUser;
    QString m_conversationId;
    int m_chatType = 0;
    qint64 m_lastMessageTimestamp = 0;
    QSet<QString> m_originalsRequested; // 已请求过原图的图片消息（避免反复请求）
    QSet<QString> m_failedDownloads;    // 下载失败的图片消息（允许回退显示缩略图）
    QSet<QString> m_completedDownloads; // 已成功下载过的图片消息（允许展示缩略图）

    QStackedWidget *m_stack = nullptr;
    QLabel *m_titleLabel = nullptr;
    QLabel *m_statusLabel = nullptr;
    QLabel *m_typeHintLabel = nullptr;
    QLabel *m_typingLabel = nullptr;
    QLabel *m_pendingStatusLabel = nullptr; // 最后一条自己消息的状态标签
    QTimer *m_typingTimer = nullptr;
    QListWidget *m_messageList = nullptr;
    ComposerWidget *m_composer = nullptr;
    QPushButton *m_sendButton = nullptr;
};
