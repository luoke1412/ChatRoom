//为啥突然想搞业务层，因为业务会变复杂。并且我发现原本服务器层很多私有方法/属性都被线程池层访问了
//所以加一个业务层 来访问数据

/*
* 这里把注册和登录的业务梳理清楚
* 如果是一个刚刚连接上的客户端，那么他可以选择注册或登录(选哪个由他自己决定)
* 如果是注册，他发过来的账号，用户名(当前只有用户名嘞) 去数据库检查一下，如果没有这个名字就注册成功，并添加进数据库。
* 提醒客户端注册成功并发送新报文来登录
*   有就失败并发送失败报文(于是乎别忘了还有写失败报文(封装成接口))  
*  
* 如果是登录，他发过来账号和姓名也要数据库校验一下，成功就发送广播通知xxx登录成功(已实现)，失败就发送给他错误报文
* 数据库表细节确定表结构和报文结构再说
*/
#pragma once
#include"myhead.h"

#include"proto/myProto.h"
#include"db/Connection/MySQLConnection.h"
#include"db/Connection/RedisConnection.h"
#include"db/DAO/MySQLDAO.h"
#include"db/DAO/RedisDAO.h"
#include"db/ConnectionPool/ConnectionPool.h"
using Clock=std::chrono::steady_clock;
constexpr int ttl_sec =90;
class Server;

class Service
{
    private:
    //数据库连接池
    //为什么用引用，一是因为拷贝不了锁属性，二是本来就是借的
    ConnectionPool&mypool; 
    ConnectionPool&repool;
    //需要网络层的接口
    Server&server; 
    
     //维护用户名对应的通信套接字(同时也表明登录状态)
    std::unordered_map<std::string,int>cliname_fd; 
    //反向--通过fd找到名字，便于直接查键
    //具体应用：客户端下线，server那里只知道fd，我要在service写接口删掉他的信息，首先通过fd查这个哈希表
    //找到名字后再删上面的表和这张表(fd已经失效了) 而注册信息持久化保存在数据库上的
    std::unordered_map<int,std::string>fd_cliname;  
    //两个哈希表是可读可写的，是临界资源，所以必须加锁
    std::mutex mtx;

    //(新增)维护登录态用户名->redis登录态上次续期的时间点  (!!!还可以拿来判断是否登录) 
    //好处：续期的频率从此跟心跳频率解耦， 虽然不加，每次用set redis也能扛
    std::unordered_map<std::string,Clock::time_point>last_Renewal;
    /**
     * 参数1：sockfd —— 发起注册的客户端连接 fd
     * 参数2：msg_struct —— 解析好的 AuthMsg（myname=用户名，passwd=密码）
     * 返回值：无
     * 函数作用：处理注册：INSERT users 入库 → 回成功报文（复用 REGISTER 类型，text 给提示）；
     *          重名或写库失败回 ERROR 报文。注册不写登录表，成功也不自动登录
     */
    void handleRegister(int sockfd,AuthMsg&msg_struct); //登录才加入哈希表，注册只是注册用户信息

    /**
     * 参数1：sockfd —— 发起登录的客户端连接 fd
     * 参数2：msg_struct —— 解析好的 AuthMsg（myname=用户名，passwd=密码）
     * 返回值：无
     * 函数作用：处理登录：按 name 查库取出密码比对 → 通过则锁内写 cliname_fd / fd_cliname 两张登录表
     *          → 广播 LOGIN 通知 → 推离线消息；查无此人/密码错回 ERROR「用户名或密码错误」
     */
    void handleLogin(int sockfd,AuthMsg&msg_struct);

    /**
     * 参数1：sockfd —— 发送方客户端连接 fd
     * 参数2：msg_struct —— 解析好的 ChatMsg（toname=接收人，text=正文）
     * 返回值：无
     * 函数作用：处理聊天转发：按 fd 查出真名（未登录回 ERROR）→ 锁内查 toname 的 fd → 锁外发 ServerMsg；
     *          对方不在线转存离线消息（待接 Redis）
     */
    void handleChat(int sockfd,ChatMsg&msg_struct);

