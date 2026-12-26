#include"ui.h"
#include<cstdio>
#include<cstring>
#include<cerrno>
#include<strings.h>   // strcasecmp：消息类型大小写不敏感
#include<poll.h>       // poll：等键盘输入时顺便盯 biz.dead()
#include<unistd.h>     // read

//去掉尾部空白（空格 / \t / \r / \n）：服务端定长字段可能补了空格，别把一百多个空格打到屏幕上
static std::string trimRight(const char* s)
{
    std::string out(s?s:"");
    while(!out.empty())
    {
        char c=out.back();
        if(c==' '||c=='\t'||c=='\r'||c=='\n')out.pop_back();
        else break;
    }
    return out;
}

bool UI::run()
{
    while(true)
    {
        //登录 UI（循环：注册成功要重新登录，所以是个 loop，不是走一次就进聊天室）
        //登录阶段只有 loginFlow 在消费 pending 队列，打印线程还没起——避免两条线抢同一条队列
        if(!loginFlow())
        {
            running=false;
            return true;
        }

        //登录成功后才起后台打印线程（轮询 nextMsg 打印聊天流）
        running=true;
        std::thread printer(&UI::printLoop,this);

        //聊天 UI
        chatLoop();

        running=false;
        printer.join();

        //连接断了(顶号 / 服务器关闭 / 心跳超时) → 回不去登录界面，直接退出
        if(biz.dead())
        {
            std::lock_guard<std::mutex> lk(outLock);
            printf("\n[网络层] 连接已断开，退出\n");
            return true;
        }
        //用户 quit → 回到注册/登录界面，继续下一轮
    }
}

bool UI::loginFlow()
{
    char myname[129]={0};
    char passwd[129]={0};

    while(true)
    {
        int choice=0;
        printf("\n请选择：1.注册  2.登录  0.退出\n");
        if(scanf("%d",&choice)!=1)break;
        if(choice==0)break;
        if(choice!=1&&choice!=2){printf("选择无效\n");continue;}

        printf("用户名：");
        if(scanf("%s",myname)!=1)break;
        printf("密码：");
        if(scanf("%s",passwd)!=1)break;

        int t=(choice==1)?REGISTER:LOGIN;
        printf("已发送，等待服务端确认…\n");
        biz.auth(t,myname,passwd);

        //等回执：从 nextMsg 里读，直到拿到 REGISTER/LOGIN/ERROR 类型
        //（CHAT / HEARTBEAT 等别的报文可能夹在中间，跳过）
        int got=0;
        using Clock=std::chrono::steady_clock;
        auto start=Clock::now();
        while(got==0)
        {
            auto [sm,has]=biz.nextMsg();
            if(!has)
            {
                if(Clock::now()-start>std::chrono::seconds(10))
                {
                    printf("等待回执超时（10s），重新选择\n");
                    break;
                }
                if(biz.dead())
                {
                    printf("连接已失效，退出\n");
                    return false;
                }
                continue;
            }
            //只认回执类报文，聊天流 / 心跳跳过（让 printLoop 处理展示）
            if(sm.type==REGISTER||sm.type==LOGIN||sm.type==ERROR)
            {
                got=sm.type;
                //A 方案：回执类由 loginFlow 自己打印（printLoop 不碰认证类）
                printf("\n[%s] %s: %s\n",sm.timestamp,sm.myname,sm.text);
            }
        }

        if(got==0)continue; // 超时，回菜单重试

        //按 type 决策：REGISTER 成功 → 没登录，提示重新登录；LOGIN 成功 → 进聊天室
        if(got==REGISTER)
        {
            //服务端回的 REGISTER 型 text="注册成功，请登录"（上面已打印）
            printf("\n注册成功，请重新选择 2 登录\n");
            continue; // 回菜单，让用户再走登录
        }
        else if(got==LOGIN)
        {
            //服务端回的 LOGIN 型 text="登录成功!"（上面已打印）
            printf("\n登录成功，进入聊天室\n");
            return true; // 进聊天室
        }
        else // got==ERROR
        {
            //服务端回的 ERROR 型 text=失败原因（上面已打印）
            printf("\n认证失败，重新选择\n");
            continue; // 回菜单重试
        }
    }
    return false;
}

void UI::printPrompt()
{
    printf("%s",curPrompt.c_str());
}

bool UI::readLine(char* out,size_t size)
{
    while(true)
    {
        //缓冲里已经有一整行 → 直接取
        size_t nl=inBuf.find('\n');
        if(nl!=std::string::npos)
        {
            std::string line=inBuf.substr(0,nl);
            inBuf.erase(0,nl+1);
            if(!line.empty()&&line.back()=='\r')line.pop_back();
            if(line.size()>size-1)line.resize(size-1);
            memcpy(out,line.data(),line.size());
            out[line.size()]=0;
            return true;
        }

        //没有整行：连接断了就不等了（等键盘输入的线程立刻退出）
        if(biz.dead())return false;

        //等 200ms 看有没有键盘输入；超时回去再看一眼 biz.dead()
        struct pollfd pfd;
        pfd.fd=0;
        pfd.events=POLLIN;
        pfd.revents=0;
        int r=poll(&pfd,1,200);
        if(r<0)
        {
            if(errno==EINTR)continue;
            return false;
        }
        if(r==0)continue;
        if(pfd.revents&(POLLERR|POLLHUP|POLLNVAL))return false;
        if(pfd.revents&POLLIN)
        {
            char tmp[512];
            ssize_t n=::read(0,tmp,sizeof(tmp));
            if(n>0)inBuf.append(tmp,(size_t)n);
            else if(n==0)return false;          // EOF
            else if(errno!=EINTR)return false;
        }
    }
}

