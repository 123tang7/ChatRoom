#include "clienttask.h"

#include <QTcpSocket>
#include <QThread>
#include <QMutexLocker>

ClientTask::ClientTask(int id, qintptr descriptor, QObject *parent)
    : QObject(parent), m_id(id), m_descriptor(descriptor)
{
}

void ClientTask::postMessage(const QByteArray &frame)
{
    QMutexLocker locker(&m_mutex);
    m_outgoing.append(frame);
}

void ClientTask::requestStop()
{
    QMutexLocker locker(&m_mutex);
    m_stopRequested = true;
}

void ClientTask::flushOutgoing(QTcpSocket *socket)
{
    QList<QByteArray> batch;
    {
        QMutexLocker locker(&m_mutex);
        if (m_outgoing.isEmpty())
            return;
        batch.swap(m_outgoing);        // 只在锁内搬走队列，真正写套接字在锁外完成
    }
    for (const QByteArray &frame : batch)
        socket->write(frame);
    socket->flush();
}

void ClientTask::takeBuffer(QTcpSocket *socket, bool *tooLong)
{
    m_buffer += socket->readAll();

    int start = 0;
    for (;;) {
        const int idx = m_buffer.indexOf('\n', start);
        if (idx < 0)
            break;
        const QByteArray line = m_buffer.mid(start, idx - start).trimmed();
        start = idx + 1;
        if (!line.isEmpty())
            emit lineReceived(m_id, line);   // 一行一条 JSON，交给主线程解析
    }
    if (start > 0)
        m_buffer.remove(0, start);
    if (m_buffer.size() > 8192)
        *tooLong = true;                     // 单行超过 8KB，判定为异常数据
}

void ClientTask::run()
{
    QTcpSocket socket;                       // 套接字在池线程内创建，亲和性正确
    if (!socket.setSocketDescriptor(m_descriptor)) {
        emit sessionClosed(m_id, QStringLiteral("无法接管套接字"));
        return;
    }

    const QString threadName =
        QStringLiteral("池线程 0x%1").arg(quintptr(QThread::currentThreadId()), 0, 16);
    emit sessionOpened(m_id,
                       QStringLiteral("%1:%2").arg(socket.peerAddress().toString())
                           .arg(socket.peerPort()),
                       threadName);

    QString reason = QStringLiteral("客户端主动退出");
    bool tooLong = false;

    for (;;) {
        {
            QMutexLocker locker(&m_mutex);
            if (m_stopRequested) {
                reason = QStringLiteral("服务器主动断开");
                break;
            }
        }

        flushOutgoing(&socket);

        if (socket.state() != QAbstractSocket::ConnectedState) {
            reason = socket.error() == QAbstractSocket::RemoteHostClosedError
                         ? QStringLiteral("客户端异常断开")
                         : QStringLiteral("连接中断：%1").arg(socket.errorString());
            break;
        }

        if (socket.bytesAvailable() == 0) {
            if (!socket.waitForReadyRead(20)) {     // 20ms 超时轮询，兼顾发送延迟与 CPU 占用
                if (socket.state() != QAbstractSocket::ConnectedState) {
                    reason = socket.error() == QAbstractSocket::RemoteHostClosedError
                                 ? QStringLiteral("客户端异常断开")
                                 : QStringLiteral("连接中断：%1").arg(socket.errorString());
                    break;
                }
                continue;
            }
        }

        takeBuffer(&socket, &tooLong);
        if (tooLong) {
            reason = QStringLiteral("单行数据超长，服务器强制断开");
            break;
        }
    }

    flushOutgoing(&socket);
    socket.disconnectFromHost();
    if (socket.state() != QAbstractSocket::UnconnectedState)
        socket.waitForDisconnected(500);

    emit sessionClosed(m_id, reason);
}
