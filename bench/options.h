#pragma once
#include "myhead.h"

// 压测模式（对应场景编号见 README）：
//   CONNECT  S1 连接容量：只建连不登录
//   SMOKE    S0 冒烟：1 条连接走全套 注册→登录→私聊自己→心跳→退出
//   CHAT     S4 聊天转发：注册→登录→成对私聊（偶数号发、奇数号收）
enum class BenchMode
{
    Connect,
    Smoke,
    Chat
};

// 命令行选项。全部有默认值，只有 ip / port 是必须给的
struct BenchOptions
{
    std::string ip = "172.17.165.43";
    int port = 9005;
    BenchMode mode = BenchMode::Smoke;

    int conns = 1;         // 总连接数（SMOKE 固定 1；CHAT 必须 >=2 的偶数）
    int threads = 4;       // IO 线程数（不是连接数：1 个线程管几千条连接）
    int durationSec = 10;  // 放闸后计时多少秒
    int ramp = 0;          // 每秒建多少条连接；0 = 不限速（全部立刻发起）
    int rate = 0;          // CHAT 发送总速率(条/秒)；0 = 能发多快发多快
    int waitSec = 30;      // 等全部就绪的最长秒数（等不到也继续/收场）
    std::string prefix = "bench"; // 账号名前缀，账号叫 <prefix>_<id>
    bool verbose = false;
};

// 模式名 -> 字符串（打印报告用）
const char* modeName(BenchMode m);

// 解析命令行；失败返回 false，原因写进 err
bool parseOptions(int argc, char* argv[], BenchOptions& opt, std::string& err);

// 打印用法
void printUsage(const char* prog);
