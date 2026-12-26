// g++ -std=c++17 -g -O0 -Wall -Wextra -pthread \
//     -fsanitize=address,undefined \
//     -Iinclude -I. \
//     -I/usr/include/mysql \
//     client.cpp \
//     src/Config/MySQLConfig.cpp \
//     src/Config/PoolConfig.cpp \
//     src/Config/RedisConfig.cpp \
//     src/Connection/MySQLConnection.cpp \
//     src/Connection/RedisConnection.cpp \
//     src/ConnectionPool/ConnectionPool.cpp \
//     src/DAO/MySQLDAO.cpp \
//     src/DAO/RedisDAO.cpp \
//     -L/usr/lib64/mysql -lmysqlclient -lz \
//     -L/usr/local/lib -lhiredis \
//     -Wl,-rpath,/usr/local/lib \
//     -o client_asan

#include<iostream>
#include<stdio.h>
#include<functional>
#include<atomic>
#include"Config/MySQLConfig.h"
#include"Config/RedisConfig.h"
#include"Connection/MySQLConnection.h"
#include"Connection/RedisConnection.h"
#include"ConnectionPool/ConnectionPool.h"
#include"DAO/MySQLDAO.h"
#include"DAO/RedisDAO.h"

using namespace std;
atomic_int ok,fail;
void testMysql()
{
    try
    {
         //获取Mysql连接池
        optional<MySQLConfig>mycnf=MySQLConfig::load(code/config/mysql_pool_json);
        auto poolcnf=PoolConfig::load(code/config/mysql_pool_json);
        if(poolcnf==nullopt||mycnf==nullopt)
        {
            cerr<<"load error!\n";
            return;
        }

        chrono::milliseconds connectTimeout=poolcnf->connectTimeoutSec;
        ConnectionPool mypool(*poolcnf,[mycnf,connectTimeout](){
            return make_unique<MySQLConnection>(mycnf->host,mycnf->port,mycnf->user,
            mycnf->passwd,mycnf->db,mycnf->character_set,connectTimeout);
        }); 

        //启动连接池
        mypool.start();
        
        //模拟线程工作
        vector<thread>t;
        for(int i=0;i<48;i++)
        {
            t.emplace_back([&mypool](){
            // 线程入口是异常的最后一道墙：
            // 线程里的异常没人接的话直接 std::terminate -> abort -> 整个进程 Aborted
            try
            {
                auto con=mypool.acquireCon();
                //检验是否获取成功
                if(con==nullptr)
                {
                    cerr<<"连接获取失败\n";
                    return;
                }
                //校验是否是死连接
                if(!con->Ping())
                {
                    cerr<<"连接失效\n";
                    return;
                }
                //初始化DAO
                MySQLDAO dao(*con); //我靠，解引用出来是抽象类型，要用多态构造函数参数也必须是抽象类型
                for(int x=0;x<100;x++)
                {
                    string sql="select* from dictionary where id="+to_string(x);
                    resRtr res=dao.Select(sql);
                    if(res!=nullptr)
                    {
                        printf("%d号线程查询成功！\n",x);
                        ok++;
                    }
                    else
                    {
                        cerr<<"select error\n";
                        fail++;
                    }
                }
            }
            catch(const std::exception& e)
            {
                // 接住了：打日志、这次任务作废，线程和服务器继续活着
                cerr<<"[线程内异常已兜住] "<<e.what()<<"\n";
                fail++;
            }
            });
        }
        for(auto&c:t)
        {
            if(c.joinable()) c.join();
        }
    }
    catch(const std::exception& e)
    {
        std::cerr << e.what() << '\n';
    }
}

