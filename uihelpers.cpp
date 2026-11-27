#include "uihelpers.h"

#include <QApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFontMetrics>
#include <QMouseEvent>
#include <QPainter>
#include <QSvgRenderer>
#include <QTextLayout>
#include <QTextLine>
#include <QUuid>
#include <QtMath>

namespace {

// 头像底色板：按用户名哈希取色，保证同一用户颜色稳定（对齐截图里的绿/红/紫）。
const char *kAvatarColors[] = {
    "#009eff", "#6c63ff", "#00b578", "#ff8f1f", "#f53f3f", "#0fc6c2", "#a78bfa",
};

} // 匿名命名空间结束

void ClickableLabel::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton && onClick) {
        onClick();
        return;
    }
    QLabel::mouseReleaseEvent(event);
}

void ClickableFrame::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton && onClick) {
        onClick();
        return;
    }
    QFrame::mouseReleaseEvent(event);
}

namespace UiHelper {

QPixmap tintedPixmap(const QString &resourcePath, const QColor &color, int size)
{
    // 图标是黑色描边 SVG，这里按目标颜色整体重着色（类似 CSS 滤镜）。
    QSvgRenderer renderer(resourcePath);
    const qreal dpr = qApp->devicePixelRatio();
    QPixmap pixmap(QSize(qCeil(size * dpr), qCeil(size * dpr)));
    pixmap.setDevicePixelRatio(dpr);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    renderer.render(&painter, QRectF(0, 0, size, size));
    painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
    painter.fillRect(QRectF(0, 0, size, size), color);
    return pixmap;
}

QIcon navIcon(const QString &resourcePath)
{
    QIcon icon;
    icon.addPixmap(tintedPixmap(resourcePath, QColor(QStringLiteral("#b7c1c7")), 24),
                   QIcon::Normal, QIcon::Off);
    icon.addPixmap(tintedPixmap(resourcePath, QColor(QStringLiteral("#7c5cfc")), 24),
                   QIcon::Normal, QIcon::On);
    return icon;
}

QLabel *makeAvatar(const QString &name, int diameter)
{
    auto *avatar = new QLabel;
    avatar->setObjectName(QStringLiteral("avatarLabel"));
    avatar->setFixedSize(diameter, diameter);
    avatar->setAlignment(Qt::AlignCenter);
    const QString initial = name.isEmpty() ? QStringLiteral("?") : name.left(1).toUpper();
    avatar->setText(initial);
    const QString color = QString::fromLatin1(
        kAvatarColors[qHash(name) % (sizeof(kAvatarColors) / sizeof(kAvatarColors[0]))]);
    avatar->setStyleSheet(QStringLiteral(
        "background: %1; border-radius: %2px; color: #ffffff; font-weight: 600; font-size: %3px;")
                              .arg(color)
                              .arg(diameter / 2)
                              .arg(qRound(diameter * 0.42)));
    return avatar;
}

QLabel *attachUnreadDot(QLabel *avatar)
{
    // 未读提示对齐截图：头像右下角一个红色小圆点（带白边）。
    auto *dot = new QLabel(avatar);
    dot->setObjectName(QStringLiteral("unreadDot"));
    dot->setFixedSize(9, 9);
    dot->setStyleSheet(
        QStringLiteral("background:#ff0055; border:1.5px solid #ffffff; border-radius:4px;"));
    dot->move(avatar->width() - 9, avatar->height() - 9);
    return avatar;
}

QString chatTypeHint(int chatType)
{
    switch (chatType) {
    case 1:
        return QStringLiteral("群聊");
    case 2:
        return QStringLiteral("聊天室");
    default:
        return QStringLiteral("单聊");
    }
}

QString formatListTime(qint64 timestampMs)
{
    if (timestampMs <= 0)
        return QString();
    const QDateTime time = QDateTime::fromMSecsSinceEpoch(timestampMs);
    const QDate today = QDate::currentDate();
    if (time.date() == today)
        return time.toString(QStringLiteral("HH:mm"));
    if (time.date() == today.addDays(-1))
        return QStringLiteral("昨天");
    return time.toString(QStringLiteral("MM-dd"));
}

QString formatSeparatorTime(qint64 timestampMs)
{
    const QDateTime time = QDateTime::fromMSecsSinceEpoch(timestampMs);
    const QDate today = QDate::currentDate();
    if (time.date() == today)
        return time.toString(QStringLiteral("HH:mm"));
    if (time.date() == today.addDays(-1))
        return QStringLiteral("昨天 %1").arg(time.toString(QStringLiteral("HH:mm")));
    return time.toString(QStringLiteral("MM-dd HH:mm"));
}

QString formatFileSize(qint64 bytes)
{
    if (bytes < 0)
        return QString();
    if (bytes < 1024)
        return QStringLiteral("%1 B").arg(bytes);
    if (bytes < 1024 * 1024)
        return QStringLiteral("%1 KB").arg(bytes / 1024.0, 0, 'f', 1);
    return QStringLiteral("%1 MB").arg(bytes / 1024.0 / 1024.0, 0, 'f', 1);
}

QSize measureBubbleText(const QString &text, const QFont &font, int maxTextWidth)
{
    QTextLayout layout(text, font);
    layout.beginLayout();
    qreal width = 0;
    int lineCount = 0;
    while (true) {
        QTextLine line = layout.createLine();
        if (!line.isValid())
            break;
        line.setLineWidth(maxTextWidth);
        width = qMax(width, line.naturalTextWidth());
        ++lineCount;
    }
    layout.endLayout();
    const QFontMetrics metrics(font);
    return QSize(qCeil(width) + 1, qMax(1, lineCount) * metrics.lineSpacing());
}

bool isTypingCommand(const ChatMessage &message)
{
    return message.commandAction == QLatin1String("TypingBegin")
           || message.commandAction == QLatin1String("TypingEnd");
}

QString cacheAttachment(const QString &sourcePath)
{
    const QFileInfo info(sourcePath);
    if (!info.exists() || !info.isFile())
        return QString();

    const QString baseRoot = EmClientManager::dataRoot();
    if (baseRoot.isEmpty())
        return QString();

    // 每次发送使用独立子目录，保留原文件名，便于展示与避免覆盖。
    const QString directory = baseRoot + QStringLiteral("/attachments/")
                              + QUuid::createUuid().toString(QUuid::WithoutBraces);
    if (!QDir().mkpath(directory))
        return QString();

    const QString target = directory + QLatin1Char('/') + info.fileName();
    if (!QFile::copy(sourcePath, target))
        return QString();
    return target;
}

bool isInsideAppData(const QString &path)
{
    if (path.isEmpty())
        return false;
    // qrc 资源（:/...）由 Qt 直接读取，不涉及文件系统权限。
    if (path.startsWith(QLatin1Char(':')))
        return true;

    const QString root = EmClientManager::dataRoot();
    if (root.isEmpty())
        return false;
    const QString cleanRoot = QDir::cleanPath(root) + QLatin1Char('/');
    return QDir::cleanPath(path).startsWith(cleanRoot);
}

} // namespace UiHelper
