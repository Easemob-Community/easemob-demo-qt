#include "chatpanel.h"

#include "composerwidget.h"
#include "uihelpers.h"

#include <QAction>
#include <QClipboard>
#include <QDateTime>
#include <QDebug>
#include <QDesktopServices>
#include <QFileInfo>
#include <QFontMetrics>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QImageReader>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QMovie>
#include <QPushButton>
#include <QStackedWidget>
#include <QStyle>
#include <QTimer>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>
#include <QtMath>

namespace {
// 判断附件是否已有可用的本地文件。
// SDK 返回的 local_path 可能指向已被删除、或从未下载成功的文件（0 字节），
// 因此必须真实检查文件是否存在且非空，不能只看路径是否为空字符串。
bool hasUsableLocalFile(const QString &path)
{
    if (path.isEmpty())
        return false;
    // qrc 内资源无需检查磁盘。
    if (path.startsWith(QLatin1Char(':')))
        return true;
    const QFileInfo info(path);
    return info.exists() && info.isFile() && info.size() > 0;
}
} // namespace

ChatPanel::ChatPanel(QWidget *parent)
    : QFrame(parent)
{
    setObjectName(QStringLiteral("card"));

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(m_stack = new QStackedWidget);

    m_stack->addWidget(buildEmptyPage());
    m_stack->addWidget(buildChatContent());
    m_stack->setCurrentIndex(0);
}

QWidget *ChatPanel::buildEmptyPage()
{
    // 空状态：对齐网页版（大图标 + 标题 + 防诈骗提示）。
    auto *page = new QWidget;
    auto *layout = new QVBoxLayout(page);
    layout->addStretch(1);

    auto *icon = new QLabel;
    icon->setPixmap(UiHelper::tintedPixmap(QStringLiteral(":/icons/resources/icons/empty_chat.svg"),
                                           QColor(QStringLiteral("#d9d9d9")), 100));
    icon->setAlignment(Qt::AlignCenter);
    layout->addWidget(icon);
    layout->addSpacing(12);

    auto *title = new QLabel(QStringLiteral("环信 IM Demo | 仅供功能体验"));
    title->setObjectName(QStringLiteral("emptyTitle"));
    title->setAlignment(Qt::AlignCenter);
    layout->addWidget(title);
    layout->addSpacing(8);

    auto *subtitle = new QLabel(
        QStringLiteral("请勿轻信转账、汇款、中奖等信息，谨慎接听陌生来电，谨防诈骗"));
    subtitle->setObjectName(QStringLiteral("emptySubtitle"));
    subtitle->setAlignment(Qt::AlignCenter);
    layout->addWidget(subtitle);
    layout->addStretch(1);
    return page;
}

QWidget *ChatPanel::buildChatContent()
{
    auto *content = new QWidget;
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    buildHeader(content);
    layout->addWidget(m_messageList, 1);

    // 输入区：工具条 + 输入框的组合外框，右侧发送按钮。
    auto *inputArea = new QWidget;
    auto *inputLayout = new QHBoxLayout(inputArea);
    inputLayout->setContentsMargins(12, 8, 12, 12);
    inputLayout->setSpacing(10);
    m_composer = new ComposerWidget;
    inputLayout->addWidget(m_composer, 1);

    m_sendButton = new QPushButton(QStringLiteral("发送"));
    m_sendButton->setObjectName(QStringLiteral("sendButton"));
    m_sendButton->setCursor(Qt::PointingHandCursor);
    m_sendButton->setFixedHeight(40);
    inputLayout->addWidget(m_sendButton, 0, Qt::AlignBottom);
    layout->addWidget(inputArea);

    connect(m_sendButton, &QPushButton::clicked, this, &ChatPanel::sendCurrentInput);
    connect(m_composer, &ComposerWidget::sendRequested, this, &ChatPanel::sendCurrentInput);
    connect(m_composer, &ComposerWidget::sendAttachment,
            this, &ChatPanel::handleComposerAttachment);

    // 对方正在输入提示的超时隐藏。
    m_typingTimer = new QTimer(this);
    m_typingTimer->setSingleShot(true);
    m_typingTimer->setInterval(6000);
    connect(m_typingTimer, &QTimer::timeout, this, [this] { setTypingVisible(false); });

    return content;
}

