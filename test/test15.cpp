// ============================================================
// test15 — RedisDAO：错误路径与二进制安全
//
// 测什么：命令出错时 DAO 的返回值、连接还能不能用、二进制数据会不会坏
// 被测：RedisDAO.h / RedisDAO.cpp
// 构建：make test15        运行：./test15
//
// 前置：本地 Redis 在跑。键统一 "test:" 前缀，用完 Del。
//
// 用例清单：
// [ ] 1. 对 string 类型做 LPop → false，不崩，连接还能继续用
// [ ] 2. 对不存在的列表 LPop → false
// [ ] 3. HGet 不存在的 key / field → 空串，不崩
// [ ] 4. 空 key、空 value 的命令 → 观察返回值，写清楚「应该」是什么
// [ ] 5. 二进制安全：HSet(key, field, "\x00\x01\x02", 3) 再 HGet，
//        返回的 string 长度是 3 且字节一致（别用 strlen 的思路去验）
// [ ] 6. value 里带 '\0' 的 Set/Get（Redis 值本身二进制安全）→ 长度和字节对得上
// [ ] 7. 一条命令失败之后紧接着一条正常命令 → 后者必须成功
//        （失败的命令不能把连接的读缓冲搞乱，否则后面全串）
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
