//g++ main.cpp myProto.cpp server.cpp service.cpp threadpool.cpp -pthread

// cd ~/cppcode/network/reactor/server   # 进到 server 源码目录
// cmake -S . -B build                   # 配置：-S 源码目录=.，-B 构建产物目录=build
// cmake --build build                   # 编译链接，产出 ./build/server
// ./build/server                        # 启动服务端

/** 排查
 * ss -ltnp | grep 172.17.165.43   #显示活着的服务器进程
 */
#include"threadpool/threadpool.h"
#include"net/server.h"
#include"proto/myProto.h"
#include"service/service.h"
#include"db/Config/MySQLConfig.h"
#include"db/Config/PoolConfig.h"
#include"db/Config/RedisConfig.h"
#include"db/Connection/AbstractConnection.h"
#include"db/Connection/MySQLConnection.h"
#include"db/Connection/RedisConnection.h"
#include"db/DAO/MySQLDAO.h"
#include"db/DAO/RedisDAO.h"
#include"db/ConnectionPool/ConnectionPool.h"


using namespace std;
//遇到的时候再改：除了接收以及socket通信要用，其他情况一律用string
//1.总结哪些是临界资源
//2.加数据库，自己构造网络报文
//3.画出架构图
int main()
{
    try
    {//看属性和构造函数，找依赖关系就行了

/************************数据层，池子传给业务层********************************* */
       //1.连接池配置
       auto mycnf=MySQLConfig::load("code/config/mysql_pool_json");
       auto poolcnf=PoolConfig::load("code/config/mysql_pool_json");
        auto recnf=RedisConfig::load("code/config/redis_pool_json");
       if(mycnf==nullopt||poolcnf==nullopt||recnf==nullopt)
       {
          cerr<<"pool config error\n";
          return 1;
       }
       //2.初始化连接池
      ConnectionPool mypool(*poolcnf,[mycnf,connectTimeout=poolcnf->connectTimeoutSec](){
            return make_unique<MySQLConnection>(mycnf->host,mycnf->port,mycnf->user,
            mycnf->passwd,mycnf->db,mycnf->character_set,connectTimeout);
        }); 
      
      ConnectionPool repool(*poolcnf,[recnf,connectTimeout=poolcnf->connectTimeoutSec](){
            return make_unique<RedisConnection>(recnf->host,recnf->port,recnf->passWd,
            connectTimeout);
        }); 

        //3.启动连接池
        mypool.start();
        repool.start();

/*************************************************************** */

       //初始化网络层
       Server server;
        //初始化业务层(网络对象，连接池对象，业务对象都只有一个，用引用，但是DAO可以不止一个，用的时候构造)
        Service service(server,mypool,repool);
        server.setOnPeerDisconnect([&service](int fd){ //初始化回调函数
            service.delLoginuser(fd);
        }); 
        //初始化线程池
       threadPool pool(100,service);

       //一切的入口
       server.run(pool);
    }
    catch(const std::exception& e)
    {
        std::cerr << e.what() << '\n';
    }
}