void ChatPanel::buildHeader(QWidget *chatContent)
{
    auto *layout = static_cast<QVBoxLayout *>(chatContent->layout());

    auto *header = new QFrame;
    header->setObjectName(QStringLiteral("chatHeader"));
    header->setFixedHeight(64);
    auto *headerLayout = new QHBoxLayout(header);
    headerLayout->setContentsMargins(16, 8, 12, 8);
    headerLayout->setSpacing(8);

    // 名称 + 状态两行。
    auto *titleColumn = new QVBoxLayout;
    titleColumn->setSpacing(2);
    m_titleLabel = new QLabel;
    m_titleLabel->setObjectName(QStringLiteral("chatTitle"));
    titleColumn->addWidget(m_titleLabel);
    auto *statusRow = new QHBoxLayout;
    statusRow->setSpacing(4);
    m_statusLabel = new QLabel;
    m_statusLabel->setObjectName(QStringLiteral("chatStatus"));
    statusRow->addWidget(m_statusLabel);
    m_typeHintLabel = new QLabel;
    m_typeHintLabel->setObjectName(QStringLiteral("chatTypeHint"));
    statusRow->addWidget(m_typeHintLabel);
    statusRow->addStretch(1);
    titleColumn->addLayout(statusRow);
    headerLayout->addLayout(titleColumn, 1);

    m_typingLabel = new QLabel(QStringLiteral("对方正在输入…"));
    m_typingLabel->setObjectName(QStringLiteral("typingLabel"));
    m_typingLabel->hide();
    headerLayout->addWidget(m_typingLabel);

    // 右上角「⋯」菜单：刷新消息 / 退出登录。
    auto *moreButton = new QToolButton;
    moreButton->setObjectName(QStringLiteral("moreButton"));
    moreButton->setText(QStringLiteral("⋯"));
    moreButton->setFixedSize(28, 28);
    moreButton->setCursor(Qt::PointingHandCursor);
    moreButton->setPopupMode(QToolButton::InstantPopup);
    auto *menu = new QMenu(moreButton);
    QAction *refreshAction = menu->addAction(QStringLiteral("刷新消息"));
    connect(refreshAction, &QAction::triggered, this, &ChatPanel::refreshRequested);
    QAction *logoutAction = menu->addAction(QStringLiteral("退出登录"));
    connect(logoutAction, &QAction::triggered, this, &ChatPanel::logoutRequested);
    moreButton->setMenu(menu);
    headerLayout->addWidget(moreButton);

    layout->addWidget(header);

    // 消息列表（右键菜单支持撤回/复制）。
    m_messageList = new QListWidget;
    m_messageList->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_messageList->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_messageList->setSelectionMode(QAbstractItemView::NoSelection);
    m_messageList->setFocusPolicy(Qt::NoFocus);
    m_messageList->setSpacing(6);
    m_messageList->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_messageList, &QListWidget::customContextMenuRequested,
            this, &ChatPanel::showMessageMenu);
}

void ChatPanel::setCurrentUser(const QString &user)
{
    m_currentUser = user;
}

void ChatPanel::openConversation(const QString &id, int chatType, const QString &title)
{
    m_conversationId = id;
    m_chatType = chatType;
    m_pendingStatusLabel = nullptr;
    m_lastMessageTimestamp = 0;

    m_titleLabel->setText(title);
    m_typeHintLabel->setText(chatType == 0
                                 ? QString()
                                 : QStringLiteral("· %1").arg(UiHelper::chatTypeHint(chatType)));
    m_stack->setCurrentIndex(1);
    m_messageList->clear();
    setTypingVisible(false);
    m_composer->focusInput();
}

void ChatPanel::setOnline(bool online)
{
    m_statusLabel->setText(online ? QStringLiteral("在线") : QStringLiteral("离线"));
    m_statusLabel->setStyleSheet(online ? QStringLiteral("color:#00b578;")
                                        : QStringLiteral("color:#b7c1c7;"));
}

void ChatPanel::showMessages(const QList<ChatMessage> &messages)
{
    m_messageList->clear();
    m_pendingStatusLabel = nullptr;
    m_lastMessageTimestamp = 0;
    for (const ChatMessage &message : messages) {
        // 「正在输入」命令不是聊天内容，历史里也不显示。
        if (UiHelper::isTypingCommand(message))
            continue;
        appendMessage(message);
    }
}

