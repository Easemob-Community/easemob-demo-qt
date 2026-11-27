#include "mainwindow.h"

#include "appstyle.h"
#include "chatpanel.h"
#include "contactspanel.h"
#include "conversationpanel.h"
#include "uihelpers.h"

#include <QButtonGroup>
#include <QDateTime>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QImage>
#include <QImageReader>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QStackedWidget>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

MainWindow::MainWindow(EmClientManager *client, QWidget *parent)
    : QMainWindow(parent)
    , m_client(client)
{
    setWindowTitle(QStringLiteral("环信即时通讯云"));
    resize(1200, 800);
    setMinimumSize(960, 640);
    setStyleSheet(QString::fromUtf8(kAppStyleSheet));

    // 附件状态变化可能非常频繁，这里做一次短防抖后再刷新消息列表。
    m_refreshTimer = new QTimer(this);
    m_refreshTimer->setSingleShot(true);
    m_refreshTimer->setInterval(200);
    connect(m_refreshTimer, &QTimer::timeout, this, &MainWindow::reloadCurrentMessages);

    auto *central = new QWidget;
    central->setObjectName(QStringLiteral("central"));
    setCentralWidget(central);

    auto *rootLayout = new QHBoxLayout(central);
    rootLayout->setContentsMargins(8, 8, 8, 8);
    rootLayout->setSpacing(8);
    rootLayout->addWidget(buildNavRail());

    // 右侧页面：0 消息页（会话列表 + 聊天区），1 通讯录。
    m_pageStack = new QStackedWidget;

    auto *chatPage = new QWidget;
    auto *chatLayout = new QHBoxLayout(chatPage);
    chatLayout->setContentsMargins(0, 0, 0, 0);
    chatLayout->setSpacing(8);
    m_conversationPanel = new ConversationPanel;
    m_chatPanel = new ChatPanel;
    m_chatPanel->setCurrentUser(m_client->currentUser());
    chatLayout->addWidget(m_conversationPanel);
    chatLayout->addWidget(m_chatPanel, 1);
    m_pageStack->addWidget(chatPage);
    m_contactsPanel = new ContactsPanel;
    m_pageStack->addWidget(m_contactsPanel);

    rootLayout->addWidget(m_pageStack, 1);

    // ===== 面板 → 主窗口 =====
    connect(m_conversationPanel, &ConversationPanel::conversationActivated,
            this, &MainWindow::openConversation);
    connect(m_conversationPanel, &ConversationPanel::addConversationRequested,
            this, &MainWindow::startNewConversation);
    connect(m_contactsPanel, &ContactsPanel::contactActivated,
            this, &MainWindow::openSingleChatWith);

    connect(m_chatPanel, &ChatPanel::sendText, this, [this](const QString &text) {
        m_client->sendText(m_currentConversationId, m_currentChatType, text);
    });
    connect(m_chatPanel, &ChatPanel::sendAttachment, this,
            [this](const QString &kind, const QString &path) {
                if (kind == QLatin1String("image")) {
                    QImageReader reader(path);
                    QSize size = reader.size();
                    if (size.isEmpty())
                        size = QImage(path).size();
                    m_client->sendImage(m_currentConversationId, m_currentChatType, path,
                                        size.width(), size.height());
                } else if (kind == QLatin1String("video")) {
                    m_client->sendVideo(m_currentConversationId, m_currentChatType, path);
                } else if (kind == QLatin1String("voice")) {
                    m_client->sendVoice(m_currentConversationId, m_currentChatType, path);
                } else {
                    const QFileInfo info(path);
                    m_client->sendFile(m_currentConversationId, m_currentChatType, path,
                                       info.fileName(), info.size());
                }
            });
    connect(m_chatPanel, &ChatPanel::recallRequested, this,
            [this](const QString &messageId) { m_client->recallMessage(messageId); });
    connect(m_chatPanel, &ChatPanel::refreshRequested, this, &MainWindow::reloadCurrentMessages);
    connect(m_chatPanel, &ChatPanel::logoutRequested, this, &MainWindow::logout);
    connect(m_chatPanel, &ChatPanel::attachmentDownloadRequested, this,
            [this](const QString &messageId, bool thumbnail, const QString &kind) {
                requestAttachmentDownload(messageId, thumbnail, kind, /*autoRequest=*/true);
            });
    connect(m_chatPanel, &ChatPanel::attachmentRetryRequested, this,
            [this](const QString &messageId, bool thumbnail, const QString &kind) {
                requestAttachmentDownload(messageId, thumbnail, kind, /*autoRequest=*/false);
            });

    // ===== SDK → 主窗口 =====
    connect(m_client, &EmClientManager::conversationsLoaded,
            this, &MainWindow::onConversationsLoaded);
    connect(m_client, &EmClientManager::conversationListChanged,
            this, &MainWindow::onConversationListChanged);
    connect(m_client, &EmClientManager::contactsLoaded,
            this, &MainWindow::onContactsLoaded);
    connect(m_client, &EmClientManager::contactsChanged,
            this, &MainWindow::onContactsChanged);
    connect(m_client, &EmClientManager::messagesLoaded,
            this, &MainWindow::onMessagesLoaded);
    connect(m_client, &EmClientManager::messageReceived,
            this, &MainWindow::onMessageReceived);
    connect(m_client, &EmClientManager::messageSent, this, &MainWindow::onMessageSent);
    connect(m_client, &EmClientManager::recalled, this, &MainWindow::onRecalled);
    connect(m_client, &EmClientManager::messagesChanged, this, &MainWindow::onMessagesChanged);
    connect(m_client, &EmClientManager::attachmentDownloaded,
            this, &MainWindow::onAttachmentDownloaded);
    connect(m_client, &EmClientManager::attachmentStatusChanged,
            this, &MainWindow::onAttachmentStatusChanged);
    connect(m_client, &EmClientManager::connectionStateChanged,
            this, &MainWindow::onConnectionStateChanged);
    connect(m_client, &EmClientManager::sessionEnded, this, &MainWindow::onSessionEnded);

    // 进入主页即拉取一次会话列表（本地优先）。
    m_client->fetchConversations();
}

