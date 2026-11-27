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
    QObject::connect(&loginWindow, &LoginWindow::loginSucceeded, &a,
                     [&](const QString &) {
                         if (mainWindow)
                             return;
                         mainWindow = new MainWindow(&client);
                         mainWindow->setAttribute(Qt::WA_DeleteOnClose);
                         QObject::connect(mainWindow, &QObject::destroyed, &a,
                                          [&] { mainWindow = nullptr; });
                         mainWindow->show();
                         loginWindow.hide();
                     });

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

    // 调试钩子：EM_SHOT=<路径> 会把登录窗口渲染成 PNG 后退出。
    if (const QString shot = qEnvironmentVariable("EM_SHOT"); !shot.isEmpty()) {
        QTimer::singleShot(600, &a, [&loginWindow, shot] {
            loginWindow.grab().save(shot, "PNG");
            QApplication::quit();
        });
    }

    return QApplication::exec();
}
