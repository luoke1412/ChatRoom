// ============================================================
// test10 — Service：QUIT 的语义
//
// 测什么：你定的「退出 ≠ 断开连接」这条，代码是不是真的这么干
// 被测：service.h / service.cpp
// 构建：make test10        运行：./test10
//
// 用例清单：
// [ ] 1. A 登录 → 发 QUIT → 连接不断开：同一个 fd 还能再干净地 dispatch 一包
// [ ] 2. QUIT 后 A 不在广播名单里：B 登录时，A 的对端收不到 LOGIN 广播
// [ ] 3. QUIT 后同一个 fd 能重新 LOGIN，且重新出现在广播名单里
// [ ] 4. QUIT 报文里的 myname 是伪造的/空的 → 服务器应按 fd 查到的真名清理，
//        不能把别人的表项删掉
// [ ] 5. 断开（server 通知 delLoginuser）vs QUIT：一个 fd 还在、一个 fd 已经废了。
//        对比两种路径下表的状态是否一致
// ============================================================
#include "test_util.h"
#include "server.h"
#include "service.h"
#include "myProto.h"

static void run_tests() {
    // TODO
}

int main() {
    run_tests();
    return TEST_SUMMARY();
}
