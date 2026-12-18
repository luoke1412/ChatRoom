// ============================================================
// test02 — myProto：字节布局与稳定性
//
// 测什么：序列化以后的字节，是不是我们以为的样子
// 被测：myProto.h / myProto.cpp
// 构建：make test02        运行：./test02
//
// 用例清单：
// [ ] 1. type 字段在字节流里是不是大端序（手工构造 type=1，看第一个 int 的字节）
// [ ] 2. 各字段的偏移固定：同一条 MSG 分两次序列化，前 N 字节完全相同
// [ ] 3. 换一个字段值，只有它自己的区间变化，别的字段区间不动
//        ——这能验证「定长」：改 text 最后一个字节，timestamp 区的字节不变
// [ ] 4. 用 0xCD 把整个 MSG 预填充（memset），再设字段，序列化里不出现 0xCD 的残留
// [ ] 5. 结构体 sizeof(MSG) 和 serialize().size() 记下来，差值写清楚是什么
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
