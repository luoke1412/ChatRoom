// ============================================================
// test14 — RedisDAO：正常路径
//
// 测什么：每个命令的请求-应答闭环，值进出对不对
// 被测：RedisDAO.h / RedisDAO.cpp
// 构建：make test14        运行：./test14
//
// 前置：本地 Redis 在跑。
// 规矩：所有键都带 "test:" 前缀，用例结束自己 Del 掉，别污染别的数据。
//
// 用例清单：
// [ ] 1. Set("test:k","v") → Get 返回 true 且 == "v"
// [ ] 2. Get 一个不存在的 key → false，value 保持传进去时的原值（不被乱写）
// [ ] 3. Del 后 ExistsKey == false；Del 不存在的 key 返回什么？先观察（设计说 true）
// [ ] 4. LPush 三次 a,b,c → LPop 顺序（注意 Redis 列表头尾）
// [ ] 5. RPush 三次 → RPop 顺序
// [ ] 6. LPOP 把列表清空后再 LPop → false
// [ ] 7. HSet / HGet 往返；HGet 不存在的 field → 空串
// [ ] 8. 每个用例结束检查：连接还能继续发下一条命令（没有被上一次弄坏）
// ============================================================
#include "test_util.h"
#include "RedisConnection.h"
#include "RedisDAO.h"

static void run_tests() {
    // TODO
}

int main() {
    run_tests();
    return TEST_SUMMARY();
}
