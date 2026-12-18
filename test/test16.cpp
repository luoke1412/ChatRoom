// ============================================================
// test16 — RedisConnectionPool：借与还（RAII 闭环）
//
// 测什么：acquireCon 借出的连接，指针销毁时有没有真的还回池子
// 被测：RedisConnectionPool.h / RedisConnectionPool.cpp
// 构建：make test16        运行：./test16
//
// 前置：本地 Redis 在跑；配置文件路径相对当前工作目录，
//       在 test/ 下运行就写 "../../../../redis/RedisConnection/config/redis_pool_json"，
//       或者复制一份到 test/config_test.json 自己改。
//       注意：池子是单例，一个进程只能 start 一次——每个用例共用同一个池子。
//
// 用例清单：
// [ ] 1. start 之后 acquireCon() 立刻能拿到非空的 conPtr
// [ ] 2. 作用域 {} 结束（conPtr 析构）→ 下一个人能立刻再借到（说明归还发生了）
// [ ] 3. 连续借还 1000 次 → 不超时、不泄漏（ASan）、速度稳定
// [ ] 4. 借出来的 conPtr 里装的是空指针（池子里有空壳）→ 先观察现在会不会发生
// [ ] 5. 拿到 conPtr 后自己 release() → 再 acquire 会发生什么？这是「泄漏」路径，
//        先观察行为，再决定要不要在接口上堵死
// [ ] 6. 池子析构之后，外面还活着一个 conPtr → deleter 触发时 ASan 会报警吗？
//        （单例 + 全局回收顺序，这是你迟早要面对的生命周期边界）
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
