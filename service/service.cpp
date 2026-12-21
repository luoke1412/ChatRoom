// TODO [阶段0→1] 字节流/变长协议: 切非阻塞+ET时, 每变长字段加 4 字节长度头,
//   替换现在的定长 MAX_MSG_SIZE 塞满方式(当前 4 字节总长度头已删)
// TODO [阶段0→2] recv 收包: 非阻塞 fd 下 ret==-1 需区分 EAGAIN(继续收) 与真错误(断连),
//   且非阻塞无阻塞点, do-while 收满循环要改成"收一段就回 epoll_wait"
//   (当前阻塞 fd 下 ret==0=EOF、收满才交任务, 是对的)

#include"service.h"
#include"net/server.h"  //要用到发送消息和广播的接口
#include<vector>


void Service::handleRegister(int sockfd,AuthMsg&msg_struct)
{
    std::string myname(msg_struct.myname);
    std::string passwd(msg_struct.passwd);
    ServerMsg servermsg;
    if(myname=="ALL")
    {
        servermsg.type=ERROR;
        strcpy(servermsg.text,"用户名非法：ALL 是群聊保留字");
        server.sendMsg(sockfd,servermsg.serialize().c_str());
        return;  
    }

    //1.借连接 → 探活 → INSERT（DB 操作收在作用域里，出了作用域连接就还池，别抱着连接去发消息）
    bool ok=false;
    {
        auto mycon=mypool.acquireCon();
        if(mycon==nullptr)
        {
            std::cerr<<"[Service][Register] 从连接池拿不到连接\n";
        }
        else if(!mycon->Ping())
        {
            std::cerr<<"[Service][Register] 借到的连接探活失败\n";
        }
        else
        {
            MySQLDAO mydao(*mycon);
            // created_at 列有 DEFAULT CURRENT_TIMESTAMP，不用自己填（填时间戳字符串格式也不对）
            // TODO 字符串拼接有注入风险，以后换 mysql_real_escape_string / 预处理语句
            std::string sql="INSERT INTO users (name,passwd) VALUES ('"+myname+"','"+passwd+"')";
            ok=mydao.Update(sql);
            // TODO 失败时想区分「用户名已存在(1062)」和别的错，需要 DAO 把 mysql_errno 暴露出来
        }
    }

    //2.回包：成功复用 REGISTER 类型，失败 ERROR
   
    strncpy(servermsg.myname,myname.c_str(),NAME);
    if(ok)
    {
        servermsg.type=REGISTER;
        strcpy(servermsg.text,"注册成功，请登录！");
    }
    else
    {
        servermsg.type=ERROR;
        strcpy(servermsg.text,"注册失败：用户名已存在或服务器繁忙");
    }
    server.sendMsg(sockfd,servermsg.serialize().c_str());
}


