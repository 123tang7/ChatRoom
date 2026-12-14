#include "chatserver.h"
#include "clienttask.h"

#include <QTcpSocket>
#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonParseError>
#include <QTime>
#include <QDateTime>
#include <algorithm>

namespace {
QString nowText()
{
    return QTime::currentTime().toString(QStringLiteral("HH:mm:ss"));
}

QJsonObject makeError(const QString &text)
{
    return QJsonObject{{QStringLiteral("type"), QStringLiteral("error")},
                       {QStringLiteral("text"), text}};
}
} // namespace

ChatServer::ChatServer(QObject *parent)
    : QTcpServer(parent), m_slots(kMaxSessions)
{
    m_pool.setMaxThreadCount(kMaxSessions);   // 线程池上限与信号量一致，保证不会排队
}

ChatServer::~ChatServer()
{
    stop();
}

bool ChatServer::start(quint16 port, QString *errorText)
{
    if (m_running)
        return true;

    if (!listen(QHostAddress::Any, port)) {
        if (errorText)
            *errorText = errorString();
        log(QStringLiteral("服务器启动失败：%1").arg(errorString()));
        return false;
    }

    m_running = true;
    emit stateChanged(true);
    log(QStringLiteral("服务器启动成功，正在监听 0.0.0.0:%1  线程池上限 %2  信号量 %3")
            .arg(port).arg(m_pool.maxThreadCount()).arg(kMaxSessions));
    return true;
}

void ChatServer::stop()
{
    if (!m_running)
        return;

    m_running = false;
    close();                                  // 停止监听，不再接受新连接

    const QList<int> ids = m_sessions.keys();
    for (int id : ids) {
        if (m_sessions.value(id).task)
            m_sessions.value(id).task->requestStop();   // 通知各池线程退出循环
    }
    m_pool.waitForDone(3000);                 // 等所有会话线程收尾

    for (int id : ids) {
        if (m_sessions.contains(id)) {
            ClientTask *task = m_sessions.take(id).task;
            if (task)
                task->deleteLater();
        }
    }
    while (m_slots.tryAcquire()) { }           // 复位信号量
    m_slots.release(kMaxSessions);

    emit sessionsChanged(rows());
    emit usersChanged(QStringList());
    emit stateChanged(false);
    log(QStringLiteral("服务器已停止，所有会话已断开"));
}

void ChatServer::incomingConnection(qintptr socketDescriptor)
{
    if (!m_running) {
        QTcpSocket sock;
        if (sock.setSocketDescriptor(socketDescriptor))
            sock.close();
        return;
    }

    // 信号量：限制同时在线会话数，超过上限直接回一条错误再关闭
    if (!m_slots.tryAcquire(1)) {
        QTcpSocket sock;
        if (sock.setSocketDescriptor(socketDescriptor)) {
            const QByteArray frame =
                QJsonDocument(makeError(QStringLiteral("服务器繁忙：并发会话已达上限")))
                    .toJson(QJsonDocument::Compact) + '\n';
            sock.write(frame);
            sock.flush();
            sock.waitForBytesWritten(200);
            sock.disconnectFromHost();
        }
        log(QStringLiteral("拒绝新连接：并发会话已达上限 %1").arg(kMaxSessions));
        return;
    }

    const int id = m_nextId++;
    auto *task = new ClientTask(id, socketDescriptor, this);
    task->setAutoDelete(false);               // 由主线程 deleteLater 回收，避免在线程池线程里析构 QObject

    connect(task, &ClientTask::sessionOpened, this, &ChatServer::onSessionOpened);
    connect(task, &ClientTask::lineReceived, this, &ChatServer::onLine);
    connect(task, &ClientTask::sessionClosed, this, &ChatServer::onClosed);

    m_sessions.insert(id, Session{task, QString(), QString(), QString()});
    m_pool.start(task);

    log(QStringLiteral("接受新连接：会话 #%1 已提交线程池（活跃线程 %2/%3）")
            .arg(id).arg(m_pool.activeThreadCount()).arg(m_pool.maxThreadCount()));
    emit sessionsChanged(rows());
}

void ChatServer::onSessionOpened(int id, const QString &peer, const QString &threadName)
{
    if (!m_sessions.contains(id))
        return;
    m_sessions[id].peer = peer;
    m_sessions[id].thread = threadName;
    log(QStringLiteral("会话 #%1 已就绪：对端 %2，处理线程 %3").arg(id).arg(peer, threadName));
    emit sessionsChanged(rows());
}

