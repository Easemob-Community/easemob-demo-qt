#include "emclientmanager.h"
#include "loginwindow.h"
#include "mainwindow.h"

#include <QApplication>
#include <QDebug>
#include <QSettings>
#include <QTimer>

int main(int argc, char *argv[])
{
    QApplication a(argc, argv);
    QApplication::setOrganizationName(QStringLiteral("Easemob"));
    QApplication::setApplicationName(QStringLiteral("easemob-demo-qt"));

    // 客户提供的 App Key（及其他设置）的持久化位置。
    qInfo("Settings file: %s", qUtf8Printable(QSettings().fileName()));

    // 登录页深色主题输入框的占位文字颜色。
    QPalette palette = a.palette();
    palette.setColor(QPalette::PlaceholderText, QColor(0xb0, 0xbe, 0xc5));
    a.setPalette(palette);

    // 登录窗口与聊天窗口共享同一个 SDK 封装实例。
    EmClientManager client;

    LoginWindow loginWindow(&client);
    MainWindow *mainWindow = nullptr;
    // 进入主界面（登录成功或启动时自动登录成功时调用）。
    auto showMainWindow = [&]() {
        if (mainWindow)
            return;
        mainWindow = new MainWindow(&client);
        mainWindow->setAttribute(Qt::WA_DeleteOnClose);
        QObject::connect(mainWindow, &QObject::destroyed, &a,
                         [&] { mainWindow = nullptr; });
        mainWindow->show();
        loginWindow.hide();
    };
    QObject::connect(&loginWindow, &LoginWindow::loginSucceeded, &a,
                     [&](const QString &) { showMainWindow(); });

    // SDK 的自动登录（Config::auto_login）发生在 initialize 期间，因此初始化
    // 必须放在应用启动入口，而不是等登录页提交之后：本地存有 App Key 时立即
    // 初始化，SDK 会用上次登录持久化在数据目录里的凭据自动登录。
    if (const QString appKey = LoginWindow::savedAppKey(); !appKey.isEmpty()) {
        // 初始化本身失败（如数据目录不可写）：留在登录页并提示；之后手动登录
        // 会再次走按需初始化（SDK 允许失败后重试）。
        QObject::connect(&client, &EmClientManager::initialized, &a,
                         [&loginWindow](const QString &error) {
                             if (!error.isEmpty())
                                 loginWindow.showStartupError(
                                     QStringLiteral("SDK 初始化失败：%1").arg(error));
                         });
        // 自动登录成功：跳过登录页直接进入主界面；失败（没有持久化凭据或凭据
        // 已过期）属于正常路径，安静地留在登录页等待手动登录。
        QObject::connect(&client, &EmClientManager::autoLoginFinished, &a,
                         [&](bool ok, const QString &error) {
                             if (ok) {
                                 showMainWindow();
                             } else {
                                 qWarning("[autologin] 自动登录失败: %s",
                                          qUtf8Printable(error));
                             }
                         });
        client.initialize(appKey, EmClientManager::dataRoot());
    }

    // 退出登录后回到登录页；持久化的 App Key 会再次显示在那里
    // （LoginWindow::prepareForRelogin）。
    QObject::connect(&client, &EmClientManager::logoutFinished, &a,
                     [&](const QString &) {
                         if (!mainWindow)
                             return;
                         mainWindow->close(); // WA_DeleteOnClose（关闭即销毁）
                         loginWindow.prepareForRelogin();
                         loginWindow.show();
                         loginWindow.raise();
                         loginWindow.activateWindow();
                     });

    loginWindow.show();

    // 调试钩子：EM_SHOT=<路径> 会把登录窗口渲染成 PNG 后退出
    // （自动登录成功进入主界面后登录页不可见，此时跳过截图）。
    if (const QString shot = qEnvironmentVariable("EM_SHOT"); !shot.isEmpty()) {
        QTimer::singleShot(600, &a, [&loginWindow, shot] {
            if (loginWindow.isVisible())
                loginWindow.grab().save(shot, "PNG");
            QApplication::quit();
        });
    }

    return QApplication::exec();
}
