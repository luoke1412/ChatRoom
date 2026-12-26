// cd ~/cppcode/network/reactor/client
// cmake -S . -B build
// cmake --build build
// ./build/client
#include"client/client.h"
#include"session/session.h"
#include"ui/ui.h"
#include"proto/myproto.h"

using namespace std;

int main(int argc,char* argv[])
{
    //服务器地址：默认 172.17.165.43:9005，命令行可覆盖
    string ip=argc>1?argv[1]:"172.17.165.43";
    int port=argc>2?atoi(argv[2]):9005;

    try
    {
        //1.网络层：建连
        Client net(ip,port);

        //2.业务层：注册/登录/聊天/心跳/离线消息
        Session biz(net);

        //3.交互层：键盘 + 打印
        UI ui(biz);
        ui.run();
    }
    catch(const std::exception&e)
    {
        fprintf(stderr,"连接服务器失败：%s\n",e.what());
        return 1;
    }
    return 0;
}
