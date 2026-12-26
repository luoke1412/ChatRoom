#include"client.h"

static int setNonBlock(int fd)
{
    int opt=fcntl(fd,F_GETFL,0);
    if(opt<0)return -1;
    return fcntl(fd,F_SETFL,opt|O_NONBLOCK);
}

Client::Client(std::string ip,int port):dead(false)
{
    cfd=socket(AF_INET,SOCK_STREAM,0);
    if(cfd==-1)
    {
        perror("socket error");
        throw std::runtime_error("socket error");
    }

    //先阻塞 connect 等它连上（服务端 accept 很快），连上后再转非阻塞
    sockaddr_in sin;
    memset(&sin,0,sizeof(sin));
    sin.sin_family=AF_INET;
    sin.sin_port=htons(port);
    if(inet_pton(AF_INET,ip.c_str(),&sin.sin_addr)!=1)
    {
        close(cfd);
        cfd=-1;
        throw std::runtime_error("inet_pton error: "+ip);
    }

    int ret=connect(cfd,(const sockaddr*)&sin,sizeof(sin));
    if(ret==-1)
    {
        perror("connect error");
        close(cfd);
        cfd=-1;
        throw std::runtime_error("connect error to "+ip);
    }

    //转非阻塞：recv 循环里靠 EAGAIN 判"没数据"
    if(setNonBlock(cfd)==-1)
    {
        perror("fcntl error");
        close(cfd);
        cfd=-1;
        throw std::runtime_error("fcntl error");
    }
    running=true;
}

Client::~Client()
{
    running=false;
    if(recvThread.joinable())
    {
        recvThread.join();
    }
    if(cfd!=-1)
    {
        close(cfd);
    }
}

void Client::start(OnChunk cb,std::function<void()> dead)
{
    onChunk=std::move(cb);
    onDead=std::move(dead);
    recvThread=std::thread(&Client::recvLoop,this);
}

void Client::recvLoop()
{
    using Clock=std::chrono::steady_clock;
    auto lastAny=Clock::now();   //最后一次收到任何报文的时刻（判死用）

    char rbuf[4096];
    while(running.load())
    {
        int rd=recv(cfd,rbuf,sizeof(rbuf),0);
        if(rd<0)
        {
            if(errno==EAGAIN||errno==EWOULDBLOCK)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(100));

                //判死：90s 没收到任何字节流（收线程内自己超时）
                if(Clock::now()-lastAny>=std::chrono::seconds(HB_TIMEOUT))
                {
                    dead=true;
                    if(onDead)onDead();
                    return;
                }
                continue;
            }
            //其他错误：连接断了，立刻置位，不等 90s
            dead=true;
            if(onDead)onDead();
            return;
        }
        if(rd==0)
        {
            //对端主动关闭，立刻置位
            dead=true;
            if(onDead)onDead();
            return;
        }

        lastAny=Clock::now();
        buf.append(rbuf,rd);

        //定长 516 字节一条，凑齐就丢给业务层
        const size_t MSG_LEN=516;
        while(buf.size()>=MSG_LEN)
        {
            if(onChunk)onChunk(MSG_LEN,buf.data());
            buf.erase(0,MSG_LEN);
        }
    }
}

void Client::send(const std::string& bytes)
{
    std::lock_guard<std::mutex>lk(sendLock);
    if(cfd==-1||dead.load())return;
    size_t total=0;
    int ret=0;
    do
    {
        ret=::send(cfd,bytes.data()+total,bytes.size()-total,0);
        if(ret<0)
        {
            if(errno==EAGAIN||errno==EWOULDBLOCK)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
                continue;
            }
            //其他错误：连接断了，置 dead 标志（业务层 dead() 立刻感知）
            dead=true;
            cfd=-1;
            running=false;
            return;
        }
        total+=ret;
    }while(total<bytes.size());
}

bool Client::isDead()const
{
    return dead.load();
}
