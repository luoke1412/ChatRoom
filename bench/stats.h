#pragma once
#include "myhead.h"
#include "options.h"
#include <vector>
#include <cstdint>

// 延迟直方图：0 ~ 99999 微秒逐微秒一格，>=100ms 全记进最后一格(buckets[100000])
// 为什么用直方图不收原始样本：压测可能几百万条消息，全存下来吃内存还要排序；
// 直方图固定 800KB，加一加就能出分位数
class LatencyHisto
{
public:
    static constexpr size_t kMaxUs = 100000;   // 100ms

    LatencyHisto();

    // 记一次延迟（纳秒）
    void recordNs(uint64_t ns);

    // 把另一份直方图并进自己（报告时把各线程的并起来）
    void merge(const LatencyHisto& o);

    // 分位数，p 取 0~100（如 99.0），返回微秒；没有样本返回 0
    uint64_t percentileUs(double p) const;

    // 最大延迟，微秒
    uint64_t maxUs() const;

    // 样本总数
    uint64_t count() const;

private:
    std::vector<uint64_t> buckets;
    uint64_t total;
};

// 全局计数器。worker 线程各自写，主线程汇总读
struct Stats
{
    std::atomic<uint64_t> connOk{0};     // TCP 连上
    std::atomic<uint64_t> connFail{0};   // TCP 连不上
    std::atomic<uint64_t> regReplyOk{0}; // REGISTER 回的是成功（名字已存在回 ERROR 不算失败，接着去登录）
    std::atomic<uint64_t> loginOk{0};    // 登录成功
    std::atomic<uint64_t> loginFail{0};  // 登录失败（ERROR / 连接问题）
    std::atomic<uint64_t> msgSent{0};    // 压测端排队发出的聊天天数（不含注册/登录/心跳）
    std::atomic<uint64_t> msgRecv{0};    // 接收端收到的压测聊天帧（带 B4| 标记的）
    std::atomic<uint64_t> otherRecv{0};  // 其它帧：登录广播、PONG、ERROR...
    std::atomic<uint64_t> ioFail{0};     // 收发过程中断/出错

    // 每个 worker 一格，各自写各自的（LatencyHisto 不是线程安全的）
    std::vector<LatencyHisto> histo;

    explicit Stats(int threads) : histo(threads) {}

    // 打印最终报告
    void report(const BenchOptions& opt, double elapsedSec, double startupSec);
};
