#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QStringList>

class ChatWorker;
class QThread;
class QLineEdit;
class QSpinBox;
class QPushButton;
class QListWidget;
class QListWidgetItem;
class QLabel;
class QTextBrowser;
class QTimer;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

signals:
    // 这三个信号连到工作线程里的槽，跨线程自动变成队列连接
    void requestConnect(const QString &host, quint16 port);
    void requestSend(const QByteArray &frame);
    void requestDisconnect();

private slots:
    void onConnectClicked();
    void onDisconnectClicked();
    void onSendClicked();
    void onConnected();
    void onDisconnected();
    void onFailed(const QString &text);
    void onLine(const QByteArray &line);
    void onStateText(const QString &text);
    void onUserActivated(QListWidgetItem *item);
    void tick();

private:
    QWidget *createSidePanel();
    QWidget *createChatPanel();
    void setConnectedUi(bool connected);
    void appendMessage(const QString &html);
    void updatePrivateHint();
    void resetPrivateTarget();

    ChatWorker *m_worker = nullptr;
    QThread *m_thread = nullptr;

    QLineEdit *m_hostEdit = nullptr;
    QSpinBox *m_portSpin = nullptr;
    QLineEdit *m_nameEdit = nullptr;
    QPushButton *m_connectButton = nullptr;
    QPushButton *m_disconnectButton = nullptr;
    QListWidget *m_userList = nullptr;
    QLabel *m_userCountLabel = nullptr;
    QLabel *m_privateHint = nullptr;
    QLabel *m_stateLabel = nullptr;
    QTextBrowser *m_chatView = nullptr;
    QLineEdit *m_input = nullptr;
    QPushButton *m_sendButton = nullptr;
    QLabel *m_clockLabel = nullptr;
    QTimer *m_clock = nullptr;

    QString m_myName;
    QString m_privateTarget;
    bool m_connected = false;
    bool m_loggedIn = false;
    bool m_userClosing = false;   // 用户主动点「断开」，此时不再弹断线提示
};

#endif // MAINWINDOW_H
