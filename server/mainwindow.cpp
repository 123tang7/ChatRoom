#include "mainwindow.h"
#include "chatserver.h"

#include <QWidget>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QSplitter>
#include <QLabel>
#include <QSpinBox>
#include <QPushButton>
#include <QTableWidget>
#include <QHeaderView>
#include <QPlainTextEdit>
#include <QScrollBar>
#include <QStatusBar>
#include <QMessageBox>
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

QLabel *sectionTitle(const QString &text)
{
    auto *label = new QLabel(text);
    label->setFont(uiFont(10, true));
    label->setStyleSheet(QStringLiteral("color:#334155;"));
    return label;
}

} // namespace

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    setWindowTitle(QStringLiteral("聊天室服务器 - 唐婉淇 2024414290431"));
    resize(1120, 760);

    m_server = new ChatServer(this);
    connect(m_server, &ChatServer::logMessage, this, &MainWindow::appendLog);
    connect(m_server, &ChatServer::sessionsChanged, this, &MainWindow::onSessionsChanged);
    connect(m_server, &ChatServer::stateChanged, this, &MainWindow::onStateChanged);

    auto *central = new QWidget(this);
    central->setObjectName(QStringLiteral("central"));
    central->setStyleSheet(QStringLiteral("QWidget#central{background:#F1F5F9;}"));

    auto *root = new QVBoxLayout(central);
    root->setContentsMargins(16, 16, 16, 12);
    root->setSpacing(12);
    root->addWidget(createHeader());
    root->addWidget(createBody(), 1);
    setCentralWidget(central);

    auto *dev = new QLabel(QString::fromUtf8(kDeveloper), this);
    dev->setFont(uiFont(9));
    dev->setStyleSheet(QStringLiteral("color:#64748B;"));
    statusBar()->addPermanentWidget(dev);
    statusBar()->setStyleSheet(QStringLiteral("QStatusBar{background:#E2E8F0;color:#334155;}"));
    statusBar()->showMessage(QStringLiteral("服务器未启动，请设置端口后点击「启动服务器」"));

    onStateChanged(false);
    appendLog(QStringLiteral("[系统] 服务器程序已就绪，等待启动（快捷键 Ctrl+S 可启动/停止）"));

    auto *toggleShortcut = new QShortcut(QKeySequence(QStringLiteral("Ctrl+S")), this);
    connect(toggleShortcut, &QShortcut::activated, this, &MainWindow::toggleServer);
}

MainWindow::~MainWindow() = default;

QWidget *MainWindow::createHeader()
{
    auto *card = new QWidget(this);
    card->setStyleSheet(QStringLiteral(
        "QWidget{background:#FFFFFF;border:1px solid #E2E8F0;border-radius:10px;}"));

    auto *row = new QHBoxLayout(card);
    row->setContentsMargins(18, 14, 18, 14);
    row->setSpacing(12);

    auto *titleBox = new QVBoxLayout;
    titleBox->setSpacing(2);
    auto *title = new QLabel(QStringLiteral("聊天室服务器"), card);
    title->setFont(uiFont(15, true));
    title->setStyleSheet(QStringLiteral("color:#0F172A;border:none;"));
    auto *subtitle = new QLabel(
        QStringLiteral("QTcpServer 接受连接　·　每会话一个池线程　·　信号量限制并发　·　JSON 行协议广播"),
        card);
    subtitle->setFont(uiFont(9));
    subtitle->setStyleSheet(QStringLiteral("color:#64748B;border:none;"));
    titleBox->addWidget(title);
    titleBox->addWidget(subtitle);

    row->addLayout(titleBox);
    row->addStretch(1);

    auto *portLabel = new QLabel(QStringLiteral("监听端口"), card);
    portLabel->setFont(uiFont(10));
    portLabel->setStyleSheet(QStringLiteral("color:#334155;border:none;"));

    m_portSpin = new QSpinBox(card);
    m_portSpin->setRange(1024, 65535);
    m_portSpin->setValue(8899);
    m_portSpin->setFixedWidth(96);
    m_portSpin->setFont(uiFont(10));
    m_portSpin->setStyleSheet(QStringLiteral(
        "QSpinBox{background:#F8FAFC;border:1px solid #CBD5E1;border-radius:6px;padding:4px 6px;}"
        "QSpinBox:disabled{color:#94A3B8;background:#F1F5F9;}"));

    m_toggleButton = new QPushButton(QStringLiteral("启动服务器"), card);
    m_toggleButton->setFont(uiFont(10, true));
    m_toggleButton->setCursor(Qt::PointingHandCursor);
    m_toggleButton->setMinimumWidth(112);
    m_toggleButton->setStyleSheet(QStringLiteral(
        "QPushButton{background:%1;color:#FFFFFF;border:none;border-radius:6px;padding:7px 16px;}"
        "QPushButton:hover{background:#1D4ED8;}"
        "QPushButton:pressed{background:#1E40AF;}"
        "QPushButton:checked{background:#DC2626;}"
        "QPushButton:checked:hover{background:#B91C1C;}")
        .arg(QString::fromLatin1(kAccent)));
    m_toggleButton->setCheckable(true);
    connect(m_toggleButton, &QPushButton::clicked, this, &MainWindow::toggleServer);

    m_stateLabel = new QLabel(card);
    m_stateLabel->setFont(uiFont(10, true));
    m_stateLabel->setMinimumWidth(200);
    m_stateLabel->setStyleSheet(QStringLiteral("border:none;"));

    row->addWidget(portLabel);
    row->addWidget(m_portSpin);
    row->addWidget(m_toggleButton);
    row->addSpacing(6);
    row->addWidget(m_stateLabel);

    return card;
}

