// ============================================================
// test09 — Service：私聊转发与广播
//
// 测什么：发给谁、包里是什么、伪造发送者会怎样
// 被测：service.h / service.cpp
// 构建：make test09        运行：./test09
//
// 测试手法：每个虚拟客户端一对 socketpair，sv[i][0] 交给 dispatch，
// 从 sv[i][1] 收报文。收到多包时分包读取（定长 MAX_MSG_SIZE）。
//
// 用例清单：
// [ ] 1. A、B 登录，把 LOGIN 广播从各自的 socket 里读干净
//        A 发 CHAT 给 B → B 收到；A 收不到（除非设计要回显）
// [ ] 2. B 收到的包：type == CHAT、myname == A、text == 原文、toname == B
// [ ] 3. A 冒充 B 发 CHAT（myname 里填 B）→ B 收到的包里 myname 应该是
//        服务器查出来的 A（「校验是补丁，覆盖是根治」——这条是根治的验收）
// [ ] 4. 广播 LOGIN → 所有已登录者都收到；包里的 type 应该是 LOGIN
//        （重点查这个字段，广播报文是自己拼的，容易漏初始化）
// [ ] 5. 广播时某个 fd 的对端已经 close → 其他人照常收到，不崩
// [ ] 6. 接收缓冲塞满再广播（对端不读）→ 观察会不会卡住别人
//        ——这条是给你将来「锁里不做 IO」的验收探针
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
