#include "worker.h"
#include <cerrno>
#include <cstring>
#include <cstdio>

// ============================================================================
//  脚手架部分：线程、epoll 循环、放闸、工具函数
// ============================================================================

Worker::Worker(int tid, const BenchOptions& opt, const sockaddr_in& srv,
               const std::vector<BenchConn*>& conns, Stats& stats, BenchShared& shared)
    : tid(tid), opt(opt), srv(srv), conns(conns), stats(stats), shared(shared),
      histo(&stats.histo[tid]), epfd(-1)
{
}

void Worker::queueSend(BenchConn& c, const std::string& bytes)
{
    c.outbuf.append(bytes);
}

void Worker::setEvents(BenchConn& c, uint32_t events)
{
    if (c.fd == -1) return;
    epoll_event ev{};
    ev.events = events;
    ev.data.ptr = &c;   // 注意：server 里用的是 data.fd，这里直接用 ptr 指回连接结构体
    if (epoll_ctl(epfd, EPOLL_CTL_MOD, c.fd, &ev) == -1)
        perror("epoll_ctl MOD");
}

void Worker::closeConn(BenchConn& c)
{
    if (c.fd != -1)
    {
        epoll_ctl(epfd, EPOLL_CTL_DEL, c.fd, nullptr);
        close(c.fd);
        c.fd = -1;
    }
    c.outbuf.clear();
    c.outOff = 0;
    c.inLen = 0;
}

void Worker::fail(BenchConn& c, int stage)
{
    if (c.state == ConnState::FAILED || c.state == ConnState::CLOSED) return;
    bool wasReady = (c.state == ConnState::READY || c.state == ConnState::ACTIVE);
    if (stage == FAIL_CONNECT)      stats.connFail.fetch_add(1);
    else if (stage == FAIL_LOGIN)   stats.loginFail.fetch_add(1);
    else                            stats.ioFail.fetch_add(1);
    c.state = ConnState::FAILED;
    closeConn(c);
    if (!wasReady) shared.failed.fetch_add(1);   // 放闸前就挂了才计入 failed
}

void Worker::onEvent(BenchConn& c, uint32_t events)
{
    if (c.fd == -1) return;
    if (events & EPOLLOUT) onWritable(c);
    if (c.fd == -1) return;   // onWritable 里可能已经 fail 关掉了
    if (events & (EPOLLIN | EPOLLERR | EPOLLHUP)) onReadable(c);
}

void Worker::run()
{
    epfd = epoll_create1(0);
    if (epfd == -1) { perror("epoll_create1"); return; }

    std::vector<epoll_event> evs(256);

    // 限速建连节拍：全局 --ramp 条/秒 分摊到 threads 个线程，
    // 所以本线程两条之间间隔 = threads / ramp 秒。ramp==0 时第一次循环里全部发起
    const double intervalUs = (opt.ramp > 0) ? (1e6 * opt.threads / opt.ramp) : 0.0;
    size_t nextToStart = 0;
    auto nextConnectAt = std::chrono::steady_clock::now();

    while (!shared.stop.load(std::memory_order_acquire))
    {
        auto now = std::chrono::steady_clock::now();

        // 1) 建连节拍到了就 connect（tryConnect）
        while (nextToStart < conns.size() && (opt.ramp == 0 || now >= nextConnectAt))
        {
            tryConnect(*conns[nextToStart]);
            nextToStart++;
            if (opt.ramp > 0)
                nextConnectAt = now + std::chrono::microseconds((long long)intervalUs);
        }

        // 2) 算 epoll_wait 的超时：
        //    平时 10ms 醒一次做计时检查；
        //    建连节拍 / chat 发送节拍比 10ms 还近的话，按那个时间醒，
        //    否则节拍会被 epoll_wait 的 10ms 粒度卡死
        //    （之前 S1 --ramp 1000 启动花了 26s 就是这里没算建连节拍：
        //      每次醒来只发起 1 条连接、再睡 10ms → 4 线程 × 100 条/s = 400 条/s）
        int timeoutMs = 10;
        if (nextToStart < conns.size() && opt.ramp > 0)
        {
            auto us = std::chrono::duration_cast<std::chrono::microseconds>(nextConnectAt - now).count();
            int ms = (us <= 0) ? 0 : (int)((us + 999) / 1000);
            if (ms < timeoutMs) timeoutMs = ms;
        }
        if (opt.mode == BenchMode::Chat && shared.start.load(std::memory_order_acquire))
        {
            for (BenchConn* cp : conns)
            {
                BenchConn& c = *cp;
                if (c.state != ConnState::ACTIVE || c.role != 1 || c.fd == -1) continue;
                auto us = std::chrono::duration_cast<std::chrono::microseconds>(c.nextSendAt - now).count();
                int ms = (us <= 0) ? 0 : (int)((us + 999) / 1000);
                if (ms < timeoutMs) timeoutMs = ms;
                if (timeoutMs == 0) break;
            }
        }

        // 3) 等事件
        int n = epoll_wait(epfd, evs.data(), (int)evs.size(), timeoutMs);
        if (n < 0)
        {
            if (errno == EINTR) continue;
            perror("epoll_wait");
            break;
        }
        for (int i = 0; i < n; i++)
        {
            BenchConn* c = (BenchConn*)evs[i].data.ptr;
            if (c != nullptr) onEvent(*c, evs[i].events);
        }

        // 4) 放闸之后：READY → ACTIVE；chat 发送方按节拍发消息
        if (shared.start.load(std::memory_order_acquire))
        {
            auto t = std::chrono::steady_clock::now();
            for (BenchConn* cp : conns)
            {
                BenchConn& c = *cp;
                if (c.state == ConnState::READY)
                {
                    c.state = ConnState::ACTIVE;
                    c.nextSendAt = t;
                }
                if (c.state == ConnState::ACTIVE && c.role == 1)
                    pumpChat(c, t);
            }
        }

        // 5) smoke 流程走完（就 1 条连接）就收场
        if (opt.mode == BenchMode::Smoke && !conns.empty() && conns[0]->done)
        {
            shared.stop.store(true, std::memory_order_release);
            break;
        }
    }

    // 收尾：把自己的连接全关掉
    for (BenchConn* cp : conns)
    {
        BenchConn& c = *cp;
        if (c.fd != -1)
        {
            epoll_ctl(epfd, EPOLL_CTL_DEL, c.fd, nullptr);
            close(c.fd);
            c.fd = -1;
        }
    }
    close(epfd);
}

