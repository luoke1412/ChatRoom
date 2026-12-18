// ============================================================
// test12 — Server：断连回调（依赖倒置的接线）
//
// 测什么：客户端断开时，网络层有没有正确通知业务层，通知的是不是那个 fd
// 被测：server.h / server.cpp
// 构建：make test12        运行：./test12
//
// 前置 / 现实情况：
//   现在回调是在 run() 的 epoll 循环里触发的，单独调不到。
//   二选一：
//     a) 把「处理一个连接上的事件 / 处理一次断开」抽成函数，单测它
//     b) 写集成测试：真起 Server::run（另开线程），真连一个 client，然后关掉
//   选 a 更省事，选 b 更真。先选 a，阶段 2 再用 b 兜一遍。
//
// 用例清单：
// [ ] 1. setDisconnect 注册回调 → 模拟一次断连 → 回调被调用，参数 fd 正确
// [ ] 2. 没注册回调就断连 → 不崩（std::function 为空时不能直接调）
// [ ] 3. 回调里调 Service::delLoginuser(fd) → 不死锁
// [ ] 4. 回调里做发送（给别的 fd）→ 不死锁、不阻塞 epoll 循环太久
// [ ] 5. 同一 fd 断连通知两次 → 业务层重复清理不崩（幂等性）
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
