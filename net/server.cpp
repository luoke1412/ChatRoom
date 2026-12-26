#include"server.h"
#include"threadpool/threadpool.h"
constexpr int kEpollTimeoutMs=1000;   // 兜底唤醒周期，类型是int
constexpr auto  kScanIt   = std::chrono::milliseconds(1000); //扫表周期，单位是毫秒
constexpr auto  kIdle   = std::chrono::seconds(90);  // 连接判死时间
static Clock::time_point last_scan; //上一次扫表时间点

void Server::initServer()//初始化服务器
{
   //1.创建套接字
    sfd=socket(AF_INET,SOCK_STREAM,0);
    if(sfd==-1) 
    {
        perror("socket error");
        return;
    }

    //设置地址重用，必须在绑定之前
    int reuse=1;
    if(setsockopt(sfd,SOL_SOCKET,SO_REUSEADDR,&reuse,sizeof(reuse))==-1)
    {
        perror("setsockopt erorr");
        return;
    }

    //2.绑定地址
    //sockaddr_in sin;
    sin.sin_family=AF_INET;
    sin.sin_port=htons(SER_PORT);
    sin.sin_addr.s_addr=inet_addr(SER_IP);
    slen=sizeof(sin);
    if(bind(sfd,(const sockaddr*)&sin,slen)==-1)
    {
        perror("bind error");
        return;
    } 


    //3.开启监听
    if(listen(sfd,128)==-1)
    {
        perror("listen error");
        return ;
    }
}
Server::Server()
{
    initServer();
}
Server::~Server()
{
    //关闭之前其实可以给所有客户端发消息先发消息
    if(sfd!=-1) close(sfd);
    if(epfd!=-1) close(epfd);
}
void Server::run(threadPool&pool) //启动服务器(epoll架构)
{
    running=1;
    
    /*************epoll部分**********/
    //epoll树的句柄,创建一棵epoll树
    epfd=epoll_create(1);
    if(epfd==-1)
    {
        perror("epoll_create error");
        return ;
    }

    //创建epoll实例，把其加入到epoll树中
    //struct epoll_event ev;
    ev.events=EPOLLIN;  //检查读事件
    ev.data.fd=sfd;

    epoll_ctl(epfd,EPOLL_CTL_ADD,sfd,&ev); //拷贝，所以ev可复用，直接作为成员属性


    while(running) //但是感觉没啥用
    {
        //阻塞等待事件发生,且返回事件数量
        //int num=epoll_wait(epfd,evs,128,-1);
        int num=epoll_wait(epfd,evs,128,kEpollTimeoutMs);
        if(num==-1)
        {
            perror("epoll_wait error");
            break;
        }
        //说明有事件发生了，遍历容器
        for(int i=0;i<num;i++)
        {
            int evfd=evs[i].data.fd;
            if(evfd==sfd) //说明是连接请求 
            {
                 sockaddr_in cin;
                 socklen_t len=sizeof(cin);
                int newfd=accept(sfd,(sockaddr*)&cin,&len); 
                if(newfd==-1)
                {
                    sleep(1);
                    perror("accept error");
                    break;
                }
                
                {
                    std::lock_guard<std::mutex>lock(mutex);
                    //存储套接字信息
                    conStat.insert({newfd,ConStat{cin,std::chrono::steady_clock::now()}});
                }
                
                

                //把新的套接字注册到epoll树上
                ev.events=EPOLLIN; 
                ev.data.fd=newfd;

                epoll_ctl(epfd,EPOLL_CTL_ADD,newfd,&ev);
            }
            //我当时觉得没用到线程池，是因为没有定义任务，如果客户端是有要处理的耗时长的
            //任务的，让主线程来处理肯定不妥，会拖慢整个处理事件的进度
            //所以这里的做法是把消息+套接字等等信息打包成任务让线程池处理
            
            else{   //处理任务
               
                {
                     std::lock_guard<std::mutex>lock(mutex);
                     conStat[evfd].last_active=Clock::now();
                }
               //1.主线程先接收消息
               //注意：必须在这里就读出类型，避免半包和粘包问题
                char buf[SERVER_MSG_SIZE];
                int rd=0; //>0:当前读的字节数
                int msg_len=0;  //客户端报文长度
                recvMsg(buf,rd,msg_len,evfd);
                //2.然后添加到任务队列里面(注意把文件描述符传进去)
                //if(ret!=0&&ret!=-1)pool.addTask(evfd,buf);   !!!!危险，这个数组是在网络层栈内存里啊
                //注意先判 msg_len>0 再构造 string：收包失败时 msg_len==-1，
                //会变成 string(buf,(size_t)-1) 去申请一块天文数字的内存
                if(msg_len>0)
                {
                    std::string msg_string(buf,msg_len); //内部字符数组是堆内存
                    pool.addTask(evfd,std::move(msg_string));
                }
            }
        }

        //比较上一次的扫表时间决定是否扫表
        if(Clock::now()-last_scan>=kScanIt)
        {
            checkCon();
            last_scan=Clock::now(); // 扫完要记账，不然每轮醒来都重扫一遍
        }
    }
}

