// ============================================================
// test13 — RedisConnection：单条连接
//
// 测什么：建连、认证、探活、销毁；失败时不留半条连接
// 被测：RedisConnection.h / RedisConnection.cpp
// 构建：make test13        运行：./test13
//
// 前置：本地 Redis 在跑（配置见 ~/redis/RedisConnection/config/redis_pool_json：
//       127.0.0.1:6379，密码在那个文件里，测试里别抄死，读同一份或自己填）
//
// 用例清单：
// [ ] 1. initConnection 成功 → Ping() == true
// [ ] 2. 错密码 → initConnection 返回 false，析构后 ASan 无泄漏（不能留半条 TCP）
// [ ] 3. 错端口 / 连不上 → false，不泄漏，不卡超过 connectTimeoutMs
// [ ] 4. 连一个「接受 TCP 但不回应」的假服务端（nc -l），Ping(100ms) → false
//        重点：Ping 自带的超时参数真的生效吗？耗时量一下
// [ ] 5. freeConnection() 之后析构 → 不 double free（ASan）
// [ ] 6. 不调 freeConnection 直接析构 → ASan 无泄漏
// [ ] 7. getTimeStamp / setTimeStamp 单调，set 之后 now - tp 接近 0
// ============================================================
#include "test_util.h"
#include "RedisConnection.h"

static void run_tests() {
    // TODO
}

int main() {
    run_tests();
    return TEST_SUMMARY();
}
