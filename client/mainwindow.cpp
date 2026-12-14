#include "mainwindow.h"
#include "chatworker.h"

#include <QWidget>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFrame>
#include <QLabel>
#include <QLineEdit>
#include <QSpinBox>
#include <QPushButton>
#include <QListWidget>
#include <QTextBrowser>
#include <QScrollBar>
#include <QStatusBar>
#include <QMessageBox>
#include <QThread>
#include <QTimer>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QJsonParseError>
#include <QFont>
#include <QTime>
#include <QShortcut>

namespace {

const char *kDeveloper = "开发者：唐婉淇　2024414290431　24软件4班";
const char *kAccent = "#2563EB";

QFont uiFont(int pt = 10, bool bold = false)
{
    QFont f(QStringLiteral("Microsoft YaHei UI"));
    f.setPointSize(pt);
    f.setBold(bold);
    return f;
}

QLabel *fieldLabel(const QString &text, QWidget *parent)
{
    auto *l = new QLabel(text, parent);
    l->setFont(uiFont(9));
    l->setStyleSheet(QStringLiteral("color:#64748B;border:none;"));
    return l;
}

QString escaped(const QString &s)
{
    QString out = s;
    out.replace('&', QStringLiteral("&amp;"));
    out.replace('<', QStringLiteral("&lt;"));
    out.replace('>', QStringLiteral("&gt;"));
    out.replace('\n', QStringLiteral("<br/>"));
    return out;
}

} // namespace

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    setWindowTitle(QStringLiteral("聊天室客户端 - 唐婉淇 2024414290431"));
    resize(1060, 730);

    // 网络工作对象放到子线程：UI 线程只处理界面
    m_thread = new QThread(this);
    m_worker = new ChatWorker;
    m_worker->moveToThread(m_thread);
    connect(m_thread, &QThread::finished, m_worker, &QObject::deleteLater);

    connect(this, &MainWindow::requestConnect, m_worker, &ChatWorker::doConnect);
    connect(this, &MainWindow::requestSend, m_worker, &ChatWorker::doSend);
    connect(this, &MainWindow::requestDisconnect, m_worker, &ChatWorker::doDisconnect);
    connect(m_worker, &ChatWorker::connected, this, &MainWindow::onConnected);
    connect(m_worker, &ChatWorker::disconnected, this, &MainWindow::onDisconnected);
    connect(m_worker, &ChatWorker::failed, this, &MainWindow::onFailed);
    connect(m_worker, &ChatWorker::lineReceived, this, &MainWindow::onLine);
    connect(m_worker, &ChatWorker::stateText, this, &MainWindow::onStateText);
    m_thread->start();

    auto *central = new QWidget(this);
    central->setObjectName(QStringLiteral("central"));
    central->setStyleSheet(QStringLiteral("QWidget#central{background:#F1F5F9;}"));

    auto *root = new QHBoxLayout(central);
    root->setContentsMargins(16, 16, 16, 12);
    root->setSpacing(12);
    root->addWidget(createSidePanel());
    root->addWidget(createChatPanel(), 1);
    setCentralWidget(central);

    statusBar()->setStyleSheet(QStringLiteral("QStatusBar{background:#E2E8F0;color:#334155;}"));
    statusBar()->showMessage(QStringLiteral("未连接：请填写服务器地址与昵称后点击「连接」"));

    m_clockLabel = new QLabel(this);
    m_clockLabel->setFont(uiFont(9));
    m_clockLabel->setStyleSheet(QStringLiteral("color:#475569;padding-right:10px;"));
    statusBar()->addPermanentWidget(m_clockLabel);

    auto *dev = new QLabel(QString::fromUtf8(kDeveloper), this);
    dev->setFont(uiFont(9));
    dev->setStyleSheet(QStringLiteral("color:#64748B;"));
    statusBar()->addPermanentWidget(dev);

    m_clock = new QTimer(this);
    connect(m_clock, &QTimer::timeout, this, &MainWindow::tick);
    m_clock->start(1000);       // 界面上每秒刷新一次，用于直观验证 UI 线程没有被阻塞
    tick();

    // 快捷键：Ctrl+M 回到输入框，Ctrl+Enter 发送，Ctrl+L 断开
    auto *focusShortcut = new QShortcut(QKeySequence(QStringLiteral("Ctrl+M")), this);
    connect(focusShortcut, &QShortcut::activated, this, [this]() {
        m_input->setFocus();
        m_input->selectAll();
    });
    auto *sendShortcut = new QShortcut(QKeySequence(QStringLiteral("Ctrl+Return")), this);
    connect(sendShortcut, &QShortcut::activated, this, &MainWindow::onSendClicked);
    auto *dropShortcut = new QShortcut(QKeySequence(QStringLiteral("Ctrl+L")), this);
    connect(dropShortcut, &QShortcut::activated, this, [this]() {
        if (m_connected)
            onDisconnectClicked();
    });
    auto *usersShortcut = new QShortcut(QKeySequence(QStringLiteral("Ctrl+U")), this);
    connect(usersShortcut, &QShortcut::activated, this, [this]() {
        m_userList->setFocus();
        if (m_userList->count() > 0 && !m_userList->currentItem())
            m_userList->setCurrentRow(0);
    });

    setConnectedUi(false);
}

