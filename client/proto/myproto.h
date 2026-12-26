#pragma once
#include"myhead.h"

#define REGISTER 1
#define LOGIN 2
#define CHAT 3
#define QUIT 4
#define ERROR 5
#define HEARTBEAT 6

#define NAME 128
#define TEXT 128
#define TIME 128
#define SERVER_MSG_SIZE NAME*2+TEXT+sizeof(int)+TIME
#define AUTH_MSG_SIZE NAME+TEXT+sizeof(int)
#define CHAT_MSG_SIZE NAME+TEXT+sizeof(int)
#define CTRL_MSG_SIZE sizeof(int)

//客户端发出（三类）

struct AuthMsg
{
    int type;
    char myname[NAME+1];
    char passwd[TEXT+1];

    AuthMsg();
    AuthMsg(int type, std::string myname, std::string passwd);
    std::string serialize();
    void reserialize(const std::string& msg_string);
};

struct ChatMsg
{
    int type;
    char toname[NAME+1];
    char text[TEXT+1];

    ChatMsg();
    ChatMsg(int type, std::string toname, std::string text);
    std::string serialize();
    void reserialize(const std::string& msg_string);
};

struct CtrlMsg
{
    int type;
    CtrlMsg();
    CtrlMsg(int type);
    std::string serialize();
    void reserialize(const std::string& msg_string);
};

//服务器发出（一类）
struct ServerMsg
{
    int type;
    char myname[NAME+1];
    char toname[NAME+1];
    char text[TEXT+1];
    char timestamp[TIME+1];

    std::string serialize();
    void reserialize(std::string msg_string);
    void settimeStamp();

    ServerMsg();
    ServerMsg(int type, std::string myname, std::string toname, std::string text);
};

//按类型算客户端报文长度
int clientMsgLen(int type);