QWidget *MainWindow::createBody()
{
    auto *splitter = new QSplitter(Qt::Horizontal, this);
    splitter->setChildrenCollapsible(false);
    splitter->setHandleWidth(8);

    // 左：在线会话表
    auto *left = new QWidget(splitter);
    left->setStyleSheet(QStringLiteral("QWidget{background:transparent;}"));
    auto *leftBox = new QVBoxLayout(left);
    leftBox->setContentsMargins(0, 0, 10, 0);
    leftBox->setSpacing(8);

    auto *leftHead = new QHBoxLayout;
    leftHead->addWidget(sectionTitle(QStringLiteral("在线会话（每行一个池线程）")));
    leftHead->addStretch(1);
    m_countLabel = new QLabel(QStringLiteral("0 人在线"), left);
    m_countLabel->setFont(uiFont(9, true));
    m_countLabel->setStyleSheet(QStringLiteral("color:%1;").arg(QString::fromLatin1(kAccent)));
    leftHead->addWidget(m_countLabel);
    leftBox->addLayout(leftHead);

    m_sessionTable = new QTableWidget(0, 4, left);
    m_sessionTable->setHorizontalHeaderLabels(
        {QStringLiteral("会话号"), QStringLiteral("昵称"), QStringLiteral("对端地址"), QStringLiteral("处理线程")});
    m_sessionTable->verticalHeader()->setVisible(false);
    m_sessionTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_sessionTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_sessionTable->setAlternatingRowColors(true);
    m_sessionTable->setShowGrid(false);
    m_sessionTable->setFont(uiFont(9));
    m_sessionTable->horizontalHeader()->setFont(uiFont(9, true));
    m_sessionTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    m_sessionTable->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    m_sessionTable->setColumnWidth(0, 62);
    m_sessionTable->setColumnWidth(1, 92);
    m_sessionTable->setColumnWidth(3, 124);
    m_sessionTable->setStyleSheet(QStringLiteral(
        "QTableWidget{background:#FFFFFF;border:1px solid #E2E8F0;border-radius:8px;}"
        "QTableWidget::item{padding:4px 6px;color:#1E293B;}"
        "QHeaderView::section{background:#EEF2F7;color:#334155;border:none;"
        "border-bottom:1px solid #E2E8F0;padding:6px;}"));
    leftBox->addWidget(m_sessionTable, 1);

    // 右：日志
    auto *right = new QWidget(splitter);
    right->setStyleSheet(QStringLiteral("QWidget{background:transparent;}"));
    auto *rightBox = new QVBoxLayout(right);
    rightBox->setContentsMargins(0, 0, 0, 0);
    rightBox->setSpacing(8);

    auto *rightHead = new QHBoxLayout;
    rightHead->addWidget(sectionTitle(QStringLiteral("服务器日志")));
    rightHead->addStretch(1);
    auto *clearButton = new QPushButton(QStringLiteral("清空"), right);
    clearButton->setFont(uiFont(9));
    clearButton->setCursor(Qt::PointingHandCursor);
    clearButton->setStyleSheet(QStringLiteral(
        "QPushButton{background:#FFFFFF;color:#475569;border:1px solid #CBD5E1;"
        "border-radius:6px;padding:3px 12px;}"
        "QPushButton:hover{background:#F1F5F9;}"));
    connect(clearButton, &QPushButton::clicked, this, &MainWindow::clearLog);
    rightHead->addWidget(clearButton);
    rightBox->addLayout(rightHead);

    m_logView = new QPlainTextEdit(right);
    m_logView->setReadOnly(true);
    m_logView->setMaximumBlockCount(5000);
    QFont mono(QStringLiteral("Consolas"));
    mono.setStyleHint(QFont::Monospace);
    mono.setPointSize(9);
    m_logView->setFont(mono);
    m_logView->setStyleSheet(QStringLiteral(
        "QPlainTextEdit{background:#FBFDFF;border:1px solid #E2E8F0;border-radius:8px;"
        "padding:8px;color:#1E293B;}"));
    rightBox->addWidget(m_logView, 1);

    splitter->addWidget(left);
    splitter->addWidget(right);
    splitter->setStretchFactor(0, 4);
    splitter->setStretchFactor(1, 5);
    splitter->setSizes({460, 620});
    return splitter;
}