void ChatPanel::appendMessage(const ChatMessage &message)
{
    appendTimeSeparatorIfNeeded(message.timestampMs);
    QWidget *row = makeMessageRow(message);
    auto *item = new QListWidgetItem(m_messageList);
    item->setSizeHint(row->sizeHint());
    // 消息快照存进 item，供右键菜单（撤回 / 复制）使用。
    item->setData(Qt::UserRole, QVariant::fromValue(message));
    m_messageList->setItemWidget(item, row);
    m_messageList->scrollToBottom();

    // 收到的附件消息若还没有可用的本地文件（路径为空或文件已被删除）：
    // - 图片/视频：自动下载缩略图展示；原图等用户点击时再判断、下载。
    // - 语音/文件：没有缩略图，自动下载完整文件。
    if (!message.outgoing && !message.id.isEmpty()
        && (message.kind == QLatin1String("image") || message.kind == QLatin1String("video")
            || message.kind == QLatin1String("voice") || message.kind == QLatin1String("file"))) {
        if (hasUsableLocalFile(message.localPath))
            return;
        qInfo("[attachment] 本地文件不存在 id=%s kind=%s localPath=%s",
              qUtf8Printable(message.id), qUtf8Printable(message.kind),
              qUtf8Printable(message.localPath.isEmpty()
                                 ? QStringLiteral("(空)")
                                 : message.localPath));
        // 图片/视频每条消息只自动请求一次，失败后可点击占位卡片重试；
        // 避免「刷新 → 失败 → 刷新」死循环。
        if (message.kind == QLatin1String("image") || message.kind == QLatin1String("video")) {
            if (m_originalsRequested.contains(message.id)
                || m_failedDownloads.contains(message.id)) {
                return;
            }
            m_originalsRequested.insert(message.id);
            // GIF 的缩略图是静态图，无法播放动画，直接下载原图展示；
            // 其余图片/视频先下缩略图，原图等用户点击时再下。
            const bool thumbnail = !message.isGif;
            emit attachmentDownloadRequested(message.id, thumbnail, message.kind);
            return;
        }
        emit attachmentDownloadRequested(message.id, /*thumbnail=*/false, message.kind);
    }
}

void ChatPanel::setTypingVisible(bool visible)
{
    m_typingLabel->setVisible(visible);
    // 显示时启动超时兜底，避免对方未发 TypingEnd 时提示一直停留。
    if (visible)
        m_typingTimer->start();
    else
        m_typingTimer->stop();
}

void ChatPanel::onAttachmentDownloadFinished(const QString &messageId, bool ok)
{
    // 成功：清掉失败标记；失败：占位卡片显示「点击重试」。
    if (ok)
        m_failedDownloads.remove(messageId);
    else
        m_failedDownloads.insert(messageId);
}

void ChatPanel::markLastSendFailed()
{
    if (!m_pendingStatusLabel)
        return;
    m_pendingStatusLabel->setText(QStringLiteral("发送失败"));
    m_pendingStatusLabel->setProperty("failed", true);
    m_pendingStatusLabel->style()->unpolish(m_pendingStatusLabel);
    m_pendingStatusLabel->style()->polish(m_pendingStatusLabel);
    m_pendingStatusLabel = nullptr;
}

void ChatPanel::sendCurrentInput()
{
    const QString text = m_composer->text().trimmed();
    if (text.isEmpty() || m_conversationId.isEmpty())
        return;

    // 乐观回显：先上屏，发送结果由 MainWindow 回传后处理失败标记。
    ChatMessage message;
    message.conversationId = m_conversationId;
    message.chatType = m_chatType;
    message.from = m_currentUser;
    message.kind = QStringLiteral("text");
    message.text = text;
    message.timestampMs = QDateTime::currentMSecsSinceEpoch();
    message.outgoing = true;
    appendMessage(message);

    m_composer->clear();
    emit sendText(text);
}

