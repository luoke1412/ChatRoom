#include "ConnectionPool/ConnectionPool.h"
#include <chrono>
#include <exception>
#include <iostream>

ConnectionPool::ConnectionPool(PoolConfig conf, ConnectionFactory factory)
    : config(conf), factory(std::move(factory)), run(false)
{
    // 删除器：借出去的 ConPtr 析构时被调用
    // 句柄还在(isAlive) → 活连接，加锁还池；句柄已释放 → 直接 delete 对象
    deleter = [this](AbstractConnection* con) {
        if (con == nullptr) return;

        if (!con->isAlive())
        {
            delete con;
            return;
        }

        {
            std::lock_guard<std::mutex> lock(mtx);
            returnCon(ConPtr(con, deleter));
        }
        cv.notify_all();
    };
}

ConnectionPool::~ConnectionPool()
{
    run = false;
    cv.notify_all();

    // 先回收工作线程(join 而不是 detach：detach 会让析构和线程赛跑)
    for (auto& t : threads)
    {
        if (t.joinable()) t.join();
    }

    // 等业务线程把借出的连接还回来(谓词已满足则立刻返回)
    {
        std::unique_lock<std::mutex> lock(mtx);
        cv.wait_for(lock, config.connectTimeoutSec, [this]() {
            return curentSize == static_cast<int>(idleCons.size());
        });
    }

    // 释放空闲队列里的连接：置空句柄，ConPtr 析构时删除器 delete 对象
    while (!idleCons.empty())
    {
        auto con = std::move(idleCons.front());
        idleCons.pop();
        con->freeConnection();
    }
    std::cout << "[pool] ~ConnectionPool\n";
}

ConPtr ConnectionPool::makeConPtr()
{
    std::unique_ptr<AbstractConnection> raw;
    try
    {
        // 建连动作由 main 注入的 factory 决定；建连失败它抛异常
        raw = factory();
    }
    catch (const std::exception& e)
    {
        std::cerr << "[pool] 建连失败: " << e.what() << "\n";
        return ConPtr{};
    }

    if (!raw)
    {
        std::cerr << "[pool] factory 返回空指针\n";
        return ConPtr{};
    }

    // 把 factory 给的(默认删除器)指针收编成池子管理的 ConPtr(带池子删除器)
    return ConPtr(raw.release(), deleter);
}

bool ConnectionPool::initCon()
{
    for (int i = 0; i < config.initSize; i++)
    {
        ConPtr con = makeConPtr();
        if (!con)
        {
            std::cerr << "[pool] 预建连接失败(" << i << "/" << config.initSize << ")\n";
            return false;
        }
        con->setTimeStamp();
        idleCons.push(std::move(con));
        curentSize++;
    }
    return true;
}

ConPtr ConnectionPool::acquireCon()
{
    if (!run)
    {
        return ConPtr{};
    }

    ConPtr conptr{};
    {
        std::unique_lock<std::mutex> lock(mtx);
        auto ret = cv.wait_for(lock, config.acquireTimeoutMs, [this]() {
            return !run || !idleCons.empty();
        });
        if (!ret) return ConPtr{};   // 等超时
        if (!run) return ConPtr{};   // 池子停了

        conptr = std::move(idleCons.front());
        idleCons.pop();
    }
    cv.notify_all();   // 叫醒 creator：队列空出来了，按需造
    return conptr;
}

void ConnectionPool::createCon()
{
    while (run)
    {
        // 建连(可能 TCP 握手 + AUTH)放在锁外做，别在锁里做 IO
        ConPtr conptr = makeConPtr();
        if (!conptr)
        {
            // 建连失败：退避 1s 再试，别空转刷屏
            std::this_thread::sleep_for(std::chrono::seconds(1));
            continue;
        }

        {
            std::unique_lock<std::mutex> lock(mtx);
            // 队列里还有空闲连接，或者总数到上限 → 等；池子要停了也醒
            cv.wait(lock, [this]() {
                return !run || (curentSize < config.maxSize && idleCons.empty());
            });

            if (run)
            {
                conptr->setTimeStamp();
                idleCons.push(std::move(conptr));
                curentSize++;
            }
            else
            {
                // 池子要停了：刚造好的连接直接释放(置空句柄，析构时删除器 delete 对象)
                conptr->freeConnection();
            }
        }
        cv.notify_all();
    }
}

void ConnectionPool::inspectCon()
{
    while (run)
    {
        std::vector<ConPtr> checking;

        {
            std::unique_lock<std::mutex> lock(mtx);
            // 睡一个巡检间隔；run=false + notify 时立刻醒，不用干等满一个周期
            cv.wait_for(lock, config.inspectIntervalSec, [this]() { return !run; });
            if (!run) return;

            // 1. 空闲超时淘汰：队列按归还时间有序(归还时更新时间戳)，队首最老，只看队首；
            //    总数不低于 initSize
            while (!idleCons.empty() && curentSize > config.initSize)
            {
                if (std::chrono::steady_clock::now() - idleCons.front()->getTimeStamp() >= config.maxIdleSec)
                {
                    auto con = std::move(idleCons.front());
                    idleCons.pop();
                    con->freeConnection();   // 置空句柄；con 析构时删除器 delete 对象
                    curentSize--;
                }
                else
                {
                    break;
                }
            }

            // 2. 取剩下的一半，解锁后拿去 Ping 探活
            int half = static_cast<int>(idleCons.size()) / 2;
            for (int i = 0; i < half; i++)
            {
                checking.emplace_back(std::move(idleCons.front()));
                idleCons.pop();
            }
        }

        // 3. 锁外 Ping。策略：一条探活失败就认为后端有问题，
        //    这条销毁、剩下的全部直接归还，不再挨个超时
        bool broken = false;
        for (auto& con : checking)
        {
            if (!con) continue;

            if (broken || !run)
            {
                {
                    std::lock_guard<std::mutex> lock(mtx);
                    returnCon(std::move(con));
                }
                cv.notify_all();
                continue;
            }

            if (!con->Ping(config.pingTimeoutSec))
            {
                broken = true;
                // 置空句柄，本轮循环结束 con 析构时删除器 delete 对象
                con->freeConnection();
                {
                    std::lock_guard<std::mutex> lock(mtx);
                    curentSize--;
                }
                continue;
            }

            // 探活通过：直接归还(这些本来就在池里，不是借出去的，不走删除器)
            {
                std::lock_guard<std::mutex> lock(mtx);
                returnCon(std::move(con));
            }
            cv.notify_all();
        }
    }
}

void ConnectionPool::returnCon(ConPtr conptr)
{
    // 每次进队列前都要更新时间戳
    conptr->setTimeStamp();
    idleCons.emplace(std::move(conptr));
}

void ConnectionPool::start()
{
    if (run)
    {
        std::cerr << "[pool] already started\n";
        return;
    }

    if (!initCon())
    {
        std::cerr << "[pool] initCon failed, creator thread will retry\n";
    }
    run = true;

    threads.emplace_back(&ConnectionPool::createCon, this);
    threads.emplace_back(&ConnectionPool::inspectCon, this);
}
