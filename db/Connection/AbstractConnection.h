#pragma once
#include <chrono>
using namespace std::chrono_literals;
/**
 * 连接抽象基类：池子只通过这一层接口使用连接
 * (借出、Ping 探活、freeConnection 释放句柄、isAlive 判死活、时间戳记归还时刻)
 *
 * 初始化不在基类：连接"构造即连上"，连不上构造函数直接抛 std::runtime_error；
 * 所以没有 initConnection 这个虚函数，连接也不需要认识任何 Config 类型。
 */
struct AbstractConnection
{
    virtual ~AbstractConnection() = default;

    /**
     * 参数：无
     * 返回值：无
     * 函数作用：释放底层句柄并置空，不销毁对象本身。
     *          池子的删除器靠 isAlive() 判断这条连接该还池还是该 delete
     */
    virtual void freeConnection() = 0;

    /**
     * 参数：timeout 本次探活最多等多久
     * 返回值：true 连接还活着；false 连接已死 / 超时 / 句柄为空
     * 函数作用：探活，判断这条连接还能不能用
     */
    virtual bool Ping(std::chrono::milliseconds timeout = 1000ms) = 0;

    /**
     * 参数：无
     * 返回值：底层句柄是否还在
     * 函数作用：给池子的删除器判断：true 活连接要归还池子；false(句柄已释放) 直接 delete 对象
     */
    virtual bool isAlive() const = 0;

    /**
     * 参数：无
     * 返回值：无
     * 函数作用：把时间戳更新为现在(归还空闲队列时由池子调用，用于空闲超时淘汰)
     */
    void setTimeStamp()
    {
        tp = std::chrono::steady_clock::now();
    }

    /**
     * 参数：无
     * 返回值：进入空闲队列的时间戳
     * 函数作用：池子巡检时判断这条空闲连接有没有超时
     */
    std::chrono::steady_clock::time_point getTimeStamp() const
    {
        return tp;
    }

    // 连接本体由池子和 unique_ptr 管理：禁止拷贝/移动(默认浅拷贝会把句柄拷两份)
    AbstractConnection(const AbstractConnection&) = delete;
    AbstractConnection& operator=(const AbstractConnection&) = delete;
    AbstractConnection(AbstractConnection&&) = delete;
    AbstractConnection& operator=(AbstractConnection&&) = delete;

protected:
    AbstractConnection() = default;

private:
    std::chrono::steady_clock::time_point tp;  // 进入空闲队列的时间戳
};