MainWindow::~MainWindow()
{
    if (m_worker)
        QMetaObject::invokeMethod(m_worker, "doDisconnect", Qt::BlockingQueuedConnection);
    m_thread->quit();
    m_thread->wait(2000);
}

QWidget *MainWindow::createSidePanel()
{
    auto *panel = new QWidget(this);
    panel->setFixedWidth(268);
    panel->setStyleSheet(QStringLiteral(
        "QWidget#side{background:#FFFFFF;border:1px solid #E2E8F0;border-radius:10px;}"));
    panel->setObjectName(QStringLiteral("side"));

    auto *box = new QVBoxLayout(panel);
    box->setContentsMargins(16, 14, 16, 14);
    box->setSpacing(6);

    auto *title = new QLabel(QStringLiteral("连接设置"), panel);
    title->setFont(uiFont(11, true));
    title->setStyleSheet(QStringLiteral("color:#0F172A;border:none;"));
    box->addWidget(title);

    box->addSpacing(4);
    box->addWidget(fieldLabel(QStringLiteral("服务器地址"), panel));
    m_hostEdit = new QLineEdit(QStringLiteral("127.0.0.1"), panel);
    m_hostEdit->setFont(uiFont(10));
    box->addWidget(m_hostEdit);

    box->addWidget(fieldLabel(QStringLiteral("端口"), panel));
    m_portSpin = new QSpinBox(panel);
    m_portSpin->setRange(1024, 65535);
    m_portSpin->setValue(8899);
    m_portSpin->setFont(uiFont(10));
    box->addWidget(m_portSpin);

    box->addWidget(fieldLabel(QStringLiteral("我的昵称"), panel));
    m_nameEdit = new QLineEdit(QStringLiteral("唐婉淇"), panel);
    m_nameEdit->setFont(uiFont(10));
    m_nameEdit->setMaxLength(16);
    box->addWidget(m_nameEdit);

    const QString editStyle = QStringLiteral(
        "QLineEdit,QSpinBox{background:#F8FAFC;border:1px solid #CBD5E1;border-radius:6px;"
        "padding:5px 8px;color:#0F172A;}"
        "QLineEdit:focus,QSpinBox:focus{border:1px solid %1;}"
        "QLineEdit:disabled,QSpinBox:disabled{background:#F1F5F9;color:#94A3B8;}")
        .arg(QString::fromLatin1(kAccent));
    m_hostEdit->setStyleSheet(editStyle);
    m_portSpin->setStyleSheet(editStyle);
    m_nameEdit->setStyleSheet(editStyle);

    auto *buttons = new QHBoxLayout;
    buttons->setSpacing(8);
    m_connectButton = new QPushButton(QStringLiteral("连接"), panel);
    m_connectButton->setFont(uiFont(10, true));
    m_connectButton->setCursor(Qt::PointingHandCursor);
    m_connectButton->setStyleSheet(QStringLiteral(
        "QPushButton{background:%1;color:#FFFFFF;border:none;border-radius:6px;padding:7px 10px;}"
        "QPushButton:hover{background:#1D4ED8;}"
        "QPushButton:disabled{background:#CBD5E1;color:#F8FAFC;}")
        .arg(QString::fromLatin1(kAccent)));
    connect(m_connectButton, &QPushButton::clicked, this, &MainWindow::onConnectClicked);

    m_disconnectButton = new QPushButton(QStringLiteral("断开"), panel);
    m_disconnectButton->setFont(uiFont(10));
    m_disconnectButton->setCursor(Qt::PointingHandCursor);
    m_disconnectButton->setStyleSheet(QStringLiteral(
        "QPushButton{background:#FFFFFF;color:#475569;border:1px solid #CBD5E1;"
        "border-radius:6px;padding:6px 10px;}"
        "QPushButton:hover{background:#F1F5F9;}"
        "QPushButton:disabled{color:#CBD5E1;}"));
    connect(m_disconnectButton, &QPushButton::clicked, this, &MainWindow::onDisconnectClicked);

    buttons->addWidget(m_connectButton, 1);
    buttons->addWidget(m_disconnectButton, 1);
    box->addSpacing(4);
    box->addLayout(buttons);

    auto *line = new QFrame(panel);
    line->setFrameShape(QFrame::HLine);
    line->setStyleSheet(QStringLiteral("color:#E2E8F0;background:#E2E8F0;border:none;"));
    line->setFixedHeight(1);
    box->addSpacing(8);
    box->addWidget(line);
    box->addSpacing(6);

    auto *userHead = new QHBoxLayout;
    auto *userTitle = new QLabel(QStringLiteral("在线用户"), panel);
    userTitle->setFont(uiFont(11, true));
    userTitle->setStyleSheet(QStringLiteral("color:#0F172A;border:none;"));
    m_userCountLabel = new QLabel(QStringLiteral("0 人"), panel);
    m_userCountLabel->setFont(uiFont(9, true));
    m_userCountLabel->setStyleSheet(
        QStringLiteral("color:%1;border:none;").arg(QString::fromLatin1(kAccent)));
    userHead->addWidget(userTitle);
    userHead->addStretch(1);
    userHead->addWidget(m_userCountLabel);
    box->addLayout(userHead);

    m_userList = new QListWidget(panel);
    m_userList->setFont(uiFont(10));
    m_userList->setStyleSheet(QStringLiteral(
        "QListWidget{background:#F8FAFC;border:1px solid #E2E8F0;border-radius:8px;padding:4px;"
        "color:#1E293B;}"
        "QListWidget::item{padding:6px 8px;border-radius:5px;}"
        "QListWidget::item:selected{background:#DBEAFE;color:#1D4ED8;}"));
    connect(m_userList, &QListWidget::itemDoubleClicked, this, &MainWindow::onUserActivated);
    connect(m_userList, &QListWidget::itemActivated, this, &MainWindow::onUserActivated);
    box->addWidget(m_userList, 1);

    auto *hint = new QLabel(QStringLiteral("双击某个用户可切换为私聊"), panel);
    hint->setFont(uiFont(8));
    hint->setWordWrap(true);
    hint->setStyleSheet(QStringLiteral("color:#94A3B8;border:none;"));
    box->addWidget(hint);

    return panel;
}

