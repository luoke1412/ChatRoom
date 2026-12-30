#include "stats.h"
#include <cstdio>
#include <sys/resource.h>

LatencyHisto::LatencyHisto()
    : buckets(kMaxUs + 1, 0), total(0)
{
}

void LatencyHisto::recordNs(uint64_t ns)
{
    uint64_t us = ns / 1000;
    if (us > kMaxUs) us = kMaxUs;
    buckets[(size_t)us]++;
    total++;
}

void LatencyHisto::merge(const LatencyHisto& o)
{
    for (size_t i = 0; i < buckets.size(); i++)
        buckets[i] += o.buckets[i];
    total += o.total;
}

uint64_t LatencyHisto::percentileUs(double p) const
{
    if (total == 0) return 0;
    if (p < 0) p = 0;
    if (p > 100) p = 100;
    uint64_t need = (uint64_t)((double)total * p / 100.0);
    if (need == 0) need = 1;
    uint64_t acc = 0;
    for (size_t i = 0; i < buckets.size(); i++)
    {
        acc += buckets[i];
        if (acc >= need) return (uint64_t)i;
    }
    return kMaxUs;
}

uint64_t LatencyHisto::maxUs() const
{
    for (size_t i = buckets.size(); i-- > 0;)
        if (buckets[i] > 0) return (uint64_t)i;
    return 0;
}

uint64_t LatencyHisto::count() const
{
    return total;
}

void Stats::report(const BenchOptions& opt, double elapsedSec, double startupSec)
{
    // 把各线程的直方图并成一份
    LatencyHisto all;
    for (size_t i = 0; i < histo.size(); i++)
        all.merge(histo[i]);

    // 压测端自己的 CPU 时间（所有线程 user+sys 累计）
    double cpuSec = 0.0;
    struct rusage ru;
    if (getrusage(RUSAGE_SELF, &ru) == 0)
        cpuSec = ru.ru_utime.tv_sec + ru.ru_utime.tv_usec / 1e6
               + ru.ru_stime.tv_sec + ru.ru_stime.tv_usec / 1e6;

    double sentRate = elapsedSec > 0 ? (double)msgSent.load() / elapsedSec : 0.0;
    double recvRate = elapsedSec > 0 ? (double)msgRecv.load() / elapsedSec : 0.0;

    printf("\n================ 压测结果 ================\n");
    printf("模式 %s | 连接 %d | IO 线程 %d | 计时 %.2f s | 启动 %.2f s\n",
           modeName(opt.mode), opt.conns, opt.threads, elapsedSec, startupSec);
    printf("TCP 建连  成功 %llu / 失败 %llu\n",
           (unsigned long long)connOk.load(), (unsigned long long)connFail.load());
    printf("登录      成功 %llu / 失败 %llu\n",
           (unsigned long long)loginOk.load(), (unsigned long long)loginFail.load());
    printf("消息      发送 %llu 条 (%.1f 条/s) | 接收 %llu 条 (%.1f 条/s) | 其它帧 %llu | IO 错误 %llu\n",
           (unsigned long long)msgSent.load(), sentRate,
           (unsigned long long)msgRecv.load(), recvRate,
           (unsigned long long)otherRecv.load(), (unsigned long long)ioFail.load());
    if (all.count() > 0)
    {
        printf("端到端延迟 样本 %llu | P50 %.3f ms | P95 %.3f ms | P99 %.3f ms | max %.3f ms\n",
               (unsigned long long)all.count(),
               all.percentileUs(50) / 1000.0,
               all.percentileUs(95) / 1000.0,
               all.percentileUs(99) / 1000.0,
               all.maxUs() / 1000.0);
        printf("           (>=100ms 的样本都记在最后一格，max 显示 100.000 就说明有超 100ms 的)\n");
    }
    printf("压测端 CPU %.2f s（计时窗口内等效 %.1f%% 单核）\n",
           cpuSec, elapsedSec > 0 ? cpuSec / elapsedSec * 100.0 : 0.0);
    printf("==========================================\n");
}