MainWindow::~MainWindow() = default;

QWidget *MainWindow::buildNavRail()
{
    auto *rail = new QFrame;
    rail->setObjectName(QStringLiteral("rail"));
    rail->setFixedWidth(60);

    auto *layout = new QVBoxLayout(rail);
    layout->setContentsMargins(0, 10, 0, 10);
    layout->setSpacing(8);

    // 顶部：当前用户头像 + 在线小绿点（对齐截图）。
    QLabel *avatar = UiHelper::makeAvatar(m_client->currentUser(), 40);
    avatar->setToolTip(m_client->currentUser());
    auto *onlineDot = new QLabel(avatar);
    onlineDot->setFixedSize(10, 10);
    onlineDot->setStyleSheet(
        QStringLiteral("background:#00ff95; border:2px solid #ffffff; border-radius:5px;"));
    onlineDot->move(avatar->width() - 10, avatar->height() - 10);
    layout->addWidget(avatar, 0, Qt::AlignHCenter);
    layout->addSpacing(9);

    // 导航按钮：消息 / 通讯录（选中态淡紫底 + 紫色图标）。
    auto *navGroup = new QButtonGroup(rail);
    navGroup->setExclusive(true);

    const auto makeNavButton = [this](const QString &iconPath, const QString &tip) {
        auto *button = new QToolButton;
        button->setObjectName(QStringLiteral("navButton"));
        button->setIcon(UiHelper::navIcon(iconPath));
        button->setIconSize(QSize(24, 24));
        button->setFixedSize(40, 40);
        button->setCheckable(true);
        button->setCursor(Qt::PointingHandCursor);
        button->setToolTip(tip);
        return button;
    };

    m_chatNavButton = makeNavButton(QStringLiteral(":/icons/resources/icons/chat.svg"),
                                    QStringLiteral("消息"));
    m_chatNavButton->setChecked(true);
    navGroup->addButton(m_chatNavButton, 0);
    layout->addWidget(m_chatNavButton, 0, Qt::AlignHCenter);

    m_contactsNavButton = makeNavButton(QStringLiteral(":/icons/resources/icons/contacts.svg"),
                                        QStringLiteral("通讯录"));
    navGroup->addButton(m_contactsNavButton, 1);
    layout->addWidget(m_contactsNavButton, 0, Qt::AlignHCenter);

    connect(navGroup, &QButtonGroup::idClicked, this, &MainWindow::switchNav);

    layout->addStretch(1);

    // 底部工具区：设置（占位）与退出登录。
    auto *settingsButton = makeNavButton(QStringLiteral(":/icons/resources/icons/settings.svg"),
                                         QStringLiteral("设置（待实现）"));
    layout->addWidget(settingsButton, 0, Qt::AlignHCenter);
    layout->addSpacing(6);

    auto *logoutButton = makeNavButton(QStringLiteral(":/icons/resources/icons/logout.svg"),
                                       QStringLiteral("退出登录"));
    connect(logoutButton, &QToolButton::clicked, this, &MainWindow::logout);
    layout->addWidget(logoutButton, 0, Qt::AlignHCenter);

    return rail;
}

void MainWindow::switchNav(int index)
{
    m_pageStack->setCurrentIndex(index);
    m_chatNavButton->setChecked(index == 0);
    m_contactsNavButton->setChecked(index == 1);

    // 首次进入通讯录时才请求好友列表（本地优先，本地为空再找服务器）。
    if (index == 1 && !m_contactsRequested) {
        m_contactsRequested = true;
        m_contactsPanel->setLoading(true);
        m_client->fetchContacts();
    }
}

