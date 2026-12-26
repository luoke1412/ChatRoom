# ChatRoom

一个用 C++17 从零手写的网络聊天室。
网络层基于 Linux `epoll` 单 Reactor + 线程池，自己实现固定长度二进制协议、MySQL / Redis 连接池与 DAO、在线态与离线消息。

---

## 项目描述

分成两个独立工程，各自一份 `CMakeLists.txt`、各自构建，互不依赖：

- **server/**：服务端。`epoll` 事件循环 + 线程池处理业务；MySQL 存账号，Redis 存在线态和离线消息。
- **client/**：客户端。命令行交互，按分层拆成网络层 / 业务层 / 交互层；协议层是独立的一份副本，不引用服务端代码。

已实现的功能：

- 注册 / 登录（账号密码存 MySQL `users` 表）
- 广播（接收人填 `ALL`）与私聊
- 离线消息：私聊对象不在线时写入 Redis List，上线后推送（最多 100 条，保留 7 天）
- 心跳保活：客户端每 30s 发一次心跳，服务端回 `PONG`；在线态 TTL 90s，过半（45s）才续期
- 超时踢人：90s 没收到任何报文的连接由服务端清理
- 顶号：同一账号在新连接登录，旧连接收到 `ERROR` 后被断开
- 退出 / 掉线：清理内存表和在线态，并广播「xxx：退出聊天室」
- 定长二进制协议：发送端一次发固定字节数，接收端按固定长度拆包，绕开粘包 / 半包

---

## 技术栈

| 方面   | 用的东西                                                     |
| :----- | :----------------------------------------------------------- |
| 语言   | C++17                                                        |
| 网络   | Linux `epoll`、非阻塞 socket、TCP                            |
| 并发   | 线程池（服务端）、`std::thread` + 互斥量（客户端）           |
| 协议   | 自定义定长二进制协议（`htonl` / `ntohl` 网络字节序）         |
| 存储   | MySQL（`libmysqlclient`）、Redis（`hiredis`）                |
| 数据层 | 自研通用连接池（懒创建 + 定期探活 + 空闲回收 + 借用超时）、MySQL DAO / Redis DAO |
| 构建   | CMake ≥ 3.16                                                 |
| 调试   | AddressSanitizer / UndefinedBehaviorSanitizer / ThreadSanitizer（本地单测） |

---

## 环境

- Linux（开发环境是 Windows 下的 WSL2，g++）
- CMake ≥ 3.16
- g++（支持 C++17）
- MySQL 服务 + 开发库（`mysqlclient`，头文件一般来自 `libmysqlclient-dev`）
- Redis 服务 + `hiredis`（默认装在 `/usr/local/lib`）

---

## 目录结构

```
.
├── .gitignore
├── client/                     # 客户端（独立工程）
│   ├── CMakeLists.txt
│   ├── main.cpp
│   ├── client/                 # 网络层：建连、收发字节、按 516 字节拆包
│   ├── session/                # 业务层：认证 / 聊天 / 心跳 / 消息队列
│   ├── ui/                     # 交互层：读键盘、打印
│   └── proto/                  # 协议序列化 / 反序列化
└── server/                     # 服务端（独立工程）
    ├── CMakeLists.txt
    ├── code/
    │   ├── main.cpp
    │   ├── net/                # 网络层：epoll 事件循环、连接管理
    │   ├── service/            # 业务层：注册/登录/聊天/心跳/离线消息/顶号
    │   ├── threadpool/         # 线程池
    │   ├── proto/              # 服务端协议
    │   ├── db/                 # 连接池 + DAO + 配置读取
    │   └── config/             # 配置模板（*-example）
    └── doc/                    # 阶段一业务流程梳理、阶段总结
```

---

## 如何使用

### 1. 准备 MySQL

建库并建表（`users`）：

```sql
CREATE TABLE users (
    id          INT PRIMARY KEY AUTO_INCREMENT,
    name        VARCHAR(128) NOT NULL UNIQUE,
    passwd      VARCHAR(128) NOT NULL,
    created_at  DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP
);
```

### 2. 准备 Redis

启动 Redis 即可，服务端会用两个 key 前缀：

- `online:user:{name}`：在线态（String，TTL 90s）
- `offline:msg:{name}`：离线消息（List）

### 3. 填写配置

`server/code/config/` 下有两个模板文件，复制一份去掉 ` -example` 后缀，填入你自己的连接信息：

- `mysql_pool_json -example` → `mysql_pool_json`
- `redis_pool_json -example` → `redis_pool_json`

> 真实配置文件已在 `.gitignore` 中忽略，不会入库。

### 4. 修改服务端监听地址（如需）

服务端监听地址写死在 `server/code/net/server.h`：

```cpp
#define SER_IP   "172.17.165.43"   // 本机测试可改成 "127.0.0.1"
#define SER_PORT 9005
```

### 5. 编译

服务端：

```bash
cd server
cmake -S . -B build
cmake --build build
```

客户端：

```bash
cd client
cmake -S . -B build
cmake --build build
```

### 6. 运行

先起服务端（**在 `server/` 目录下运行**，配置路径是相对该目录的）：

```bash
cd server
./build/server
```

再起客户端，可传服务器地址和端口，不传默认 `172.17.165.43:9005`：

```bash
cd client
./build/client <服务器IP> <端口>
```

### 7. 客户端操作

登录后按提示依次填字段：

```
输入消息类型(chat/quit): chat     # 大小写均可；填 quit 直接退出
接收人(ALL=广播): ALL              # ALL 都是广播，填用户名是私聊
内容(回车发送): 你好               # 一行，最多 128 字节（超出会截断）
```

收到消息的显示格式：

```
recv> 发送时间:[...] 发送人:李白 正文:...
```

---

## 协议简述（定长）

客户端 → 服务端：

| 报文                              | 布局                                  | 长度 |
| :-------------------------------- | :------------------------------------ | :--- |
| `AuthMsg`（REGISTER=1 / LOGIN=2） | `type[4] + myname[128] + passwd[128]` | 260  |
| `ChatMsg`（CHAT=3）               | `type[4] + toname[128] + text[128]`   | 260  |
| `CtrlMsg`（QUIT=4 / HEARTBEAT=6） | `type[4]`                             | 4    |

服务端 → 客户端：

| 报文                            | 布局                                                         | 长度 |
| :------------------------------ | :----------------------------------------------------------- | :--- |
| `ServerMsg`（1~6 所有类型共用） | `type[4] + myname[128] + toname[128] + text[128] + timestamp[128]` | 516  |

- 所有 `int` 字段用网络字节序（发送前 `htonl`，收到后 `ntohl`）。
- 字符串字段按定长拷贝，不足部分补 `\0`（或按约定补零）。

