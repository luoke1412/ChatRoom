// ============================================================
// test07 — Service：注册 / 登录 / 非法类型
//
// 测什么：dispatch 收到各类报文时，回什么、表怎么变
// 被测：service.h / service.cpp
// 构建：make test07        运行：./test07
//
// 测试手法：
//   Server srv; Service svc(srv);
//   用 socketpair 造一对 fd，sv[0] 当「客户端通信 fd」传给 dispatch，
//   从 sv[1] 读，就能看到 send_msg 到底发了什么。
//   前置：handleLogin / handleRegister 里数据库查询现在是写死的 res=1（桩），
//        所以这一轮测的是「状态流转和报文」，不是真校验；DB 接上后再回来补。
//
// 用例清单：
// [ ] 1. REGISTER → 客户端收到一包；type 是什么？text 是不是「注册成功」？
//        （你定的设计是「注册成功，请登录」——对一下）
// [ ] 2. LOGIN → 客户端收到 LOGIN 广播；发送方自己也在广播名单里吗？
// [ ] 3. 没登录过的 fd 发 CHAT → 按你定的「登录前只能校验」，应收到 ERROR。
//        现在收得到吗？收不到就说明这条路径没写
// [ ] 4. toname 不存在 → 应收到 ERROR
// [ ] 5. type=99（非法）→ 不崩，走默认分支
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