// ============================================================================
//  核心逻辑 6 个函数（按原来的思路注释实现）
//  阅读顺序：tryConnect → onConnected → onWritable → flushSend → onReadable
//            → onFrame → pumpChat
// ============================================================================

// 发起一条非阻塞 connect
void Worker::tryConnect(BenchConn& c)
{
    // 1) 建 socket + 设非阻塞
    c.fd = socket(AF_INET, SOCK_STREAM, 0);
    if (c.fd == -1)
    {
        fail(c, FAIL_CONNECT);
        return;
    }
    int flags = fcntl(c.fd, F_GETFL, 0);
    fcntl(c.fd, F_SETFL, flags | O_NONBLOCK);

    // 2) connect：非阻塞下三种结果
    //      返回 0           —— 本机回环偶尔会立刻连上，不能当没发生
    //      -1 + EINPROGRESS —— 正常，连接进行中，等 EPOLLOUT 通知结果
    //      -1 + 其它 errno  —— 真失败
    int ret = connect(c.fd, (const sockaddr*)&srv, sizeof(srv));
    if (ret == 0)
    {
        // 立刻连上：先挂进 epoll（只关注 EPOLLIN），再走统一的「连上了」逻辑
        epoll_event ev{};
        ev.events = EPOLLIN;
        ev.data.ptr = &c;
        if (epoll_ctl(epfd, EPOLL_CTL_ADD, c.fd, &ev) == -1)
        {
            perror("epoll_ctl ADD");
            fail(c, FAIL_CONNECT);
            return;
        }
        onConnected(c);
        return;
    }
    if (errno != EINPROGRESS)
    {
        fail(c, FAIL_CONNECT);
        return;
    }

    // 3) 连接进行中：注册 EPOLLIN|EPOLLOUT，等可写时用 SO_ERROR 问结果
    c.state = ConnState::CONNECTING;
    epoll_event ev{};
    ev.events = EPOLLIN | EPOLLOUT;
    ev.data.ptr = &c;
    if (epoll_ctl(epfd, EPOLL_CTL_ADD, c.fd, &ev) == -1)
    {
        perror("epoll_ctl ADD");
        fail(c, FAIL_CONNECT);
        return;
    }
}