QWidget *MainWindow::createChatPanel()
{
    auto *panel = new QWidget(this);
    auto *box = new QVBoxLayout(panel);
    box->setContentsMargins(0, 0, 0, 0);
    box->setSpacing(10);

    auto *head = new QHBoxLayout;
    auto *title = new QLabel(QStringLiteral("公共聊天室"), panel);
    title->setFont(uiFont(12, true));
    title->setStyleSheet(QStringLiteral("color:#0F172A;"));
    m_stateLabel = new QLabel(QStringLiteral("未连接"), panel);
    m_stateLabel->setFont(uiFont(9, true));
    m_stateLabel->setStyleSheet(QStringLiteral(
        "color:#DC2626;background:#FEE2E2;border-radius:9px;padding:2px 10px;"));
    head->addWidget(title);
    head->addStretch(1);
    head->addWidget(m_stateLabel);
    box->addLayout(head);

    m_chatView = new QTextBrowser(panel);
    m_chatView->setOpenExternalLinks(false);
    m_chatView->setFont(uiFont(9));
    m_chatView->setStyleSheet(QStringLiteral(
        "QTextBrowser{background:#FFFFFF;border:1px solid #E2E8F0;border-radius:10px;"
        "padding:10px;color:#1E293B;}"));
    box->addWidget(m_chatView, 1);

    auto *inputCard = new QWidget(panel);
    inputCard->setObjectName(QStringLiteral("inputCard"));
    inputCard->setStyleSheet(QStringLiteral(
        "QWidget#inputCard{background:#FFFFFF;border:1px solid #E2E8F0;border-radius:10px;}"));
    auto *inputBox = new QVBoxLayout(inputCard);
    inputBox->setContentsMargins(12, 8, 12, 10);
    inputBox->setSpacing(6);

    m_privateHint = new QLabel(QStringLiteral("发送给：全体（广播）"), inputCard);
    m_privateHint->setFont(uiFont(8));
    m_privateHint->setStyleSheet(QStringLiteral("color:#64748B;border:none;"));
    inputBox->addWidget(m_privateHint);

    auto *inputRow = new QHBoxLayout;
    inputRow->setSpacing(8);
    m_input = new QLineEdit(inputCard);
    m_input->setPlaceholderText(QStringLiteral("输入消息后按回车或点击「发送」…"));
    m_input->setFont(uiFont(10));
    m_input->setStyleSheet(QStringLiteral(
        "QLineEdit{background:#F8FAFC;border:1px solid #CBD5E1;border-radius:6px;"
        "padding:7px 10px;color:#0F172A;}"
        "QLineEdit:focus{border:1px solid %1;}"
        "QLineEdit:disabled{background:#F1F5F9;}")
        .arg(QString::fromLatin1(kAccent)));
    connect(m_input, &QLineEdit::returnPressed, this, &MainWindow::onSendClicked);

    m_sendButton = new QPushButton(QStringLiteral("发送"), inputCard);
    m_sendButton->setFont(uiFont(10, true));
    m_sendButton->setCursor(Qt::PointingHandCursor);
    m_sendButton->setMinimumWidth(88);
    m_sendButton->setStyleSheet(QStringLiteral(
        "QPushButton{background:%1;color:#FFFFFF;border:none;border-radius:6px;padding:7px 16px;}"
        "QPushButton:hover{background:#1D4ED8;}"
        "QPushButton:disabled{background:#CBD5E1;color:#F8FAFC;}")
        .arg(QString::fromLatin1(kAccent)));
    connect(m_sendButton, &QPushButton::clicked, this, &MainWindow::onSendClicked);

    inputRow->addWidget(m_input, 1);
    inputRow->addWidget(m_sendButton);
    inputBox->addLayout(inputRow);
    box->addWidget(inputCard);

    return panel;
}