void ChatServer::onLine(int id, const QByteArray &line)
{
    if (!m_sessions.contains(id))
        return;

    QJsonParseError err {};
    const QJsonDocument doc = QJsonDocument::fromJson(line, &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        log(QStringLiteral("会话 #%1 数据解析失败：%2（原始内容 %3 字节）")
                .arg(id).arg(err.errorString()).arg(line.size()));
        sendTo(id, makeError(QStringLiteral("JSON 格式错误")));
        return;
    }

    const QJsonObject obj = doc.object();
    const QString type = obj.value(QStringLiteral("type")).toString();

    if (type == QLatin1String("login")) {
        handleLogin(id, obj);
    } else if (type == QLatin1String("chat")) {
        handleChat(id, obj);
    } else if (type == QLatin1String("private")) {
        handlePrivate(id, obj);
    } else if (type == QLatin1String("logout")) {
        log(QStringLiteral("会话 #%1 请求退出").arg(id));
        m_sessions[id].loggingOut = true;
        if (m_sessions.value(id).task)
            m_sessions.value(id).task->requestStop();
    } else {
        sendTo(id, makeError(QStringLiteral("未知的消息类型：%1").arg(type)));
    }
}

void ChatServer::handleLogin(int id, const QJsonObject &obj)
{
    Session &s = m_sessions[id];
    const QString name = obj.value(QStringLiteral("name")).toString().trimmed();

    if (name.isEmpty() || name.size() > 16) {
        sendTo(id, QJsonObject{{QStringLiteral("type"), QStringLiteral("login_fail")},
                               {QStringLiteral("reason"), QStringLiteral("昵称不能为空且不超过 16 个字符")}});
        log(QStringLiteral("会话 #%1 登录被拒绝：昵称不合法").arg(id));
        return;
    }

    const QStringList users = userNames();
    if (users.contains(name)) {              // 用户列表一致性：昵称必须唯一
        sendTo(id, QJsonObject{{QStringLiteral("type"), QStringLiteral("login_fail")},
                               {QStringLiteral("reason"), QStringLiteral("昵称「%1」已在线，请更换").arg(name)}});
        log(QStringLiteral("会话 #%1 登录被拒绝：昵称「%2」重复").arg(id).arg(name));
        return;
    }

    s.name = name;

    QJsonArray arr;
    for (const QString &u : userNames())
        arr.append(u);

    sendTo(id, QJsonObject{{QStringLiteral("type"), QStringLiteral("login_ok")},
                           {QStringLiteral("name"), name},
                           {QStringLiteral("users"), arr},
                           {QStringLiteral("online"), m_sessions.size()}});

    broadcast(QJsonObject{{QStringLiteral("type"), QStringLiteral("system")},
                          {QStringLiteral("text"), QStringLiteral("%1 加入了聊天室").arg(name)},
                          {QStringLiteral("time"), nowText()}},
              id);
    broadcastUsers();

    log(QStringLiteral("「%1」登录成功，在线 %2 人：%3")
            .arg(name).arg(m_sessions.size()).arg(userNames().join(QStringLiteral("、"))));
    emit sessionsChanged(rows());
}

void ChatServer::handleChat(int id, const QJsonObject &obj)
{
    Session &s = m_sessions[id];
    if (s.name.isEmpty()) {
        sendTo(id, makeError(QStringLiteral("请先登录")));
        return;
    }

    QString text = obj.value(QStringLiteral("text")).toString().trimmed();
    if (text.isEmpty())
        return;
    if (text.size() > 2000)
        text = text.left(2000);

    ++m_chatCount;
    // 广播给全部在线会话（包含发送者）：客户端不做本地回显，因此不会重复
    broadcast(QJsonObject{{QStringLiteral("type"), QStringLiteral("chat")},
                          {QStringLiteral("from"), s.name},
                          {QStringLiteral("text"), text},
                          {QStringLiteral("time"), nowText()}});

    log(QStringLiteral("[广播] %1：%2  → 已投递 %3 个会话（累计 %4 条）")
            .arg(s.name, text.left(40)).arg(m_sessions.size()).arg(m_chatCount));
}

