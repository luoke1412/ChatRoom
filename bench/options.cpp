#include "options.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>

const char* modeName(BenchMode m)
{
    switch (m)
    {
        case BenchMode::Connect: return "connect";
        case BenchMode::Smoke:   return "smoke";
        case BenchMode::Chat:    return "chat";
    }
    return "?";
}

void printUsage(const char* prog)
{
    printf("用法:\n");
    printf("  %s <ip> <port> [选项]\n", prog);
    printf("选项:\n");
    printf("  --mode connect|smoke|chat  压测模式，默认 smoke\n");
    printf("  --conns N                  连接数（smoke 固定 1；chat 必须为 >=2 的偶数），默认 1\n");
    printf("  --threads T                IO 线程数，默认 4\n");
    printf("  --duration S               放闸后计时秒数，默认 10\n");
    printf("  --ramp R                   每秒建连数，0=不限速，默认 0\n");
    printf("  --rate R                   chat 总发送条/秒，0=尽力发，默认 0\n");
    printf("  --wait S                   等全部就绪的最长秒数，默认 30\n");
    printf("  --prefix P                 账号名前缀，默认 bench\n");
    printf("  --verbose                  多打印一些帧信息\n");
    printf("例子:\n");
    printf("  %s 172.17.165.43 9005 --mode smoke\n", prog);
    printf("  %s 172.17.165.43 9005 --mode connect --conns 10000 --threads 4 --ramp 1000 --duration 10\n", prog);
    printf("  %s 172.17.165.43 9005 --mode chat --conns 200 --threads 4 --rate 5000 --duration 10\n", prog);
}

bool parseOptions(int argc, char* argv[], BenchOptions& opt, std::string& err)
{
    if (argc < 3)
    {
        err = "至少要给 <ip> <port>";
        return false;
    }
    opt.ip = argv[1];
    opt.port = atoi(argv[2]);
    if (opt.port <= 0 || opt.port > 65535)
    {
        err = "端口不合法";
        return false;
    }

    for (int i = 3; i < argc; i++)
    {
        std::string a = argv[i];
        if (a == "--mode" && i + 1 < argc)
        {
            std::string m = argv[++i];
            if (m == "connect")      opt.mode = BenchMode::Connect;
            else if (m == "smoke")   opt.mode = BenchMode::Smoke;
            else if (m == "chat")    opt.mode = BenchMode::Chat;
            else { err = "--mode 只能是 connect|smoke|chat"; return false; }
        }
        else if (a == "--conns" && i + 1 < argc)     opt.conns = atoi(argv[++i]);
        else if (a == "--threads" && i + 1 < argc)   opt.threads = atoi(argv[++i]);
        else if (a == "--duration" && i + 1 < argc)  opt.durationSec = atoi(argv[++i]);
        else if (a == "--ramp" && i + 1 < argc)      opt.ramp = atoi(argv[++i]);
        else if (a == "--rate" && i + 1 < argc)      opt.rate = atoi(argv[++i]);
        else if (a == "--wait" && i + 1 < argc)      opt.waitSec = atoi(argv[++i]);
        else if (a == "--prefix" && i + 1 < argc)    opt.prefix = argv[++i];
        else if (a == "--verbose")                   opt.verbose = true;
        else if (a == "-h" || a == "--help")         { err = ""; return false; }
        else { err = "不认识的参数: " + a; return false; }
    }

    // 兜底纠正 / 校验
    if (opt.conns < 1) { err = "--conns 至少 1"; return false; }
    if (opt.threads < 1) opt.threads = 1;
    if (opt.threads > opt.conns) opt.threads = opt.conns;   // 线程比连接多没意义
    if (opt.mode == BenchMode::Smoke) { opt.conns = 1; opt.threads = 1; }
    if (opt.mode == BenchMode::Chat && (opt.conns < 2 || opt.conns % 2 != 0))
    {
        err = "chat 模式 --conns 必须是 >=2 的偶数（偶数号发、奇数号收）";
        return false;
    }
    if (opt.durationSec < 0) opt.durationSec = 0;
    if (opt.ramp < 0) opt.ramp = 0;
    if (opt.rate < 0) opt.rate = 0;
    if (opt.waitSec < 1) opt.waitSec = 1;
    return true;
}
