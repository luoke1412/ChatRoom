// ============================================================
// test19 — RedisConnectionPool：心跳检测
//
// 测什么：死掉的空闲连接会不会被 PING 出来并替换；检测期间别人会不会拿到它
// 被测：RedisConnectionPool.h / RedisConnectionPool.cpp
// 构建：make test19        运行：./test19
//
// 前置：本地 Redis 在跑；test/config_test.json（见 test18）。
//
// 用例清单：
// [ ] 1. 让一条空闲连接死掉：最省事的是 redis-cli CLIENT KILL 干掉一条，
//        或者在代码里拿到 fd 直接 close（需要暴露点东西，量力而行）
//        → 等两轮巡检 → 这条连接消失，池子的连接数回到该有的值
// [ ] 2. 检测期间（连接被摘到 checkCons 的时候）并发借连接
//        → 没任何人拿到「正在被 PING」的那几条
// [ ] 3. 巡检一轮结束后，checkCons 必须空：不能有连接永久卡在检测中
// [ ] 4. 一条 PING 失败 → 观察「剩下的是不是全部放回」这条策略有没有实现
// [ ] 5. PING 自己的超时：把 Redis 卡住（SIGSTOP 也行），
//        量一次巡检卡的秒数，对比 pingTimeoutSec 的配置值
// [ ] 6. 关闭池子（析构）时巡检线程正在 PING → 能干净退出（timeout 10 ./test19）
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
