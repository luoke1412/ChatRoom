//线程池模块：负责工作线程的创建与销毁，任务队列的管理（入队/出队），以及基于互斥锁和条件变量的线程同步
#pragma once
#include"myhead.h"
//#include"service.h"
#include<atomic>
#include"proto/myProto.h"

class Service;   // 前向声明


//线程池
class threadPool
{
private:

    //std::vector<std::function<void()>>threadset; //线程容器

    //把 lambda等可调用对象直接传给了 std::thread的构造函数，在 vector 里原地构造了一个线程对象
    std::vector<std::thread>worker;  //存储线程本身，而不是线程体。这样主线程才能删除线程池
    std::queue<std::function<void()>>Task;  //任务队列
    std::atomic_bool run;  //标识线程池是否启动，默认不启动

    //与同步互斥相关  
    std::mutex mutex;  //要保护临界区时加锁
    std::condition_variable cv;  //在条件满足的时候加锁
    //这里总结哪些是临界资源(写写/读写) :Task,run

    //创建n个线程 
    void initThread(int num);   

    //业务处理接口(有锁属性存在，不能拷贝，只能引用！)
    Service& service;

public:
    threadPool(int num,Service&s); //构造
    ~threadPool();  //析构
    // void handleTask(char*buf,int newfd,sockaddr_in* cli_sockaddr);//从队列里取任务来执行
    //不用了,addtask逻辑已经写好了

    //封装任务(业务部分)，并且要唤醒一个线程来干活
    void addTask(int sockfd,std::string&& msg_string);  //右值引用，不会创造对象，不会有移动构造的开销
                                                        //就当是这个空间的别名直接用
};