void testRedis()
{
    try{
    //获取Redis连接池
        optional<RedisConfig>recnf=RedisConfig::load("code/config/redis_pool_json");
        auto poolcnf=PoolConfig::load("code/config/redis_pool_json");
        if(poolcnf==nullopt||recnf==nullopt)
        {
            cerr<<"load error!\n";
            return;
        }

        chrono::milliseconds connectTimeout=poolcnf->connectTimeoutSec;
        ConnectionPool repool(*poolcnf,[recnf,connectTimeout](){
            return make_unique<RedisConnection>(recnf->host,recnf->port,recnf->passWd
            ,connectTimeout);
        }); 

        //启动连接池
        repool.start();
        
        //模拟线程工作
        vector<thread>t;
        for(int i=0;i<48;i++)
        {
            t.emplace_back([&repool](){
            // 线程入口是异常的最后一道墙(同上)：异常不接 -> std::terminate -> Aborted
            try
            {
                auto con=repool.acquireCon();
                //检验是否获取成功
                if(con==nullptr)
                {
                    cerr<<"连接获取失败\n";
                    return;
                }
                //校验是否是死连接
                if(!con->Ping())
                {
                    cerr<<"连接失效\n";
                    return;
                }
                //初始化DAO
                RedisDAO dao(*con);
                for(int x=0;x<100;x++)
                {
                    if(dao.HSet("today","year","2026"))
                    {
                        printf("%d号线程查询成功！\n",x);
                        ok++;
                    }
                    else
                    {
                        cerr<<"set error\n";
                        fail++;
                    }
                    if(dao.HGet("today","year")!="")
                    {
                        printf("%d号线程查询成功！\n",x);
                        ok++;
                    }
                    else
                    {
                        cerr<<"get error\n";
                        fail++;
                    }
                }
            }
            catch(const std::exception& e)
            {
                cerr<<"[线程内异常已兜住] "<<e.what()<<"\n";
                fail++;
            }
            });
        }
        for(auto&c:t)
        {
            if(c.joinable()) c.join();
        }
    }
    catch(const std::exception& e)
    {
        std::cerr << e.what() << '\n';
    }
}


// 演示：故意把 MySQL 连接塞给 RedisDAO
// RedisDAO 构造里的 dynamic_cast 会抛 std::bad_cast；
// 这里用 try-catch 接住 -> 打日志 -> 继续跑，进程不 Aborted。
// (不接的话：异常冒到线程/主线程入口 -> std::terminate -> abort -> 进程死)
void testWrongConn()
{
    optional<MySQLConfig> mycnf=MySQLConfig::load(code/config/mysql_pool_json);
    auto poolcnf=PoolConfig::load(code/config/mysql_pool_json);
    if(!mycnf||!poolcnf){ cerr<<"load error!\n"; return; }

    chrono::milliseconds connectTimeout=poolcnf->connectTimeoutSec;
    ConnectionPool mypool(*poolcnf,[mycnf,connectTimeout](){
        return make_unique<MySQLConnection>(mycnf->host,mycnf->port,mycnf->user,
            mycnf->passwd,mycnf->db,mycnf->character_set,connectTimeout);
    });
    mypool.start();

    auto con=mypool.acquireCon();
    if(con==nullptr){ cerr<<"连接获取失败\n"; return; }

    try
    {
        RedisDAO dao(*con);   // 传错连接：构造里 dynamic_cast 抛 std::bad_cast
        cerr<<"不该走到这里！\n";
    }
    catch(const std::exception& e)
    {
        // 接住了：异常只作废这一次构造，进程继续活着
        cout<<"[预期] 传错连接被接住: "<<e.what()<<"\n";
    }
    // con 离开作用域 -> 删除器把这条 MySQL 连接还回池子
    cout<<"testWrongConn 之后进程还活着\n";
}


int main(int argc, const char *argv[])
{
    auto before=chrono::steady_clock::now();

    //testRedis();
    testWrongConn();
    auto after=chrono::steady_clock::now();
    cout<<"after-before:"<<(after-before).count()<<endl;
    cout<<"ok:"<<ok<<" fail:"<<fail<<endl;
    return 0;
}