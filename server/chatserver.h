#ifndef CHATSERVER_H
#define CHATSERVER_H

#include <QTcpServer>
#include <QThreadPool>
#include <QSemaphore>
#include <QHash>
#include <QJsonObject>
#include <QStringList>
#include <QVector>

class ClientTask;

// 聊天室服务器：主线程只负责 accept 与协议解析/广播，
// 每个客户端会话由线程池中的一个线程阻塞式收发；信号量限制并发会话数。
class ChatServer : public QTcpServer
{
    Q_OBJECT
public:
    static const int kMaxSessions = 8;

    explicit ChatServer(QObject *parent = nullptr);
    ~ChatServer() override;

    bool start(quint16 port, QString *errorText = nullptr);
    void stop();
    bool isRunning() const { return m_running; }

signals:
    void logMessage(const QString &text);
    void sessionsChanged(const QVector<QStringList> &rows);
    void usersChanged(const QStringList &users);
    void stateChanged(bool running);

protected:
    void incomingConnection(qintptr socketDescriptor) override;

private slots:
    void onSessionOpened(int id, const QString &peer, const QString &threadName);
    void onLine(int id, const QByteArray &line);
    void onClosed(int id, const QString &reason);

private:
    struct Session {
        ClientTask *task = nullptr;
        QString name;      // 登录成功后的昵称，空表示尚未登录
        QString peer;      // 对端地址
        QString thread;    // 处理该会话的池线程标识
        bool loggingOut = false;   // 是否已收到客户端的 logout 请求
    };

    void handleLogin(int id, const QJsonObject &obj);
    void handleChat(int id, const QJsonObject &obj);
    void handlePrivate(int id, const QJsonObject &obj);

    void sendTo(int id, const QJsonObject &obj);
    void broadcast(const QJsonObject &obj, int exceptId = -1);
    void broadcastUsers();
    QStringList userNames() const;
    QVector<QStringList> rows() const;
    void log(const QString &text);

    QThreadPool m_pool;
    QSemaphore m_slots;
    QHash<int, Session> m_sessions;
    int m_nextId = 1;
    bool m_running = false;
    int m_chatCount = 0;
};

#endif // CHATSERVER_H

//2.添加异常处理
//3.完善客户端与服务器的连接
//4.修改报错代码
//5.检查