void ChatPanel::handleComposerAttachment(const QString &kind, const QString &path)
{
    if (m_conversationId.isEmpty() || path.isEmpty())
        return;

    // 选中文件后先复制到应用数据目录：发送与后续渲染都读写自己的目录，
    // 避免重启后再次读取「下载/桌面/文稿」触发系统隐私授权弹窗。
    QString localPath = UiHelper::cacheAttachment(path);
    if (localPath.isEmpty())
        localPath = path; // 复制失败时退回原路径

    // 展示名与大小取副本（同名同内容），避免再次 stat 受保护目录里的原文件。
    const QFileInfo info(localPath);
    ChatMessage echo;
    echo.conversationId = m_conversationId;
    echo.chatType = m_chatType;
    echo.from = m_currentUser;
    echo.kind = kind;
    echo.localPath = localPath;
    echo.fileName = info.fileName();
    echo.fileSize = info.size();
    echo.timestampMs = QDateTime::currentMSecsSinceEpoch();
    echo.outgoing = true;

    // 图片需要原图宽高，用于接收端排版。
    if (kind == QLatin1String("image")) {
        QImageReader reader(localPath);
        QSize size = reader.size();
        if (size.isEmpty())
            size = QImage(localPath).size();
        echo.imageWidth = size.width();
        echo.imageHeight = size.height();
    }

    appendMessage(echo);
    emit sendAttachment(kind, localPath);
}

// ===== 消息渲染 =====

QWidget *ChatPanel::makeTextBubble(const ChatMessage &message)
{
    constexpr int kBubbleMaxWidth = 380;
    constexpr int kPaddingH = 14; // 与 QSS 的左右内边距保持一致
    constexpr int kPaddingV = 10; // 与 QSS 的上下内边距保持一致

    auto *bubble = new QLabel(message.text);
    bubble->setObjectName(message.outgoing ? QStringLiteral("bubbleSelf")
                                           : QStringLiteral("bubblePeer"));
    // 纯文本显示：消息里出现尖括号时不会被当成富文本解析。
    bubble->setTextFormat(Qt::PlainText);
    bubble->setWordWrap(true);
    QFont font = bubble->font();
    font.setPixelSize(14);
    bubble->setFont(font);
    bubble->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);

    const QSize textSize =
        UiHelper::measureBubbleText(message.text, font, kBubbleMaxWidth - kPaddingH * 2);
    // 内容宽度留 4px 余量：QLabel 内部换行按整数像素计算，刚好等宽时会多折一行。
    bubble->setFixedSize(qMin(kBubbleMaxWidth, textSize.width() + kPaddingH * 2 + 4),
                         textSize.height() + kPaddingV * 2 + 2);
    return bubble;
}

QWidget *ChatPanel::makeImagePlaceholder(const ChatMessage &message, const QString &subtitle)
{
    auto *card = new ClickableFrame;
    card->setObjectName(message.outgoing ? QStringLiteral("attachSelf")
                                         : QStringLiteral("attachPeer"));
    card->setFixedWidth(230);
    card->setCursor(Qt::PointingHandCursor);
    card->setToolTip(QStringLiteral("点击加载图片"));
    card->onClick = [this, message] {
        // 有消息 ID 时请求下载（手动重试，允许重试失败项），否则尝试打开本地文件。
        // 与自动请求保持一致：GIF 要原图，普通图片/视频要缩略图。
        if (message.id.isEmpty()) {
            openAttachment(message);
        } else {
            const bool thumbnail = message.kind == QLatin1String("video")
                                   || (message.kind == QLatin1String("image")
                                       && !message.isGif);
            emit attachmentRetryRequested(message.id, thumbnail, message.kind);
        }
    };

    auto *layout = new QHBoxLayout(card);
    layout->setContentsMargins(12, 10, 12, 10);
    layout->setSpacing(10);
    auto *icon = new QLabel;
    icon->setPixmap(UiHelper::tintedPixmap(
        QStringLiteral(":/icons/resources/icons/image.svg"),
        message.outgoing ? QColor(Qt::white) : QColor(QStringLiteral("#6b7280")), 22));
    layout->addWidget(icon, 0, Qt::AlignVCenter);
    auto *column = new QVBoxLayout;
    column->setSpacing(2);
    auto *title = new QLabel(QStringLiteral("图片"));
    title->setObjectName(message.outgoing ? QStringLiteral("attachTitleOnDark")
                                          : QStringLiteral("attachTitle"));
    column->addWidget(title);
    auto *subtitleLabel = new QLabel(subtitle);
    subtitleLabel->setObjectName(message.outgoing ? QStringLiteral("attachSubOnDark")
                                                  : QStringLiteral("attachSub"));
    column->addWidget(subtitleLabel);
    layout->addLayout(column, 1);
    return card;
}

