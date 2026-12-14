#ifndef CHATWORKER_H
#define CHATWORKER_H

#include <QObject>
#include <QByteArray>
#include <QAbstractSocket>

class QTcpSocket;
class QTimer;

// 网络工作对象：整体 moveToThread 到子线程运行。
// 套接字在本对象所属线程内创建和使用，主线程只通过信号槽与它交互，
// 因此 UI 线程永远不会被网络 IO 阻塞。
class ChatWorker : public QObject
{
    Q_OBJECT
public:
    explicit ChatWorker(QObject *parent = nullptr);
    ~ChatWorker() override;

public slots:
    void doConnect(const QString &host, quint16 port);
    void doSend(const QByteArray &frame);
    void doDisconnect();

signals:
    void connected();
    void disconnected();
    void failed(const QString &text);
    void lineReceived(const QByteArray &line);
    void stateText(const QString &text);

private slots:
    void onReadyRead();
    void onError(QAbstractSocket::SocketError error);
    void onConnectTimeout();

private:
    QTcpSocket *m_socket = nullptr;
    QTimer *m_timeout = nullptr;
    QByteArray m_buffer;
};

#endif // CHATWORKER_H