// connect 成功后的统一入口（两条路：tryConnect 立刻成功 / onWritable 里 SO_ERROR==0）
void Worker::onConnected(BenchConn& c)
{
    stats.connOk.fetch_add(1);

    if (opt.mode == BenchMode::Connect)
    {
        // S1：只建连不登录，连上就算就绪
        c.state = ConnState::READY;
        shared.ready.fetch_add(1);
        setEvents(c, EPOLLIN);   // 摘掉 EPOLLOUT，别让可写事件空转
        return;
    }

    // SMOKE / CHAT：连上就立刻发 REGISTER（重名会回 ERROR，也继续去登录）
    AuthMsg reg(REGISTER, c.name, c.pass);
    queueSend(c, reg.serialize());
    c.state = ConnState::WAIT_REGISTER;
    flushSend(c);   // 发完把事件切成 EPOLLIN；发不完（EAGAIN）会自动挂上 EPOLLOUT
}

// EPOLLOUT 来了：可能是 connect 有结果了，也可能是发送缓冲能继续发了
void Worker::onWritable(BenchConn& c)
{
    if (c.state == ConnState::CONNECTING)
    {
        // A) connect 的结果：用 SO_ERROR 读（非阻塞 connect 失败不会走返回值）
        int err = 0;
        socklen_t len = sizeof(err);
        if (getsockopt(c.fd, SOL_SOCKET, SO_ERROR, &err, &len) == -1 || err != 0)
        {
            fail(c, FAIL_CONNECT);
            return;
        }
        onConnected(c);   // 里面会发 REGISTER 并 flush
        return;
    }

    // B) 已连上的连接：有剩余字节就继续发；没东西发就把 EPOLLOUT 摘掉
    if (c.outOff < c.outbuf.size())
        flushSend(c);
    else
        setEvents(c, EPOLLIN);
}

// 把 outbuf[outOff..] 尽量发出去。true = 全发完；false = 还有剩或出错
bool Worker::flushSend(BenchConn& c)
{
    while (c.outOff < c.outbuf.size())
    {
        ssize_t ret = send(c.fd, c.outbuf.data() + c.outOff,
                           c.outbuf.size() - c.outOff, MSG_NOSIGNAL);
        if (ret > 0)
        {
            c.outOff += (size_t)ret;
            continue;
        }
        if (ret == -1 && (errno == EAGAIN || errno == EWOULDBLOCK))
        {
            // 缓冲区满了：等 EPOLLOUT 叫醒 onWritable 再接着发
            setEvents(c, EPOLLIN | EPOLLOUT);
            return false;
        }
        if (ret == -1 && errno == EINTR) continue;
        fail(c, FAIL_IO);
        return false;
    }

    // 全发完：清缓冲，事件只留 EPOLLIN
    c.outbuf.clear();
    c.outOff = 0;
    setEvents(c, EPOLLIN);
    return true;
}

// EPOLLIN：非阻塞 recv，往 inbuf 拼，凑满一帧 516B 就解析
void Worker::onReadable(BenchConn& c)
{
    while (true)
    {
        ssize_t ret = recv(c.fd, c.inbuf + c.inLen, SERVER_MSG_SIZE - c.inLen, 0);
        if (ret > 0)
        {
            c.inLen += (size_t)ret;
            if (c.inLen == SERVER_MSG_SIZE)
            {
                std::string raw(c.inbuf, SERVER_MSG_SIZE);
                ServerMsg sm;
                sm.reserialize(raw);
                c.inLen = 0;
                onFrame(c, sm);
                if (c.fd == -1) return;   // onFrame 里可能已经关了（smoke 收尾）
            }
            continue;   // 缓冲区可能还有下一帧
        }
        if (ret == 0)
        {
            // 对端关了
            fail(c, FAIL_IO);
            return;
        }
        if (errno == EAGAIN || errno == EWOULDBLOCK) return;   // 读完了
        if (errno == EINTR) continue;
        fail(c, FAIL_IO);
        return;
    }
}

