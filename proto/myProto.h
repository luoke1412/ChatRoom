//我要把它封装成真正的应用层协议报文，不是用结构体
//那么就要解决：怎么分包 / 粘包？怎么跨机器兼容？怎么知道收到了完整的一包？
#pragma once
#include"myhead.h"
#define REGISTER 1 //注册功能
#define LOGIN 2
#define CHAT 3
#define QUIT 4
#define ERROR 5  //错误报文
#define HEARTBEAT 6 //心跳报文


#define NAME 128 //定义最大名称：如果客户端输入超过了，会提示重新输入
#define TEXT 128 //定义最大消息输入量：如果客户端输入超过了，会提示重新输入
#define TIME 128
#define SERVER_MSG_SIZE NAME*2+TEXT+sizeof(int)+TIME
#define AUTH_MSG_SIZE NAME+TEXT+sizeof(int)
#define CHAT_MSG_SIZE NAME+TEXT+sizeof(int)
#define CTRL_MSG_SIZE sizeof(int)
//封装客户端报文(三类)
/*REGISTER,LOGIN*/
struct AuthMsg
{
    int type;
    //我的用户名
    char myname[NAME+1];
    char passwd[TEXT+1];

    /**
     * 参数：无
     * 返回值：无
     * 函数作用：默认构造：type 置 0，数组尾位补 '\0'，保证 C 字符串合法
     */
    AuthMsg();

    /**
     * 参数1：type —— 报文类型（REGISTER / LOGIN）
     * 参数2：myname —— 用户名，超过 NAME 字节被截断
     * 参数3：passwd —— 密码，超过 TEXT 字节被截断
     * 返回值：无
     * 函数作用：填字段，保证每个数组尾位是 '\0'
     */
    AuthMsg(int type, std::string myname, std::string passwd);

    /**
     * 参数：无
     * 返回值：定长 AUTH_MSG_SIZE（260）字节的线上字节串：
     *         type 按大端 4 字节，myname 128 字节，passwd 128 字节（不带宽字符的尾位 '\0'）
     * 函数作用：AuthMsg → 字节流（客户端发 / 服务器单测用）
     */
    std::string serialize();

    /**
     * 参数1：msg_string —— 网络层按 clientMsgLen 收满的 260 字节字节串
     * 返回值：无
     * 函数作用：字节流 → AuthMsg：type 大端转主机序，字段 memcpy 后补尾位 '\0'
     */
    void reserialize(const std::string& msg_string);
};

/*CHAT*/
struct ChatMsg
{
    int type;
    //对方的用户名
    char toname[NAME+1];
    char text[TEXT+1];

    /**
     * 参数：无
     * 返回值：无
     * 函数作用：默认构造：type 置 0，数组尾位补 '\0'，保证 C 字符串合法
     */
    ChatMsg();

    /**
     * 参数1：type —— 报文类型（CHAT）
     * 参数2：toname —— 接收方用户名，超过 NAME 字节被截断
     * 参数3：text —— 消息正文，超过 TEXT 字节被截断
     * 返回值：无
     * 函数作用：填字段，保证每个数组尾位是 '\0'
     */
    ChatMsg(int type, std::string toname, std::string text);

    /**
     * 参数：无
     * 返回值：定长 CHAT_MSG_SIZE（260）字节的线上字节串：
     *         type 按大端 4 字节，toname 128 字节，text 128 字节（不含尾位 '\0'）
     * 函数作用：ChatMsg → 字节流（客户端发 / 服务器单测用）
     */
    std::string serialize();

    /**
     * 参数1：msg_string —— 网络层按 clientMsgLen 收满的 260 字节字节串
     * 返回值：无
     * 函数作用：字节流 → ChatMsg：type 大端转主机序，字段 memcpy 后补尾位 '\0'
     */
    void reserialize(const std::string& msg_string);
};

/*QUIT,HEARTBEAT(客户端发出的控制类)*/
struct CtrlMsg
{
    int type;

    /**
     * 参数：无
     * 返回值：无
     * 函数作用：默认构造：type 置 0
     */
    CtrlMsg();

    /**
     * 参数1：type —— 报文类型（QUIT / HEARTBEAT）
     * 返回值：无
     * 函数作用：按类型构造控制报文
     */
    CtrlMsg(int type);

    /**
     * 参数：无
     * 返回值：定长 CTRL_MSG_SIZE（4）字节的线上字节串：type 按大端
     * 函数作用：CtrlMsg → 字节流
     */
    std::string serialize();

    /**
     * 参数1：msg_string —— 网络层按 clientMsgLen 收满的 4 字节字节串
     * 返回值：无
     * 函数作用：字节流 → CtrlMsg：type 大端转主机序
     */
    void reserialize(const std::string& msg_string);
};

//服务器报文(只有一类) 要问为什么不能复用AuthMsg，其实可以，但是客户端要同意接收那么多字节啊
struct ServerMsg
{
    //消息类型
    int type;  
    //我的用户名(ID)
    char myname[NAME+1];
    //目标用户的ID，为"ALL"则为广播(用ID来指代客户端，上层不需要知道对方的IP)
    char toname[NAME+1];  
    //消息正文/ 密码，由协议类型决定
    char text[TEXT+1];  
    // 发送时间戳 类似格式：[xxx年-xxx月-xxx日 xxx时:xxx分:xxx秒]
    char timestamp[TIME+1]; 

    //这里再补充两个方法，用于提高传输效率
    //序列化和反序列化：
    //定义： 序列化是将对象转换为可存储或传输的字节流或文本格式（如 JSON、二进制），
    //反序列化则是将这些数据恢复为原始对象的过程

    //序列化：将结构体转化为字符串
    std::string serialize(); 

     //反序列化：将string字符串恢复为结构体：接收之后用
    void reserialize(std::string msg_string);
    //将当前时间转化为字符串
    void settimeStamp();  

    ServerMsg();

    ServerMsg(int type,std::string myname,std::string toname,std::string text);
};
 
 //通过协议类型查询协议长度，唯一知道[哪种 type 多长]，作为网络层的接口
 int clientMsgLen(int type);