    /**
     * 参数1：sockfd —— 发起退出的客户端连接 fd
     * 返回值：无
     * 函数作用：处理退出：按 fd 查真名（未登录回 ERROR）→ delLoginuser 清两张登录表 → 广播 QUIT；
     *          只清业务登录态，不关 fd（QUIT ≠ 断连）
     */
    void handleQuit(int sockfd);  //quit是服务器主动发送退出消息，server那里是掉线，由server通知

    //处理心跳
    /**
     * 梳理流程：通过fd查是否登录：
     * 如果登录，则看是否续期。  如果未登录跳过  无论登录与否，内容都是ACK
     */
    void handleHeartBeat(int sockfd);


    /*********辅助方法*********** */
    /**
     * 参数1：myname —— 广播者的真名（服务器查出来的，不是客户端填的）
     * 参数2：text —— 正文/提示（如"进入聊天室" / "退出聊天室" / 群聊消息内容）
     * 返回值：无
     * 函数作用：拼一条 ServerMsg(type=CHAT, myname, toname="ALL", text="名字：文案")
     *          → 序列化 → 锁内拷贝已登录用户的 fd 快照 → 锁外逐个 sendMsg。
     *          登录/退出通知和群聊统一用 CHAT 类型，客户端一律当聊天消息显示
     */
    void Broadcast(std::string myname,std::string text);


    void sendErrorMsg(int sockfd,std::string errtext);

    public:
    /**
     * 参数1：s —— 网络层 Server 对象（发消息、广播用）
     * 参数2：mypool —— MySQL 连接池（存引用，不拥有）
     * 参数3：repool —— Redis 连接池（存引用，不拥有）
     * 返回值：无
     * 函数作用：构造业务层：注入网络层和两个连接池的引用（锁和两张表不能拷贝，所以整体也不可拷贝）
     */
    Service(Server&s,ConnectionPool&mypool,ConnectionPool&repool); //跟数据库相关

    /**
     * 参数：无
     * 返回值：无
     * 函数作用：析构，当前没有额外资源要释放（连接池和 Server 归 main 管）
     */
    ~Service();
   

    //补充方法-->
    /*
    Q1:最大的问题还是客户端套接字地址是私有的，访问不了，是让服务器层加接口还是把socket融合到一起
    服务器加接口，服务器架构必须遵循分层解耦。
    网络层（服务器层）只负责底层字节流的传输、连接管理（fd 的增删）和 epoll事件驱动；业务层只负责处理“消息的含义”

    Q2:怎么加，直接返回哈希表吗?
    no,首先最明显的问题就是业务层可以修改哈希表了,这不行
    再来，遍历的时候可能fd被删除，fd突然失效了。 如果加锁，但是调用了服务器层的方法，会导致死锁
    最后职责清晰：业务层只需要知道发给谁，发什么，怎么发，怎么发具体的细节不需要考虑



    最后:接口的意义在于：

让错误的代码根本写不出来

业务层不可能误删 map

业务层不可能遍历时踩到迭代器失效

业务层不需要知道锁的存在

业务层不需要知道 fd 是怎么管理的
    

     /**
      * 参数1：fd —— 断开或退出的连接 fd
      * 返回值：无
      * 函数作用：清登录态：锁内按 fd 反查用户名 → 删 cliname_fd 和 fd_cliname 两条记录；
      *          表里没有这个 fd 直接返回。QUIT 和网络层断连回调（锁外线程）都会调它
      */
     void delLoginuser(int fd);

     /**
      * 参数1：msg_string —— 网络层收满的一包原始报文字节串
      * 参数2：sockfd —— 报文来自哪个连接 fd
      * 返回值：无
      * 函数作用：业务总入口（在线程池任务里执行）：读前 4 字节 type（大端转主机序）→ 按 type 构造
      *          AuthMsg / ChatMsg / CtrlMsg 并 reserialize → 分发给 handleRegister / handleLogin /
      *          handleChat / handleQuit，未知类型打日志丢弃
      */
     void  dispatch(std::string msg_string,int sockfd);
};