QWidget *ChatPanel::makeImageContent(const ChatMessage &message)
{
    // 图片按最大 220px 等比缩放显示；没有本地文件时退化为可点击的占位卡片。
    constexpr int kMaxImageSide = 220;

    // 先确认本地文件真实存在：SDK 可能返回一个已被删除/未下载成功的路径，
    // 此时应按照「没有本地文件」处理，继续触发下载而不是读一个不存在的文件。
    const bool hasFile = hasUsableLocalFile(message.localPath);

    // 应用数据目录以外的文件（例如历史消息里指向「下载」的路径）不主动读取，
    // 避免每次启动/渲染都触发 macOS 的文件与文件夹授权弹窗；改为点击后再打开。
    if (hasFile && !UiHelper::isInsideAppData(message.localPath))
        return makeImagePlaceholder(message, QStringLiteral("点击查看"));

    // 收到的图片：缩略图由 SDK 自动下载，本地有文件（缩略图或原图）就直接展示；
    // 还没有任何本地文件时显示占位卡片，等自动下载的缩略图落盘后刷新展示。
    if (!message.outgoing && !hasFile) {
        const QString subtitle = message.id.isEmpty()
                                     ? QStringLiteral("暂无图片")
                                     : (m_failedDownloads.contains(message.id)
                                            ? QStringLiteral("点击重试")
                                            : QStringLiteral("下载中…"));
        return makeImagePlaceholder(message, subtitle);
    }

    QPixmap pixmap;
    if (hasFile) {
        // Qt 按文件头（magic bytes）自动探测图片格式，与后缀名无关，
        // SDK 下载的「<uuid>?size=small」这类无后缀文件可以直接读。
        // 先用 QMovie 探测：GIF 等动画格式会返回有效对象，静态图片
        // （PNG/JPG）返回无效，交给下面的静态渲染。这样不依赖 is_gif
        // 标记或文件扩展名，收到的 GIF 只要原始文件下载完成就能播放动画。
        auto *movie = new QMovie(message.localPath);
        if (movie->isValid()) {
            QImageReader sizeReader(message.localPath);
            const QSize original = sizeReader.size();
            QSize scaled = original.isEmpty()
                               ? QSize(kMaxImageSide, kMaxImageSide)
                               : original.scaled(kMaxImageSide, kMaxImageSide,
                                                 Qt::KeepAspectRatio);
            if (scaled.isEmpty())
                scaled = QSize(kMaxImageSide, kMaxImageSide);

            auto *movieLabel = new ClickableLabel;
            movieLabel->setObjectName(QStringLiteral("imagePreview"));
            movieLabel->setToolTip(message.fileName.isEmpty() ? QStringLiteral("点击查看图片")
                                                              : message.fileName);
            movieLabel->setCursor(Qt::PointingHandCursor);
            movieLabel->onClick = [this, message] { openAttachment(message); };
            // QMovie 交给 label 管理，随控件一起销毁。
            movie->setParent(movieLabel);
            movie->setScaledSize(scaled);
            movieLabel->setMovie(movie);
            movieLabel->setFixedSize(scaled);
            movie->start();
            return movieLabel;
        }
        delete movie;

        QImageReader reader(message.localPath);
        reader.setAutoTransform(true);
        if (reader.canRead()) {
            const QSize original = reader.size();
            if (!original.isEmpty()) {
                // 只解码到目标尺寸，避免大图整张解码拖慢列表。
                reader.setScaledSize(original.scaled(kMaxImageSide, kMaxImageSide,
                                                     Qt::KeepAspectRatio));
            }
            pixmap = QPixmap::fromImage(reader.read());
        }
        if (pixmap.isNull()) {
            pixmap.load(message.localPath);
            if (!pixmap.isNull()) {
                pixmap = pixmap.scaled(kMaxImageSide, kMaxImageSide, Qt::KeepAspectRatio,
                                       Qt::SmoothTransformation);
            }
        }
    }
    if (pixmap.isNull()) {
        // 下载失败且没有可显示的文件时，提示可手动重试。
        return makeImagePlaceholder(message, m_failedDownloads.contains(message.id)
                                                 ? QStringLiteral("点击重试")
                                                 : QStringLiteral("点击加载"));
    }

    auto *label = new ClickableLabel;
    label->setObjectName(QStringLiteral("imagePreview"));
    label->setPixmap(pixmap);
    label->setFixedSize(pixmap.size());
    label->setToolTip(message.fileName.isEmpty() ? QStringLiteral("点击查看图片")
                                                 : message.fileName);
    label->setCursor(Qt::PointingHandCursor);
    label->onClick = [this, message] { openAttachment(message); };
    return label;
}