// ===== 会话相关 =====

void MainWindow::onConversationsLoaded(const QList<ConversationInfo> &conversations)
{
    m_conversations = conversations;
    // 手动发起但 SDK 尚未落库的会话：追加在列表末尾，避免输入中途消失。
    for (const QString &id : m_extraConversationIds) {
        bool exists = false;
        for (const ConversationInfo &info : m_conversations) {
            if (info.id == id) {
                exists = true;
                break;
            }
        }
        if (!exists) {
            ConversationInfo extra;
            extra.id = id;
            extra.chatType = 0;
            m_conversations.append(extra);
        }
    }
    m_conversationPanel->setConversations(m_conversations);
}

void MainWindow::onConversationListChanged()
{
    // SDK 通知会话列表变化（新消息、未读变化等），重新拉取刷新。
    m_client->fetchConversations();
}

void MainWindow::openConversation(const ConversationInfo &info)
{
    m_currentConversationId = info.id;
    m_currentChatType = info.chatType;

    m_conversationPanel->setCurrentConversation(info.id);
    m_conversationPanel->clearUnreadDot(info.id);
    m_chatPanel->openConversation(info.id, info.chatType, info.id);
    m_chatPanel->setOnline(m_client->isLoggedIn() && m_connectionState == 2);

    m_client->markConversationRead(info.id, info.chatType);
    m_client->fetchMessages(info.id, info.chatType);
}

void MainWindow::openSingleChatWith(const QString &username)
{
    // 从通讯录发起单聊：切回消息页。
    m_pageStack->setCurrentIndex(0);
    m_chatNavButton->setChecked(true);
    m_contactsNavButton->setChecked(false);

    for (const ConversationInfo &info : m_conversations) {
        if (info.id == username) {
            openConversation(info);
            return;
        }
    }
    if (!m_extraConversationIds.contains(username))
        m_extraConversationIds.append(username);

    ConversationInfo info;
    info.id = username;
    info.chatType = 0;
    openConversation(info);
    m_client->fetchConversations();
}

void MainWindow::startNewConversation()
{
    bool ok = false;
    const QString username = QInputDialog::getText(
        this, QStringLiteral("发起单聊"), QStringLiteral("对方用户名："),
        QLineEdit::Normal, QString(), &ok);
    if (!ok)
        return;
    const QString id = username.trimmed();
    if (id.isEmpty())
        return;
    openSingleChatWith(id);
}

// ===== 消息相关 =====

void MainWindow::onMessagesLoaded(const QString &conversationId,
                                  const QList<ChatMessage> &messages)
{
    // 仅渲染当前打开会话的结果，丢弃切换前的过期响应。
    if (conversationId != m_currentConversationId)
        return;
    m_chatPanel->showMessages(messages);
}

void MainWindow::onMessageReceived(const ChatMessage &message)
{
    // 「正在输入」命令：只更新输入提示，不插入消息气泡。
    if (UiHelper::isTypingCommand(message)) {
        if (message.conversationId != m_currentConversationId)
            return;
        m_chatPanel->setTypingVisible(message.commandAction == QLatin1String("TypingBegin"));
        return;
    }

    if (message.conversationId == m_currentConversationId) {
        // 对方真正发来消息后，输入提示立即失效。
        if (!message.outgoing)
            m_chatPanel->setTypingVisible(false);
        m_chatPanel->appendMessage(message);
        // 正在查看该会话：立即上报已读。
        m_client->markConversationRead(message.conversationId, message.chatType);
    }
    // 会话列表的预览与未读角标统一由 conversationListChanged 触发刷新。
}

void MainWindow::onMessageSent(const QString &conversationId, const QString &messageId,
                               const QString &error)
{
    Q_UNUSED(messageId);
    if (conversationId != m_currentConversationId)
        return;
    if (!error.isEmpty())
        m_chatPanel->markLastSendFailed();
}

void MainWindow::onRecalled(const QString &error)
{
    // 撤回成功后重新加载当前会话；失败时保持界面不变。
    if (error.isEmpty())
        reloadCurrentMessages();
}

void MainWindow::onMessagesChanged()
{
    // 对方撤回或消息内容变化时刷新当前会话。
    reloadCurrentMessages();
}

void MainWindow::onConnectionStateChanged(int state, const QString &detail)
{
    Q_UNUSED(detail);
    m_connectionState = state;
    m_conversationPanel->setConnectionStatus(state);
    m_chatPanel->setOnline(m_client->isLoggedIn() && state == 2);
}

