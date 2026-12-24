// TODO [阶段0→1] 字节流/变长协议: 切非阻塞+ET时, 每变长字段加 4 字节长度头,
//   替换现在的定长 MAX_MSG_SIZE 塞满方式(当前 4 字节总长度头已删)
// TODO [阶段0→2] recv 收包: 非阻塞 fd 下 ret==-1 需区分 EAGAIN(继续收) 与真错误(断连),
//   且非阻塞无阻塞点, do-while 收满循环要改成"收一段就回 epoll_wait"
//   (当前阻塞 fd 下 ret==0=EOF、收满才交任务, 是对的)

#include"service.h"
#include"net/server.h"  //要用到发送消息和广播的接口
#include<vector>
#include<mysql/mysqld_error.h>  //ER_DUP_ENTRY(1062)：唯一键冲突


void Service::handleRegister(int sockfd,AuthMsg&msg_struct)
{
    std::string myname(msg_struct.myname);
    std::string passwd(msg_struct.passwd);
    ServerMsg servermsg;
    //0.查数据库前校验：用户名/密码是否为空，用户名是否为ALL,是否已登录，注册在插入时校验

    if(myname.empty()||passwd.empty())
    {
        if(myname.empty()) sendErrorMsg(sockfd,"用户名不能为空");
        else if(passwd.empty())   sendErrorMsg(sockfd,"密码不能为空");
         return;
    }

    else if(myname=="ALL")
    {
        sendErrorMsg(sockfd,"用户名非法：ALL 是群聊保留字");
        return;
    }

    // 「已登录」按 fd 查 fd_cliname：这个连接已经登录过就不能再注册(设计 §3.2)
    //按名字查 cliname_fd不妥，可能会导致一个连接注册多个用户，不安全
    bool fd_logged=false;
    {
            std::lock_guard<std::mutex>lock(mtx);
            fd_logged=(fd_cliname.find(sockfd)!=fd_cliname.end());
    }
    if(fd_logged)
    {
            sendErrorMsg(sockfd,"已登录，不能再注册");
            return;
    }

    //1.借连接 → 探活 → INSERT（DB 操作收在作用域里，出了作用域连接就还池，别抱着连接去发消息）
    bool ok=false;
    unsigned int err_no=0;  // 失败时 DAO 给的最后错误码；出作用域还要用，所以声明在外面
    {
        auto mycon=mypool.acquireCon();
        if(mycon==nullptr)
        {
            std::cerr<<"[Service][Register] 从mysql连接池拿不到连接\n";
        }
        else if(!mycon->Ping())
        {
            std::cerr<<"[Service][Register] 借到的mysql连接探活失败\n";
        }
        else
        {
            MySQLDAO mydao(*mycon);
            // created_at 列有 DEFAULT CURRENT_TIMESTAMP，不用自己填（填时间戳字符串格式也不对）
            // 预处理语句：? 只是占位，值单独传——引号/反斜杠都只是普通字符，没有注入这回事
            ok=mydao.Update("INSERT INTO users (name,passwd) VALUES (?,?)",{myname,passwd});
            // 失败后马上取错误码：这之后连接归还/被借走，同一个句柄上的错误码就不可靠了
            if(!ok) err_no=mydao.LastErrno();
        }
    }

    //2.回包：成功复用 REGISTER 类型，失败 ERROR

    strncpy(servermsg.myname,myname.c_str(),NAME);
    if(ok)
    {
        servermsg.type=REGISTER;
        strcpy(servermsg.text,"注册成功，请登录！");
    }
    else if(err_no==ER_DUP_ENTRY)
    {
        servermsg.type=ERROR;
        strcpy(servermsg.text,"注册失败：用户名已存在");
    }
    else
    {
        servermsg.type=ERROR;
        strcpy(servermsg.text,"注册失败：服务器繁忙，请稍后重试");
    }
    server.sendMsg(sockfd,servermsg.serialize().c_str());
}


