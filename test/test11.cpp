// ============================================================
// test11 — Server：发送完整性与定长收包
//
// 测什么：send_msg 能不能把一包发完；收包逻辑在粘包/半包下对不对
// 被测：server.h / server.cpp
// 构建：make test11        运行：./test11
//
// 前置 / 现实情况：
//   收包循环现在焊死在 Server::run() 的 epoll 循环里，外面调不到。
//   这一条先测能独立测的 send_msg；
//   要测半包/粘包，得把「从一个 fd 收满 MAX_MSG_SIZE 字节」抽成一个函数
//   （比如 recvFull(fd, buf, n)），run() 里只剩调用。
//   ——这一步重构，就是这组测试逼出来的，别跳过。
//
// 用例清单：
// [ ] 1. socketpair：send_msg 发一包，对端一次或多次 recv，正好收到 MAX_MSG_SIZE 字节
// [ ] 2. 对端已经 close → send_msg 不崩，返回后服务器还能继续工作
// [ ] 3. （抽出 recvFull 后）写一半 → 阻塞等到补齐，不返回半包
// [ ] 4. （抽出后）一次写两包 → 切成两条独立消息
// [ ] 5. （抽出后）写 0 字节（EOF）→ 走到断连路径，不把 0 当数据
// [ ] 6. （抽出后）对端写 1 字节就断 → 半包 + EOF，不能死等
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
