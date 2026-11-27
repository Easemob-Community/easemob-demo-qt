#include "conversationpanel.h"

#include "uihelpers.h"

#include <QButtonGroup>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QStyle>
#include <QVBoxLayout>

ConversationPanel::ConversationPanel(QWidget *parent)
    : QFrame(parent)
{
    setObjectName(QStringLiteral("card"));
    setFixedWidth(340);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 12, 12, 12);
    layout->setSpacing(10);

    // 头部：标题「会话列表」+ 连接状态 + 发起会话按钮（⊕）。
    auto *header = new QHBoxLayout;
    header->setSpacing(6);
    auto *title = new QLabel(QStringLiteral("会话列表"));
    title->setObjectName(QStringLiteral("panelTitle"));
    header->addWidget(title);
    header->addStretch(1);

    m_statusLabel = new QLabel;
    m_statusLabel->setObjectName(QStringLiteral("statusLabel"));
    header->addWidget(m_statusLabel);

    auto *addButton = new QPushButton(QStringLiteral("+"));
    addButton->setObjectName(QStringLiteral("addButton"));
    addButton->setFixedSize(22, 22);
    addButton->setCursor(Qt::PointingHandCursor);
    addButton->setToolTip(QStringLiteral("发起单聊"));
    connect(addButton, &QPushButton::clicked, this, &ConversationPanel::addConversationRequested);
    header->addWidget(addButton);
    layout->addLayout(header);

    // 筛选 chip：全部 / 未读 / 单聊 / 群组（@我 依赖 SDK 未提供的提及状态，故不实现）。
    auto *chips = new QHBoxLayout;
    chips->setSpacing(8);
    m_filterGroup = new QButtonGroup(this);
    m_filterGroup->setExclusive(true);
    const struct {
        const char *key;
        const char *label;
    } chipDefs[] = {
        {"all", "全部"},
        {"unread", "未读"},
        {"single", "单聊"},
        {"group", "群组"},
    };
    for (int i = 0; i < static_cast<int>(sizeof(chipDefs) / sizeof(chipDefs[0])); ++i) {
        auto *chip = new QPushButton(QString::fromUtf8(chipDefs[i].label));
        chip->setObjectName(QStringLiteral("filterChip"));
        chip->setCheckable(true);
        chip->setCursor(Qt::PointingHandCursor);
        chip->setChecked(i == 0);
        m_filterGroup->addButton(chip, i);
        chips->addWidget(chip);
    }
    chips->addStretch(1);
    layout->addLayout(chips);

    connect(m_filterGroup, &QButtonGroup::idClicked, this, [this](int id) {
        static const char *keys[] = {"all", "unread", "single", "group"};
        m_filter = QString::fromLatin1(keys[id]);
        rebuildList();
    });

    // 搜索框。
    m_searchEdit = new QLineEdit;
    m_searchEdit->setObjectName(QStringLiteral("searchEdit"));
    m_searchEdit->setPlaceholderText(QStringLiteral("搜索会话..."));
    m_searchEdit->setClearButtonEnabled(true);
    // 只响应点击聚焦，避免窗口打开时抢走初始焦点。
    m_searchEdit->setFocusPolicy(Qt::ClickFocus);
    connect(m_searchEdit, &QLineEdit::textChanged, this, [this] { rebuildList(); });
    layout->addWidget(m_searchEdit);

    m_listWidget = new QListWidget;
    m_listWidget->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_listWidget->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_listWidget->setSpacing(2);
    // 行控件对鼠标透明，点击交由列表处理；用 itemClicked 保证重复点击同一会话
    // 也能重新打开。
    connect(m_listWidget, &QListWidget::itemClicked, this, [this](QListWidgetItem *item) {
        QWidget *rowWidget = m_listWidget->itemWidget(item);
        for (auto it = m_rows.constBegin(); it != m_rows.constEnd(); ++it) {
            if (it.value() != rowWidget)
                continue;
            for (const ConversationInfo &conversation : m_conversations) {
                if (conversation.id == it.key()) {
                    emit conversationActivated(conversation);
                    return;
                }
            }
            return;
        }
    });
    layout->addWidget(m_listWidget, 1);

    setConnectionStatus(2); // 能进入主页说明已连接
}

void ConversationPanel::setConnectionStatus(int state)
{
    // 0 未连接 / 1 连接中 / 2 已连接（emclient::ConnectionState）。
    QString color;
    QString text;
    switch (state) {
    case 2:
        color = QStringLiteral("#00b578");
        text = QStringLiteral("已连接");
        break;
    case 1:
        color = QStringLiteral("#ff8f1f");
        text = QStringLiteral("连接中");
        break;
    default:
        color = QStringLiteral("#b7c1c7");
        text = QStringLiteral("未连接");
        break;
    }
    m_statusLabel->setText(
        QStringLiteral("<span style=\"color:%1\">●</span> %2").arg(color, text));
}

void ConversationPanel::setConversations(const QList<ConversationInfo> &conversations)
{
    m_conversations = conversations;
    rebuildList();
}

void ConversationPanel::setCurrentConversation(const QString &conversationId)
{
    m_currentConversationId = conversationId;
    updateRowSelection();
    for (int row = 0; row < m_listWidget->count(); ++row) {
        QWidget *rowWidget = m_listWidget->itemWidget(m_listWidget->item(row));
        if (rowWidget == m_rows.value(conversationId)) {
            m_listWidget->setCurrentRow(row);
            break;
        }
    }
}