void Service::handleLogin(int sockfd,AuthMsg&msg_struct)
{
    std::string myname(msg_struct.myname);
    std::string passwd(msg_struct.passwd);

    //0.先校验这些东西：用户名/密码是否为空是否重复登录
    if(myname.empty()||passwd.empty())
    {
        if(myname.empty()) sendErrorMsg(sockfd,"用户名不能为空");
        else if(passwd.empty())   sendErrorMsg(sockfd,"密码不能为空");
         return;
    }

    // 「已登录」按 fd 查 fd_cliname(设计 §3.3)：这个连接已经登录过 → 换名字再登也不行
    //避免一个连接占着多个登录的用户，其他用户就会变成幽灵(在登陆状态但是找不到它，因为fd_cliname哈希表被覆盖)
    // 名字已被别的连接占着 → 设计定的是顶号(§5)；顶号还没接，先「拒绝」占位
    bool fd_logged=false;
    {
        std::lock_guard<std::mutex>lock(mtx);
        fd_logged=(fd_cliname.find(sockfd)!=fd_cliname.end());
    }
    if(fd_logged)
    {
       sendErrorMsg(sockfd,"已登录，请勿重复登录");
         return;
    }

    //1.查库验密（同样：连接只在作用域里借，查完就还）
    //  查询本身失败(DB 挂了/拿不到连接) 和 查无此人/密码不对 要分开回不同文案
    enum class AuthRes { ok, badCredential, dbError };
    AuthRes res=AuthRes::dbError;
    {
        auto mycon=mypool.acquireCon();
        if(mycon==nullptr)
        {
            std::cerr<<"[Service][Login] 从mysql连接池拿不到连接\n";
        }
        else if(!mycon->Ping())
        {
            std::cerr<<"[Service][Login] 借到的mysql连接探活失败\n";
        }
        else
        {
            MySQLDAO mydao(*mycon);
            // name 是唯一索引，点查。预处理语句：? 只是占位，值单独传
            auto rows=mydao.Select("SELECT passwd FROM users WHERE name=?",{myname});
            if(!rows)
            {
                // nullopt = 查询本身出错(连接坏/SQL 错)；
                // 0 行是「有值但 empty」，不是出错
                res=AuthRes::dbError;
            }
            else if(rows->empty()||(*rows)[0].empty())
            {
                // 没这个人 → 和密码错同一个文案，不泄露名字存不存在
                res=AuthRes::badCredential;
            }
            else
            {
                // DAO 按真实字节长度取出来的 std::string，直接 == 比就行(不用 strcmp)
                res=((*rows)[0][0]==passwd)?AuthRes::ok:AuthRes::badCredential;
            }
        }
    }

    if(res!=AuthRes::ok)
    {
        if(res==AuthRes::badCredential)
            sendErrorMsg(sockfd,"用户名或密码错误");
        else
           sendErrorMsg(sockfd,"服务器繁忙，请稍后重试");
        return;
    }

   
    //2.锁内写三张表
    int oldfd=-1;
    {
        //锁内获取旧fd，删表，覆盖，锁外判断是否断连
        std::lock_guard<std::mutex>lock(mtx);
        if(cliname_fd.find(myname)!=cliname_fd.end())
        {
            oldfd=cliname_fd[myname];
            fd_cliname.erase(oldfd);
        }
        cliname_fd[myname]=sockfd;
        fd_cliname[sockfd]=myname;

        //更新续期时刻表
        last_Renewal[myname]=Clock::now();
        
    }
      
    //3.复用报文类型回复客户
    ServerMsg okmsg(LOGIN,"","","登录成功!");
    server.sendMsg(sockfd,okmsg.serialize().c_str());

     //4.广播/处理旧连接
    if(oldfd==-1)Broadcast(myname,"进入聊天室");
    else 
    {
        sendErrorMsg(oldfd,"账号在其他地方登录");
        server.closeClient(oldfd);
    }

    /***************redis离线消息和在线态******************** */
     
    auto recon=repool.acquireCon();
    if(recon==nullptr)
    {
        std::cerr<<"[Service][Login] 从连接池拿不到redis连接\n";

    }
    else if(!recon->Ping())
    {
        std::cerr<<"[Service][Login] 借到的redis连接探活失败\n";
    }
    
    else
    {
        RedisDAO redao(*recon);

        // 5.Redis 在线态：服务器宕机后重启，哈希表内存会丢失，但是可以从reids中找到登录态
        //内容： SET online:user:{myname} + TTL 90s
        std::string key="online:user:"+myname;
        if(!redao.Set(key,"1",ttl_sec))
        {
            std::cerr<<"redis Set error\n";
        }

        // 6. 接受离线消息：登录成功后锁外循环 LPOP offline:msg:{myname} 逐条推送，最多100条
        key="offline:msg:"+myname;
        std::string value;
       
        redao.LTrim(key,-100,-1);
        for(int i=0;i<100;i++)
        {
            if(!redao.LPop(key,value)) break;
            if(value.size()==SERVER_MSG_SIZE)server.sendMsg(sockfd,value.c_str());
            else std::cerr<<"value.size() error\n";
        }
    }
    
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
      //0.发送前校验：toname/text是否为空
      if(toname.empty()||text.empty())
      {
        if(toname.empty()) sendErrorMsg(sockfd,"接收方用户名不能为空");
        else if(text.empty())   sendErrorMsg(sockfd,"正文不能为空");
        return;
      }

      //1.锁内一次查完：发送者真名(fd→name) + 接收方 fd(name→fd)，全部拿快照
      std::string myname;      // 空 = 这个 fd 没登录
      int target_fd=-1;        // -1 = 对方不在线
      {
          std::lock_guard<std::mutex>lock(mtx);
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
          sendErrorMsg(sockfd,"未登录，请先登录");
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
      ServerMsg fwd(CHAT,myname,toname,text);
      if(fd!=-1)
      {
          server.sendMsg(fd,fwd.serialize().c_str());  // 锁外发送
      }
      else
      {
          // 按设计：对方不在线不是错误，不报 ERROR
          // 离线消息：RPUSH offline:msg:{toname} <ServerMsg 序列化字节> + LTRIM -100 -1(留最新100条) + EXPIRE 7天
            auto recon=repool.acquireCon();
            if(recon==nullptr) 
            {
                std::cerr<<"[Service][Chat] 从redis连接池拿不到连接\n";
                sendErrorMsg(sockfd,"离线消息添加失败,请稍后重试");
            }
            else if(!recon->Ping())
            {
                 std::cerr<<"[Service][Chat] 借到的redis连接探活失败\n";
                sendErrorMsg(sockfd,"离线消息添加失败,请稍后重试");
            } 
            else
            {
                RedisDAO redao(*recon);
                std::string key="offline:msg:"+toname;
                if(!redao.RPush(key,fwd.serialize())) 
                {
                    std::cerr<<"[Service][Chat] RPush 离线消息失败\n";
                    //影响到业务，要发error给客户端
                    sendErrorMsg(sockfd,"离线消息添加失败,请稍后重试");
                }
                else {
                    if(!redao.Expire(key,604800)) std::cerr<<"[Service][Chat] Expire 离线消息失败\n";

                    //保证最多保存100条最近的离线消息
                    if(!redao.LTrim(key,-100,-1)) std::cerr<<"[Service][Chat] LTrim 离线消息失败\n";
                }
            }
      }
}

void Service::handleQuit(int sockfd)
{

    //1.锁内按 fd 查真名
    std::string myname;
    {
        std::lock_guard<std::mutex>lock(mtx);
        auto it=fd_cliname.find(sockfd);
        if(it!=fd_cliname.end()) myname=it->second;
    }
    if(myname.empty())  // 没登录过，没什么可退的
    {
        sendErrorMsg(sockfd,"未登录状态，无退出");
        return;
    }

    //2.清内存三张表+redis在线态 ++广播 xxx 退出成功（不关 fd：QUIT ≠ 断连）
    delLoginuser(sockfd);
    //3.复用报文类型回复成功
    ServerMsg okmsg(QUIT,"","","退出成功!");
    server.sendMsg(sockfd,okmsg.serialize().c_str());
    
}

void Service::handleHeartBeat(int sockfd)
{
    bool renew=0;
    std::string myname;
    {
        std::unique_lock<std::mutex>lock(mtx);
        
        //是否登录
        if(fd_cliname.find(sockfd)!=fd_cliname.end())
        {   
            myname=fd_cliname[sockfd];
            //继续判断需要续期吗
            if(last_Renewal.find(myname)==last_Renewal.end()|| 
            Clock::now()-last_Renewal[myname]>std::chrono::seconds(ttl_sec)/2)
            {
                renew=1;
            }
        }
    }
    
    if(renew)
    {
        //借连接并续期
        auto recon=repool.acquireCon();
        if(recon==nullptr)
        {
            std::cerr<<"[Service][HeartBeat] 从redis连接池拿不到连接\n";
        }
        else if(!recon->Ping())
        {
            std::cerr<<"[Service][HeartBeat] 借到的redis连接探活失败\n";
        }
        else
        {
            RedisDAO redao(*recon);
            std::string key="online:user:"+myname;
            // 先只刷 TTL；key 已经不在（过期 / redis 重启过）就重新 SET 自愈
            bool ok=redao.Expire(key,ttl_sec);
            if(!ok) ok=redao.Set(key,"1",ttl_sec);
            if(!ok)
            {
                std::cerr<<"[Service][HeartBeat] 在线态续期失败 key="<<key<<"\n";
            }
            else
            {
                //更新续期时间：真续上了才记账，失败让下一次心跳再试
                std::lock_guard<std::mutex>lock(mtx);
                last_Renewal[myname]=Clock::now();
            }
        }
    }
    

    //发PONG报文，告诉客户端自己活着
    server.sendMsg(sockfd,ServerMsg(HEARTBEAT,"","","PONG").serialize().c_str());

}

Service::Service(Server&s,ConnectionPool&mypool,ConnectionPool&repool)
:server(s),mypool(mypool),repool(repool){}


Service::~Service(){}


void Service::delLoginuser(int fd)
{
   std::string myname;
  {
    std::lock_guard<std::mutex>lock(mtx);
      if(fd_cliname.find(fd)==fd_cliname.end()) return;
      myname=fd_cliname[fd];
      if(cliname_fd.find(myname)!=cliname_fd.end())
      cliname_fd.erase(myname); 
      if(last_Renewal.find(myname)!=last_Renewal.end())
      last_Renewal.erase(myname); 
      fd_cliname.erase(fd);
  }
  //删除在线态
    auto recon=repool.acquireCon();
    if(recon==nullptr)
    {
        std::cerr<<"[Service][delLoginuser] 从redis连接池拿不到连接\n";
    }
    else if(!recon->Ping())
    {
        std::cerr<<"[Service][delLoginuser] 借到的redis连接探活失败\n";
    }
    else
    {
        RedisDAO redao(*recon);
        std::string key="online:user:"+myname;
        if(!redao.Del(key)) std::cerr<<"[Service][delLoginuser] 删除在线态失败 key="<<key<<"\n";
    }

    //广播
     Broadcast(myname,"退出聊天室");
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
        std::lock_guard<std::mutex>lock(mtx);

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

void Service::sendErrorMsg(int sockfd,std::string errtext)
{
    ServerMsg err_struct;
    err_struct.type=ERROR;
    strncpy(err_struct.text,errtext.c_str(),TEXT);
    server.sendMsg(sockfd,err_struct.serialize().c_str());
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
            handleQuit(sockfd);
            break;
        }

        //HEARTBEAT：回 ServerMsg(type=HEARTBEAT) 的 ack + 续 Redis TTL + 更新 last_active
        // 网络层每隔几秒过一遍所有连接，now - last_active > 90s → 判死 → close(fd) 
        // → 走断连回调 → 清表 + 删在线态 + 广播。收到任何报文都该刷新 last_active，不只是心跳。
        case HEARTBEAT:
        {
            handleHeartBeat(sockfd);
            break;
        }
        default:
            std::cerr<<"[Service][dispatch] 非法消息类型: type="<<type<<", fd="<<sockfd<<"\n";
            sendErrorMsg(sockfd,"非法消息类型");
            break;

    }
    //不用循环，一次消息就是一个任务，子线程执行完了就进入下一个任务
    //这是由单reactor每次请求都会由主线程接收引起的
}
