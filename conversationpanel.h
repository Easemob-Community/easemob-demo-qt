#pragma once

#include "emclientmanager.h" // ConversationInfo

#include <QFrame>
#include <QHash>
#include <QList>
#include <QStringList>

class QButtonGroup;
class QLabel;
class QLineEdit;
class QListWidget;

// 会话列表：标题 + ⊕ 新建、筛选 chip（全部/未读/单聊/群组）、搜索框与会话行。
class ConversationPanel : public QFrame
{
    Q_OBJECT

public:
    explicit ConversationPanel(QWidget *parent = nullptr);

    // 连接状态圆点（0 未连接 / 1 连接中 / 2 已连接）。
    void setConnectionStatus(int state);

    // 用完整会话列表刷新界面（面板内部负责筛选、搜索与行构建）。
    void setConversations(const QList<ConversationInfo> &conversations);
    // 当前选中的会话（行高亮由面板维护）。
    void setCurrentConversation(const QString &conversationId);
    QString currentConversationId() const { return m_currentConversationId; }
    // 打开会话后隐藏该行的未读红点。
    void clearUnreadDot(const QString &conversationId);

signals:
    void conversationActivated(const ConversationInfo &conversation);
    void addConversationRequested();

private:
    QWidget *makeConversationRow(const ConversationInfo &conversation);
    void rebuildList();
    bool matchesFilter(const ConversationInfo &conversation) const;
    void updateRowSelection();

    QList<ConversationInfo> m_conversations;
    QString m_currentConversationId;
    QString m_filter = QStringLiteral("all"); // all / unread / single / group
    QHash<QString, QWidget *> m_rows;         // 会话 ID → 行控件
    QHash<QString, QString> m_lastPreviews;   // 最后一次真实消息预览（跳过「正在输入」）

    QLabel *m_statusLabel = nullptr;
    QButtonGroup *m_filterGroup = nullptr;
    QLineEdit *m_searchEdit = nullptr;
    QListWidget *m_listWidget = nullptr;
};
