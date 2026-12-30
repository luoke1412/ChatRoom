#pragma once
#include "myhead.h"
#include "proto/myproto.h"
#include <cstdint>

// 一条压测连接的状态（状态机就是在这几个值之间跳）
enum class ConnState : int
{
    IDLE = 0,        // 还没发起 connect
    CONNECTING,      // connect() 返回 EINPROGRESS，等 EPOLLOUT 确认
    WAIT_REGISTER,   // 已发 REGISTER，等回包
    WAIT_LOGIN,      // 已发 LOGIN，等回包
    READY,           // connect 模式=已连上；chat=已登录，等主线程放闸
    ACTIVE,          // 放闸之后：接收方开始收，发送方开始按节拍发
    SMOKE_CHAT,      // smoke：已发私聊给自己，等回显
    SMOKE_PONG,      // smoke：已发心跳，等 PONG
    SMOKE_QUIT,      // smoke：已发 QUIT，等回包
    CLOSED,          // 正常关闭
    FAILED           // 出错关闭
};

// 1 万连接 = 1 万个这个结构体（每条连接全部状态都在这，几十~几百字节）
struct BenchConn
{
    int fd = -1;
    int id = 0;
    ConnState state = ConnState::IDLE;

    std::string name;   // 用这个账号注册/登录
    std::string pass;
    std::string peer;   // chat 模式发送方的接收人名字（接收方为空）

    int role = 0;       // 0 无 / 1 发送方 / 2 接收方

    // 发送缓冲：[outOff, outbuf.size()) 是还没发出去的字节
    // 为什么要有：非阻塞 send 可能只发出去一半（EAGAIN），剩的留着等 EPOLLOUT 再发
    std::string outbuf;
    size_t outOff = 0;

    // 接收缓冲：定长帧，收满 SERVER_MSG_SIZE(516) 字节才算一帧
    // 为什么要有：一次 recv 可能只收到半帧
    char inbuf[SERVER_MSG_SIZE];
    size_t inLen = 0;

    uint64_t seq = 0;                                   // 发送方消息序号
    std::chrono::steady_clock::time_point nextSendAt{}; // 限速：下一条最早什么时候发

    bool done = false;  // smoke 模式：整个流程走完
};

// chat 正文里嵌的延迟标记：B4|<seq>|<steady_clock纳秒>
// 为什么用 ASCII 不用二进制：服务端 text 是 strncpy 拷贝，中间有 '\0' 会被截断
inline std::string makePayload(uint64_t seq, uint64_t ns)
{
    char buf[64];
    snprintf(buf, sizeof(buf), "B4|%llu|%llu",
             (unsigned long long)seq, (unsigned long long)ns);
    return std::string(buf);
}

// 解析对方正文里的延迟标记；不是压测消息（没有 B4| 前缀）返回 false
inline bool parsePayload(const char* text, uint64_t& seq, uint64_t& ns)
{
    if (strncmp(text, "B4|", 3) != 0) return false;
    unsigned long long s = 0, t = 0;
    if (sscanf(text + 3, "%llu|%llu", &s, &t) != 2) return false;
    seq = s;
    ns = t;
    return true;
}

// 当前 steady_clock 纳秒时间戳。同机所有进程共享一个 CLOCK_MONOTONIC，
// 所以发送端写入的 ns 和接收端读到的 now 可以直接相减
inline uint64_t nowNs()
{
    return (uint64_t)std::chrono::steady_clock::now().time_since_epoch().count();
}