void MainWindow::onConnectClicked()
{
    const QString name = m_nameEdit->text().trimmed();
    if (name.isEmpty()) {
        QMessageBox::information(this, QStringLiteral("昵称不能为空"),
                                 QStringLiteral("请先填写一个昵称，服务器用它标识你的身份。"));
        m_nameEdit->setFocus();
        return;
    }
    if (m_nameEdit->text().contains(QLatin1Char('\n'))) {
        QMessageBox::information(this, QStringLiteral("昵称不合法"),
                                 QStringLiteral("昵称不能包含换行符。"));
        return;
    }

    m_myName = name;
    m_connectButton->setEnabled(false);
    m_hostEdit->setEnabled(false);
    m_portSpin->setEnabled(false);
    m_nameEdit->setEnabled(false);
    m_stateLabel->setText(QStringLiteral("连接中…"));
    m_stateLabel->setStyleSheet(QStringLiteral(
        "color:#B45309;background:#FEF3C7;border-radius:9px;padding:2px 10px;"));
    appendMessage(QStringLiteral("<span style=\"color:#94A3B8;\">正在连接 %1:%2 …</span>")
                      .arg(escaped(m_hostEdit->text()))
                      .arg(m_portSpin->value()));

    emit requestConnect(m_hostEdit->text().trimmed(),
                        static_cast<quint16>(m_portSpin->value()));
}

