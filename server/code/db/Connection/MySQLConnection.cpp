#include "Connection/MySQLConnection.h"

#include <chrono>
#include <stdexcept>
#include <string>
#include <sys/socket.h>
#include <sys/time.h>

MySQLConnection::MySQLConnection(const std::string& host, uint16_t port,
                                 const std::string& user, const std::string& passwd,
                                 const std::string& db, const std::string& characterSet,
                                 std::chrono::milliseconds connectTimeout)
{
    // 库级全局初始化：MySQL C API 要求第一次调用任何 MySQL 函数之前做一次，且它不是线程安全的。
    // 写成函数内 static 变量：C++11 保证只初始化一次且线程安全(多个 creator 同时构造也安全)
    static const int libraryInited = mysql_library_init(0, nullptr, nullptr);
    (void)libraryInited;

    MYSQL* conn = mysql_init(nullptr);
    if (conn == nullptr)
    {
        throw std::runtime_error("[MySQLConnection] mysql_init 失败(内存分配)");
    }

    // 超时单位是秒；小于 1 按 1 算(0 在 MySQL 里等于不超时)
    unsigned int timeoutSec = static_cast<unsigned int>(connectTimeout.count() / 1000);
    if (timeoutSec < 1) timeoutSec = 1;
    mysql_options(conn, MYSQL_OPT_CONNECT_TIMEOUT, &timeoutSec);
    // 读写超时是连接级设置：之后这条连接上所有读(查询、mysql_ping)都受它管
    mysql_options(conn, MYSQL_OPT_READ_TIMEOUT, &timeoutSec);
    mysql_options(conn, MYSQL_OPT_WRITE_TIMEOUT, &timeoutSec);

    // 字符集在握手前指定，避免中文乱码
    mysql_options(conn, MYSQL_SET_CHARSET_NAME, characterSet.c_str());

    if (mysql_real_connect(conn, host.c_str(), user.c_str(), passwd.c_str(),
                           db.c_str(), port, nullptr, 0) == nullptr)
    {
        std::string msg = "[MySQLConnection] 连接 " + host + ":" + std::to_string(port) +
                          " 失败: " + mysql_error(conn);
        mysql_close(conn);
        throw std::runtime_error(msg);
    }

    // 全部成功才落到成员上：中途失败都抛异常，不会留下半条连接
    mysql = conn;
}

MySQLConnection::~MySQLConnection()
{
    freeConnection();
}

void MySQLConnection::freeConnection()
{
    if (mysql != nullptr)
    {
        mysql_close(mysql);
        mysql = nullptr;
    }
    // 不 delete this：对象本身由 unique_ptr 的删除器负责；
    // 池子的删除器靠 isAlive() 判断这条连接该还池还是该销毁
}

bool MySQLConnection::Ping(std::chrono::milliseconds timeout)
{
    if (mysql == nullptr)
    {
        return false;
    }

    // 底层 socket 句柄：libmysqlclient 放在 mysql->net.fd 里
    int fd = static_cast<int>(mysql->net.fd);

    auto usec = std::chrono::duration_cast<std::chrono::microseconds>(timeout).count();
    struct timeval tv;
    tv.tv_sec  = static_cast<long>(usec / 1000000);
    tv.tv_usec = static_cast<long>(usec % 1000000);

    struct timeval saved;
    socklen_t savedLen = sizeof(saved);
    bool hasSaved = (getsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &saved, &savedLen) == 0);
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

    int ret = mysql_ping(mysql);

    if (ret == 0)
    {
        // 活着：把读超时还原，别污染下一个借到它的人
        if (hasSaved) setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &saved, sizeof(saved));
        return true;
    }
    // 失败：连接已经废了，准备丢弃了，不还原超时
    // (死 socket 上 setsockopt 可能失败，还会冲掉错误信息)
    return false;
}

bool MySQLConnection::isAlive() const
{
    return mysql != nullptr;
}
