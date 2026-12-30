// 压测客户端：S0 smoke / S1 connect / S4 chat
// cd ~/cppcode/network/reactor/bench
// cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build
// ulimit -n 65535   # 压万级连接前先抬 fd 上限
// ./build/bench 172.17.165.43 9005 --mode smoke
#include "options.h"
#include "stats.h"
#include "conn.h"
#include "worker.h"

#include <memory>
#include <vector>
#include <thread>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <csignal>
#include <unistd.h>
#include <arpa/inet.h>
#include <netinet/in.h>

static std::atomic<bool> g_sigStop{false};
static void onSigInt(int) { g_sigStop.store(true); }

int main(int argc, char* argv[])
{
    BenchOptions opt;
    std::string err;
    if (!parseOptions(argc, argv, opt, err))
    {
        if (!err.empty()) fprintf(stderr, "参数错误：%s\n\n", err.c_str());
        printUsage(argv[0]);
        return 1;
    }

    // 1. 服务器地址
    sockaddr_in srv{};
    srv.sin_family = AF_INET;
    srv.sin_port = htons((uint16_t)opt.port);
    if (inet_pton(AF_INET, opt.ip.c_str(), &srv.sin_addr) != 1)
    {
        fprintf(stderr, "IP 格式不对：%s\n", opt.ip.c_str());
        return 1;
    }

    signal(SIGPIPE, SIG_IGN);
    signal(SIGINT, onSigInt);

    // 2. 每条连接的名字 / 角色
    //    chat：偶数号是发送方(role=1)，发给 i+1 号；奇数号是接收方(role=2)
    //    名字 <prefix>_<id>，密码统一 "p"。第一次跑会注册进 MySQL，
    //    以后再跑注册会回「已存在」→ 状态机接着去登录，同一个账号密码能复用
    std::vector<BenchConn> pool(opt.conns);
    char buf[256];
    for (int i = 0; i < opt.conns; i++)
    {
        BenchConn& c = pool[i];
        c.id = i;
        c.pass = "p";
        if (opt.mode == BenchMode::Smoke)
            snprintf(buf, sizeof(buf), "%s_smoke_%d", opt.prefix.c_str(), (int)getpid());
        else
            snprintf(buf, sizeof(buf), "%s_%d", opt.prefix.c_str(), i);
        c.name = buf;

        if (opt.mode == BenchMode::Chat)
        {
            c.role = (i % 2 == 0) ? 1 : 2;
            if (c.role == 1)
            {
                snprintf(buf, sizeof(buf), "%s_%d", opt.prefix.c_str(), i + 1);
                c.peer = buf;
            }
        }
    }

    Stats stats(opt.threads);
    BenchShared shared;

    // 3. 起 IO 线程：连接按 i % threads 分片，每片一个 epoll
    std::vector<std::unique_ptr<Worker>> workers;
    std::vector<std::thread> threads;
    for (int t = 0; t < opt.threads; t++)
    {
        std::vector<BenchConn*> slice;
        for (int i = t; i < opt.conns; i += opt.threads) slice.push_back(&pool[i]);
        workers.push_back(std::make_unique<Worker>(t, opt, srv, slice, stats, shared));
        threads.emplace_back(&Worker::run, workers.back().get());
    }

    auto tProgram = std::chrono::steady_clock::now();
    double startupSec = 0.0;

    if (opt.mode == BenchMode::Smoke)
    {
        // 单连接全套流程：等它自己走完（worker 收尾后置 stop），或者超时 / Ctrl+C
        while (!g_sigStop.load() && !shared.stop.load())
        {
            if (std::chrono::steady_clock::now() - tProgram >= std::chrono::seconds(opt.waitSec)) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
        shared.t0 = tProgram;
        shared.stop.store(true, std::memory_order_release);
    }
    else
    {
        // 等启动阶段：全 ready / 全 failed / 超时 / Ctrl+C
        while (!g_sigStop.load())
        {
            uint64_t done = shared.ready.load() + shared.failed.load();
            if (done >= (uint64_t)opt.conns) break;
            if (std::chrono::steady_clock::now() - tProgram >= std::chrono::seconds(opt.waitSec)) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
        startupSec = std::chrono::duration<double>(std::chrono::steady_clock::now() - tProgram).count();
        printf("[启动] ready=%llu failed=%llu / %d，用时 %.2f s\n",
               (unsigned long long)shared.ready.load(),
               (unsigned long long)shared.failed.load(),
               opt.conns, startupSec);

        // 有就绪的就放闸计时；全挂了就不放了
        if (!g_sigStop.load() && shared.ready.load() > 0)
        {
            shared.t0 = std::chrono::steady_clock::now();
            shared.start.store(true, std::memory_order_release);
            printf("[开始计时] 持续 %d s...\n", opt.durationSec);
            auto t1 = std::chrono::steady_clock::now();
            while (!g_sigStop.load() &&
                   std::chrono::steady_clock::now() - t1 < std::chrono::seconds(opt.durationSec))
                std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
        shared.stop.store(true, std::memory_order_release);
    }
    if (g_sigStop.load())
    {
        shared.stop.store(true, std::memory_order_release);
        printf("[Ctrl+C] 提前结束\n");
    }

    auto tEnd = std::chrono::steady_clock::now();
    for (auto& th : threads)
        if (th.joinable()) th.join();

    double elapsedSec = std::chrono::duration<double>(tEnd - shared.t0).count();
    if (elapsedSec < 0) elapsedSec = 0;
    stats.report(opt, elapsedSec, startupSec);
    return 0;
}
