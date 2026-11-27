#include "composerwidget.h"

#include "uihelpers.h"

#include <QFileDialog>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QInputMethodEvent>
#include <QKeyEvent>
#include <QMenu>
#include <QPlainTextEdit>
#include <QStyle>
#include <QTextDocument>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidgetAction>
#include <QtMath>

namespace {

// 输入框占位文案；有内容或正在输入法组词时隐藏。
const char kInputPlaceholder[] = "请输入消息...";

} // 匿名命名空间结束

ComposerWidget::ComposerWidget(QWidget *parent)
    : QFrame(parent)
{
    setObjectName(QStringLiteral("composer"));
    setProperty("focused", false);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(8, 6, 8, 6);
    layout->setSpacing(2);

    buildToolbar(); // 工具条由 buildToolbar 直接加入本控件布局

    m_inputEdit = new QPlainTextEdit;
    m_inputEdit->setObjectName(QStringLiteral("inputEdit"));
    m_inputEdit->setPlaceholderText(QString::fromUtf8(kInputPlaceholder));
    m_inputEdit->setFixedHeight(44);
    m_inputEdit->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_inputEdit->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    m_inputEdit->installEventFilter(this);
    connect(m_inputEdit->document(), &QTextDocument::contentsChanged, this, [this] {
        QTimer::singleShot(0, this, &ComposerWidget::updateInputHeight);
        updateInputPlaceholder();
    });
    layout->addWidget(m_inputEdit);
}

QToolButton *ComposerWidget::makeToolButton(const QString &iconPath, const QString &tip)
{
    auto *button = new QToolButton;
    button->setObjectName(QStringLiteral("toolButton"));
    button->setIcon(QIcon(UiHelper::tintedPixmap(iconPath, QColor(QStringLiteral("#6b7280")), 20)));
    button->setIconSize(QSize(20, 20));
    button->setFixedSize(28, 28);
    button->setCursor(Qt::PointingHandCursor);
    button->setToolTip(tip);
    return button;
}

void ComposerWidget::buildToolbar()
{
    // 工具条：表情 / 图片 / 视频 / 文件 / 语音（对齐 Web 版输入框图标）。
    auto *toolbar = new QHBoxLayout;
    toolbar->setSpacing(2);
    toolbar->setContentsMargins(0, 0, 0, 0);

    auto *emojiButton = makeToolButton(QStringLiteral(":/icons/resources/icons/emoji.svg"),
                                       QStringLiteral("表情"));
    connect(emojiButton, &QToolButton::clicked, this,
            [this, emojiButton] { showEmojiPicker(emojiButton); });
    toolbar->addWidget(emojiButton);

    auto *imageButton = makeToolButton(QStringLiteral(":/icons/resources/icons/image.svg"),
                                       QStringLiteral("发送图片"));
    connect(imageButton, &QToolButton::clicked, this, &ComposerWidget::pickImage);
    toolbar->addWidget(imageButton);

    auto *videoButton = makeToolButton(QStringLiteral(":/icons/resources/icons/video.svg"),
                                       QStringLiteral("发送视频"));
    connect(videoButton, &QToolButton::clicked, this, &ComposerWidget::pickVideo);
    toolbar->addWidget(videoButton);

    auto *fileButton = makeToolButton(QStringLiteral(":/icons/resources/icons/file.svg"),
                                      QStringLiteral("发送文件"));
    connect(fileButton, &QToolButton::clicked, this, &ComposerWidget::pickFile);
    toolbar->addWidget(fileButton);

    auto *voiceButton = makeToolButton(QStringLiteral(":/icons/resources/icons/mic.svg"),
                                       QStringLiteral("发送语音"));
    connect(voiceButton, &QToolButton::clicked, this, &ComposerWidget::pickVoice);
    toolbar->addWidget(voiceButton);

    toolbar->addStretch(1);

    // 加入第一行（外框布局为 QVBoxLayout）。
    static_cast<QVBoxLayout *>(layout())->addLayout(toolbar);
}

QString ComposerWidget::text() const
{
    return m_inputEdit->toPlainText();
}

void ComposerWidget::clear()
{
    m_inputEdit->clear();
}

void ComposerWidget::focusInput()
{
    m_inputEdit->setFocus();
}

bool ComposerWidget::eventFilter(QObject *watched, QEvent *event)
{
    if (watched != m_inputEdit)
        return QFrame::eventFilter(watched, event);

    switch (event->type()) {
    case QEvent::KeyPress: {
        auto *keyEvent = static_cast<QKeyEvent *>(event);
        const bool isReturn = keyEvent->key() == Qt::Key_Return
                              || keyEvent->key() == Qt::Key_Enter;
        if (isReturn && !(keyEvent->modifiers() & Qt::ShiftModifier)) {
            emit sendRequested();
            return true;
        }
        break;
    }
    case QEvent::InputMethod: {
        // 输入法组词阶段文字尚未提交到文档，Qt 仍会绘制占位提示。
        auto *imeEvent = static_cast<QInputMethodEvent *>(event);
        m_composing = !imeEvent->preeditString().isEmpty();
        updateInputPlaceholder();
        break;
    }
    case QEvent::FocusIn:
        setComposerFocused(true);
        break;
    case QEvent::FocusOut:
        m_composing = false;
        updateInputPlaceholder();
        setComposerFocused(false);
        break;
    case QEvent::Resize:
        // 视口宽度变化会改变换行结果，等布局稳定后重新计算输入框高度。
        QTimer::singleShot(0, this, &ComposerWidget::updateInputHeight);
        break;
    default:
        break;
    }
    return QFrame::eventFilter(watched, event);
}

