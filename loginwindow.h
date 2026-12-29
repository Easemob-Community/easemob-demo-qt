#pragma once

#include <QPixmap>
#include <QWidget>

class QCheckBox;
class QLabel;
class QLineEdit;
class QPushButton;

class EmClientManager;

// 仿 easemob-demo-vue3 网页版设计的登录页：
// 深蓝紫渐变背景配右上角紫色光晕，左上角白色 logo，左侧主视觉插画，
// 右侧为带流光线条的玻璃卡片，内含登录表单（App Key + 用户名 + 密码）。
//
// 客户填写的 App Key 会持久化到本地（QSettings），下次展示页面时
// （应用启动或退出登录返回）自动恢复。
class LoginWindow : public QWidget
{
    Q_OBJECT

public:
    explicit LoginWindow(EmClientManager *client, QWidget *parent = nullptr);

    // 本地保存的 App Key（供应用启动时决定是否直接初始化 SDK 并尝试自动登录）。
    // 优先级：QSettings > EMCLIENT_APP_KEY 环境变量 > 空。
    static QString savedAppKey();

    // 为重登录重置页面（退出登录后调用）：解锁表单、清空密码并重新加载
    // 持久化的 App Key。
    void prepareForRelogin();

    // 显示启动阶段的错误信息（SDK 初始化失败等），红字提示在表单下方。
    void showStartupError(const QString &text);

signals:
    void loginSucceeded(const QString &username);

protected:
    void paintEvent(QPaintEvent *event) override;

private slots:
    void submitLogin();
    void onLoginFinished(bool ok, const QString &error);

private:
    QWidget *buildCard();
    QWidget *buildLoginForm();
    QWidget *buildTermsRow();
    void setBusy(bool busy);
    void showLoginError(const QString &text);
    void loadSavedAppKey();

    EmClientManager *m_client;
    QString m_pendingUser;
    bool m_busy = false;
    bool m_done = false;

    QPixmap m_logo;
    QCheckBox *m_agreeCheck = nullptr;
    QLabel *m_infoLabel = nullptr;

    QLineEdit *m_appKeyEdit = nullptr;
    QLineEdit *m_usernameEdit = nullptr;
    QLineEdit *m_passwordEdit = nullptr;
    QLabel *m_loginError = nullptr;
    QPushButton *m_loginButton = nullptr;
};