void MainWindow::toggleServer()
{
    if (!m_server->isRunning()) {
        QString error;
        if (!m_server->start(static_cast<quint16>(m_portSpin->value()), &error)) {
            QMessageBox::critical(this, QStringLiteral("启动失败"),
                                  QStringLiteral("无法在端口 %1 上监听：\n%2\n\n"
                                                 "请更换端口，或检查该端口是否已被其它程序占用。")
                                      .arg(m_portSpin->value())
                                      .arg(error));
            m_toggleButton->setChecked(false);
            return;
        }
        statusBar()->showMessage(
            QStringLiteral("服务器运行中，正在监听端口 %1").arg(m_portSpin->value()));
    } else {
        m_server->stop();
        statusBar()->showMessage(QStringLiteral("服务器已停止"));
    }
}

void MainWindow::onStateChanged(bool running)
{
    updateStateUi(running);

    if (running) {
        m_stateLabel->setText(QStringLiteral("● 监听中  0.0.0.0:%1").arg(m_portSpin->value()));
        m_stateLabel->setStyleSheet(QStringLiteral("color:#16A34A;border:none;"));
        m_toggleButton->setText(QStringLiteral("停止服务器"));
        m_portSpin->setEnabled(false);
    } else {
        m_stateLabel->setText(QStringLiteral("● 未启动"));
        m_stateLabel->setStyleSheet(QStringLiteral("color:#94A3B8;border:none;"));
        m_toggleButton->setText(QStringLiteral("启动服务器"));
        m_portSpin->setEnabled(true);
        m_countLabel->setText(QStringLiteral("0 人在线"));
    }
}

void MainWindow::updateStateUi(bool running)
{
    m_toggleButton->setChecked(running);
}

void MainWindow::onSessionsChanged(const QVector<QStringList> &rows)
{
    m_sessionTable->setRowCount(rows.size());
    for (int i = 0; i < rows.size(); ++i) {
        const QStringList &r = rows.at(i);
        for (int c = 0; c < 4 && c < r.size(); ++c) {
            auto *item = new QTableWidgetItem(r.at(c));
            item->setTextAlignment(c == 0 ? Qt::AlignCenter : (Qt::AlignLeft | Qt::AlignVCenter));
            m_sessionTable->setItem(i, c, item);
        }
    }

    int online = 0;
    for (const QStringList &r : rows) {
        if (r.size() > 1 && r.at(1) != QStringLiteral("（未登录）"))
            ++online;
    }
    m_countLabel->setText(QStringLiteral("%1 人在线 / %2 个会话").arg(online).arg(rows.size()));
}

void MainWindow::appendLog(const QString &text)
{
    m_logView->appendPlainText(text);
    m_logView->verticalScrollBar()->setValue(m_logView->verticalScrollBar()->maximum());
}

void MainWindow::clearLog()
{
    m_logView->clear();
    appendLog(QStringLiteral("[系统] 日志已清空"));
}
