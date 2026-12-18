#pragma once
#include "Connection/AbstractConnection.h"
#include <hiredis/hiredis.h>
#include <cstdint>
#include <string>

/**
 * Redis 连接：构造即建连(TCP + 设读写超时 + AUTH)，任一步失败抛 std::runtime_error，
 * 不会留下半条连接对象
 */
struct RedisConnection : public AbstractConnection
{
    redisContext* ctx = nullptr;   // 底层句柄；DAO 执行命令时直接用它

    /**
     * 参数：host 服务器地址
     * 参数：port 端口号
     * 参数：passWd 密码；空串表示服务端没配 requirepass，跳过 AUTH
     * 参数：connectTimeout 建连/读写超时
     * 返回值：无
     * 函数作用：构造即建连：建 TCP → 设读写超时 → AUTH；任一步失败抛 std::runtime_error
     */
    RedisConnection(const std::string& host, uint16_t port,
                    const std::string& passWd,
                    std::chrono::milliseconds connectTimeout);

    /**
     * 参数：无
     * 返回值：无
     * 函数作用：析构，释放底层 ctx(若还非空)
     */
    ~RedisConnection() override;

    /**
     * 参数：无
     * 返回值：无
     * 函数作用：释放 ctx 并置空；不 delete 对象本身(对象由 unique_ptr 删除器负责)
     */
    void freeConnection() override;

    /**
     * 参数：timeout 本次探活的超时；只对这一次 PING 生效，成功时用完还原
     * 返回值：true 回了 PONG；false 连接已死 / 超时 / 命令失败
     * 函数作用：PING 探活，判断这条连接还能不能用
     */
    bool Ping(std::chrono::milliseconds timeout=1000ms) override;

    /**
     * 参数：无
     * 返回值：true ctx 非空
     * 函数作用：给池子删除器判断句柄还在不在
     */
    bool isAlive() const override;
};