QWidget *ChatPanel::makeAttachmentCard(const ChatMessage &message)
{
    // 文件 / 视频 / 语音统一用「图标 + 标题 + 说明」的卡片样式。
    const bool dark = message.outgoing;
    QString iconPath;
    QString title;
    QString subtitle;
    if (message.kind == QLatin1String("file")) {
        iconPath = QStringLiteral(":/icons/resources/icons/file.svg");
        title = message.fileName.isEmpty() ? QStringLiteral("文件") : message.fileName;
        subtitle = UiHelper::formatFileSize(message.fileSize);
    } else if (message.kind == QLatin1String("video")) {
        iconPath = QStringLiteral(":/icons/resources/icons/video.svg");
        title = QStringLiteral("视频");
        subtitle = message.durationSeconds > 0
                       ? QStringLiteral("%1 秒").arg(message.durationSeconds)
                       : QStringLiteral("点击查看");
    } else {
        iconPath = QStringLiteral(":/icons/resources/icons/mic.svg");
        title = QStringLiteral("语音");
        subtitle = message.durationSeconds > 0
                       ? QStringLiteral("%1 秒").arg(message.durationSeconds)
                       : QStringLiteral("语音消息");
    }

    auto *card = new ClickableFrame;
    card->setObjectName(dark ? QStringLiteral("attachSelf") : QStringLiteral("attachPeer"));
    card->setFixedWidth(230);
    const bool hasFile = hasUsableLocalFile(message.localPath);
    card->setToolTip(hasFile ? message.localPath : QStringLiteral("点击下载"));
    card->setCursor(Qt::PointingHandCursor);
    card->onClick = [this, message] { openAttachment(message); };

    auto *layout = new QHBoxLayout(card);
    layout->setContentsMargins(12, 10, 12, 10);
    layout->setSpacing(10);

    auto *icon = new QLabel;
    icon->setPixmap(UiHelper::tintedPixmap(
        iconPath, dark ? QColor(Qt::white) : QColor(QStringLiteral("#6b7280")), 22));
    layout->addWidget(icon, 0, Qt::AlignVCenter);

    auto *column = new QVBoxLayout;
    column->setSpacing(2);
    auto *titleLabel = new QLabel;
    titleLabel->setObjectName(dark ? QStringLiteral("attachTitleOnDark")
                                   : QStringLiteral("attachTitle"));
    titleLabel->setText(QFontMetrics(titleLabel->font()).elidedText(title, Qt::ElideMiddle, 160));
    column->addWidget(titleLabel);
    auto *subtitleLabel = new QLabel(subtitle);
    subtitleLabel->setObjectName(dark ? QStringLiteral("attachSubOnDark")
                                      : QStringLiteral("attachSub"));
    column->addWidget(subtitleLabel);
    layout->addLayout(column, 1);
    return card;
}

QWidget *ChatPanel::buildMessageContent(const ChatMessage &message)
{
    if (message.kind == QLatin1String("image"))
        return makeImageContent(message);
    if (message.kind == QLatin1String("file") || message.kind == QLatin1String("video")
        || message.kind == QLatin1String("voice"))
        return makeAttachmentCard(message);
    return makeTextBubble(message);
}

QWidget *ChatPanel::makeMessageRow(const ChatMessage &message)
{
    QWidget *content = buildMessageContent(message);

    auto *row = new QWidget;
    auto *rowLayout = new QHBoxLayout(row);
    rowLayout->setContentsMargins(16, 0, 16, 0);
    rowLayout->setSpacing(8);

    if (message.outgoing) {
        // 自己：右侧气泡/卡片 + 状态 + 自己的头像（对齐截图）。
        auto *column = new QVBoxLayout;
        column->setSpacing(3);
        column->addWidget(content, 0, Qt::AlignRight);

        auto *status = new QLabel;
        status->setObjectName(QStringLiteral("msgStatus"));
        status->setAlignment(Qt::AlignRight);
        column->addWidget(status);
        m_pendingStatusLabel = status;

        rowLayout->addStretch(1);
        rowLayout->addLayout(column);
        rowLayout->addWidget(UiHelper::makeAvatar(m_currentUser, 36), 0, Qt::AlignTop);
    } else {
        // 对方：左侧头像 + 内容；群聊在内容上方显示发送者昵称。
        auto *column = new QVBoxLayout;
        column->setSpacing(3);
        if (message.chatType != 0) {
            auto *peerName = new QLabel(message.from);
            peerName->setObjectName(QStringLiteral("peerName"));
            column->addWidget(peerName);
        }
        column->addWidget(content, 0, Qt::AlignLeft);
        rowLayout->addWidget(UiHelper::makeAvatar(message.from, 36), 0, Qt::AlignTop);
        rowLayout->addLayout(column);
        rowLayout->addStretch(1);
    }

    return row;
}

