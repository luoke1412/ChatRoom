#include"session.h"
#include<chrono>
#include<utility>

Session::Session(Client& net):net(net),running(true),lastAny(std::chrono::steady_clock::now())
{
    //收线程：网络层吐裸字节 → onChunk reserialize 成 ServerMsg → 塞 pending
    //reserialize 只在这里出现一次，业务/UI 层拿现成的
    //失效传播不走回调：网络层断连自己置 isDead()，Session::dead() 轮询感知，
    //onDead 回调留空（不需要它）
    net.start([this](size_t len,const char* raw){ onChunk(len,raw); },
              []{/* 失效走 isDead() 轮询，不用回调 */});

    //心跳线程
    hbThread=std::thread(&Session::hbLoop,this);
}

Session::~Session()
{
    running=false;
    pendingCv.notify_all();
    if(hbThread.joinable())
    {
        hbThread.join();
    }
}

void Session::onChunk(size_t len,const char* raw)
{
    //唯一的 reserialize：裸字节 → ServerMsg（协议层的活，收进业务层的收包回调）
    //业务层只负责"把收到的报文交给 UI 层"，不替调用方判断成败
    ServerMsg sm;
    sm.reserialize(std::string(raw,len));

    //记 lastAny（供心跳线程判 90s 失效）
    {
        std::lock_guard<std::mutex>lk(hbLock);
        lastAny=std::chrono::steady_clock::now();
    }

    //解好的 ServerMsg 进队列（UI 层不再 reserialize）
    {
        std::lock_guard<std::mutex>lk(pendingLock);
        pending.push_back(sm);
    }
    pendingCv.notify_one();
}

void Session::auth(int type,const std::string& myname,const std::string& passwd)
{
    AuthMsg am(type,myname,passwd);
    net.send(am.serialize());
}

void Session::chat(const std::string& toname,const std::string& text)
{
    ChatMsg cm(CHAT,toname,text);
    net.send(cm.serialize());
}

void Session::quit()
{
    CtrlMsg cm(QUIT);
    net.send(cm.serialize());
}

std::pair<ServerMsg,bool> Session::nextMsg()
{
    std::unique_lock<std::mutex>lk(pendingLock);
    pendingCv.wait_for(lk,std::chrono::milliseconds(500),
        [this]{ return !pending.empty()||!running.load(); });
    if(pending.empty())
    {
        return {ServerMsg(),false};
    }
    ServerMsg out=pending.front();
    pending.erase(pending.begin());
    return {out,true};
}

bool Session::dead()
{
    //两种失效：1) 网络层报告连接真断了（recv 返回 0/错，立刻感知）
    //          2) 90s 没收到任何报文（收线程内自己超时，lastAny 卡住）
    if(net.isDead())return true;
    std::lock_guard<std::mutex>lk(hbLock);
    return std::chrono::steady_clock::now()-lastAny>std::chrono::seconds(90);
}

void Session::hbLoop()
{
    using Clock=std::chrono::steady_clock;
    auto lastHb=Clock::now();
    while(running.load())
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(500));

        //每 30s 发一次心跳
        if(Clock::now()-lastHb>=std::chrono::seconds(30))
        {
            lastHb=Clock::now();
            CtrlMsg cm(HEARTBEAT);
            net.send(cm.serialize());
        }
    }
}
