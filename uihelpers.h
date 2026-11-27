#pragma once

#include "emclientmanager.h" // ChatMessage

#include <QColor>
#include <QFrame>
#include <QIcon>
#include <QLabel>
#include <QPixmap>
#include <QString>

#include <functional>

// 可点击的标签 / 卡片：附件点击后打开本地文件（或触发下载）。
class ClickableLabel : public QLabel
{
public:
    using QLabel::QLabel;
    std::function<void()> onClick;

protected:
    void mouseReleaseEvent(QMouseEvent *event) override;
};

class ClickableFrame : public QFrame
{
public:
    using QFrame::QFrame;
    std::function<void()> onClick;

protected:
    void mouseReleaseEvent(QMouseEvent *event) override;
};

// 各面板共用的绘制与格式化工具。
namespace UiHelper {

// 把黑色描边 SVG 按指定颜色重新着色。
QPixmap tintedPixmap(const QString &resourcePath, const QColor &color, int size);

// 导航图标两态：未选中灰色、选中紫色（对齐截图）。
QIcon navIcon(const QString &resourcePath);

// 首字彩色圆形头像；name 为空时显示「?」。
QLabel *makeAvatar(const QString &name, int diameter);

// 在头像右下角叠加未读红点（返回同一个 avatar）。
QLabel *attachUnreadDot(QLabel *avatar);

// 会话类型文字（emclient::ChatType）。
QString chatTypeHint(int chatType);

// 会话列表时间：当天 HH:mm、昨天「昨天」、更早 MM-dd。
QString formatListTime(qint64 timestampMs);

// 消息列表时间分隔条：当天 HH:mm、昨天「昨天 HH:mm」、更早 MM-dd HH:mm。
QString formatSeparatorTime(qint64 timestampMs);

// 「2.4 MB」之类的可读大小；小于 0 返回空串。
QString formatFileSize(qint64 bytes);

// 按最大宽度对文本做换行测量（与 QLabel 换行规则一致）。
QSize measureBubbleText(const QString &text, const QFont &font, int maxTextWidth);

// 是否为「正在输入」命令（TypingBegin / TypingEnd）。
bool isTypingCommand(const ChatMessage &message);

// 把选中的附件复制到应用数据目录（Application Support/.../attachments/
// <uuid>/<原文件名>），返回副本路径；失败返回空串。
// 目的：发送与后续渲染都读写应用自己的目录，避免反复触发 macOS 对
// 「下载/桌面/文稿」等受保护目录的隐私授权弹窗。
QString cacheAttachment(const QString &sourcePath);

// 路径是否位于应用数据目录内（或为 qrc 资源）。位于目录外的文件不主动读取，
// 避免启动/渲染时触发 macOS 的文件与文件夹授权弹窗。
bool isInsideAppData(const QString &path);

} // namespace UiHelper
