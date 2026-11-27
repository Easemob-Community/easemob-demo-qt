#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>

QT_BEGIN_NAMESPACE
namespace Ui {
class MainWindow;
}
QT_END_NAMESPACE

class EmClientManager;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    // 管理器由调用方持有（它与登录窗口共享同一个实例）。
    explicit MainWindow(EmClientManager *client, QWidget *parent = nullptr);
    ~MainWindow() override;

private slots:
    void onInitializeClicked();
    void onLoginClicked();
    void onLogoutClicked();
    void onSendClicked();

    void onSdkInitialized(const QString &error);
    void onLoginFinished(bool ok, const QString &error);
    void onLogoutFinished(const QString &error);
    void onConnectionStateChanged(int state, const QString &detail);
    void onSessionEnded(const QString &detail);
    void onMessageReceived(const QString &from, const QString &to, int chatType,
                           const QString &summary, qint64 timestampMs);
    void onTextSent(const QString &recipient, const QString &messageId, const QString &error);

private:
    void appendLog(const QString &line);
    void updateUiState();

    Ui::MainWindow *ui;
    EmClientManager *m_client;
};

#endif // MAINWINDOW_H