void Service::handleLogin(int sockfd,AuthMsg&msg_struct)
{
    std::string myname(msg_struct.myname);
    std::string passwd(msg_struct.passwd);

    //1.查库验密（同样：连接只在作用域里借，查完就还）
    //  查询本身失败(DB 挂了/拿不到连接) 和 查无此人/密码不对 要分开回不同文案
    enum class AuthRes { ok, badCredential, dbError };
    AuthRes res=AuthRes::dbError;
    {
        auto mycon=mypool.acquireCon();
        if(mycon==nullptr)
        {
            std::cerr<<"[Service][Login] 从连接池拿不到连接\n";
        }
        else if(!mycon->Ping())
        {
            std::cerr<<"[Service][Login] 借到的连接探活失败\n";
        }
        else
        {
            MySQLDAO mydao(*mycon);
            // name 是唯一索引，点查；字符串要用单引号括起来
            // TODO 字符串拼接有注入风险，以后换 mysql_real_escape_string / 预处理语句
            std::string sql="SELECT passwd FROM users WHERE name='"+myname+"'";
            resRtr result=mydao.Select(sql);
            if(result==nullptr)
            {
                // mysql_store_result 成功时即使 0 行也会返回非空结果集，
                // 所以 nullptr 只代表查询出错，不是「查无此人」
                res=AuthRes::dbError;
            }
            else
            {
                // 取一行：没行 = 没这个用户，按「用户名或密码错误」回，不泄露名字存不存在
                MYSQL_ROW row=mysql_fetch_row(result.get());
                if(row==nullptr||row[0]==nullptr)
                {
                    res=AuthRes::badCredential;
                }
                else
                {
                    // 密码可能满 128 字节没有 '\0'，按 行数据的真实长度 比，别用 strcmp
                    unsigned long* lens=mysql_fetch_lengths(result.get());
                    std::string dbpasswd(row[0],lens[0]);
                    res=(dbpasswd==passwd)?AuthRes::ok:AuthRes::badCredential;
                }
            }
        }
    }

    if(res!=AuthRes::ok)
    {
        ServerMsg errbuf;
        errbuf.type=ERROR;
        if(res==AuthRes::badCredential)
            strcpy(errbuf.text,"用户名或密码错误");
        else
            strcpy(errbuf.text,"服务器繁忙，请稍后重试");
        server.sendMsg(sockfd,errbuf.serialize().c_str());
        return;
    }

    

    //2.广播
    Broadcast(myname,"进入聊天室");
    //3.锁内写两张表
    {
        std::lock_guard<std::mutex>lock(mutex_cli);
        cliname_fd[myname]=sockfd;
        fd_cliname[sockfd]=myname;
    }

    //4.复用报文类型回复客户
    ServerMsg okmsg(LOGIN,"","","登录成功!");
    server.sendMsg(sockfd,okmsg.serialize().c_str());

    // TODO 离线消息：登录成功后锁外循环 LPOP offline:msg:{myname} 逐条推送
    // TODO Redis 在线态：SET online:user:{myname} + TTL 90s
}
/*
- 登录那一刻，fd → 名字 还没有，只能靠数据库校验 name + password。验过了才写表。
- 登录之后，身份锚在 fd 上。你说的“对得上”是校验；更根治的是服务器填——转发 CHAT 之前，
   把 msg.myname 覆盖成 fd 查出来的真名。客户端写什么都不算数。
   校验是补丁，覆盖是根治。
*/
void Service::handleChat(int sockfd,ChatMsg&msg_struct)
{
      std::string toname(msg_struct.toname);
      std::string text(msg_struct.text);

      //1.锁内一次查完：发送者真名(fd→name) + 接收方 fd(name→fd)，全部拿快照
      std::string myname;      // 空 = 这个 fd 没登录
      int target_fd=-1;        // -1 = 对方不在线
      {
          std::lock_guard<std::mutex>lock(mutex_cli);
          auto it_me=fd_cliname.find(sockfd);
          if(it_me!=fd_cliname.end())
          {
              myname=it_me->second;
              auto it_to=cliname_fd.find(toname);
              if(it_to!=cliname_fd.end()) target_fd=it_to->second;
              
          }
      }

      //2.未登录 → ERROR
      if(myname.empty())
      {
          ServerMsg err_struct;
          err_struct.type=ERROR;
          strcpy(err_struct.text,"未登录，请先登录");
          server.sendMsg(sockfd,err_struct.serialize().c_str());
          return;
      }

      //3.群聊：toname=="ALL" → 广播给所有已登录用户（含发送者自己），不存离线
      //  ALL 要在「找对方 fd」之前分流：否则 target_fd 永远是 -1，会掉进下面的离线分支
      if(toname=="ALL")
      {
          Broadcast(myname,text);
          return;
      }

      //4.私聊转发：接收方认的是 ServerMsg(516)，不是客户端发的 ChatMsg(260)，
      //  所以要重新造一个 ServerMsg，myname 填服务器查出来的真名（客户端写什么都不算数）
      int fd=target_fd;
      if(fd!=-1)
      {
          ServerMsg fwd(CHAT,myname,toname,text);
          server.sendMsg(fd,fwd.serialize().c_str());  // 锁外发送
      }
      else
      {
          // 按设计：对方不在线不是错误，不报 ERROR
          // TODO 离线消息：RPUSH offline:msg:{toname} <ServerMsg 序列化字节> + LTRIM 0 99 + EXPIRE 7天
      }
}