QWidget *ChatPanel::makeTimeSeparator(const QString &text)
{
    auto *row = new QWidget;
    auto *layout = new QHBoxLayout(row);
    layout->setContentsMargins(0, 12, 0, 6);
    auto *pill = new QLabel(text);
    pill->setObjectName(QStringLiteral("timeSeparator"));
    layout->addStretch(1);
    layout->addWidget(pill);
    layout->addStretch(1);
    return row;
}

void ChatPanel::appendTimeSeparatorIfNeeded(qint64 timestampMs)
{
    if (timestampMs <= 0)
        return;
    // 与上一条消息间隔不足 5 分钟时不重复插入时间条。
    if (m_lastMessageTimestamp > 0 && timestampMs - m_lastMessageTimestamp < 5 * 60 * 1000)
        return;
    m_lastMessageTimestamp = timestampMs;

    auto *separator = makeTimeSeparator(UiHelper::formatSeparatorTime(timestampMs));
    auto *item = new QListWidgetItem(m_messageList);
    item->setSizeHint(separator->sizeHint());
    item->setFlags(Qt::NoItemFlags);
    m_messageList->setItemWidget(item, separator);
}

// ===== 消息操作 =====

void ChatPanel::openAttachment(const ChatMessage &message)
{
    const bool hasFile = hasUsableLocalFile(message.localPath);

    // 图片：点击时判断本地是否已有原图。有原图直接打开；
    // 只有缩略图或没有文件时，先下载原图（下载完成刷新后再次点击即可打开）。
    if (message.kind == QLatin1String("image")) {
        if (hasFile && !message.localIsThumbnail) {
            QDesktopServices::openUrl(QUrl::fromLocalFile(message.localPath));
            return;
        }
        qInfo("[attachment] 点击时本地无原图，请求下载 id=%s localPath=%s",
              qUtf8Printable(message.id),
              qUtf8Printable(message.localPath.isEmpty()
                                 ? QStringLiteral("(空)")
                                 : message.localPath));
        emit attachmentRetryRequested(message.id, /*thumbnail=*/false, message.kind);
        return;
    }

    // 其他附件：已有本地文件就用系统默认程序打开（视频/语音/文件）。
    if (hasFile) {
        QDesktopServices::openUrl(QUrl::fromLocalFile(message.localPath));
        return;
    }
    // 没有本地文件：请外部重新发起下载（用户手动点击允许重试）。
    const bool thumbnail = message.kind == QLatin1String("video");
    emit attachmentRetryRequested(message.id, thumbnail, message.kind);
}

void ChatPanel::showMessageMenu(const QPoint &position)
{
    QListWidgetItem *item = m_messageList->itemAt(position);
    if (!item)
        return;
    const ChatMessage message = item->data(Qt::UserRole).value<ChatMessage>();

    QMenu menu(this);
    QAction *recallAction = nullptr;
    QAction *copyAction = nullptr;
    // 只有自己发送且已落库（有消息 ID）的消息才能撤回。
    if (message.outgoing && !message.id.isEmpty())
        recallAction = menu.addAction(QStringLiteral("撤回"));
    if (message.kind == QLatin1String("text"))
        copyAction = menu.addAction(QStringLiteral("复制"));
    if (menu.isEmpty())
        return;

    QAction *chosen = menu.exec(m_messageList->viewport()->mapToGlobal(position));
    if (!chosen)
        return;
    if (chosen == recallAction)
        emit recallRequested(message.id);
    else if (chosen == copyAction)
        QGuiApplication::clipboard()->setText(message.text);
}
