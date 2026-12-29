#include "loginwindow.h"

#include "emclientmanager.h"

#include <QCheckBox>
#include <QFrame>
#include <QGraphicsDropShadowEffect>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPushButton>
#include <QSettings>
#include <QSvgRenderer>
#include <QVBoxLayout>

namespace {

// 视觉规范取自 easemob-demo-vue3 的 src/views/login（login.scss）。
const char kStyleSheet[] = R"(
QLabel {
    color: rgba(255, 255, 255, 0.9);
    background: transparent;
}
QLabel#subtitle {
    color: rgba(255, 255, 255, 0.45);
    font-size: 16px;
    font-weight: 500;
}
QLabel#tagline {
    color: rgba(255, 255, 255, 0.3);
    font-size: 12px;
    font-weight: 500;
}
QLabel#errorLabel {
    color: rgba(239, 100, 100, 0.9);
    font-size: 12px;
}
QLabel#infoLabel {
    color: rgba(134, 239, 172, 0.9);
    font-size: 12px;
}
QLabel#termsLabel {
    color: rgba(255, 255, 255, 0.35);
    font-size: 12px;
}
QLabel#footerLabel {
    color: rgba(255, 255, 255, 0.35);
    font-size: 13px;
}

QFrame#loginCard {
    background: rgba(12, 8, 40, 0.72);
    border: 1px solid rgba(255, 255, 255, 0.1);
    border-radius: 24px;
}
QFrame#shimmerTop {
    background: qlineargradient(x1:0, y1:0, x2:1, y2:0,
        stop:0 transparent, stop:0.4 rgba(0, 158, 255, 0.8),
        stop:0.6 rgba(108, 99, 255, 0.8), stop:1 transparent);
}
QFrame#shimmerBottom {
    background: qlineargradient(x1:0, y1:0, x2:1, y2:0,
        stop:0 transparent, stop:0.5 rgba(108, 99, 255, 0.4), stop:1 transparent);
}

QLineEdit {
    background: rgba(255, 255, 255, 0.06);
    border: 1.5px solid rgba(255, 255, 255, 0.1);
    border-radius: 8px;
    color: rgba(255, 255, 255, 0.9);
    font-size: 14px;
    font-weight: 500;
    padding: 12px 14px;
    selection-background-color: #009eff;
}
QLineEdit:focus {
    border: 1.5px solid rgba(0, 158, 255, 0.7);
    background: rgba(255, 255, 255, 0.08);
}
QLineEdit:disabled {
    color: rgba(255, 255, 255, 0.35);
}

QPushButton#submitButton {
    background: #009eff;
    border: none;
    border-radius: 8px;
    color: #ffffff;
    font-size: 16px;
    font-weight: 700;
    padding: 14px 0;
}
QPushButton#submitButton:hover:!disabled {
    background: #1aa9ff;
}
QPushButton#submitButton:pressed:!disabled {
    background: #008de6;
}
QPushButton#submitButton:disabled {
    background: rgba(0, 158, 255, 0.5);
    color: rgba(255, 255, 255, 0.7);
}

QCheckBox#agreeCheck {
    spacing: 0;
}
QCheckBox#agreeCheck::indicator {
    width: 16px;
    height: 16px;
    border-radius: 4px;
    border: 1.5px solid rgba(255, 255, 255, 0.24);
    background: transparent;
}
QCheckBox#agreeCheck::indicator:checked {
    background: #009eff;
    border: 1.5px solid #009eff;
    image: url(:/login/resources/login/check.svg);
}
)";

// 客户提供的 App Key 在 QSettings 中的键名。键名中不能带 "/":
// macOS 原生（plist）后端会把斜杠当作分组分隔符，导致与 `defaults`
// 等工具互操作时出问题。
const char kAppKeySetting[] = "loginAppKey";

// 演示用默认账号密码（便于本地调试，仍可手动修改）。
const char kDefaultUsername[] = "wf1";
const char kDefaultPassword[] = "1";

