// ============================================================
// test18 — RedisConnectionPool：空闲回收
//
// 测什么：躺太久的连接会不会被巡检线程收掉，收到什么程度，收的时候会不会误伤
// 被测：RedisConnectionPool.h / RedisConnectionPool.cpp
// 构建：make test18        运行：./test18
//
// 前置：
//   复制一份配置到 test/config_test.json，把时间调短：
//   inspectIntervalSec = 1, maxIdleSec = 2, acquireTimeoutMs = 500
//   否则按线上配置要等 60 秒一轮，测试没法跑。
//
// 现实约束：
//   池子没有「当前连接数」的公开读法。现在的观察手段只有两个：
//   行为（acquire 会不会超时）和日志。要不要加一个 getStats() 由你决定——
//   但从测试角度说，测试需要「能观测的状态」，这本身就是一条设计意见。
//
// 用例清单：
// [ ] 1. 借出全部连接再全部归还（时间戳刷新）→ 等 5 秒
//        再借：还能借到几条？先观察实际行为
// [ ] 2. 回收之后再正常借还，池子仍可用（没把自己收坏）
// [ ] 3. 正在被借出的连接不能被回收（借出期间持有 10 秒，期间巡检跑两轮）
// [ ] 4. 回收到底收缩到哪：0 条？initSize 条？观察结果写进断言或注释
// [ ] 5. 巡检线程和借还线程并发跑 30 秒：不崩、不泄漏（ASan）
// ============================================================
#include "test_util.h"
#include "RedisConnection.h"
#include "RedisConnectionPool.h"
#include "RedisDAO.h"

static void run_tests() {
    // TODO
}

int main() {
    run_tests();
    return TEST_SUMMARY();
}