void UI::chatLoop()
{
    quitAck=false;

    //进聊天室先把用法打出来，不然用户不知道能发啥
    {
        std::lock_guard<std::mutex> lk(outLock);
        printf("\n—— 聊天室 ——\n");
        printf("  按提示依次填写报文字段：消息类型 -> 接收人 -> 内容\n");
        printf("  消息类型：chat(大小写均可) / quit\n");
        printf("  接收人：ALL=广播，填用户名=私聊\n");
        printf("  内容：输入一行后回车发送(最多 %d 字节，报文里固定占 %d 字节)\n",TEXT,TEXT);
    }

    char typ[64]={0};
    char toname[NAME+1]={0};
    char content[1024]={0};

    while(true)
    {
        //1) 消息类型
        {
            std::lock_guard<std::mutex> lk(outLock);
            curPrompt="输入消息类型(chat/quit): ";
            printPrompt();
            fflush(stdout);
        }
        if(!readLine(typ,sizeof(typ)))break;
        if(typ[0]=='\0')continue;   // 空行重问

        if(strcasecmp(typ,"quit")==0)
        {
            biz.quit();
            //等服务端 QUIT 回执（printLoop 打完回执会置 quitAck），最多等 1s
            for(int i=0;i<20&&!quitAck.load();i++)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
            }
            std::lock_guard<std::mutex> lk(outLock);
            printf("已通知服务器退出，再见\n");
            break;
        }
        if(strcasecmp(typ,"chat")!=0)
        {
            std::lock_guard<std::mutex> lk(outLock);
            printf("不认识的消息类型：%s（只认 chat / quit）\n",typ);
            continue;
        }

        //2) 接收人
        {
            std::lock_guard<std::mutex> lk(outLock);
            curPrompt="接收人(ALL=广播): ";
            printPrompt();
            fflush(stdout);
        }
        if(!readLine(toname,sizeof(toname)))break;
        if(toname[0]=='\0')
        {
            std::lock_guard<std::mutex> lk(outLock);
            printf("接收人不能为空，重新输入\n");
            continue;
        }

        //3) 内容：读一行，协议层自己按定长 128 字节补零发出去（不足 128 也能发）
        {
            std::lock_guard<std::mutex> lk(outLock);
            curPrompt="内容(回车发送): ";
            printPrompt();
            fflush(stdout);
        }
        if(!readLine(content,sizeof(content)))break;
        if(strlen(content)>TEXT)
        {
            std::lock_guard<std::mutex> lk(outLock);
            printf("正文超过 %d 字节，只发送前 %d 字节\n",TEXT,TEXT);
            content[TEXT]=0;
        }
        biz.chat(toname,content);
    }
}

void UI::printLoop()
{
    //UI 层拿的是 Session 解好的 ServerMsg，只管展示，不再 reserialize
    while(running.load())
    {
        auto [sm,has]=biz.nextMsg();
        if(!has)
        {
            //断连由主线程的 readLine 发现，退出消息统一在 run() 里打（这里静默收工）
            if(biz.dead())break;
            continue;
        }

        std::lock_guard<std::mutex> lk(outLock);
        bool needPrompt=false;  // 这条占了一行，要把主线程当前提示补回来
        switch(sm.type)
        {
            case REGISTER:
            case LOGIN:
                //认证回执由 loginFlow 处理（登录成功后已在 loginFlow 里消费掉），
                //这里兜底：万一漏过来也不重复打印
                break;
            case CHAT:
                //客户端不需要关心广播还是私聊：只展示 时间 / 发送人 / 正文
                //正文尾部空白去掉（定长字段补的空格不往屏幕上打）
                printf("\nrecv> 发送时间:%s 发送人:%s 正文:%s\n",
                       sm.timestamp,sm.myname,trimRight(sm.text).c_str());
                needPrompt=true;
                break;
            case QUIT:
                //QUIT 型是给本人的回执（myname 空，text="退出成功!"）；
                //"xxx：退出聊天室"那个广播是 CHAT 型，走上面 CHAT 分支
                printf("\nrecv> [%s] %s\n",sm.timestamp,sm.text);
                quitAck=true;   // 通知 chatLoop：QUIT 回执打出来了，可以回登录界面了
                break;
            case ERROR:
                printf("\nrecv> [ERROR] %s: %s\n",sm.myname,sm.text);
                needPrompt=true;
                break;
            case HEARTBEAT:
                break;
            default:
                printf("\nrecv> [未知类型 %d] %s\n",sm.type,sm.text);
                needPrompt=true;
        }
        //主线程还在等键盘输入，补打提示符（靠 outLock 跟主线程的输出串行）
        if(needPrompt&&running.load())
        {
            printPrompt();
            fflush(stdout);
        }
        fflush(stdout);
    }
}
