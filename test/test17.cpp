// ============================================================
// test17 — RedisConnectionPool：池空、上限与排队唤醒
//
// 测什么：借不到的时候是等还是立刻失败；等多久；并发下会不会超上限
// 被测：RedisConnectionPool.h / RedisConnectionPool.cpp
// 构建：make test17
// 数据竞争检查：
//   make test17 CXXFLAGS="-std=c++17 -g -O1 -Wall -Wextra -fsanitize=thread"
//
// 前置：本地 Redis 在跑；配置文件同 test16。
//
// 用例清单：
// [ ] 1. 主线程先借出若干条并一直持有（比如 initSize 条）→ 再 acquire
//        应该阻塞到 acquireTimeoutMs 左右然后返回空。量一下实际耗时
// [ ] 2. 第 1 步卡住的时候，另一个线程还一条 → 等待者应该被唤醒拿到
// [ ] 3. N 个线程各借 M 次，用原子变量记「同时在手的连接数」
//        峰值必须 ≤ maxSize。超了就是上限判断没在锁里
// [ ] 4. 借满之后新来的 acquire 不应该是「新建一条」——观察它到底等谁
// [ ] 5. TSan 构建下把 3、4 各跑一遍，零报告
// [ ] 6. 所有线程结束后，全部归还，再 acquire 仍能拿到（池子恢复了）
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
