// ============================================================
// test05 — threadPool：并发提交（数据竞争专项）
//
// 测什么：多个线程同时 addTask，任务不丢、不重、计数准确
// 被测：threadpool.h / threadpool.cpp
// 构建：make test05
// 运行：./test05
// 再跑一遍数据竞争检查（ASan 和 TSan 不能同时开，分两次构建）：
//   make test05 CXXFLAGS="-std=c++17 -g -O1 -Wall -Wextra -fsanitize=thread"
//
// 用例清单：
// [ ] 1. 4 个生产线程各提交 1000 个任务，任务里 ++atomic 计数
//        跑完后计数 == 4000（丢一个、重一个都会被抓出来）
// [ ] 2. 每个任务把结果写到自己下标的格子（vector<atomic<int>>）
//        跑完检查 4000 个格子全部 == 1
// [ ] 3. 生产线程提交的同时工作线程一直在消费（任务里忙等一小会儿）
//        —— 专门挤一挤条件变量唤醒的边界
// [ ] 4. TSan 构建下跑 1 和 2，必须零报告
// [ ] 5. 任务里抛异常会发生什么？先观察（多半是 std::terminate），再决定「应该」怎样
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
