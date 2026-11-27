#include "mainwindow.h"
#include "ui_mainwindow.h"

#include "emclientmanager.h"

#include <emclient/client.h>

#include <QDateTime>
#include <QTime>

namespace {

QString chatTypeLabel(int type)
{
    switch (static_cast<emclient::ChatType>(type)) {
    case emclient::ChatType::single:
        return QStringLiteral("单聊");
    case emclient::ChatType::group:
        return QStringLiteral("群聊");
    case emclient::ChatType::chatroom:
        return QStringLiteral("聊天室");
    }
    return QStringLiteral("会话");
}

QString connectionStateLabel(int state)
{
    switch (static_cast<emclient::ConnectionState>(state)) {
    case emclient::ConnectionState::disconnected:
        return QStringLiteral("未连接");
    case emclient::ConnectionState::connecting:
        return QStringLiteral("连接中");
    case emclient::ConnectionState::connected:
        return QStringLiteral("已连接");
    }
    return QStringLiteral("未知状态");
}

} // namespace

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
    , m_client(new EmClientManager(this))
{
    ui->setupUi(this);

    // Demo app key; EMCLIENT_APP_KEY overrides it. Device ID is deliberately
    // left empty so the SDK generates one and persists it in the data directory.
    QString appKey = QStringLiteral("easemob-demo#support");
    if (const QString fromEnv = qEnvironmentVariable("EMCLIENT_APP_KEY"); !fromEnv.isEmpty())
        appKey = fromEnv;
    ui->appKeyEdit->setText(appKey);

    QString dataDirectory = QString::fromStdString(
        emclient::default_data_directory("com.easemob.qt.easemob-demo-qt"));
    if (!dataDirectory.isEmpty())
        ui->dataDirEdit->setText(dataDirectory + QStringLiteral("/default"));

    connect(ui->initializeButton, &QPushButton::clicked, this, &MainWindow::onInitializeClicked);
    connect(ui->loginButton, &QPushButton::clicked, this, &MainWindow::onLoginClicked);
    connect(ui->logoutButton, &QPushButton::clicked, this, &MainWindow::onLogoutClicked);
    connect(ui->sendButton, &QPushButton::clicked, this, &MainWindow::onSendClicked);
    connect(ui->messageEdit, &QLineEdit::returnPressed, this, &MainWindow::onSendClicked);

    connect(m_client, &EmClientManager::initialized, this, &MainWindow::onSdkInitialized);
    connect(m_client, &EmClientManager::loginFinished, this, &MainWindow::onLoginFinished);
    connect(m_client, &EmClientManager::logoutFinished, this, &MainWindow::onLogoutFinished);
    connect(m_client, &EmClientManager::connectionStateChanged,
            this, &MainWindow::onConnectionStateChanged);
    connect(m_client, &EmClientManager::sessionEnded, this, &MainWindow::onSessionEnded);
    connect(m_client, &EmClientManager::messageReceived, this, &MainWindow::onMessageReceived);
    connect(m_client, &EmClientManager::textSent, this, &MainWindow::onTextSent);

    updateUiState();
    appendLog(QStringLiteral("请填写 App Key 与数据目录后点击「初始化」。"));
}

MainWindow::~MainWindow()
{
    // Blocking SDK shutdown (may wait for a Core network timeout). Done before
    // the widgets go away so late callbacks never touch a half-destroyed UI.
    m_client->close();
    delete ui;
}

void MainWindow::onInitializeClicked()
{
    if (m_client->isInitialized())
        return;

    const QString appKey = ui->appKeyEdit->text().trimmed();
    const QString dataDir = ui->dataDirEdit->text().trimmed();
    if (appKey.isEmpty()) {
        ui->statusLabel->setText(QStringLiteral("请填写 App Key"));
        return;
    }
    if (dataDir.isEmpty()) {
        ui->statusLabel->setText(QStringLiteral("请填写数据目录"));
        return;
    }

    ui->initializeButton->setEnabled(false);
    ui->statusLabel->setText(QStringLiteral("初始化中…"));
    appendLog(QStringLiteral("正在初始化 SDK…"));
    m_client->initialize(appKey, dataDir, ui->deviceIdEdit->text().trimmed());
}

void MainWindow::onLoginClicked()
{
    const QString username = ui->usernameEdit->text().trimmed();
    const QString credential = ui->credentialEdit->text();
    if (username.isEmpty() || credential.isEmpty()) {
        ui->statusLabel->setText(QStringLiteral("请填写用户名和密码/Token"));
        return;
    }

    ui->loginButton->setEnabled(false);
    ui->statusLabel->setText(QStringLiteral("登录中…"));
    appendLog(QStringLiteral("登录中：%1").arg(username));
    m_client->login(username, credential, ui->useTokenCheck->isChecked());
    ui->credentialEdit->clear();
}

