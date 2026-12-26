#include "DAO/RedisDAO.h"
#include <cstdarg>
#include <cstdio>
#include <cstring>

// hiredis 自己的错误码 → 可读名字
static const char* ErrName(int err)
{
    switch (err)
    {
        case REDIS_ERR_IO:       return "IO";        // 网络读写失败
        case REDIS_ERR_EOF:      return "EOF";       // 服务端把连接关了
        case REDIS_ERR_PROTOCOL: return "PROTOCOL";  // 收到的数据不是合法协议
        case REDIS_ERR_OOM:      return "OOM";       // 内存不够
        case REDIS_ERR_TIMEOUT:  return "TIMEOUT";   // 超时
        case REDIS_ERR_OTHER:    return "OTHER";
        default:                 return "UNKNOWN";
    }
}

// 统一的错误日志出口，以后换成项目里的日志库只改这一处
static void LogError(const char* where, const char* msg)
{
    fprintf(stderr, "[RedisDAO][%s] %s\n", where, msg);
}

// ============================================================
// ============================================================
// 构造：把池子交出来的抽象连接还原成具体连接(唯一的向下转型关口)
//
// [为什么这里用 dynamic_cast，而不是 static_cast]
// 池子交出来的是 AbstractConnection&(类型被擦掉了)，DAO 要摸到 ctx 句柄，必须知道它真是 RedisConnection。
// - dynamic_cast：运行时检查类型(靠 RTTI；要求基类是多态类型——AbstractConnection 有虚析构/纯虚函数，满足)。
//   引用形式转错抛 std::bad_cast；指针形式转错返回 nullptr。适合这种「运行时才知道具体类型」的场合。
// - static_cast：只在编译期换个类型标签，不做任何检查。传错连接不会报错、不抛异常，
//   接着拿错对象当 RedisConnection 用 = 未定义行为(UB)，可能崩溃也可能安静地读脏内存。
// 代价是每次转型多一次运行时检查，但只在构造 DAO 时做一次，可忽略。
//
// [为什么抛了 bad_cast 会 Aborted，以及该在哪接]
// 抛出的异常如果沿调用栈一路没人接，到达线程入口 → std::terminate → abort() → 进程被 OS 杀掉。
// 所以调用方(业务线程/任务边界)要包 try-catch：接住、打日志、丢掉这次请求，服务器继续跑。
// 见 client.cpp 里线程 lambda 的 try-catch 和 testWrongConn()。
// ============================================================
RedisDAO::RedisDAO(AbstractConnection& conn)
    : con(dynamic_cast<RedisConnection&>(conn))
{
}

RedisDAO::~RedisDAO()
{
    // 什么都不做。
    // 连接是借来的，生命周期归连接池管；
    // 这里要是 Close 了，池子里那条连接就被别人偷偷销毁了
}

// ============================================================
// 命令
// ============================================================

bool RedisDAO::Set(const std::string& key, const std::string& value)
{
    // %b 按长度取二进制，值里有 '\0' 也不会被截断
    redisReply* reply = Command("SET %b %b",
                                key.data(), key.size(),
                                value.data(), value.size());
    if (reply == nullptr)
        return false;

    bool ok = (reply->type == REDIS_REPLY_STATUS &&
               reply->str != nullptr &&
               strcmp(reply->str, "OK") == 0);
    freeReplyObject(reply);
    return ok;
}

bool RedisDAO::Set(const std::string& key, const std::string& value, int ttl_sec)
{
    if (ttl_sec <= 0)
    {
        LogError("Set", "ttl_sec 必须 > 0（<=0 服务端会报 invalid expire time）");
        return false;
    }

    // SET ... EX：写值和挂过期时间在一条命令里，原子完成
    redisReply* reply = Command("SET %b %b EX %d",
                                key.data(), key.size(),
                                value.data(), value.size(),
                                ttl_sec);
    if (reply == nullptr)
        return false;

    bool ok = (reply->type == REDIS_REPLY_STATUS &&
               reply->str != nullptr &&
               strcmp(reply->str, "OK") == 0);
    freeReplyObject(reply);
    return ok;
}

bool RedisDAO::Get(const std::string& key, std::string& value)
{
    redisReply* reply = Command("GET %b", key.data(), key.size());
    if (reply == nullptr)
        return false;

    bool ok = false;
    if (reply->type == REDIS_REPLY_STRING)
    {
        // 用 str + len 构造，二进制安全
        value.assign(reply->str, reply->len);
        ok = true;
    }
    // REDIS_REPLY_NIL 表示 key 不存在，value 保持原样

    freeReplyObject(reply);
    return ok;
}

bool RedisDAO::LPush(const std::string& key, const std::string& value)
{
    redisReply* reply = Command("LPUSH %b %b",
                                key.data(), key.size(),
                                value.data(), value.size());
    if (reply == nullptr)
        return false;

    // 返回值是推完以后的列表长度
    bool ok = (reply->type == REDIS_REPLY_INTEGER);
    freeReplyObject(reply);
    return ok;
}

bool RedisDAO::RPush(const std::string& key, const std::string& value)
{
    redisReply* reply = Command("RPUSH %b %b",
                                key.data(), key.size(),
                                value.data(), value.size());
    if (reply == nullptr)
        return false;

    bool ok = (reply->type == REDIS_REPLY_INTEGER);
    freeReplyObject(reply);
    return ok;
}

bool RedisDAO::LPop(const std::string& key, std::string& value)
{
    redisReply* reply = Command("LPOP %b", key.data(), key.size());
    if (reply == nullptr)
        return false;

    bool ok = false;
    if (reply->type == REDIS_REPLY_STRING)
    {
        value.assign(reply->str, reply->len);
        ok = true;
    }
    // REDIS_REPLY_NIL 表示列表为空

    freeReplyObject(reply);
    return ok;
}

