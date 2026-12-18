#pragma once
#include "Connection/AbstractConnection.h"
#include <mysql/mysql.h>
#include <cstdint>
#include <string>

/**
 * MySQL 连接：构造即建连(设超时/字符集 → mysql_real_connect)，失败抛 std::runtime_error，
 * 不会留下半条连接对象
 */
struct MySQLConnection : public AbstractConnection
{
    MYSQL* mysql = nullptr;   // 底层句柄；DAO 执行查询时直接用它

    /**
     * 参数：host 数据库地址
     * 参数：port 数据库端口
     * 参数：user 用户名
     * 参数：passwd 密码
     * 参数：db 库名
     * 参数：characterSet 连接字符集(如 utf8mb4)
     * 参数：connectTimeout 建连/读写超时(小于 1 秒按 1 秒算，0 在 MySQL 里等于不超时)
     * 返回值：无
     * 函数作用：构造即建连：库级初始化 → 设超时/字符集 → mysql_real_connect；
     *          失败抛 std::runtime_error
     */
    MySQLConnection(const std::string& host, uint16_t port,
                    const std::string& user, const std::string& passwd,
                    const std::string& db, const std::string& characterSet,
                    std::chrono::milliseconds connectTimeout);

    /**
     * 参数：无
     * 返回值：无
     * 函数作用：析构，释放底层 MYSQL*(若还非空)
     */
    ~MySQLConnection() override;

    /**
     * 参数：无
     * 返回值：无
     * 函数作用：释放 MYSQL* 并置空；不 delete 对象本身(对象由 unique_ptr 删除器负责)
     */
    void freeConnection() override;

    /**
     * 参数：timeout 本次探活允许等待的超时
     * 返回值：true 连接还活着(mysql_ping 成功)；false 句柄为空 / 已死 / 超时
     * 函数作用：探活。MySQL 读超时是连接级选项，所以在底层 socket 上临时改
     *          SO_RCVTIMEO，探完还原
     */
    bool Ping(std::chrono::milliseconds timeout=1000ms) override;

    /**
     * 参数：无
     * 返回值：true mysql 非空
     * 函数作用：给池子删除器判断句柄还在不在
     */
    bool isAlive() const override;
};
