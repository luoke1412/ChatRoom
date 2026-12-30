# bench — 压测客户端

独立工程，跟 `server/`、`client/` 互不依赖。协议序列化直接复用 `client/proto/myproto.cpp`。

- 多线程：`--threads T` 个 IO 线程，每个线程一个 `epoll`，各管一部分连接
- 海量连接：1 万连接 = 1 万个 `BenchConn` 结构体 + 4 个线程，**不是** 1 万线程
- 三种模式：

| 模式 | 场景 | 干什么 |
| :--- | :--- | :--- |
| `smoke` | S0 冒烟 | 1 条连接走全套：注册 → 登录 → 私聊自己 → 心跳 → 退出，每帧打印 |
| `connect` | S1 连接容量 | 只建连不登录，看能撑多少条连接、RSS、耗时 |
| `chat` | S4 聊天转发 | 全部注册→登录，偶数号发给奇数号，量 QPS 和端到端延迟 |

## 编译

```bash
cd ~/cppcode/network/reactor/bench
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

## 运行

```bash
ulimit -n 65535          # 先抬 fd 上限（默认软限制 10240）

# S0 冒烟：先跑这个，确认压测客户端自己是对的
./build/bench 172.17.165.43 9005 --mode smoke

# S1 连接容量：1 万连接，4 个 IO 线程，每秒建 1000 条，连上后保持 10 秒
./build/bench 172.17.165.43 9005 --mode connect --conns 10000 --threads 4 --ramp 1000 --duration 10

# S4 聊天转发：200 条连接 = 100 对，总速率 5000 条/秒，跑 10 秒
./build/bench 172.17.165.43 9005 --mode chat --conns 200 --threads 4 --rate 5000 --duration 10
```

`--rate 0` 是不限速（能发多快发多快），`--ramp 0` 是一次性全建。其它参数见 `--help`。

## 设计说明

```
main 线程      解析参数 → 建 BenchConn[] → 起 Worker 线程 → 等就绪 → 放闸 → 计时 → stop → join → 打报告
Worker 线程    自己一个 epoll；tryConnect 受 --ramp 限速；epoll_wait 收事件 → onEvent → onWritable / onReadable
               放闸后 READY→ACTIVE，发送方每个循环调 pumpChat 按 --rate 节拍造消息
```

- **一条连接一个 `BenchConn`**（`conn.h`）：fd、状态、发送缓冲 `outbuf` + 偏移、接收缓冲 `inbuf`（收满 516 字节才算一帧）。
- **`epoll_event.data.ptr = &c`**：直接指回连接结构体（server 那边用的是 `data.fd`）。
- **延迟怎么量**：chat 正文开头嵌 `B4|<seq>|<steady_clock纳秒>`；接收方收到后用 `now - ns` 得到端到端延迟，记进本线程的直方图。同机所有进程共享一个 `CLOCK_MONOTONIC`，可以直接相减。
- **帧过滤**：登录会触发「xxx：进入聊天室」广播（type 也是 CHAT），压测只认 `B4|` 开头的正文，其它都算 `其它帧`。
- **账号**：`chat` 模式自动用协议注册 `<prefix>_<id>` / 密码 `p`；第一次跑会插进 MySQL `users` 表，重跑时注册回「已存在」→ 状态机直接去登录，所以重跑不用清库。`smoke` 用 `<prefix>_smoke_<pid>`，每次都是新账号。

## 压测前 / 两次压测之间：清 Redis 离线消息

S4 结束时总有还在路上的消息（尤其压到饱和时，结束瞬间队列里积压几千条）。
连接一断，服务端就把它们当离线消息写进 `offline:msg:bench_*`，
下一次登录会被原样推回来——这些是旧消息，时间戳是旧的，延迟全落进 >=100ms 那一格，会污染下一轮的 P95/P99。
所以每轮 S4 之前清一下压测账号的离线消息：

```bash
redis-cli -a <你的redis密码> --no-auth-warning --scan --pattern 'offline:msg:bench_*' \
  | xargs -r redis-cli -a <你的redis密码> --no-auth-warning del
```

（判断是否被污染：看 `接收` 是否大于 `发送`，大于就是混进了上一轮的离线消息。）

## 压测客户端核心逻辑（`worker.cpp`）

脚手架：参数、统计、直方图、线程/epoll 循环、限速建连计时、放闸、报告。核心 6 个函数在 `worker.cpp` 后半段：

1. `tryConnect` — 非阻塞 connect + 注册 EPOLLOUT
2. `onWritable` — EPOLLOUT：`SO_ERROR` 看 connect 结果 / 继续发 outbuf
3. `flushSend` — 把 `outbuf[outOff..]` 尽量 `send` 完，EAGAIN 等 EPOLLOUT
4. `onReadable` — 非阻塞 `recv` 拼满 516 字节，解析成 `ServerMsg` 调 `onFrame`
5. `onFrame` — 状态机：REGISTER→LOGIN→READY→ACTIVE / smoke 几个状态 / 延迟记录
6. `pumpChat` — 发送方按 `--rate` 节拍造一条 `B4|` 消息并 flush

读代码建议顺序：`tryConnect` → `onConnected` → `onWritable` → `flushSend` → `onReadable` → `onFrame` → `pumpChat`。
先跑 `--mode smoke` 验证整套流程（必须启动 server），再压大的。

## 压测报告要写清的

机器规格 + 场景缺一不可，例如：

> WSL2 12 vCPU / 6.7 GiB（Ryzen 5 7430U，与 Windows 共享）、单机回环、server Release、MySQL/Redis 同机；
> 1000 在线连接、私聊 128B 正文、目标 5000 条/s：实测 QPS __、P95 __ ms、压测端 CPU __%、server CPU __%。