void Service::handleQuit(int sockfd,CtrlMsg&msg_struct)
{
    (void)msg_struct;  // QUIT 只有 type，名字由服务器按 fd 查

    //1.锁内按 fd 查真名
    std::string myname;
    {
        std::lock_guard<std::mutex>lock(mutex_cli);
        auto it=fd_cliname.find(sockfd);
        if(it!=fd_cliname.end()) myname=it->second;
    }
    if(myname.empty())  // 没登录过，没什么可退的
    {
        ServerMsg err;
        err.type=ERROR;
        strcpy(err.text,"未登录");
        server.sendMsg(sockfd,err.serialize().c_str());
        return;
    }

    //2.清内存两张表（TODO 删 Redis 在线态 online:user:{myname}）
    delLoginuser(sockfd);

    //3.复用报文类型回复成功
    ServerMsg okmsg(QUIT,"","","退出成功!");
    server.sendMsg(sockfd,okmsg.serialize().c_str());
    //4.广播 xxx 退出成功（不关 fd：QUIT ≠ 断连）
    Broadcast(myname,"退出聊天室");
    
}



Service::Service(Server&s,ConnectionPool&mypool,ConnectionPool&repool)
:server(s),mypool(mypool),repool(repool){}


Service::~Service(){}


void Service::delLoginuser(int fd)
{
   
  {
    std::lock_guard<std::mutex>lock(mutex_cli);
      if(fd_cliname.find(fd)==fd_cliname.end()) return;
      if(cliname_fd.find(fd_cliname[fd])!=cliname_fd.end())
      cliname_fd.erase(fd_cliname[fd]); 
      fd_cliname.erase(fd);
  }
}


//广播：给所有的在线客户端发送消息
void Service::Broadcast(std::string myname,std::string text) 
{
    ServerMsg msg_struct;
    msg_struct.type=CHAT;
    text=myname+"："+text;   // 加个冒号：不然群聊 "t_alice"+"hi all" 会粘成 "t_alicehi all"
    strncpy(msg_struct.myname,myname.c_str(),NAME);
    strncpy(msg_struct.toname,"ALL",NAME);
    strncpy(msg_struct.text,text.c_str(),TEXT);
   
   
    //先序列化再发
    std::string msg_string=msg_struct.serialize();

    //发送是系统调用很慢，甚至网络不好/缓冲区会阻塞，不要放到锁里面
    std::vector<int>sockfdSet; //提前存储
    {
        std::lock_guard<std::mutex>lock(mutex_cli);

        for(auto&c:fd_cliname)
        {
            //套接字句柄
            sockfdSet.emplace_back(c.first);
            //注意：只发给已经登录进去的用户，保存登录信息的容器在业务层
        }
    } // 锁到这里就放掉，原来的右大括号包住了下面的发送循环，等于拿着锁发网络 IO
    for(int fd:sockfdSet)
    {
        server.sendMsg(fd,msg_string.c_str());
    }
}


void  Service::dispatch(std::string msg_string,int sockfd)
{
    if(msg_string.size()<sizeof(int)) return;

    //先读前 4 字节的 type。注意线上的 type 是大端，不 ntohl 的话
    //比如 REGISTER(1) 读出来是 0x01000000，switch 一个 case 都进不去
    int net_type=0;
    memcpy(&net_type,msg_string.c_str(),sizeof(int));
    int type=ntohl(net_type);

    //按 type 构造对应的客户端报文，各自反序列化后再进业务
    switch(type)
    {

        case REGISTER:
        {
            AuthMsg msg_struct;
            msg_struct.reserialize(msg_string);
            handleRegister(sockfd,msg_struct);
            break;
        }


        case LOGIN:
        {
            AuthMsg msg_struct;
            msg_struct.reserialize(msg_string);
            handleLogin(sockfd,msg_struct);
            break;
        }


        case CHAT:
        {
            ChatMsg msg_struct;
            msg_struct.reserialize(msg_string);
            handleChat(sockfd,msg_struct);
            break;
        }


        case QUIT:
        {
            CtrlMsg msg_struct;
            msg_struct.reserialize(msg_string);
            handleQuit(sockfd,msg_struct);
            break;
        }

        // TODO HEARTBEAT：回 ServerMsg(type=HEARTBEAT) 的 ack + 续 Redis TTL + 更新 last_active

        default:
            std::cout<<"非法消息类型!\n";
            break;

    }
    //不用循环，一次消息就是一个任务，子线程执行完了就进入下一个任务
    //这是由单reactor每次请求都会由主线程接收引起的
}