void ComposerWidget::updateInputHeight()
{
    if (!m_inputEdit)
        return;
    // 输入框高度 = 文档高度 + 上下内边距，限制在 44~140 之间。
    const int documentHeight = qCeil(m_inputEdit->document()->size().height());
    const int targetHeight = qBound(44, documentHeight + 12, 140);
    if (targetHeight != m_inputEdit->height())
        m_inputEdit->setFixedHeight(targetHeight);
}

void ComposerWidget::updateInputPlaceholder()
{
    // 有内容或正在输入法组词时不显示占位提示，否则显示。
    const bool showHint = !m_composing && m_inputEdit->document()->isEmpty();
    m_inputEdit->setPlaceholderText(showHint ? QString::fromUtf8(kInputPlaceholder) : QString());
}

void ComposerWidget::setComposerFocused(bool focused)
{
    setProperty("focused", focused);
    style()->unpolish(this);
    style()->polish(this);
}

void ComposerWidget::showEmojiPicker(QToolButton *anchorButton)
{
    QMenu menu(this);
    auto *container = new QWidget(&menu);
    auto *grid = new QGridLayout(container);
    grid->setContentsMargins(8, 8, 8, 8);
    grid->setSpacing(2);

    // 常用表情（Unicode），点击插入到光标处。
    const QStringList emojis = {
        QStringLiteral("😀"), QStringLiteral("😁"), QStringLiteral("😂"), QStringLiteral("🤣"),
        QStringLiteral("😊"), QStringLiteral("😍"), QStringLiteral("😘"), QStringLiteral("😎"),
        QStringLiteral("🤔"), QStringLiteral("😴"), QStringLiteral("😭"), QStringLiteral("😡"),
        QStringLiteral("😱"), QStringLiteral("🤗"), QStringLiteral("🙄"), QStringLiteral("😇"),
        QStringLiteral("🥳"), QStringLiteral("🤩"), QStringLiteral("😅"), QStringLiteral("😉"),
        QStringLiteral("👍"), QStringLiteral("👎"), QStringLiteral("👏"), QStringLiteral("🙏"),
        QStringLiteral("💪"), QStringLiteral("👌"), QStringLiteral("✌️"), QStringLiteral("🤝"),
        QStringLiteral("❤️"), QStringLiteral("💔"), QStringLiteral("🎉"), QStringLiteral("🔥"),
        QStringLiteral("🌟"), QStringLiteral("💯"), QStringLiteral("🌈"), QStringLiteral("☀️"),
        QStringLiteral("🌙"), QStringLiteral("🍀"), QStringLiteral("🍎"), QStringLiteral("🎁"),
    };
    int row = 0;
    int column = 0;
    for (const QString &emoji : emojis) {
        auto *button = new QToolButton(container);
        button->setText(emoji);
        button->setAutoRaise(true);
        button->setFixedSize(32, 32);
        button->setCursor(Qt::PointingHandCursor);
        button->setStyleSheet(QStringLiteral(
            "QToolButton{border:none;border-radius:6px;font-size:18px;}"
            "QToolButton:hover{background:#f5f6f7;}"));
        grid->addWidget(button, row, column);
        connect(button, &QToolButton::clicked, this, [this, emoji, &menu] {
            m_inputEdit->textCursor().insertText(emoji);
            m_inputEdit->setFocus();
            menu.close();
        });
        if (++column == 8) {
            column = 0;
            ++row;
        }
    }

    auto *action = new QWidgetAction(&menu);
    action->setDefaultWidget(container);
    menu.addAction(action);
    // 面板向上弹出，避免超出窗口底部。
    const QPoint anchorPoint = anchorButton->mapToGlobal(QPoint(0, 0));
    menu.exec(anchorPoint - QPoint(0, container->sizeHint().height() + 4));
}

void ComposerWidget::pickImage()
{
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("发送图片"), QString(),
        QStringLiteral("图片 (*.png *.jpg *.jpeg *.gif *.bmp *.webp)"));
    if (!path.isEmpty())
        emit sendAttachment(QStringLiteral("image"), path);
}

void ComposerWidget::pickVideo()
{
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("发送视频"), QString(),
        QStringLiteral("视频 (*.mp4 *.mov *.m4v *.avi *.mkv)"));
    if (!path.isEmpty())
        emit sendAttachment(QStringLiteral("video"), path);
}

void ComposerWidget::pickFile()
{
    const QString path = QFileDialog::getOpenFileName(this, QStringLiteral("发送文件"));
    if (!path.isEmpty())
        emit sendAttachment(QStringLiteral("file"), path);
}

void ComposerWidget::pickVoice()
{
    // 桌面端暂未接入录音，先支持选择本地音频文件发送语音消息。
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("发送语音"), QString(),
        QStringLiteral("音频 (*.m4a *.mp3 *.wav *.aac *.amr *.ogg)"));
    if (!path.isEmpty())
        emit sendAttachment(QStringLiteral("voice"), path);
}
