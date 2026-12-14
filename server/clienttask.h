#ifndef CLIENTTASK_H
#define CLIENTTASK_H

#include <QObject>
#include <QRunnable>
#include <QMutex>
#include <QList>
#include <QByteArray>

class QTcpSocket;

// 一个客户端会话任务：由线程池中的线程执行阻塞式收发。
// 该类不继承 QThread，而是 QRunnable + QObject，
// 这样 run() 在池线程里跑，信号可以安全地排队回到主线程。
class ClientTask : public QObject, public QRunnable
{
    Q_OBJECT
public:
    ClientTask(int id, qintptr descriptor, QObject *parent = nullptr);

    void run() override;                        // 在池线程中执行：接管套接字、循环收发
    void postMessage(const QByteArray &frame);  // 主线程调用：把待发送数据放入队列
    void requestStop();                         // 主线程调用：请求工作线程退出

    int id() const { return m_id; }

signals:
    void sessionOpened(int id, const QString &peer, const QString &threadName);
    void lineReceived(int id, const QByteArray &line);
    void sessionClosed(int id, const QString &reason);

private:
    void flushOutgoing(QTcpSocket *socket);
    void takeBuffer(QTcpSocket *socket, bool *tooLong);

    int m_id;
    qintptr m_descriptor;
    QMutex m_mutex;                 // 保护 m_outgoing 与 m_stopRequested
    QList<QByteArray> m_outgoing;   // 待发送队列（主线程写、池线程读）
    bool m_stopRequested = false;
    QByteArray m_buffer;            // 半包缓存，只在池线程内使用
};

#endif // CLIENTTASK_H
