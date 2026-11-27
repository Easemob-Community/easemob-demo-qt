#include "contactspanel.h"

#include "uihelpers.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QVBoxLayout>

ContactsPanel::ContactsPanel(QWidget *parent)
    : QFrame(parent)
{
    setObjectName(QStringLiteral("card"));

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 12, 12, 12);
    layout->setSpacing(8);

    auto *title = new QLabel(QStringLiteral("通讯录"));
    title->setObjectName(QStringLiteral("panelTitle"));
    layout->addWidget(title);

    m_hintLabel = new QLabel;
    m_hintLabel->setObjectName(QStringLiteral("emptyHint"));
    m_hintLabel->setAlignment(Qt::AlignCenter);
    m_hintLabel->hide();
    layout->addWidget(m_hintLabel);

    m_listWidget = new QListWidget;
    m_listWidget->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_listWidget->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_listWidget->setSpacing(2);
    connect(m_listWidget, &QListWidget::itemClicked, this, [this](QListWidgetItem *item) {
        const int row = m_listWidget->row(item);
        if (row >= 0 && row < m_contacts.size())
            emit contactActivated(m_contacts.at(row).username);
    });
    layout->addWidget(m_listWidget, 1);
}

void ContactsPanel::setContacts(const QList<ContactInfo> &contacts)
{
    m_contacts = contacts;
    m_listWidget->clear();
    for (const ContactInfo &contact : m_contacts) {
        auto *item = new QListWidgetItem(m_listWidget);
        QWidget *row = makeContactRow(contact);
        item->setSizeHint(row->sizeHint());
        m_listWidget->setItemWidget(item, row);
    }
    // 列表为空时给出提示（本地和服务器都没有好友）。
    m_hintLabel->setText(QStringLiteral("暂无好友"));
    m_hintLabel->setVisible(m_contacts.isEmpty());
}

void ContactsPanel::setLoading(bool loading)
{
    m_hintLabel->setText(QStringLiteral("正在加载好友…"));
    m_hintLabel->setVisible(loading);
}

QWidget *ContactsPanel::makeContactRow(const ContactInfo &contact)
{
    auto *row = new QFrame;
    row->setObjectName(QStringLiteral("contactRow"));
    row->setFixedHeight(60);
    // 点击交给 QListWidget 处理。
    row->setAttribute(Qt::WA_TransparentForMouseEvents);

    auto *layout = new QHBoxLayout(row);
    layout->setContentsMargins(8, 8, 8, 8);
    layout->setSpacing(10);
    layout->addWidget(UiHelper::makeAvatar(contact.displayName(), 44), 0, Qt::AlignVCenter);

    auto *column = new QVBoxLayout;
    column->setSpacing(2);
    auto *name = new QLabel(contact.displayName());
    name->setObjectName(QStringLiteral("convName"));
    column->addWidget(name);
    // 有备注时，第二行显示用户名，便于确认对方 ID。
    if (!contact.remark.isEmpty()) {
        auto *username = new QLabel(contact.username);
        username->setObjectName(QStringLiteral("convPreview"));
        column->addWidget(username);
    }
    layout->addLayout(column, 1);
    return row;
}
