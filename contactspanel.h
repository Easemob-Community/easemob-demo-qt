#pragma once

#include "emclientmanager.h" // ContactInfo

#include <QFrame>
#include <QList>

class QLabel;
class QListWidget;

// 通讯录页：好友列表（本地优先的数据由 MainWindow 提供）。
class ContactsPanel : public QFrame
{
    Q_OBJECT

public:
    explicit ContactsPanel(QWidget *parent = nullptr);

    // 刷新好友列表；空列表时显示「暂无好友」。
    void setContacts(const QList<ContactInfo> &contacts);
    // 显示「正在加载好友…」。
    void setLoading(bool loading);

signals:
    // 点击好友：发起单聊。
    void contactActivated(const QString &username);

private:
    QWidget *makeContactRow(const ContactInfo &contact);

    QList<ContactInfo> m_contacts;
    QLabel *m_hintLabel = nullptr;
    QListWidget *m_listWidget = nullptr;
};
