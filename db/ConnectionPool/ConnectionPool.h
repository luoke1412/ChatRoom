#pragma once
#include <atomic>
#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <queue>
#include <thread>
#include <vector>
#include "Config/PoolConfig.h"
#include "Connection/AbstractConnection.h"

// 自定义删除器类型：ConPtr 析构时决定「还池」还是「销毁」
using Deleter = std::function<void(AbstractConnection*)>;
// 池子管理的连接指针：类型里带着删除器，acquireCon 返回的也是它
using ConPtr = std::unique_ptr<AbstractConnection, Deleter>;
// 造一条新连接的函数(工厂)：唯一变化点，由 main 注入(Redis / MySQL 各自填自己的构造逻辑)
// 名字叫 ConnectionFactory 而不是 Creator：Creator 容易被读成 creator 线程(生产者)
using ConnectionFactory = std::function<std::unique_ptr<AbstractConnection>()>;

/**
 * 通用连接池：一个类吃两种后端。
 * 池子逻辑(空闲队列 / 锁 / 超时 / 巡检 / 归还)只有一份，
 * 唯一变化点是「造一条新连接」——由构造函数传入的 ConnectionFactory 决定；
 * 造出来的是 RedisConnection 还是 MySQLConnection，池子不知道也不关心。
 *
 * 注意：不是单例。谁要用谁 new 一个(两个后端就 new 两个)，把引用传出去。
 *      析构会停线程、等借出的连接归还再释放；借出的 ConPtr 不能在池子析构后再析构。
 */
class ConnectionPool
{
private:
    PoolConfig config;              // 池子配置(池大小/超时/巡检)
    ConnectionFactory factory;      // 唯一变化点：造一条新连接
    Deleter deleter;                // 删除器：ConPtr 析构时决定还池还是 delete 对象

    std::queue<ConPtr> idleCons;    // 空闲队列，存储独占指针包裹的连接对象
    std::vector<std::thread> threads; // creator / inspector 两条工作线程

    std::mutex mtx;
    std::condition_variable cv;

    int curentSize = 0;             // 当前连接数：空闲队列里的 + 借出去的
    std::atomic_bool run{false};    // 标记是否运行

    /**
     * 参数：无
     * 返回值：包好的连接指针；factory 抛异常或返回空 → 返回空指针
     * 函数作用：调一次注入的 factory 造连接，把默认删除器的裸指针收编成带池子删除器的 ConPtr
     */
    ConPtr makeConPtr();

    /**
     * 参数：无
     * 返回值：true 预创建 initSize 条全部成功；false 中途失败
     * 函数作用：按 initSize 预建连接放进空闲队列(在 start 里、起线程前单线程调用)
     */
    bool initCon();

    /**
     * 参数：无
     * 返回值：无
     * 函数作用：生产者线程：按需造连接(有空闲或到上限就等)，
     *          建连在锁外做，造好再抢锁入队
     */
    void createCon();

    /**
     * 参数：无
     * 返回值：无
     * 函数作用：巡检线程：每隔 inspectIntervalSec 淘汰超过 maxIdleSec 的空闲连接，
     *          再取剩下的一半 Ping 探活(池子要停时能被 notify 立刻叫醒)
     */
    void inspectCon();

    /**
     * 参数：conptr 要归还的连接智能指针
     * 返回值：无
     * 函数作用：更新时间戳后放回空闲队列(调用方必须持有 mtx)
     */
    void returnCon(ConPtr conptr);

public:
    /**
     * 参数：conf 池子配置
     * 参数：factory 造连接函数(建连失败抛异常)
     * 返回值：无
     * 函数作用：构造连接池(还没起线程，要再调 start)
     */
    ConnectionPool(PoolConfig conf, ConnectionFactory factory);

    /**
     * 参数：无
     * 返回值：无
     * 函数作用：析构：停掉工作线程 → 等借出的连接归还 → 释放空闲队列里的连接
     */
    ~ConnectionPool();

    ConnectionPool(const ConnectionPool&) = delete;
    ConnectionPool& operator=(const ConnectionPool&) = delete;
    ConnectionPool(ConnectionPool&&) = delete;
    ConnectionPool& operator=(ConnectionPool&&) = delete;

    /**
     * 参数：无
     * 返回值：无
     * 函数作用：启动：预建 initSize 条连接 → 起 creator / inspector 两条工作线程
     */
    void start();

    /**
     * 参数：无
     * 返回值：可用连接(ConPtr，析构时自动归还)；超时 / 池子未启动或已停 返回空
     * 函数作用：从空闲队列借一条连接，最多等 acquireTimeoutMs。请求方需要校验返回值非空
     */
    ConPtr acquireCon();
};
