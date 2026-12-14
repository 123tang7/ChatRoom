#include "chatworker.h"

#include <QTcpSocket>
#include <QTimer>
#include <QThread>

ChatWorker::ChatWorker(QObject *parent)
    : QObject(parent)
{
}

ChatWorker::~ChatWorker()
{
    if (m_socket)
        m_socket->deleteLater();
}

void ChatWorker::doConnect(const QString &host, quint16 port)
{
    if (!m_socket) {
        m_socket = new QTcpSocket(this);          // 在子线程中创建，套接字亲和性正确
        connect(m_socket, &QTcpSocket::connected, this, [this]() {
            if (m_timeout)
                m_timeout->stop();
            emit connected();
        });
        connect(m_socket, &QTcpSocket::disconnected, this, [this]() {
            emit stateText(QStringLiteral("连接已断开"));
            emit disconnected();
        });
        connect(m_socket, &QTcpSocket::readyRead, this, &ChatWorker::onReadyRead);
        connect(m_socket, &QTcpSocket::errorOccurred, this, &ChatWorker::onError);
    }

    if (m_socket->state() != QAbstractSocket::UnconnectedState) {
        m_socket->abort();
        m_buffer.clear();
    }

    if (!m_timeout) {
        m_timeout = new QTimer(this);
        m_timeout->setSingleShot(true);
        connect(m_timeout, &QTimer::timeout, this, &ChatWorker::onConnectTimeout);
    }
    m_timeout->start(3000);                        // 3 秒连接超时，避免界面长时间无反馈

    emit stateText(QStringLiteral("正在连接 %1:%2 …").arg(host).arg(port));
    m_socket->connectToHost(host, port);
}

void ChatWorker::doSend(const QByteArray &frame)
{
    if (!m_socket || m_socket->state() != QAbstractSocket::ConnectedState)
        return;
    m_socket->write(frame);
    m_socket->flush();
}

void ChatWorker::doDisconnect()
{
    if (m_timeout)
        m_timeout->stop();
    if (!m_socket)
        return;
    if (m_socket->state() == QAbstractSocket::ConnectedState) {
        m_socket->disconnectFromHost();
        if (m_socket->state() != QAbstractSocket::UnconnectedState)
            m_socket->waitForDisconnected(300);
    } else {
        m_socket->abort();
    }
    m_buffer.clear();
}

void ChatWorker::onReadyRead()
{
    m_buffer += m_socket->readAll();
    int start = 0;
    for (;;) {
        const int idx = m_buffer.indexOf('\n', start);
        if (idx < 0)
            break;
        const QByteArray line = m_buffer.mid(start, idx - start).trimmed();
        start = idx + 1;
        if (!line.isEmpty())
            emit lineReceived(line);      // 排队回主线程解析
    }
    if (start > 0)
        m_buffer.remove(0, start);
}

void ChatWorker::onConnectTimeout()
{
    if (m_socket && m_socket->state() == QAbstractSocket::ConnectingState) {
        m_socket->abort();
        emit failed(QStringLiteral("连接超时：3 秒内未收到服务器响应"));
    }
}

void ChatWorker::onError(QAbstractSocket::SocketError error)
{
    if (error == QAbstractSocket::RemoteHostClosedError)
        return;                            // 由 disconnected 负责提示

    QString text;
    switch (error) {
    case QAbstractSocket::ConnectionRefusedError:
        text = QStringLiteral("连接被拒绝：目标服务器没有在监听该端口");
        break;
    case QAbstractSocket::HostNotFoundError:
        text = QStringLiteral("找不到主机：请检查服务器地址");
        break;
    case QAbstractSocket::SocketTimeoutError:
        text = QStringLiteral("网络超时");
        break;
    default:
        text = QStringLiteral("套接字错误：%1").arg(m_socket->errorString());
        break;
    }
    if (m_timeout)
        m_timeout->stop();
    emit failed(text);
}
