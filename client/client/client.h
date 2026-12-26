//网络层：socket 建连 + 非阻塞 + 裸字节发送/接收（不认识 ServerMsg / 516 布局）
//协议层和业务层的"翻译"都交给上层（client/main.cpp 里的业务层 + client/proto/ 的协议层）
#pragma once
#include"myhead.h"
#include<atomic>
#include<functional>
#include<thread>
#include<mutex>

//收线程 90s 没收到任何字节流就判服务器失效，调 onDead
#define HB_TIMEOUT  90

//收到一段完整报文的回调：(长度, 裸字节指针)。业务层拿到自己 reserialize
typedef std::function<void(size_t,const char*)> OnChunk;

class Client
{
private:
    int cfd;
    std::atomic_bool running;
    std::atomic_bool dead;    // 连接失效标志：recv 返回 0/错 时由收线程置位
    std::thread recvThread;

    //发送用的锁：主线程交互发送 + 心跳线程发送共用 cfd
    std::mutex sendLock;

    //半包缓冲：recv 回来的字节流先攒着，凑齐 516 字节才丢给回调
    std::string buf;

    OnChunk onChunk;
    std::function<void()> onDead;

public:
    /**
     * 参数：ip —— 服务器 IP，port —— 服务器端口
     * 返回值：无
     * 函数作用：建 socket、阻塞 connect、转非阻塞；失败抛异常
     */
    Client(std::string ip,int port);

    /**
     * 参数：无
     * 返回值：无
     * 函数作用：关 cfd、join 收线程
     */
    ~Client();

    /**
     * 参数1：cb —— 每收到一段 516 字节的报文就调一次（长度, 裸字节）
     * 参数2：dead —— 连接真断了（recv 返回 0 或错误）时调一次，
     * 网络层自己置 dead 标志，业务层 dead() 能立刻感知，不用等 90s 超时
     * 返回值：无
     * 函数作用：启动接收线程
     */
    void start(OnChunk cb,std::function<void()> dead);

    /**
     * 参数1：bytes —— 要发出去的字节流（业务层组好包传进来）
     * 返回值：无
     * 函数作用：发送（带锁，可能分多次发完；写失败视为连接失效，置 dead 标志）
     */
    void send(const std::string& bytes);

    /**
     * 参数：无
     * 返回值：true=连接已失效（收线程 recv 返回 0/错，或发送失败）
     * 函数作用：给业务层的 dead() 用——断连立即感知，不用等 90s
     */
    bool isDead()const;

private:
    void recvLoop();
};