void MainWindow::onLogoutClicked()
{
    ui->logoutButton->setEnabled(false);
    ui->statusLabel->setText(QStringLiteral("退出中…"));
    appendLog(QStringLiteral("正在退出登录…"));
    m_client->logout();
}

void MainWindow::onSendClicked()
{
    if (!m_client->isLoggedIn()) {
        appendLog(QStringLiteral("未登录，无法发送。"));
        return;
    }

    const QString recipient = ui->recipientEdit->text().trimmed();
    const QString text = ui->messageEdit->text();
    if (recipient.isEmpty() || text.trimmed().isEmpty()) {
        ui->statusLabel->setText(QStringLiteral("请填写对方用户名和消息内容"));
        return;
    }

    appendLog(QStringLiteral("我 -> %1：%2").arg(recipient, text));
    ui->messageEdit->clear();
    m_client->sendText(recipient, text);
}

void MainWindow::onSdkInitialized(const QString &error)
{
    if (!error.isEmpty()) {
        appendLog(QStringLiteral("初始化失败：%1").arg(error));
        ui->statusLabel->setText(QStringLiteral("初始化失败"));
        ui->initializeButton->setEnabled(true);
        return;
    }

    appendLog(QStringLiteral("SDK 初始化成功。"));
    updateUiState();
}

void MainWindow::onLoginFinished(bool ok, const QString &error)
{
    if (!ok) {
        appendLog(QStringLiteral("登录失败：%1").arg(error));
        ui->statusLabel->setText(QStringLiteral("登录失败"));
    } else {
        appendLog(QStringLiteral("登录成功：%1").arg(
            QString::fromStdString(emclient::Client::instance().current_user())));
    }
    updateUiState();
}

void MainWindow::onLogoutFinished(const QString &error)
{
    if (!error.isEmpty())
        appendLog(QStringLiteral("退出登录失败：%1").arg(error));
    else
        appendLog(QStringLiteral("已退出登录。"));
    updateUiState();
}

void MainWindow::onConnectionStateChanged(int state, const QString &detail)
{
    QString line = QStringLiteral("连接状态：%1").arg(connectionStateLabel(state));
    if (!detail.isEmpty())
        line += QStringLiteral("（%1）").arg(detail);
    appendLog(line);
    if (m_client->isLoggedIn())
        ui->statusLabel->setText(connectionStateLabel(state));
}

void MainWindow::onSessionEnded(const QString &detail)
{
    appendLog(detail.isEmpty()
                  ? QStringLiteral("会话已结束（例如在其它设备登录）。")
                  : QStringLiteral("会话已结束：%1").arg(detail));
    updateUiState();
}

void MainWindow::onMessageReceived(const QString &from, const QString &to, int chatType,
                                   const QString &summary, qint64 timestampMs)
{
    const QString time = timestampMs > 0
                             ? QDateTime::fromMSecsSinceEpoch(timestampMs).toString(QStringLiteral("HH:mm:ss"))
                             : QTime::currentTime().toString(QStringLiteral("HH:mm:ss"));
    appendLog(QStringLiteral("[%1] %2 -> %3（%4）：%5")
                  .arg(time, from, to, chatTypeLabel(chatType), summary));
}

void MainWindow::onTextSent(const QString &recipient, const QString &messageId, const QString &error)
{
    if (!error.isEmpty()) {
        appendLog(QStringLiteral("发送到 %1 失败：%2").arg(recipient, error));
        return;
    }
    // Success only means Core finished sending, not that the peer received it.
    appendLog(QStringLiteral("已发送到 %1（消息 ID：%2）").arg(recipient, messageId));
}

void MainWindow::appendLog(const QString &line)
{
    const QString time = QTime::currentTime().toString(QStringLiteral("HH:mm:ss"));
    ui->messageView->appendPlainText(QStringLiteral("[%1] %2").arg(time, line));
}

void MainWindow::updateUiState()
{
    const bool initialized = m_client->isInitialized();
    const bool loggedIn = m_client->isLoggedIn();

    ui->groupConfig->setEnabled(!initialized);
    ui->initializeButton->setEnabled(!initialized);

    ui->usernameEdit->setEnabled(!loggedIn);
    ui->credentialEdit->setEnabled(!loggedIn);
    ui->useTokenCheck->setEnabled(!loggedIn);
    ui->loginButton->setEnabled(initialized && !loggedIn);
    ui->logoutButton->setEnabled(loggedIn);

    ui->groupChat->setEnabled(loggedIn);

    if (!initialized)
        ui->statusLabel->setText(QStringLiteral("未初始化"));
    else if (loggedIn)
        ui->statusLabel->setText(QStringLiteral("已登录"));
    else
        ui->statusLabel->setText(QStringLiteral("已初始化（未登录）"));
}