void ChatServer::handlePrivate(int id, const QJsonObject &obj)
{
    Session &s = m_sessions[id];
    if (s.name.isEmpty()) {
        sendTo(id, makeError(QStringLiteral("请先登录")));
        return;
    }

    const QString to = obj.value(QStringLiteral("to")).toString().trimmed();
    QString text = obj.value(QStringLiteral("text")).toString().trimmed();
    if (text.size() > 2000)
        text = text.left(2000);
    if (to.isEmpty() || text.isEmpty())
        return;

    int targetId = -1;
    for (auto it = m_sessions.cbegin(); it != m_sessions.cend(); ++it) {
        if (it.value().name == to) {
            targetId = it.key();
            break;
        }
    }
    if (targetId < 0) {
        sendTo(id, makeError(QStringLiteral("用户「%1」不在线").arg(to)));
        log(QStringLiteral("[私聊失败] %1 → %2：用户不在线").arg(s.name, to));
        return;
    }

    const QJsonObject msg{{QStringLiteral("type"), QStringLiteral("private")},
                          {QStringLiteral("from"), s.name},
                          {QStringLiteral("to"), to},
                          {QStringLiteral("text"), text},
                          {QStringLiteral("time"), nowText()}};
    sendTo(targetId, msg);
    if (targetId != id)
        sendTo(id, msg);                     // 回送给发送者，保证两端都能看到

    log(QStringLiteral("[私聊] %1 → %2：%3（经服务器中转）").arg(s.name, to, text.left(40)));
}

void ChatServer::onClosed(int id, const QString &reason)
{
    if (!m_sessions.contains(id))
        return;

    const Session s = m_sessions.take(id);
    m_slots.release(1);                      // 立刻归还一个并发名额

    if (!s.name.isEmpty()) {
        const QString why = s.loggingOut ? QStringLiteral("客户端主动退出") : reason;
        log(QStringLiteral("「%1」离开聊天室（%2），在线 %3 人")
                .arg(s.name, why).arg(m_sessions.size()));
        if (m_running) {
            broadcast(QJsonObject{{QStringLiteral("type"), QStringLiteral("system")},
                                  {QStringLiteral("text"), QStringLiteral("%1 离开了聊天室（%2）").arg(s.name, why)},
                                  {QStringLiteral("time"), nowText()}});
            broadcastUsers();
        }
    } else {
        log(QStringLiteral("会话 #%1 在登录前断开：%2").arg(id).arg(reason));
    }

    if (s.task)
        s.task->deleteLater();
    emit sessionsChanged(rows());
}

void ChatServer::sendTo(int id, const QJsonObject &obj)
{
    if (!m_sessions.contains(id) || !m_sessions.value(id).task)
        return;
    QByteArray frame = QJsonDocument(obj).toJson(QJsonDocument::Compact);
    frame.append('\n');
    m_sessions.value(id).task->postMessage(frame);
}

void ChatServer::broadcast(const QJsonObject &obj, int exceptId)
{
    if (obj.isEmpty())
        return;
    QByteArray frame = QJsonDocument(obj).toJson(QJsonDocument::Compact);
    frame.append('\n');
    for (auto it = m_sessions.cbegin(); it != m_sessions.cend(); ++it) {
        if (it.key() == exceptId || !it.value().task)
            continue;
        it.value().task->postMessage(frame);
    }
}

void ChatServer::broadcastUsers()
{
    QJsonArray arr;
    for (const QString &u : userNames())
        arr.append(u);
    broadcast(QJsonObject{{QStringLiteral("type"), QStringLiteral("users")},
                          {QStringLiteral("users"), arr},
                          {QStringLiteral("online"), m_sessions.size()}});
    emit usersChanged(userNames());
}

QStringList ChatServer::userNames() const
{
    QStringList names;
    for (auto it = m_sessions.cbegin(); it != m_sessions.cend(); ++it) {
        if (!it.value().name.isEmpty())
            names << it.value().name;
    }
    names.sort();
    return names;
}

QVector<QStringList> ChatServer::rows() const
{
    QVector<QStringList> out;
    QList<int> ids = m_sessions.keys();
    std::sort(ids.begin(), ids.end());
    for (int id : ids) {
        const Session &s = m_sessions.value(id);
        out.append(QStringList{QString::number(id),
                               s.name.isEmpty() ? QStringLiteral("（未登录）") : s.name,
                               s.peer.isEmpty() ? QStringLiteral("-") : s.peer,
                               s.thread.isEmpty() ? QStringLiteral("-") : s.thread});
    }
    return out;
}

void ChatServer::log(const QString &text)
{
    emit logMessage(QStringLiteral("[%1] %2").arg(nowText(), text));
}
