#include"myproto.h"
#include"time.h"

// ==================== ServerMsg（服务器 → 客户端，516 字节） ====================

std::string ServerMsg::serialize()
{
    settimeStamp();
    std::string temp="";
    int type_=htonl(type);
    temp.append(reinterpret_cast<const char*>(&type_),sizeof(type));
    temp.append(myname,NAME);
    temp.append(toname,NAME);
    temp.append(text,TEXT);
    temp.append(timestamp,TIME);
    return temp;
}

void ServerMsg::reserialize(std::string msg_string)
{
    //516 字节布局：[type:4][myname:128][toname:128][text:128][timestamp:128]
    //按 SERVER_MSG_SIZE 定长取，所有字段都是 128 字节定长
    int off=0;
    int type_;
    memcpy(&type_,msg_string.c_str()+off,sizeof(int));
    type=ntohl(type_);
    off+=sizeof(int);

    //myname 在 offset=4，取 128 字节
    memcpy(myname,msg_string.c_str()+off,NAME);
    myname[NAME]=0;
    off+=NAME;

    //toname 在 offset=4+128=132，取 128 字节
    memcpy(toname,msg_string.c_str()+off,NAME);
    toname[NAME]=0;
    off+=NAME;

    //text 在 offset=4+128+128=260，取 128 字节
    memcpy(text,msg_string.c_str()+off,TEXT);
    text[TEXT]=0;
    off+=TEXT;

    //timestamp 在 offset=4+128+128+128=388，取 128 字节
    memcpy(timestamp,msg_string.c_str()+off,TIME);
    timestamp[TIME]=0;
}

void ServerMsg::settimeStamp()
{
    time_t now=time(nullptr);
    tm tm_buf;
    tm* ltm=localtime_r(&now,&tm_buf);
    snprintf(timestamp,TIME,"[%d年-%d月-%d日 %d时:%d分:%d秒]",1900+ltm->tm_year,ltm->tm_mon+1,
    ltm->tm_mday,ltm->tm_hour,ltm->tm_min,ltm->tm_sec);
}

ServerMsg::ServerMsg(int type,std::string myname,std::string toname,std::string text)
{
    memset(this->myname,0,sizeof(this->myname));
    memset(this->toname,0,sizeof(this->toname));
    memset(this->text,0,sizeof(this->text));
    memset(this->timestamp,0,sizeof(this->timestamp));
    this->type=type;
    strncpy(this->myname,myname.c_str(),NAME);
    strncpy(this->toname,toname.c_str(),NAME);
    strncpy(this->text,text.c_str(),TEXT);
}

ServerMsg::ServerMsg()
{
    memset(myname,0,sizeof(myname));
    memset(toname,0,sizeof(toname));
    memset(text,0,sizeof(text));
    memset(timestamp,0,sizeof(timestamp));
    type=0;
}

int clientMsgLen(int type)
{
    if(type==REGISTER||type==LOGIN) return AUTH_MSG_SIZE;
    else if(type==CHAT) return CHAT_MSG_SIZE;
    else if(type==QUIT||type==HEARTBEAT) return CTRL_MSG_SIZE;
    else
    {
        std::cerr<<"error type\n";
        return -1;
    }
}

// ==================== AuthMsg（REGISTER / LOGIN，260 字节） ====================
AuthMsg::AuthMsg()
{
    type=0;
    memset(myname,0,sizeof(myname));
    memset(passwd,0,sizeof(passwd));
}

AuthMsg::AuthMsg(int type,std::string myname,std::string passwd)
{
    this->type=type;
    memset(this->myname,0,sizeof(this->myname));
    memset(this->passwd,0,sizeof(this->passwd));
    strncpy(this->myname,myname.c_str(),NAME);
    strncpy(this->passwd,passwd.c_str(),TEXT);
}

std::string AuthMsg::serialize()
{
    std::string temp="";
    int type_=htonl(type);
    temp.append(reinterpret_cast<const char*>(&type_),sizeof(type));
    temp.append(myname,NAME);
    temp.append(passwd,TEXT);
    return temp;
}

void AuthMsg::reserialize(const std::string& msg_string)
{
    int off=0;
    int type_;
    memcpy(&type_,msg_string.c_str()+off,sizeof(int));
    type=ntohl(type_);
    off+=sizeof(int);
    memcpy(myname,msg_string.c_str()+off,NAME);
    myname[NAME]=0;
    off+=NAME;
    memcpy(passwd,msg_string.c_str()+off,TEXT);
    passwd[TEXT]=0;
}

// ==================== ChatMsg（CHAT，260 字节） ====================
ChatMsg::ChatMsg()
{
    type=0;
    memset(toname,0,sizeof(toname));
    memset(text,0,sizeof(text));
}

ChatMsg::ChatMsg(int type,std::string toname,std::string text)
{
    this->type=type;
    memset(this->toname,0,sizeof(this->toname));
    memset(this->text,0,sizeof(this->text));
    strncpy(this->toname,toname.c_str(),NAME);
    strncpy(this->text,text.c_str(),TEXT);
}

std::string ChatMsg::serialize()
{
    std::string temp="";
    int type_=htonl(type);
    temp.append(reinterpret_cast<const char*>(&type_),sizeof(type));
    temp.append(toname,NAME);
    temp.append(text,TEXT);
    return temp;
}

void ChatMsg::reserialize(const std::string& msg_string)
{
    int off=0;
    int type_;
    memcpy(&type_,msg_string.c_str()+off,sizeof(int));
    type=ntohl(type_);
    off+=sizeof(int);
    memcpy(toname,msg_string.c_str()+off,NAME);
    toname[NAME]=0;
    off+=NAME;
    memcpy(text,msg_string.c_str()+off,TEXT);
    text[TEXT]=0;
}

// ==================== CtrlMsg（QUIT / HEARTBEAT，4 字节） ====================
CtrlMsg::CtrlMsg()
{
    type=0;
}

CtrlMsg::CtrlMsg(int type)
{
    this->type=type;
}

std::string CtrlMsg::serialize()
{
    int type_=htonl(type);
    std::string temp(reinterpret_cast<const char*>(&type_),sizeof(int));
    return temp;
}

void CtrlMsg::reserialize(const std::string& msg_string)
{
    int type_;
    memcpy(&type_,msg_string.c_str(),sizeof(int));
    type=ntohl(type_);
}