void MainWindow::onDisconnectClicked()
{
    m_userClosing = true;
    emit requestSend(QJsonDocument(QJsonObject{{QStringLiteral("type"), QStringLiteral("logout")}})
                         .toJson(QJsonDocument::Compact) + '\n');
    emit requestDisconnect();
}

void MainWindow::onSendClicked()
{
    if (!m_loggedIn)
        return;

    const QString text = m_input->text().trimmed();
    if (text.isEmpty())
        return;

    QJsonObject obj;
    if (!m_privateTarget.isEmpty()) {
        obj = QJsonObject{{QStringLiteral("type"), QStringLiteral("private")},
                          {QStringLiteral("to"), m_privateTarget},
                          {QStringLiteral("text"), text}};
    } else {
        obj = QJsonObject{{QStringLiteral("type"), QStringLiteral("chat")},
                          {QStringLiteral("text"), text}};
    }
    emit requestSend(QJsonDocument(obj).toJson(QJsonDocument::Compact) + '\n');
    m_input->clear();                       // 不做本地回显，等服务器广播回来，避免重复显示
    m_input->setFocus();
}

void MainWindow::onConnected()
{
    m_connected = true;
    m_stateLabel->setText(QStringLiteral("已连接，正在登录…"));
    m_stateLabel->setStyleSheet(QStringLiteral(
        "color:#B45309;background:#FEF3C7;border-radius:9px;padding:2px 10px;"));
    emit requestSend(QJsonDocument(QJsonObject{{QStringLiteral("type"), QStringLiteral("login")},
                                               {QStringLiteral("name"), m_myName}})
                         .toJson(QJsonDocument::Compact) + '\n');
}

void MainWindow::onDisconnected()
{
    const bool wasLoggedIn = m_loggedIn;
    m_loggedIn = false;
    m_connected = false;
    resetPrivateTarget();
    setConnectedUi(false);
    m_userList->clear();
    m_userCountLabel->setText(QStringLiteral("0 人"));
    m_stateLabel->setText(QStringLiteral("未连接"));
    m_stateLabel->setStyleSheet(QStringLiteral(
        "color:#DC2626;background:#FEE2E2;border-radius:9px;padding:2px 10px;"));
    appendMessage(QStringLiteral("<span style=\"color:#DC2626;\">与服务器的连接已断开。</span>"));
    statusBar()->showMessage(QStringLiteral("未连接：连接已断开，可修改设置后重新连接"));

    if (wasLoggedIn && !m_userClosing) {
        QMessageBox::warning(this, QStringLiteral("连接已断开"),
                             QStringLiteral("与服务器的连接已断开。\n"
                                            "可能是服务器停止运行或网络中断，请重新连接。"));
    }
    if (m_userClosing) {
        appendMessage(QStringLiteral("<span style=\"color:#94A3B8;\">已主动断开连接。</span>"));
        statusBar()->showMessage(QStringLiteral("未连接：已主动断开，可重新连接"));
    }
    m_userClosing = false;
}