QPixmap renderSvg(const QString &resourcePath, qreal height, qreal devicePixelRatio,
                  bool forceWhite = false)
{
    QSvgRenderer renderer(resourcePath);
    const QSizeF defaultSize = renderer.defaultSize();
    if (!renderer.isValid() || defaultSize.isEmpty())
        return {};
    const qreal width = defaultSize.width() / defaultSize.height() * height;

    QPixmap pixmap(QSize(qCeil(width * devicePixelRatio), qCeil(height * devicePixelRatio)));
    pixmap.setDevicePixelRatio(devicePixelRatio);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    renderer.render(&painter, QRectF(0, 0, width, height));
    if (forceWhite) {
        // 网页端对 logo 应用了 "filter: brightness(0) invert(1)"。
        painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
        painter.fillRect(QRectF(0, 0, width, height), Qt::white);
    }
    return pixmap;
}

QLineEdit *makeInput(const QString &placeholder, bool password = false)
{
    auto *edit = new QLineEdit;
    edit->setPlaceholderText(placeholder);
    edit->setMinimumHeight(48);
    if (password)
        edit->setEchoMode(QLineEdit::Password);
    return edit;
}

} // 匿名命名空间结束

LoginWindow::LoginWindow(EmClientManager *client, QWidget *parent)
    : QWidget(parent)
    , m_client(client)
{
    setWindowTitle(QStringLiteral("环信即时通讯云"));
    resize(1180, 760);
    setMinimumSize(1000, 660);
    setStyleSheet(QString::fromUtf8(kStyleSheet));

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);
    root->addSpacing(72); // 给绘制在 (32, 24) 处的 logo 留出空间

    // 内容行：左侧主视觉插画 + 右侧表单卡片。
    auto *content = new QHBoxLayout;
    content->setContentsMargins(48, 0, 48, 0);
    content->setSpacing(64);
    content->addStretch(1);

    auto *hero = new QLabel;
    const QPixmap heroPixmap(QStringLiteral(":/login/resources/login/hero.png"));
    const qreal dpr = devicePixelRatioF();
    QPixmap heroScaled = heroPixmap.scaledToWidth(qRound(420 * dpr), Qt::SmoothTransformation);
    heroScaled.setDevicePixelRatio(dpr);
    hero->setPixmap(heroScaled);
    content->addWidget(hero, 0, Qt::AlignCenter);

    content->addWidget(buildCard(), 0, Qt::AlignVCenter);
    content->addStretch(1);
    root->addLayout(content, 1);

    // 页脚，与网页版保持一致。
    auto *footer = new QLabel(QStringLiteral("© 2026 环信　|　SDK版本：4.19.5　Demo版本：Qt 1.0.0"));
    footer->setObjectName(QStringLiteral("footerLabel"));
    footer->setAlignment(Qt::AlignCenter);
    root->addWidget(footer);
    root->addSpacing(32);

    loadSavedAppKey();

    // 演示默认账号密码，便于直接点「立即登录」调试。
    m_usernameEdit->setText(QString::fromUtf8(kDefaultUsername));
    m_passwordEdit->setText(QString::fromUtf8(kDefaultPassword));

    connect(m_client, &EmClientManager::loginFinished, this, &LoginWindow::onLoginFinished);
}

void LoginWindow::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event);
    QPainter p(this);

    // 基础渐变：150 度，#100c35 -> #1e1272（30%）-> #133080（60%）-> #0062c0。
    QLinearGradient base(0, 0, width() * 0.55, height());
    base.setColorAt(0.0, QColor(QStringLiteral("#100c35")));
    base.setColorAt(0.3, QColor(QStringLiteral("#1e1272")));
    base.setColorAt(0.6, QColor(QStringLiteral("#133080")));
    base.setColorAt(1.0, QColor(QStringLiteral("#0062c0")));
    p.fillRect(rect(), base);

    // 右上角紫色光晕（用多层径向渐变近似网页端带模糊的锥形渐变）。
    const auto glow = [&p, this](const QPointF &center, qreal radius, const QColor &color) {
        QRadialGradient g(center, radius);
        g.setColorAt(0.0, color);
        QColor edge = color;
        edge.setAlpha(0);
        g.setColorAt(1.0, edge);
        p.fillRect(rect(), g);
    };
    glow(QPointF(width() * 0.98, height() * 0.02), width() * 0.40, QColor(210, 80, 255, 150));
    glow(QPointF(width() * 0.94, height() * 0.06), width() * 0.52, QColor(255, 80, 200, 70));
    glow(QPointF(width() * 0.88, height() * 0.10), width() * 0.46, QColor(96, 96, 255, 70));
    glow(QPointF(width() * 0.99, height() * 0.01), width() * 0.22, QColor(255, 220, 255, 160));

    // Logo，与网页端反色后的 SVG 一样使用白色。
    if (m_logo.isNull())
        m_logo = renderSvg(QStringLiteral(":/login/resources/login/logo.svg"), 36,
                           devicePixelRatioF(), /*forceWhite=*/true);
    if (!m_logo.isNull())
        p.drawPixmap(QPointF(32, 24), m_logo);
}