void MainWindow::onSessionEnded(const QString &detail)
{
    // 主动退出登录触发的会话结束不再提示（登出流程会带回到登录页）。
    if (m_loggingOut)
        return;
    QMessageBox::information(this, QStringLiteral("提示"),
                             detail.isEmpty()
                                 ? QStringLiteral("会话已结束，请重新登录")
                                 : QStringLiteral("会话已结束：%1").arg(detail));
    // 触发登出流程，由 main.cpp 带回到登录页。
    logout();
}

// ===== 附件下载 =====

void MainWindow::requestAttachmentDownload(const QString &messageId, bool thumbnail,
                                           const QString &kind, bool autoRequest)
{
    if (messageId.isEmpty())
        return;

    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const bool inFlight = m_downloading.contains(messageId);

    if (autoRequest) {
        // 自动请求跳过进行中/失败过的消息，避免重复下载与
        // 「刷新→失败→刷新」死循环。
        if (inFlight || m_downloadFailed.contains(messageId))
            return;
    } else if (inFlight) {
        // 用户点击了仍在下载中的消息：10 秒内视为正常在途，忽略本次点击，
        // 否则会向 Core 发起重复任务并得到 busy（pending operation）。
        if (now - m_downloadStartedMs.value(messageId) < 10 * 1000) {
            qInfo("[attachment] 仍在下载中，忽略重复请求 id=%s", qUtf8Printable(messageId));
            return;
        }
        // 超过 10 秒仍在“下载中”，视为卡住，清掉状态后重试。
        m_downloading.remove(messageId);
    } else {
        // 手动重试：清掉失败记录。
        m_downloadFailed.remove(messageId);
    }

    m_downloading.insert(messageId);
    m_downloadStartedMs.insert(messageId, now);
    m_downloadFlags.insert(messageId, thumbnail);
    m_downloadKinds.insert(messageId, kind);
    m_client->downloadAttachment(messageId, thumbnail);
}

void MainWindow::onAttachmentDownloaded(const QString &messageId, const QString &error)
{
    // 下载结束（无论成功失败）都移出请求集合。
    m_downloading.remove(messageId);
    m_downloadStartedMs.remove(messageId);
    const bool wasThumbnail = m_downloadFlags.take(messageId);
    const QString kind = m_downloadKinds.value(messageId);

    // busy（code=5，Message already has a pending operation）：Core 对该消息
    // 已有附件任务在跑（例如自动下载缩略图），稍后重试即可，不算失败。
    if (error.contains(QLatin1String("pending operation"), Qt::CaseInsensitive)) {
        const int retries = m_downloadRetries.value(messageId);
        if (retries < 3) {
            m_downloadRetries.insert(messageId, retries + 1);
            QTimer::singleShot(1500, this, [this, messageId, wasThumbnail, kind] {
                requestAttachmentDownload(messageId, wasThumbnail, kind,
                                          /*autoRequest=*/false);
            });
            return;
        }
    }
    m_downloadRetries.remove(messageId);

    // 原图下载失败（例如服务端 403/文件已失效）时，图片自动降级去下缩略图，
    // 缩略图是独立资源，通常仍然可用；两种都失败才标记为失败。
    if (!error.isEmpty() && kind == QLatin1String("image") && !wasThumbnail
        && !m_thumbFallbackTried.contains(messageId)) {
        m_thumbFallbackTried.insert(messageId);
        qInfo("[attachment] 原图下载失败，降级请求缩略图 id=%s",
              qUtf8Printable(messageId));
        QTimer::singleShot(0, this, [this, messageId, kind] {
            requestAttachmentDownload(messageId, /*thumbnail=*/true, kind,
                                      /*autoRequest=*/false);
        });
        return;
    }

    // 记录失败，避免自动重试死循环。
    if (error.isEmpty())
        m_downloadFailed.remove(messageId);
    else
        m_downloadFailed.insert(messageId);
    m_downloadKinds.remove(messageId);
    // 把结果告诉聊天面板：成功后才展示缩略图/原图，失败后允许回退显示缩略图。
    m_chatPanel->onAttachmentDownloadFinished(messageId, error.isEmpty());
    // 重新加载消息，让界面按最新本地文件状态渲染。
    reloadCurrentMessages();
}

void MainWindow::onAttachmentStatusChanged()
{
    // 用短防抖合并连续的附件状态回调，避免频繁重建消息列表。
    if (m_refreshTimer)
        m_refreshTimer->start();
}

// ===== 其它 =====

void MainWindow::onContactsLoaded(const QList<ContactInfo> &contacts)
{
    m_contactsPanel->setContacts(contacts);
}

void MainWindow::onContactsChanged()
{
    // 好友关系变化（添加/被同意/删除等）后重新拉取（本地优先）。
    m_client->fetchContacts();
}

void MainWindow::reloadCurrentMessages()
{
    if (m_currentConversationId.isEmpty())
        return;
    m_client->fetchMessages(m_currentConversationId, m_currentChatType);
}

void MainWindow::logout()
{
    m_loggingOut = true;
    m_client->logout();
}
