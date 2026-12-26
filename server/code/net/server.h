//处理主逻辑：初始化并启动服务器，epoll架构处理客户端请求
//通信的细节都属于网络层
#pragma once
#include"myhead.h"
//#include"threadpool.h"
#define SER_IP "172.17.165.43"
#define SER_PORT 9005
using Clock=std::chrono::steady_clock;
//1024

class threadPool;

struct ServerMsg;

class Server
{
    private:
    //与通信相关
    int sfd;
    sockaddr_in sin;
    socklen_t slen;
    
    //定义一个标志表示是否启动
    std::atomic_bool running;  

    //epoll相关
    int epfd=-1;  //epoll树的句柄(没跑 run() 就是 -1，析构时不能乱 close)
    struct epoll_event ev;
    epoll_event evs[1024]; //定义存储触发事件信息的容器(一次可能有多个事件触发)

    //sockaddr_in cli_sockaddr[1024];  //存储客户端套接字地址，下标表示通信用的套接字，默认值是？
    //映射 fd<--->sockaddr，不应该用数组，动态数组也不合适，原因有三：
    //1. fd随时都有可能删除，是不连续的，vector作为连续内存，可能浪费空间
    //2. 删除复杂度是O(n)
    //3. fd 会复用，vector 无法区分“有效/无效
    /*添加last_active属性，表示上一次客户端发来消息的时间，用于比较时间检查连接是否健康。每连接一个时间戳*/
    struct ConStat  //连接的状态
    {
        sockaddr_in cin;  //对端的地址信息
        Clock::time_point last_active; //对端套接字最后一次发请求的时刻
    };
   
    std::unordered_map<int,ConStat>conStat;
    //很明显，fd可读可写可删，是临界资源，需要保护
    std::mutex mutex;

    void initServer(); //初始化服务器


    //处理依赖倒置的接口(不暴露业务层细节) 
    //作用：通知业务层踢出断开连接的用户
    std::function<void(int)> onPeerDisconnect;
public:
    void setOnPeerDisconnect(std::function<void(int)>func);

    Server();
    ~Server();
    void run(threadPool&pool); //启动服务器(epoll架构)

    //给业务层提供的接口, 广播是网络层的天然职责
   // void broadcast(MSG&msg_struct,int flag); //广播：给所有的客户端发送消息 (默认)
//已移动到业务层，理由：这里的广播是广播给所有连接上的客户端，而不是已经登录的客户端
//强行保留网络层需要关心谁谁谁登录没，不符合单一职责。   而且在聊天室广播和网络层面的广播不是一回事


    // 添加到业务层
    // 其实最好是要给报文消息加一个目的套接字字段，于是就可以单独转发给某个人
    // void MessageForward(MSG&msg_struct);


    //因为涉及到处理粘包和半包，封装一个发送接口(因为不关注发给谁，发什么内容，只管发送本身)
    void sendMsg(int sockfd,const char*buf);
    //接收客户端报文(网络层主线程用)
    void recvMsg(char*buf,int&rd,int&msg_len,int evfd);

    //封装处理服务器主动关闭客户端连接的方法
    void handlePeerDisconnect(int evfd);
    //封装服务器处理顶号断连的方法(不能通知业务层)
    void closeClient(int evfd);

    //封装扫表检查连接是否健康的方法
    void checkCon();
};






