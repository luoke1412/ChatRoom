#include "Connection/RedisConnection.h"

#include <cstring>
#include <stdexcept>
#include <string>

RedisConnection::RedisConnection(const std::string& host, uint16_t port,
                                 const std::string& passWd,
                                 std::chrono::milliseconds connectTimeout)
{
    struct timeval tv;
    auto usec = std::chrono::duration_cast<std::chrono::microseconds>(connectTimeout).count();
    tv.tv_sec  = static_cast<long>(usec / 1000000);
    tv.tv_usec = static_cast<long>(usec % 1000000);

    // 1. 建 TCP，带连接超时(不带超时的 redisConnect 在服务端半死不活时会永远卡住)
    redisContext* c = redisConnectWithTimeout(host.c_str(), port, tv);
    if (c == nullptr)
    {
        throw std::runtime_error("[RedisConnection] redisConnectWithTimeout 返回空(内存分配失败)");
    }
    if (c->err)
    {
        std::string msg = "[RedisConnection] 连接 " + host + ":" + std::to_string(port) +
                          " 失败 err=" + std::to_string(c->err) + " errstr=" + c->errstr;
        redisFree(c);
        throw std::runtime_error(msg);
    }

    // 2. 设读写超时：hiredis 默认永久阻塞，服务端收下命令却不回话时会挂死
    redisSetTimeout(c, tv);

    // 3. AUTH：密码为空说明服务端没配 requirepass，这时发 AUTH 反而会被拒绝
    if (!passWd.empty())
    {
        redisReply* reply = static_cast<redisReply*>(
            redisCommand(c, "AUTH %b", passWd.data(), passWd.size()));
        if (reply == nullptr)
        {
            std::string msg = "[RedisConnection] AUTH 发送失败 err=" +
                              std::to_string(c->err) + " errstr=" + c->errstr;
            redisFree(c);
            throw std::runtime_error(msg);
        }

        bool ok = (reply->type == REDIS_REPLY_STATUS);   // 成功回 +OK
        std::string reason;
        if (!ok) reason = reply->str ? reply->str : "(null)";
        freeReplyObject(reply);

        if (!ok)
        {
            redisFree(c);
            throw std::runtime_error("[RedisConnection] AUTH 被拒绝: " + reason);
        }
    }

    // 全部成功才落到成员上：中途任何一步失败都直接抛异常，不会留下半条连接
    ctx = c;
}

RedisConnection::~RedisConnection()
{
    freeConnection();
}

void RedisConnection::freeConnection()
{
    if (ctx != nullptr)
    {
        redisFree(ctx);
        ctx = nullptr;
    }
    // 不 delete this：对象本身由 unique_ptr 的删除器负责；
    // 池子的删除器靠 isAlive() 判断这条连接该还池还是该销毁
}

bool RedisConnection::Ping(std::chrono::milliseconds timeout)
{
    if (ctx == nullptr)
    {
        return false;
    }

    // 超时在 hiredis 里是连接级设置(存在 ctx->command_timeout 上)，对所有同步命令生效。
    // 探活要短超时——这条连接可能已经半死；但探完必须还原，否则下一个借到它的人
    // 所有命令都按探活的超时走。
    struct timeval saved;
    bool hadSaved = (ctx->command_timeout != nullptr);
    if (hadSaved) saved = *ctx->command_timeout;

    auto usec = std::chrono::duration_cast<std::chrono::microseconds>(timeout).count();
    struct timeval tv;
    tv.tv_sec  = static_cast<long>(usec / 1000000);
    tv.tv_usec = static_cast<long>(usec % 1000000);
    redisSetTimeout(ctx, tv);

    redisReply* reply = static_cast<redisReply*>(redisCommand(ctx, "PING"));

    bool ok = (reply != nullptr &&
               reply->type == REDIS_REPLY_STATUS &&
               reply->str != nullptr &&
               std::strcmp(reply->str, "PONG") == 0);

    if (reply != nullptr)
    {
        // 链路是通的，把超时还回去，别污染下一个使用者
        if (hadSaved) redisSetTimeout(ctx, saved);
        freeReplyObject(reply);
    }
    // reply == nullptr：连接已废(EOF / IO 错误 / 超时)，不还原超时——
    // 死 socket 上 setsockopt 可能失败，还会冲掉 ctx->err 里更准确的原始错误

    return ok;
}

bool RedisConnection::isAlive() const
{
    return ctx != nullptr;
}
