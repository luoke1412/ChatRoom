//UI 层：只负责读键盘、打印，调用 Session 的业务方法
//不认识网络层（Client）；协议层（ServerMsg 解析）只在 printLoop 里用一次，
//这是刻意的：UI 层需要把 raw 字节展示给人看，必须认识报文。
//业务层（Session）已经把"收到什么"抽象成 nextMsg()，UI 只管"怎么显示"
#pragma once
#include"session/session.h"
#include<atomic>
#include<thread>
#include<string>
#include<mutex>

class UI
{
private:
    Session& biz;
    std::atomic_bool running;   // 控制后台打印线程的退出
    std::mutex outLock;         // 保护 stdout：主线程打提示 / 打印线程打 recv，两条线别交错
    std::string curPrompt;      // 当前正在等的输入提示（受 outLock 保护），打印线程用它补打
    std::string inBuf;          // chatLoop 的行缓冲：poll + read 自己读 stdin，断连时不会卡死
    std::atomic_bool quitAck;   // printLoop 收到 QUIT 回执置 true，chatLoop 等它（退出前给回执留时间）

public:
    UI(Session& biz):biz(biz),running(true),quitAck(false)
    {}

    /**
     * 参数：无
     * 返回值：true=用户要退出（quit），false=连接失效要重连
     * 函数作用：主交互循环
     */
    bool run();

private:
    //注册/登录 UI，成功才返回 true
    bool loginFlow();
    //聊天 UI
    void chatLoop();
    //后台线程：轮询 nextMsg 打印收到的消息
    void printLoop();
    //打印当前输入提示 curPrompt（调用方须已持有 outLock，打完自己 fflush）
    void printPrompt();
    /**
     * 参数1：out —— 存读到的这一行（去掉行尾 \n，超长截断）
     * 参数2：size —— out 的缓冲区大小（含结尾 \0）
     * 返回值：true=读到一行；false=输入结束(EOF)或连接已断
     * 函数作用：用 poll + read 从 stdin 读一行；每 200ms 醒一次看 biz.dead()，
     *          这样连接一断主线程立刻退出，不会卡死在等键盘输入上
     */
    bool readLine(char* out,size_t size);
};
