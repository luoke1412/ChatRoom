// ============================================================
// test01 — myProto：序列化 ↔ 反序列化往返
//
// 测什么：一条 MSG 变成字节流，再变回来，字段必须逐个还原
// 被测：myProto.h / myProto.cpp
// 构建：make test01        运行：./test01
//
// 用例清单（写一条勾一条）：
// [ ] 1. REGISTER / LOGIN / CHAT / QUIT 四种类型各往返一次，type 相等
// [ ] 2. myname / toname / text 都填满 128 字节，往返后逐字节相等
// [ ] 3. timestamp 往返后内容不变
// [ ] 4. 同一条 MSG 连续序列化两次，结果逐字节相同（证明没有未初始化脏数据）
// [ ] 5. 记录 serialize().size() 是多少，和 MAX_MSG_SIZE 对一下
//        ——先观察，别假设它等于 392；等了，就直接在用例里写死并说明理由
// ============================================================
#include "test_util.h"
#include "myProto.h"

static void run_tests() {
    // TODO: 从用例 1 开始。一个用例一个 block，失败信息里有行号。
}

int main() {
    run_tests();
    return TEST_SUMMARY();
}
