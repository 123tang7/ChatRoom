# ChatRoom — 基于多线程的多用户聊天室（Qt 6 / C++17）

Qt 应用程序开发 实验四。subdirs 工程，包含两个子项目：

| 子项目 | 说明 |
|---|---|
| `server` | QTcpServer + QThreadPool + QSemaphore，负责接受连接、解析 JSON、广播与私聊中转 |
| `client` | 界面进程，网络 IO 由 moveToThread 的 ChatWorker 在子线程完成 |

## 线程模型

**服务器**

- 主线程：`ChatServer`（继承 `QTcpServer`）只做 accept、JSON 解析、会话表维护与消息投递。
- 会话线程：每个连接一个 `ClientTask`（`QRunnable`），由 `QThreadPool` 调度；
  `run()` 在线程池线程内 `setSocketDescriptor()` 建立套接字并阻塞收发，套接字从不在线程之间共享。
- 跨线程通信：`ClientTask` 的三个信号 → 主线程的槽（自动队列连接）；
  主线程投递数据时只调用 `postMessage()` 把字节放进互斥量保护的待发送队列，由会话线程真正写入套接字。
- 同步：`QSemaphore(8)` 限制并发会话数，取不到名额的连接回一条「服务器繁忙」后关闭。

**客户端**

- 主线程：界面与用户交互。
- 网络线程：`ChatWorker` 被 `moveToThread` 到子线程，套接字在该线程创建、读取、写入；
  界面通过 `requestConnect / requestSend / requestDisconnect` 信号触发，结果通过
  `connected / disconnected / failed / lineReceived` 信号排队回到界面线程。
- 因此任何一次收发都不会阻塞界面，窗口每秒刷新的时钟始终在走。

## 通信协议

UTF-8 编码，一行一个 JSON 对象，以 `\n` 结束（服务端与客户端都按换行拆包，处理半包与粘包）。

客户端 → 服务器：

```json
{"type":"login","name":"唐婉淇"}
{"type":"chat","text":"大家好"}
{"type":"private","to":"李慧敏","text":"只发给你"}
{"type":"logout"}
```

服务器 → 客户端：

```json
{"type":"login_ok","name":"唐婉淇","users":["李慧敏","唐婉淇"],"online":2}
{"type":"login_fail","reason":"昵称「唐婉淇」已在线，请更换"}
{"type":"users","users":["李慧敏","唐婉淇"],"online":2}
{"type":"chat","from":"唐婉淇","text":"大家好","time":"22:31:07"}
{"type":"private","from":"李慧敏","to":"唐婉淇","text":"只发给你","time":"22:31:20"}
{"type":"system","text":"王建国 加入了聊天室","time":"22:31:30"}
{"type":"error","text":"用户「张三」不在线"}
```

约定：`chat` 帧会广播给包括发送者在内的所有会话，客户端收到后才显示，因此本地不回显，
不会出现同一条消息显示两遍的问题。

## 构建

Qt Creator 打开 `ChatRoom.pro`（MinGW 套件）直接构建；或命令行：

```bash
qmake ChatRoom.pro -spec win32-g++
mingw32-make -j4
```

运行顺序：先起 `server`，点「启动服务器」（默认端口 8899），再起任意多个 `client`。
