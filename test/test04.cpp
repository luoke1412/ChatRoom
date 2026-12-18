// ============================================================
// test04 — threadPool：基本执行
//
// 测什么：addTask 丢进去的任务，全部执行，且只执行一次
// 被测：threadpool.h / threadpool.cpp
// 构建：make test04        运行：./test04
//
// 前置 / 已知耦合（写用例前先知道这两件事）：
//   1) threadPool 构造要 Service&，Service 构造要 Server&
//      → 测试里只能构造三个真对象：Server srv; Service svc(srv); threadPool pool(4, svc);
//   2) Server 构造会 startServer()，真的 bind 172.17.165.43:9005
//      → 先确认端口没被占用；占用也不致命，观察日志即可
//
// 用例清单：
// [ ] 1. 提交 100 个任务，每个把 atomic 计数 +1；等到计数稳定
//        期望 == 100。注意：现在池子没有 join()/stop()，只能 sleep 等——
//        这一条本身就在提醒你：线程池缺一个「等它干完」的接口
// [ ] 2. 每个任务用自己的序号标记一次（vector<atomic<int>> 或 mutex + set）
//        跑完检查：每个序号恰好执行一次，没有重复、没有丢失
// [ ] 3. num=1（单线程）时，任务是不是按提交顺序执行？先观察，确认了再写成断言
// [ ] 4. 任务里改一个外部变量：确认是按引用捕获生效，而不是拷贝
// ============================================================
#include "test_util.h"
#include "server.h"
#include "service.h"
#include "threadpool.h"

static void run_tests() {
    // Server srv;
    // Service svc(srv);
    // threadPool pool(4, svc);
    // TODO: 用例 1
}

int main() {
    run_tests();
    return TEST_SUMMARY();
}
