#include"threadpool.h"
#include"service/service.h"  //破除循环引用 
#include<functional>

    void threadPool::addTask(int sockfd,std::string&& msg_string) 
    {
        {
            //临界资源先保护
            std::lock_guard<std::mutex>lock(mutex);

            //构造任务(同样lambda)
            //子线程必须要拿到任务体，还有通信用的套接字

            //Task.push([msg_c,this,sockfd](){  //无参！

                    //同样是栈内存，生命周期问题。转移所有权
            Task.emplace([m=std::move(msg_string),this,sockfd](){  //无参！
            //因为涉及到解析协议类型，不该由线程池层管，而是业务层管
             this->service.dispatch(m,sockfd);  //调用业务层接口  
        });
        }
        
        //唤醒其中一个线程
        cv.notify_one();

    }
 
    void threadPool::initThread(int num)  //创建n个线程  
    {
        for(int i=0;i<num;i++)
        {   
            worker.emplace_back([this]{ //捕获当前类
                 //正文：如果有任务就抢锁，抢到了就工作，没抢到就睡觉，等机会去~
                 //no,不管如何先抢锁，如果没抢到任务或者本来没任务，先释放锁，再去睡觉
                 //所以应该用条件变量+互斥锁
                 while(run)
                 {
                    std::function<void()> func2;
                    {
                        std::unique_lock<std::mutex>lock(mutex);

                        cv.wait(lock,[this](){
                            return !run||!Task.empty();  //如果为0就阻塞，并且内部封装了while循环
                        });

                        //说明抢到锁了
                        //特殊情况：被主线程唤醒了并且当前没任务，直接退出
                        if(run==false&&Task.empty()) return;

                        //正常执行任务
                        func2=Task.front();
                        Task.pop();
                    }
                     
                     
                     //执行任务，直接调用就好了
                     //dispatch抛异常接住
                     try
                     {
                        func2();
                     }
                     catch(const std::exception& e)
                     {
                        std::cerr << e.what() << '\n';
                     }
                     
                     
                 }
            });  

        }
    }

    threadPool::threadPool(int num,Service&s):service(s) //构造
    {
        //启动线程池
        run=true;
        //创建线程池
        initThread(num);
        
    }
    threadPool::~threadPool()  //析构
    {
        //原子操作，当打算修改时不会被打断
        run=false;
        //唤醒所有的线程，然后阻塞回收线程资源
        cv.notify_all();

        for(int i=0;i<worker.size();i++)
        {
            
            worker[i].join();
            std::cout<<"线程池线程"<<worker[i].get_id()<<"准备退出\n";
        }
        std::cout<<"~threadPool()\n";
    }