void MainWindow::onFailed(const QString &text)
{
    appendMessage(QStringLiteral("<span style=\"color:#DC2626;\">%1</span>").arg(escaped(text)));
    m_connected = false;
    m_loggedIn = false;
    setConnectedUi(false);
    m_stateLabel->setText(QStringLiteral("未连接"));
    m_stateLabel->setStyleSheet(QStringLiteral(
        "color:#DC2626;background:#FEE2E2;border-radius:9px;padding:2px 10px;"));
    statusBar()->showMessage(QStringLiteral("连接失败：%1").arg(text));
    QMessageBox::warning(this, QStringLiteral("连接失败"), text);
}

void MainWindow::onStateText(const QString &text)
{
    statusBar()->showMessage(text);
}

void MainWindow::onLine(const QByteArray &line)
{
    QJsonParseError err {};
    const QJsonDocument doc = QJsonDocument::fromJson(line, &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        appendMessage(QStringLiteral("<span style=\"color:#DC2626;\">收到无法解析的数据</span>"));
        return;
    }

    const QJsonObject obj = doc.object();
    const QString type = obj.value(QStringLiteral("type")).toString();
    const QString time = obj.value(QStringLiteral("time")).toString();

    if (type == QLatin1String("login_ok")) {
        m_loggedIn = true;
        m_myName = obj.value(QStringLiteral("name")).toString(m_myName);
        setConnectedUi(true);
        m_stateLabel->setText(QStringLiteral("● 已连接　%1").arg(m_myName));
        m_stateLabel->setStyleSheet(QStringLiteral(
            "color:#15803D;background:#DCFCE7;border-radius:9px;padding:2px 10px;"));
        statusBar()->showMessage(QStringLiteral("已登录服务器，昵称「%1」").arg(m_myName));
        appendMessage(QStringLiteral("<span style=\"color:#16A34A;\">已连接到服务器，"
                                     "当前昵称「%1」。</span>")
                          .arg(escaped(m_myName)));
    } else if (type == QLatin1String("login_fail")) {
        const QString reason = obj.value(QStringLiteral("reason")).toString();
        appendMessage(QStringLiteral("<span style=\"color:#DC2626;\">登录失败：%1</span>")
                          .arg(escaped(reason)));
        QMessageBox::warning(this, QStringLiteral("登录失败"), reason);
        emit requestDisconnect();
    } else if (type == QLatin1String("users")) {
        const QJsonArray arr = obj.value(QStringLiteral("users")).toArray();
        QStringList names;
        for (const QJsonValue &v : arr)
            names << v.toString();

        m_userList->clear();
        for (const QString &n : names) {
            auto *item = new QListWidgetItem(n == m_myName ? QStringLiteral("%1（我）").arg(n) : n);
            item->setData(Qt::UserRole, n);
            if (n == m_privateTarget) {
                item->setText(QStringLiteral("✉ %1").arg(item->text()));
                m_userList->setCurrentItem(item);
            }
            m_userList->addItem(item);
        }
        m_userCountLabel->setText(QStringLiteral("%1 人").arg(names.size()));

        if (!m_privateTarget.isEmpty() && !names.contains(m_privateTarget)) {
            resetPrivateTarget();
            appendMessage(QStringLiteral("<span style=\"color:#94A3B8;\">私聊对象已离线，"
                                         "已切回公共广播。</span>"));
        }
    } else if (type == QLatin1String("chat")) {
        const QString from = obj.value(QStringLiteral("from")).toString();
        const QString text = obj.value(QStringLiteral("text")).toString();
        const bool mine = (from == m_myName);
        appendMessage(QStringLiteral(
                          "<span style=\"color:#94A3B8;\">[%1]</span> "
                          "<b style=\"color:%2;\">%3</b>"
                          "<span style=\"color:#CBD5E1;\">　</span><br/>%4")
                          .arg(time, mine ? QString::fromLatin1(kAccent) : QStringLiteral("#0F172A"),
                               escaped(mine ? QStringLiteral("我") : from), escaped(text)));
    } else if (type == QLatin1String("private")) {
        const QString from = obj.value(QStringLiteral("from")).toString();
        const QString to = obj.value(QStringLiteral("to")).toString();
        const QString text = obj.value(QStringLiteral("text")).toString();
        const QString who = (from == m_myName)
                                ? QStringLiteral("我 → %1").arg(escaped(to))
                                : QStringLiteral("%1 → 我").arg(escaped(from));
        appendMessage(QStringLiteral(
                          "<span style=\"color:#94A3B8;\">[%1]</span> "
                          "<span style=\"color:#7C3AED;\">【私聊】%2</span><br/>%3")
                          .arg(time, who, escaped(text)));
    } else if (type == QLatin1String("system")) {
        appendMessage(QStringLiteral("<span style=\"color:#94A3B8;\">· %1　%2</span>")
                          .arg(time, escaped(obj.value(QStringLiteral("text")).toString())));
    } else if (type == QLatin1String("error")) {
        appendMessage(QStringLiteral("<span style=\"color:#DC2626;\">服务器：%1</span>")
                          .arg(escaped(obj.value(QStringLiteral("text")).toString())));
    }
}

