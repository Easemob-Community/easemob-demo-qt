#pragma once

#include <QFrame>
#include <QString>

class QPlainTextEdit;
class QToolButton;

// 输入区组件（对齐 Web 版）：工具条（表情/图片/视频/文件/语音）+ 自动增高输入框。
// 只负责界面与选择文件，实际发送由外部通过信号处理。
class ComposerWidget : public QFrame
{
    Q_OBJECT

public:
    explicit ComposerWidget(QWidget *parent = nullptr);

    // 当前输入文本 / 清空输入框。
    QString text() const;
    void clear();
    // 聚焦输入框。
    void focusInput();

signals:
    // Enter（无 Shift）或外部触发发送。
    void sendRequested();
    // 选择文件后请求发送附件；kind 为 image / video / file / voice。
    void sendAttachment(const QString &kind, const QString &path);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    QToolButton *makeToolButton(const QString &iconPath, const QString &tip);
    void buildToolbar();
    void showEmojiPicker(QToolButton *anchorButton);
    void pickImage();
    void pickVideo();
    void pickFile();
    void pickVoice();

    void updateInputHeight();
    void updateInputPlaceholder();
    void setComposerFocused(bool focused);

    QPlainTextEdit *m_inputEdit = nullptr;
    bool m_composing = false; // 输入法是否正在组词（预编辑中）
};