/*   已经移到业务层
void Server::broadcast(MSG&msg_struct,int flag) //广播：给所有的客户端发送消息
*/


 void Server::sendMsg(int sockfd,const char*buf)
{
    int ret=0;
    do
    {
        ret+=send(sockfd,buf+ret,SERVER_MSG_SIZE-ret,MSG_NOSIGNAL);
        if(ret==-1)
        {
            perror("send error");
            break;
        }
    }while(ret!=SERVER_MSG_SIZE);
}

void Server::recvMsg(char*buf,int&rd,int&msg_len,int evfd)
{

    do
    {
        if(msg_len>0) //读其他部分
        {
            int ret=recv(evfd,buf+rd,msg_len-rd,0);
            if(ret==0) //这是在接收缓冲区收到了EOF，说明断开了(很有可能报文还没传完客户端就宕机了)
            {
                handlePeerDisconnect(evfd);
                msg_len=-1;
                return ;
            }
            else if(ret==-1)
            {
                perror("recv error");
                handlePeerDisconnect(evfd);
                 msg_len=-1;
                return ;
            }
            rd+=ret;
        }
        else //读类型
        {
            int ret=recv(evfd,buf+rd,sizeof(int)-rd,0);
            if(ret==0) //这是在接收缓冲区收到了EOF，说明断开了
            {
                handlePeerDisconnect(evfd);
                msg_len=-1;
                return ;
            }
            else if(ret==-1)
            {
                perror("recv error");
                handlePeerDisconnect(evfd);
                msg_len=-1;
                return ;
            }

            rd+=ret;
            if(rd==sizeof(int))
            {
                int net_type=0;
                memcpy(&net_type,buf,sizeof(int));
                msg_len=clientMsgLen(ntohl(net_type));
                if(msg_len==-1) //非法报文，断连
                {
                    handlePeerDisconnect(evfd);
                    return;
                }
            }
        }
    } while (rd!=msg_len);
}


 void Server::handlePeerDisconnect(int evfd)
 {
    //先把epoll树注册的给删掉
    epoll_ctl(epfd,EPOLL_CTL_DEL,evfd,&ev);
    printf("[%d]节点销毁",evfd);

    {
        std::lock_guard<std::mutex>lock(mutex);
        conStat.erase(evfd); // 删除客户端套接字
    }
    //删除业务层维护的登录表
    onPeerDisconnect(evfd);
    
    close(evfd);
 } 

 void Server::closeClient(int evfd)
 {
     //先把epoll树注册的给删掉
    epoll_ctl(epfd,EPOLL_CTL_DEL,evfd,&ev);
    printf("[%d]节点销毁",evfd);

    {
        std::lock_guard<std::mutex>lock(mutex);
        conStat.erase(evfd); // 删除客户端套接字
    }
    close(evfd);
 }

 void Server::setOnPeerDisconnect(std::function<void(int)>func)
 {
    onPeerDisconnect=func;
 }


  void Server::checkCon()
  {
     //存储待删除的套接字
     std::vector<int>clearCon;
    {
        std::unique_lock<std::mutex>lock(mutex);
        auto it=conStat.begin();
        while(it!=conStat.end())
        {
            if(Clock::now()-it->second.last_active>kIdle)
            {
                // epoll_ctl(epfd,EPOLL_CTL_DEL,c.first,&ev);
                // printf("[%d]节点销毁",c.first);  别在锁里做
                clearCon.push_back(it->first); 
                it=conStat.erase(it); //迭代器失效
            }
            else it++;
        }
    }
    for(auto&evfd:clearCon)
    {
            //先把epoll树注册的给删掉
        epoll_ctl(epfd,EPOLL_CTL_DEL,evfd,&ev);
        printf("[%d]节点销毁",evfd);
            //删除业务层维护的登录表
        onPeerDisconnect(evfd);
        
        close(evfd);
    }
   
  }