void MainWindow::onUserActivated(QListWidgetItem *item)
{
    if (!item)
        return;
    const QString name = item->data(Qt::UserRole).toString();
    if (name.isEmpty() || name == m_myName) {
        resetPrivateTarget();
        return;
    }
    m_privateTarget = (m_privateTarget == name) ? QString() : name;

    // 刷新列表前缀
    const QStringList names = [this]() {
        QStringList l;
        for (int i = 0; i < m_userList->count(); ++i)
            l << m_userList->item(i)->data(Qt::UserRole).toString();
        return l;
    }();
    m_userList->clear();
    for (const QString &n : names) {
        auto *it = new QListWidgetItem(n == m_myName ? QStringLiteral("%1（我）").arg(n) : n);
        it->setData(Qt::UserRole, n);
        if (n == m_privateTarget) {
            it->setText(QStringLiteral("✉ %1").arg(it->text()));
            m_userList->setCurrentItem(it);
        }
        m_userList->addItem(it);
    }
    updatePrivateHint();
}

void MainWindow::tick()
{
    m_clockLabel->setText(QStringLiteral("界面刷新 %1")
                              .arg(QTime::currentTime().toString(QStringLiteral("HH:mm:ss"))));
}

void MainWindow::setConnectedUi(bool connected)
{
    m_connectButton->setEnabled(!connected);
    m_disconnectButton->setEnabled(connected);
    m_hostEdit->setEnabled(!connected);
    m_portSpin->setEnabled(!connected);
    m_nameEdit->setEnabled(!connected);
    m_input->setEnabled(connected);
    m_sendButton->setEnabled(connected);
    if (connected)
        m_input->setFocus();
}

void MainWindow::appendMessage(const QString &html)
{
    m_chatView->append(html);
    m_chatView->verticalScrollBar()->setValue(m_chatView->verticalScrollBar()->maximum());
}

void MainWindow::updatePrivateHint()
{
    if (m_privateTarget.isEmpty()) {
        m_privateHint->setText(QStringLiteral("发送给：全体（广播）"));
        m_privateHint->setStyleSheet(QStringLiteral("color:#64748B;border:none;"));
    } else {
        m_privateHint->setText(QStringLiteral("私聊 → %1（再次双击列表可取消）").arg(m_privateTarget));
        m_privateHint->setStyleSheet(
            QStringLiteral("color:#7C3AED;border:none;font-weight:600;"));
    }
}

void MainWindow::resetPrivateTarget()
{
    m_privateTarget.clear();
    updatePrivateHint();
}