QWidget *LoginWindow::buildCard()
{
    auto *card = new QFrame;
    card->setObjectName(QStringLiteral("loginCard"));
    card->setFixedWidth(440);

    auto *shadow = new QGraphicsDropShadowEffect(card);
    shadow->setBlurRadius(48);
    shadow->setOffset(0, 16);
    shadow->setColor(QColor(0, 0, 0, 110));
    card->setGraphicsEffect(shadow);

    auto *cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(0, 0, 0, 0);
    cardLayout->setSpacing(0);

    auto *shimmerTop = new QFrame;
    shimmerTop->setObjectName(QStringLiteral("shimmerTop"));
    shimmerTop->setFixedHeight(1);
    cardLayout->addWidget(shimmerTop);

    auto *body = new QWidget;
    auto *bodyLayout = new QVBoxLayout(body);
    bodyLayout->setContentsMargins(40, 32, 40, 32);
    bodyLayout->setSpacing(0);

    // 标题区。
    auto *subtitle = new QLabel(QStringLiteral("欢迎体验"));
    subtitle->setObjectName(QStringLiteral("subtitle"));
    bodyLayout->addWidget(subtitle);
    bodyLayout->addSpacing(4);

    auto *title = new QLabel;
    const qreal dpr = devicePixelRatioF();
    const QPixmap titlePixmap = renderSvg(QStringLiteral(":/login/resources/login/title.svg"), 44, dpr);
    if (!titlePixmap.isNull()) {
        title->setPixmap(titlePixmap);
    } else {
        title->setText(QStringLiteral("环信即时通讯云"));
        QFont f = title->font();
        f.setPixelSize(40);
        f.setWeight(QFont::ExtraBold);
        title->setFont(f);
    }
    bodyLayout->addWidget(title);
    bodyLayout->addSpacing(6);

    auto *tagline = new QLabel(QStringLiteral("EASEMOB IM DEMO · FOR QT"));
    tagline->setObjectName(QStringLiteral("tagline"));
    QFont taglineFont = tagline->font();
    taglineFont.setLetterSpacing(QFont::AbsoluteSpacing, 4.8);
    tagline->setFont(taglineFont);
    bodyLayout->addWidget(tagline);
    bodyLayout->addSpacing(28);

    // 登录表单。
    bodyLayout->addWidget(buildLoginForm());
    bodyLayout->addSpacing(10);

    // 结果提示（例如已退出登录）。
    m_infoLabel = new QLabel;
    m_infoLabel->setObjectName(QStringLiteral("infoLabel"));
    m_infoLabel->setWordWrap(true);
    m_infoLabel->hide();
    bodyLayout->addWidget(m_infoLabel);
    bodyLayout->addSpacing(2);

    bodyLayout->addWidget(buildTermsRow());

    cardLayout->addWidget(body);

    auto *shimmerBottom = new QFrame;
    shimmerBottom->setObjectName(QStringLiteral("shimmerBottom"));
    shimmerBottom->setFixedHeight(1);
    cardLayout->addWidget(shimmerBottom);

    return card;
}

QWidget *LoginWindow::buildLoginForm()
{
    auto *form = new QWidget;
    auto *layout = new QVBoxLayout(form);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(14);

    m_appKeyEdit = makeInput(QStringLiteral("请输入 App Key（例如 yourorg#yourapp）"));
    m_usernameEdit = makeInput(QStringLiteral("请输入用户名"));
    m_passwordEdit = makeInput(QStringLiteral("请输入密码"), /*password=*/true);
    layout->addWidget(m_appKeyEdit);
    layout->addWidget(m_usernameEdit);
    layout->addWidget(m_passwordEdit);

    m_loginError = new QLabel;
    m_loginError->setObjectName(QStringLiteral("errorLabel"));
    m_loginError->setWordWrap(true);
    m_loginError->hide();
    layout->addWidget(m_loginError);

    m_loginButton = new QPushButton(QStringLiteral("立即登录"));
    m_loginButton->setObjectName(QStringLiteral("submitButton"));
    m_loginButton->setCursor(Qt::PointingHandCursor);
    layout->addWidget(m_loginButton);

    connect(m_loginButton, &QPushButton::clicked, this, &LoginWindow::submitLogin);
    connect(m_passwordEdit, &QLineEdit::returnPressed, this, &LoginWindow::submitLogin);
    return form;
}