// 状态机本体：每收满一帧 516B 调一次
void Worker::onFrame(BenchConn& c, const ServerMsg& sm)
{
    switch (c.state)
    {
        case ConnState::WAIT_REGISTER:
        {
            // 注册成功 or「已存在」（重跑压测会遇到）都接着去登录
            if (sm.type == REGISTER) stats.regReplyOk.fetch_add(1);
            if (opt.verbose)
                printf("[%s] REGISTER 回包 type=%d text=%s\n", c.name.c_str(), sm.type, sm.text);
            AuthMsg login(LOGIN, c.name, c.pass);
            queueSend(c, login.serialize());
            c.state = ConnState::WAIT_LOGIN;
            flushSend(c);
            break;
        }
        case ConnState::WAIT_LOGIN:
        {
            if (sm.type == LOGIN)
            {
                stats.loginOk.fetch_add(1);
                shared.ready.fetch_add(1);
                if (opt.mode == BenchMode::Smoke)
                {
                    // S0：登录成功 → 私聊自己一条，带时间戳
                    printf("[smoke] 登录成功 -> 发一条私聊给自己\n");
                    ChatMsg self(CHAT, c.name, makePayload(0, nowNs()));
                    queueSend(c, self.serialize());
                    c.state = ConnState::SMOKE_CHAT;
                    flushSend(c);
                }
                else
                {
                    c.state = ConnState::READY;   // 等主线程放闸
                }
            }
            else if (sm.type == ERROR)
            {
                if (opt.verbose)
                    printf("[%s] 登录失败: %s\n", c.name.c_str(), sm.text);
                fail(c, FAIL_LOGIN);
            }
            else
            {
                stats.otherRecv.fetch_add(1);
            }
            break;
        }
        case ConnState::SMOKE_CHAT:
        {
            // 只认自己那条 B4| 回显；「进入聊天室」广播之类打印后忽略
            uint64_t seq = 0, ns = 0;
            if (sm.type == CHAT && parsePayload(sm.text, seq, ns))
            {
                uint64_t delayNs = nowNs() - ns;
                printf("[smoke] 收到私聊回显 | 发送人=%s 正文=%s | 端到端 %.3f ms\n",
                       sm.myname, sm.text, delayNs / 1e6);
                CtrlMsg hb(HEARTBEAT);
                queueSend(c, hb.serialize());
                c.state = ConnState::SMOKE_PONG;
                flushSend(c);
            }
            else
            {
                printf("[smoke] 忽略其它帧 type=%d text=%s\n", sm.type, sm.text);
            }
            break;
        }
        case ConnState::SMOKE_PONG:
        {
            if (sm.type == HEARTBEAT)
            {
                printf("[smoke] 收到 PONG (text=%s) -> 发 QUIT\n", sm.text);
                CtrlMsg quit(QUIT);
                queueSend(c, quit.serialize());
                c.state = ConnState::SMOKE_QUIT;
                flushSend(c);
            }
            else
            {
                stats.otherRecv.fetch_add(1);
            }
            break;
        }
        case ConnState::SMOKE_QUIT:
        {
            if (sm.type == QUIT)
            {
                printf("[smoke] 收到退出回包 (text=%s) —— 全套流程走通\n", sm.text);
                c.done = true;
                c.state = ConnState::CLOSED;
                closeConn(c);
            }
            else
            {
                stats.otherRecv.fetch_add(1);
            }
            break;
        }
        case ConnState::READY:
        case ConnState::ACTIVE:
        {
            // chat：只认正文带 B4| 标记的私聊；其它（广播/PONG）记 otherRecv
            uint64_t seq = 0, ns = 0;
            if (sm.type == CHAT && parsePayload(sm.text, seq, ns))
            {
                uint64_t now = nowNs();
                if (now >= ns) histo->recordNs(now - ns);
                stats.msgRecv.fetch_add(1);
            }
            else
            {
                stats.otherRecv.fetch_add(1);
            }
            break;
        }
        default:
            stats.otherRecv.fetch_add(1);
            break;
    }
}

// 发送方按节拍造消息（run() 已经保证了只对 ACTIVE 且 role==1 的调）
void Worker::pumpChat(BenchConn& c, std::chrono::steady_clock::time_point now)
{
    if (c.fd == -1) return;

    // 上一条还没发完：等 EPOLLOUT 唤醒 flushSend，别继续往 outbuf 堆
    if (c.outOff < c.outbuf.size()) return;

    // 限速：每个 sender 的目标间隔 = 发送方总数 / rate 秒（发送方总数 = conns/2）
    if (opt.rate > 0)
    {
        if (now < c.nextSendAt) return;
        double senders = (double)(opt.conns / 2);
        double intervalSec = senders / (double)opt.rate;
        c.nextSendAt = now + std::chrono::duration_cast<std::chrono::steady_clock::duration>(
                                   std::chrono::duration<double>(intervalSec));
    }
    else
    {
        c.nextSendAt = now;   // 不限速
    }

    // 造一条带时间戳的聊天并立刻 flush
    uint64_t ns = nowNs();
    ChatMsg msg(CHAT, c.peer, makePayload(c.seq, ns));
    queueSend(c, msg.serialize());
    stats.msgSent.fetch_add(1);
    c.seq++;
    flushSend(c);
}
