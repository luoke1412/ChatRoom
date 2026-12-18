#include "DAO/MySQLDAO.h"
#include <iostream>


// libmysqlclient 是 C 库，内部有两份状态要初始化：
// 1. 库级全局状态：mysql_library_init() —— 只需一次，且不是线程安全的 → 在 pool.start() 里起线程前单线程调
// 2. 每线程状态：线程第一次调 MySQL API 前要 mysql_thread_init()，线程退出前 mysql_thread_end()
//    → 用下面这个 thread_local 对象兜住：业务线程第一次构造 DAO 时自动 init，线程结束时自动 end
struct MySQLThreadGuard
{
    /**
     * 参数：无
     * 返回值：无
     * 函数作用：本线程第一次构造时调用 mysql_thread_init，初始化本线程的 MySQL 状态
     */
    MySQLThreadGuard() { mysql_thread_init(); }

    /**
     * 参数：无
     * 返回值：无
     * 函数作用：线程退出时调用 mysql_thread_end，清理本线程的 MySQL 状态
     */
    ~MySQLThreadGuard() { mysql_thread_end(); }
};
thread_local MySQLThreadGuard tlsGuard;

// ============================================================
// 构造：把池子交出来的抽象连接还原成具体连接(唯一的向下转型关口)
//
// [为什么这里用 dynamic_cast，而不是 static_cast]
// 池子交出来的是 AbstractConnection&(类型被擦掉了)，DAO 要摸到 mysql 句柄，必须知道它真是 MySQLConnection。
// - dynamic_cast：运行时检查类型(靠 RTTI；要求基类是多态类型——AbstractConnection 有虚析构/纯虚函数，满足)。
//   引用形式转错抛 std::bad_cast；指针形式转错返回 nullptr。适合这种「运行时才知道具体类型」的场合。
// - static_cast：只在编译期换个类型标签，不做任何检查。传错连接不会报错、不抛异常，
//   接着拿错对象当 MySQLConnection 用 = 未定义行为(UB)，可能崩溃也可能安静地读脏内存。
// 代价是每次转型多一次运行时检查，但只在构造 DAO 时做一次，可忽略。
//
// [为什么抛了 bad_cast 会 Aborted，以及该在哪接]
// 抛出的异常如果沿调用栈一路没人接，到达线程入口 → std::terminate → abort() → 进程被 OS 杀掉。
// 所以调用方(业务线程/任务边界)要包 try-catch：接住、打日志、丢掉这次请求，服务器继续跑。
// 见 client.cpp 里线程 lambda 的 try-catch 和 testWrongConn()。
// ============================================================
MySQLDAO::MySQLDAO(AbstractConnection& con) : con(dynamic_cast<MySQLConnection&>(con))
                                                //运行时检查类型
{
    // 引用一下 tlsGuard，确保当前线程的 thread_local 守卫被构造(即做过 mysql_thread_init)
    (void)tlsGuard;
}


MySQLDAO::~MySQLDAO()
{
}


bool MySQLDAO::Update(std::string sql)
{
    if (!con.isAlive())
    {
        std::cerr << "[MySQLDAO][Update] 连接无效\n";
        return false;
    }

    if (mysql_query(con.mysql, sql.c_str()) != 0)
    {
        std::cerr << "[MySQLDAO][Update] " << mysql_error(con.mysql) << "\n";
        return false;
    }
    return true;
}


resRtr MySQLDAO::Select(std::string sql)
{
    if (con.mysql == nullptr)
    {
        std::cerr << "[MySQLDAO][Select] 连接无效\n";
        return resRtr();
    }

    if (mysql_query(con.mysql, sql.c_str()) != 0)
    {
        std::cerr << "[MySQLDAO][Select] " << mysql_error(con.mysql) << "\n";
        return resRtr();
    }

    MYSQL_RES* res = mysql_store_result(con.mysql);
    if (res == nullptr)
    {
        std::cerr << "[MySQLDAO][Select] store_result 失败: " << mysql_error(con.mysql) << "\n";
        return resRtr();
    }
    return resRtr(res);
}


bool MySQLDAO::Update(std::vector<std::string> sqls)
{
    if (con.mysql == nullptr)
    {
        std::cerr << "[MySQLDAO][Update(vector)] 连接无效\n";
        return false;
    }

    if (mysql_query(con.mysql, "BEGIN") != 0)
    {
        std::cerr << "[MySQLDAO][Update(vector)] BEGIN 失败: " << mysql_error(con.mysql) << "\n";
        return false;
    }

    for (const std::string& sql : sqls)
    {
        if (mysql_query(con.mysql, sql.c_str()) != 0)
        {
            std::cerr << "[MySQLDAO][Update(vector)] " << mysql_error(con.mysql) << "\n";
            mysql_query(con.mysql, "ROLLBACK");
            return false;
        }
    }

    if (mysql_query(con.mysql, "COMMIT") != 0)
    {
        std::cerr << "[MySQLDAO][Update(vector)] COMMIT 失败: " << mysql_error(con.mysql) << "\n";
        mysql_query(con.mysql, "ROLLBACK");
        return false;
    }
    return true;
}


bool MySQLDAO::Update(std::string sql, int n)
{
    if (con.mysql == nullptr)
    {
        std::cerr << "[MySQLDAO][Update(sql,n)] 连接无效\n";
        return false;
    }
    if (n <= 0)
    {
        std::cerr << "[MySQLDAO][Update(sql,n)] n 必须大于 0\n";
        return false;
    }

    if (mysql_query(con.mysql, "BEGIN") != 0)
    {
        std::cerr << "[MySQLDAO][Update(sql,n)] BEGIN 失败: " << mysql_error(con.mysql) << "\n";
        return false;
    }

    for (int i = 0; i < n; i++)
    {
        if (mysql_query(con.mysql, sql.c_str()) != 0)
        {
            std::cerr << "[MySQLDAO][Update(sql,n)] " << mysql_error(con.mysql) << "\n";
            mysql_query(con.mysql, "ROLLBACK");
            return false;
        }
    }

    if (mysql_query(con.mysql, "COMMIT") != 0)
    {
        std::cerr << "[MySQLDAO][Update(sql,n)] COMMIT 失败: " << mysql_error(con.mysql) << "\n";
        mysql_query(con.mysql, "ROLLBACK");
        return false;
    }
    return true;
}
