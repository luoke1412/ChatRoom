// ============================================================
// test20 — RedisConnectionPool：Redis 挂掉与恢复
//
// 测什么：Redis 不在的时候，池子让业务等多久、会不会拖死线程、回来以后能不能自愈
// 被测：RedisConnectionPool.h / RedisConnectionPool.cpp
// 构建：make test20        运行：timeout 60 ./test20
//
// 前置：需要能手动停/启 Redis（~/redis-conf/myredis/ 那套，见你的笔记）。
// 用例里不自动停 Redis —— 由你在外面手动停，程序里用「等一个 EOF / 超时」衔接，
// 或者干脆写成两个阶段：第一阶段正常，打印「现在请停掉 Redis」，按回车继续。
//
// 用例清单：
// [ ] 1. Redis 挂着时 acquire：在 acquireTimeoutMs 量级内返回空，不无限等
// [ ] 2. 100 个线程同时 acquire（Redis 挂着）：
//        不崩溃、不超 maxSize、进程不会被 connect 风暴拖死
//        观察 CPU / 日志里重连的频率 —— 这就是「要不要熔断/退避」的实测依据
// [ ] 3. Redis 拉起后：不用重启测试程序，再 acquire 能拿到可用的连接（自愈）
// [ ] 4. 自愈之后跑一条正常 SET/GET，确认连接是真的能用，不只是「非空」
// [ ] 5. 退出时（池子析构）巡检线程、创建线程都干净结束：timeout 到点前正常退出
// [ ] 6. 程序退出时外面还持有 conPtr → ASan 不报 use-after-free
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