QWidget *LoginWindow::buildTermsRow()
{
    auto *row = new QWidget;
    auto *layout = new QHBoxLayout(row);
    layout->setContentsMargins(0, 4, 0, 0);
    layout->setSpacing(8);

    m_agreeCheck = new QCheckBox;
    m_agreeCheck->setObjectName(QStringLiteral("agreeCheck"));
    m_agreeCheck->setCursor(Qt::PointingHandCursor);
    layout->addWidget(m_agreeCheck, 0, Qt::AlignTop);

    auto *text = new QLabel(QStringLiteral(
        "我已阅读并同意环信 "
        "<a href=\"https://www.easemob.com/demo/agreement\" style=\"color:#009eff; font-weight:600;\">服务条款</a>"
        " 和 "
        "<a href=\"https://www.easemob.com/console/privacy\" style=\"color:#009eff; font-weight:600;\">隐私政策</a>"));
    text->setObjectName(QStringLiteral("termsLabel"));
    text->setTextFormat(Qt::RichText);
    text->setOpenExternalLinks(true);
    text->setWordWrap(true);
    layout->addWidget(text, 1);

    return row;
}

QString LoginWindow::savedAppKey()
{
    // 优先级：本地保存的 App Key > EMCLIENT_APP_KEY 环境变量 > 空。
    QString appKey = QSettings().value(QLatin1String(kAppKeySetting)).toString();
    if (appKey.isEmpty())
        appKey = qEnvironmentVariable("EMCLIENT_APP_KEY");
    return appKey;
}

void LoginWindow::loadSavedAppKey()
{
    m_appKeyEdit->setText(savedAppKey());
}

void LoginWindow::prepareForRelogin()
{
    m_done = false;
    setBusy(false);
    m_loginError->hide();
    // 退出登录后回到默认演示账号。
    m_usernameEdit->setText(QString::fromUtf8(kDefaultUsername));
    m_passwordEdit->setText(QString::fromUtf8(kDefaultPassword));
    loadSavedAppKey();
    m_infoLabel->setText(QStringLiteral("已退出登录"));
    m_infoLabel->show();
}

void LoginWindow::setBusy(bool busy)
{
    m_busy = busy;
    m_appKeyEdit->setEnabled(!busy);
    m_usernameEdit->setEnabled(!busy);
    m_passwordEdit->setEnabled(!busy);
    m_loginButton->setEnabled(!busy);
    m_loginButton->setText(busy ? QStringLiteral("登录中...") : QStringLiteral("立即登录"));
}

void LoginWindow::showLoginError(const QString &text)
{
    m_loginError->setText(text);
    m_loginError->show();
}

void LoginWindow::showStartupError(const QString &text)
{
    showLoginError(text);
}

void LoginWindow::submitLogin()
{
    if (m_busy)
        return;
    m_loginError->hide();
    m_infoLabel->hide();

    const QString appKey = m_appKeyEdit->text().trimmed();
    const QString username = m_usernameEdit->text().trimmed();
    const QString password = m_passwordEdit->text();
    if (appKey.isEmpty()) {
        showLoginError(QStringLiteral("请输入 App Key"));
        return;
    }
    if (username.isEmpty() || password.isEmpty()) {
        showLoginError(QStringLiteral("请输入用户名和密码"));
        return;
    }
    if (!m_agreeCheck->isChecked()) {
        showLoginError(QStringLiteral("请先同意环信服务条款和隐私政策"));
        return;
    }

    // 持久化客户提供的 App Key，供下次启动/重新登录时使用。
    QSettings().setValue(QLatin1String(kAppKeySetting), appKey);

    setBusy(true);
    m_pendingUser = username;
    m_client->loginWithPassword(appKey, username, password);
}

void LoginWindow::onLoginFinished(bool ok, const QString &error)
{
    if (m_done)
        return;
    if (!ok) {
        setBusy(false);
        showLoginError(error.isEmpty() ? QStringLiteral("登录失败，请检查 App Key、用户名与密码") : error);
        return;
    }
    m_done = true;
    emit loginSucceeded(m_pendingUser);
}
