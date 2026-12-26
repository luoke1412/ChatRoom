//业务层：认识 ServerMsg，管注册/登录/聊天/心跳/离线消息
//依赖：网络层 Client（发字节、收字节）+ 协议层 myproto.h
//业务层只负责"组包发出去 + 把收到的报文塞队列"，不替调用方判断成败
#pragma once
#include"client/client.h"
#include"proto/myproto.h"
#include<atomic>
#include<mutex>
#include<condition_variable>
#include<vector>
#include<string>
#include<functional>

class Session
{
private:
    Client& net;

    //待打印队列：解好的 ServerMsg（协议层解的，业务/UI 层不再 reserialize）
    std::vector<ServerMsg> pending;
    std::mutex pendingLock;
    std::condition_variable pendingCv;

    //每 30s 发一次心跳
    std::thread hbThread;
    std::atomic_bool running;

    //判死计时：上次收到任何报文的时刻
    std::mutex hbLock;
    std::chrono::steady_clock::time_point lastAny;

public:
    /**
     * 参数1：net —— 已连接的网络层
     * 返回值：无
     * 函数作用：起收线程（回调里 reserialize 成 ServerMsg）+ 起心跳线程
     */
    Session(Client& net);

    ~Session();

    /**
     * 参数1：type —— 要发的认证报文类型（REGISTER=1 / LOGIN=2）
     * 参数2：myname —— 用户名
     * 参数3：passwd —— 密码
     * 返回值：无
     * 函数作用：组 AuthMsg 发出去，回执由调用方通过 nextMsg() 自行读取决策
     */
    void auth(int type,const std::string& myname,const std::string& passwd);

    /**
     * 参数1：toname —— 目标（"ALL" 广播）
     * 参数2：text —— 消息正文
     * 返回值：无
     * 函数作用：发一条 ChatMsg
     */
    void chat(const std::string& toname,const std::string& text);

    /**
     * 参数：无
     * 返回值：无
     * 函数作用：发 QUIT，通知服务端下线
     */
    void quit();

    /**
     * 参数：无
     * 返回值：下一条待打印的 ServerMsg（没有就阻塞 500ms 返回 has=false）
     * 函数作用：UI 线程轮询取解好的消息（不再 reserialize）
     */
    std::pair<ServerMsg,bool> nextMsg();

    /**
     * 参数：无
     * 返回值：true=连接判定失效（网络层 isDead 立刻感知，或 90s 没收到报文）
     * 函数作用：给 UI 层的 chatLoop / printLoop 检查退出用
     */
    bool dead();

private:
    //收线程回调：每凑齐 516 字节就转成 ServerMsg 塞进 pending
    void onChunk(size_t len,const char* raw);
    //心跳线程：每 30s 发一次 CtrlMsg(HEARTBEAT)
    void hbLoop();
};
