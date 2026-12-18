// ============================================================
// test06 — threadPool：关闭与析构
//
// 测什么：线程池被销毁时，线程能不能干净退出；有没有泄漏、卡死
// 被测：threadpool.h / threadpool.cpp
// 构建：make test06        运行：timeout 10 ./test06
//       （用 timeout 跑，卡死会变成 124 退出码，而不是永远挂着）
//
// 用例清单：
// [ ] 1. 构造后立刻析构，不卡死、不崩
// [ ] 2. 队列里还有任务时析构：任务是跑完还是丢弃？先观察，记下来当设计决策
// [ ] 3. 连续「构造 → 提交几个任务 → 析构」100 次
//        ASan 下看 leak 报告：线程、任务闭包、队列节点都不该漏
// [ ] 4. 析构完成后再 addTask：会崩还是安全返回？
//        崩，就说明接口没有生命周期保护——这句要写进结论
// [ ] 5. 如果析构会 join 工作线程：确认没有工作线程在等一个永远不会来的任务
// ============================================================
#include "test_util.h"
#include "server.h"
#include "service.h"
#include "threadpool.h"

static void run_tests() {
    // TODO
}

int main() {
    run_tests();
    return TEST_SUMMARY();
}