bool RedisDAO::RPop(const std::string& key, std::string& value)
{
    redisReply* reply = Command("RPOP %b", key.data(), key.size());
    if (reply == nullptr)
        return false;

    bool ok = false;
    if (reply->type == REDIS_REPLY_STRING)
    {
        value.assign(reply->str, reply->len);
        ok = true;
    }

    freeReplyObject(reply);
    return ok;
}

bool RedisDAO::LTrim(const std::string& key, long long start, long long stop)
{
    redisReply* reply = Command("LTRIM %b %lld %lld",
                                key.data(), key.size(), start, stop);
    if (reply == nullptr)
        return false;

    // LTRIM 回复 +OK；key 不存在也回 OK（当空列表）
    bool ok = (reply->type == REDIS_REPLY_STATUS &&
               reply->str != nullptr &&
               strcmp(reply->str, "OK") == 0);
    freeReplyObject(reply);
    return ok;
}

bool RedisDAO::HSet(const std::string& key, const std::string& hkey, const std::string& value)
{
    redisReply* reply = Command("HSET %b %b %b",
                                key.data(), key.size(),
                                hkey.data(), hkey.size(),
                                value.data(), value.size());
    if (reply == nullptr)
        return false;

    // 1 = 新增字段，0 = 覆盖已有字段，都算成功
    bool ok = (reply->type == REDIS_REPLY_INTEGER);
    freeReplyObject(reply);
    return ok;
}

bool RedisDAO::HSet(const char* key, const char* hkey, const char* hvalue, size_t hvaluelen)
{
    // hvalue 用 %b 加显式长度，中间有 '\0' 也不会断
    redisReply* reply = Command("HSET %s %s %b", key, hkey, hvalue, hvaluelen);
    if (reply == nullptr)
        return false;

    bool ok = (reply->type == REDIS_REPLY_INTEGER);
    freeReplyObject(reply);
    return ok;
}

std::string RedisDAO::HGet(const std::string& key, const std::string& hkey)
{
    redisReply* reply = Command("HGET %b %b",
                                key.data(), key.size(),
                                hkey.data(), hkey.size());
    if (reply == nullptr)
        return std::string();

    std::string value;
    if (reply->type == REDIS_REPLY_STRING)
        value.assign(reply->str, reply->len);
    // NIL 表示字段不存在，返回空串

    freeReplyObject(reply);
    return value;
}

bool RedisDAO::Del(const std::string& key)
{
    redisReply* reply = Command("DEL %b", key.data(), key.size());
    if (reply == nullptr)
        return false;

    // 返回值是被删除的键数量，0 表示键本来就不存在，但命令本身成功
    bool ok = (reply->type == REDIS_REPLY_INTEGER);
    freeReplyObject(reply);
    return ok;
}

bool RedisDAO::ExistsKey(const std::string& key)
{
    redisReply* reply = Command("EXISTS %b", key.data(), key.size());
    if (reply == nullptr)
        return false;

    bool exists = (reply->type == REDIS_REPLY_INTEGER && reply->integer > 0);
    freeReplyObject(reply);
    return exists;
}

bool RedisDAO::Expire(const std::string& key, int ttl_sec)
{
    if (ttl_sec <= 0)
    {
        LogError("Expire", "ttl_sec 必须 > 0");
        return false;
    }

    redisReply* reply = Command("EXPIRE %b %d", key.data(), key.size(), ttl_sec);
    if (reply == nullptr)
        return false;

    // 1 = 键存在，TTL 设上了；0 = 键不存在，什么都没发生
    bool ok = (reply->type == REDIS_REPLY_INTEGER && reply->integer == 1);
    freeReplyObject(reply);
    return ok;
}

bool RedisDAO::Ttl(const std::string& key, long long& seconds)
{
    redisReply* reply = Command("TTL %b", key.data(), key.size());
    if (reply == nullptr)
        return false;

    bool ok = false;
    if (reply->type == REDIS_REPLY_INTEGER)
    {
        seconds = reply->integer;   // -2 不存在 / -1 无过期 / >=0 剩余秒数
        ok = true;
    }

    freeReplyObject(reply);
    return ok;
}



// ============================================================
// 内部：统一命令出口
// ============================================================

redisReply* RedisDAO::Command(const char* fmt, ...)
{
    if (con.ctx == nullptr)
    {
        LogError("Command", "连接的 ctx 为空，请先 Connect");
        return nullptr;
    }

    // redisvCommand 是 redisCommand 的变参列表版本
    va_list ap;
    va_start(ap, fmt);
    redisReply* reply = (redisReply*)redisvCommand(con.ctx, fmt, ap);
    va_end(ap);

    if (reply == nullptr)
    {
        // 连接层故障：网络断了、服务挂了、超时
        char buf[512];
        snprintf(buf, sizeof(buf),
                 "命令发送失败 cmd=\"%s\" err=%s(%d) errstr=%s",
                 fmt, ErrName(con.ctx->err), con.ctx->err, con.ctx->errstr);
        LogError("Command", buf);
        return nullptr;
    }

    if (reply->type == REDIS_REPLY_ERROR)
    {
        // 命令层错误：连接是好的，服务端拒绝了这条命令
        char buf[512];
        snprintf(buf, sizeof(buf), "服务端报错 cmd=\"%s\" %s",
                 fmt, reply->str ? reply->str : "(null)");
        LogError("Command", buf);
    }

    return reply;
}