void ConversationPanel::clearUnreadDot(const QString &conversationId)
{
    QWidget *row = m_rows.value(conversationId);
    if (!row)
        return;
    const auto dots = row->findChildren<QLabel *>(QStringLiteral("unreadDot"));
    for (QLabel *dot : dots)
        dot->hide();
}

bool ConversationPanel::matchesFilter(const ConversationInfo &conversation) const
{
    if (m_filter == QLatin1String("unread"))
        return conversation.unreadCount > 0;
    if (m_filter == QLatin1String("single"))
        return conversation.chatType == 0;
    if (m_filter == QLatin1String("group"))
        return conversation.chatType == 1;
    return true; // all
}

void ConversationPanel::rebuildList()
{
    const QString keyword = m_searchEdit ? m_searchEdit->text().trimmed() : QString();

    m_listWidget->clear();
    m_rows.clear();
    int currentRow = -1;

    for (const ConversationInfo &conversation : m_conversations) {
        if (!matchesFilter(conversation))
            continue;
        if (!keyword.isEmpty() && !conversation.id.contains(keyword, Qt::CaseInsensitive)
            && !conversation.lastMessage.contains(keyword, Qt::CaseInsensitive))
            continue;

        auto *item = new QListWidgetItem(m_listWidget);
        QWidget *row = makeConversationRow(conversation);
        item->setSizeHint(row->sizeHint());
        m_listWidget->setItemWidget(item, row);
        m_rows.insert(conversation.id, row);
        if (conversation.id == m_currentConversationId)
            currentRow = m_listWidget->row(item);
    }

    if (currentRow >= 0)
        m_listWidget->setCurrentRow(currentRow);
    updateRowSelection();
}

QWidget *ConversationPanel::makeConversationRow(const ConversationInfo &conversation)
{
    auto *row = new QFrame;
    row->setObjectName(QStringLiteral("convRow"));
    row->setFixedHeight(64);
    row->setProperty("selected", false);
    // 行控件不接收鼠标事件，点击由列表处理（否则自定义行控件会吞掉点击）。
    row->setAttribute(Qt::WA_TransparentForMouseEvents);

    auto *layout = new QHBoxLayout(row);
    layout->setContentsMargins(8, 8, 8, 8);
    layout->setSpacing(10);

    // 群聊使用紫色「群」头像，单聊使用彩色首字头像。
    QLabel *avatar = nullptr;
    if (conversation.chatType == 1) {
        avatar = new QLabel(QStringLiteral("群"));
        avatar->setFixedSize(44, 44);
        avatar->setAlignment(Qt::AlignCenter);
        avatar->setStyleSheet(QStringLiteral(
            "background:#a78bfa; border-radius:22px; color:#ffffff;"
            " font-weight:600; font-size:15px;"));
    } else {
        avatar = UiHelper::makeAvatar(conversation.id, 44);
    }
    if (conversation.unreadCount > 0)
        UiHelper::attachUnreadDot(avatar);
    layout->addWidget(avatar, 0, Qt::AlignVCenter);

    auto *textColumn = new QVBoxLayout;
    textColumn->setSpacing(3);

    auto *nameRow = new QHBoxLayout;
    nameRow->setSpacing(6);
    auto *name = new QLabel;
    name->setObjectName(QStringLiteral("convName"));
    name->setText(QFontMetrics(name->font()).elidedText(conversation.id, Qt::ElideRight, 150));
    nameRow->addWidget(name);
    nameRow->addStretch(1);
    auto *time = new QLabel(UiHelper::formatListTime(conversation.lastTimestampMs));
    time->setObjectName(QStringLiteral("convTime"));
    nameRow->addWidget(time);
    textColumn->addLayout(nameRow);

    // 最新消息是「正在输入」命令时 lastMessage 为空，沿用上一条真实消息预览。
    QString previewText = conversation.lastMessage;
    QString previewFrom = conversation.lastFrom;
    if (previewText.isEmpty()) {
        previewText = m_lastPreviews.value(conversation.id);
        previewFrom.clear();
    } else {
        m_lastPreviews.insert(conversation.id, previewText);
    }
    // 群聊预览带上发送者，与截图「黄总: 大家好…」一致。
    if (conversation.chatType == 1 && !previewFrom.isEmpty())
        previewText = previewFrom + QStringLiteral(": ") + previewText;

    auto *preview = new QLabel;
    preview->setObjectName(QStringLiteral("convPreview"));
    preview->setText(QFontMetrics(preview->font()).elidedText(previewText, Qt::ElideRight, 190));
    textColumn->addWidget(preview);

    layout->addLayout(textColumn, 1);
    return row;
}

void ConversationPanel::updateRowSelection()
{
    // 自定义行控件盖住了 QListWidget 的选中绘制，选中态改为行内属性驱动。
    for (auto it = m_rows.constBegin(); it != m_rows.constEnd(); ++it) {
        QWidget *row = it.value();
        row->setProperty("selected", it.key() == m_currentConversationId);
        row->style()->unpolish(row);
        row->style()->polish(row);
    }
}
