// ============================================================
// test03 — myProto：边界与恶意输入
//
// 测什么：reserialize 拿到不该拿的输入时，会不会读越界 / 崩
// 被测：myProto.h / myProto.cpp
// 构建：make test03        运行：./test03
//
// 注意：这组用例要在 ASan 下跑（Makefile 默认已开），
//       越界读不会被 printf 看见，但 ASan 会当场报。
//
// 用例清单：
// [ ] 1. 空串 reserialize("") → 不崩（字段变成什么先观察，别假设）
// [ ] 2. 比 MAX_MSG_SIZE 短的串 → 不越界读
// [ ] 3. 比 MAX_MSG_SIZE 长的串 → 是截断还是越界？用 ASan 看
// [ ] 4. myname 里不含 '\0'（128 字节全填 'A'）→ 序列化后不越界、不被截断
// [ ] 5. text 里含 '\0'（二进制安全）→ 往返后 \0 之后的内容还在
// [ ] 6. 未初始化的 MSG（不 memset）直接序列化 → 不崩（内容可以是脏的）
// ============================================================
#include "test_util.h"
#include "myProto.h"

static void run_tests() {
    // TODO
}

int main() {
    run_tests();
    return TEST_SUMMARY();
}
