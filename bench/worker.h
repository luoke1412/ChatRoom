#pragma once
#include "myhead.h"
#include "options.h"
#include "stats.h"
#include "conn.h"
#include <vector>

// 主线程和所有 worker 共享的阶段控制（跨线程读写，所以全是 atomic）
struct BenchShared
{
    std::atomic<uint64_t> ready{0};   // 就绪数：connect=TCP 已连上；chat=已登录成功
    std::atomic<uint64_t> failed{0};  // 放闸前就彻底失败的连接数
    std::atomic<bool> start{false};   // 主线程放闸：开始计时、chat 开始发消息
    std::atomic<bool> stop{false};    // 主线程叫停（计时到 / Ctrl+C / smoke 走完）
    std::chrono::steady_clock::time_point t0{}; // 放闸时刻（只主线程用）
};

// 失败分类：决定记到 Stats 哪个计数器上
enum FailStage
{
    FAIL_CONNECT = 0,   // TCP 没连上
    FAIL_LOGIN = 1,     // 登录失败（服务器回 ERROR）
    FAIL_IO = 2         // 收发中途断/错
};

// 一个 IO 线程：自己一个 epoll，管分给它的那几千条连接
class Worker
{
public:
    Worker(int tid, const BenchOptions& opt, const sockaddr_in& srv,
           const std::vector<BenchConn*>& conns, Stats& stats, BenchShared& shared);

    // 线程入口：epoll 事件循环。脚手架已写好，不用改
    void run();

private:
    int tid;
    const BenchOptions& opt;
    sockaddr_in srv;
    std::vector<BenchConn*> conns;
    Stats& stats;
    BenchShared& shared;
    LatencyHisto* histo;   // 指向 stats.histo[tid]，本线程只写自己这一格，不用锁
    int epfd = -1;

    // ---------------- 脚手架提供的工具（已实现，直接用） ----------------
    // 往发送缓冲追加字节（不会立刻发）
    void queueSend(BenchConn& c, const std::string& bytes);
    // 改 epoll 关注的事件：只传 EPOLLIN 或 EPOLLIN|EPOLLOUT
    void setEvents(BenchConn& c, uint32_t events);
    // epoll DEL + close + 清空收发缓冲（不改 state）
    void closeConn(BenchConn& c);
    // 记一次失败 + 关连接 + 放闸前失败计入 shared.failed
    void fail(BenchConn& c, int stage);
    // 把 epoll 事件分发给 onWritable / onReadable
    void onEvent(BenchConn& c, uint32_t events);
    // connect 成功后的统一入口（tryConnect 立刻连上 / onWritable 里 SO_ERROR==0 都走这里）
    void onConnected(BenchConn& c);

    // ---------------- 下面 6 个是压测客户端核心逻辑（已按注释实现，看实现先看这里） ----
    void tryConnect(BenchConn& c);                        // 发起非阻塞 connect
    void onWritable(BenchConn& c);                        // EPOLLOUT：connect 完成 / 继续发剩余字节
    bool flushSend(BenchConn& c);                         // 把 outbuf 尽量发出去
    void onReadable(BenchConn& c);                        // EPOLLIN：收字节拼满 516 解析
    void onFrame(BenchConn& c, const ServerMsg& sm);      // 状态机本体：每收到一帧调一次
    void pumpChat(BenchConn& c, std::chrono::steady_clock::time_point now); // 发送方按节拍造消息
};
