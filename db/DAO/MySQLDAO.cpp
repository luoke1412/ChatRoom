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
// 预处理语句(二进制协议)的公共小步骤：给每个 ? 绑一个字符串参数
// MYSQL_BIND 里的 buffer / length 都是指针，指向的外部内存(参数串、长度数组)必须活到
// execute 之后，所以 binds / lens 由调用方声明、传引用进来填。
// mysql_stmt_bind_param 的返回惯例：0 = 成功，非 0 = 失败。
// ============================================================
static bool bindStringParams(MYSQL_STMT* stmt, const std::vector<std::string>& params,
                             std::vector<MYSQL_BIND>& binds, std::vector<unsigned long>& lens)
{
    binds.assign(params.size(), MYSQL_BIND{});
    lens.assign(params.size(), 0);
    for (size_t i = 0; i < params.size(); i++)
    {
        binds[i].buffer_type = MYSQL_TYPE_STRING;
        binds[i].buffer = const_cast<char*>(params[i].data());
        binds[i].buffer_length = static_cast<unsigned long>(params[i].size());
        lens[i] = static_cast<unsigned long>(params[i].size());
        binds[i].length = &lens[i];
        binds[i].is_null = nullptr;   // 参数没有 NULL
    }
    return mysql_stmt_bind_param(stmt, binds.data()) == 0;
}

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


unsigned int MySQLDAO::LastErrno() const
{
     if (con.mysql == nullptr) return 0;
    if (last_errno!= 0) return last_errno;   // 优先返回语句级错误
    return mysql_errno(con.mysql);              // 兜底：连接级
}


bool MySQLDAO::Update(const std::string& sql, const std::vector<std::string>& params)
{
    last_errno = 0;  //进来重新更新

    if (con.mysql == nullptr)
    {
        std::cerr << "[MySQLDAO][Update(params)] 连接无效\n";
        return false;
    }

    MYSQL_STMT* stmt = mysql_stmt_init(con.mysql);
    if (stmt == nullptr)
    {
        std::cerr << "[MySQLDAO][Update(params)] mysql_stmt_init 失败: " << mysql_error(con.mysql) << "\n";
        return false;
    }

    bool ok = true;
    if (mysql_stmt_prepare(stmt, sql.c_str(), static_cast<unsigned long>(sql.size())) != 0)
    {
        std::cerr << "[MySQLDAO][Update(params)] prepare 失败: " << mysql_stmt_error(stmt) << "\n";
        ok = false;
    }
    else if (mysql_stmt_param_count(stmt) != params.size())
    {
        // 占位符和值个数对不上：接着绑会错位，直接拦下
        std::cerr << "[MySQLDAO][Update(params)] 占位符 " << mysql_stmt_param_count(stmt)
                  << " 个，参数 " << params.size() << " 个，不一致\n";
        ok = false;
    }
    else
    {
        std::vector<MYSQL_BIND> binds;
        std::vector<unsigned long> lens;
        if (!params.empty() && !bindStringParams(stmt, params, binds, lens))
        {
            std::cerr << "[MySQLDAO][Update(params)] bind_param 失败: " << mysql_stmt_error(stmt) << "\n";
            ok = false;
        }
        else if (mysql_stmt_execute(stmt) != 0)
        {
            //获取1062
           last_errno=mysql_stmt_errno(stmt);
            std::cerr << "[MySQLDAO][Update(params)] execute 失败: " << mysql_stmt_error(stmt) << "\n";
            ok = false;
        }
    }

    mysql_stmt_close(stmt);
    return ok;
}


std::optional<Rows> MySQLDAO::Select(const std::string& sql, const std::vector<std::string>& params)
{
    if (con.mysql == nullptr)
    {
        std::cerr << "[MySQLDAO][Select(params)] 连接无效\n";
        return std::nullopt;
    }

    MYSQL_STMT* stmt = mysql_stmt_init(con.mysql);
    if (stmt == nullptr)
    {
        std::cerr << "[MySQLDAO][Select(params)] mysql_stmt_init 失败: " << mysql_error(con.mysql) << "\n";
        return std::nullopt;
    }

    Rows rows;
    bool ok = true;

    if (mysql_stmt_prepare(stmt, sql.c_str(), static_cast<unsigned long>(sql.size())) != 0)
    {
        std::cerr << "[MySQLDAO][Select(params)] prepare 失败: " << mysql_stmt_error(stmt) << "\n";
        ok = false;
    }
    else if (mysql_stmt_param_count(stmt) != params.size())
    {
        std::cerr << "[MySQLDAO][Select(params)] 占位符 " << mysql_stmt_param_count(stmt)
                  << " 个，参数 " << params.size() << " 个，不一致\n";
        ok = false;
    }
    else
    {
        std::vector<MYSQL_BIND> paramBinds;
        std::vector<unsigned long> paramLens;
        if (!params.empty() && !bindStringParams(stmt, params, paramBinds, paramLens))
        {
            std::cerr << "[MySQLDAO][Select(params)] bind_param 失败: " << mysql_stmt_error(stmt) << "\n";
            ok = false;
        }
        else if (mysql_stmt_execute(stmt) != 0)
        {
            std::cerr << "[MySQLDAO][Select(params)] execute 失败: " << mysql_stmt_error(stmt) << "\n";
            ok = false;
        }
        else
        {
            // 结果集有几列：从结果元数据里拿(mysql_stmt_result_metadata 给的 MYSQL_RES 要自己 free)
            MYSQL_RES* meta = mysql_stmt_result_metadata(stmt);
            if (meta == nullptr)
            {
                std::cerr << "[MySQLDAO][Select(params)] 取结果元数据失败(或这条 SQL 没有结果集): "
                          << mysql_stmt_error(stmt) << "\n";
                ok = false;
            }
            else
            {
                const unsigned int ncols = mysql_num_fields(meta);
                mysql_free_result(meta);

                // 第一遍绑定：buffer 故意留空(长度 0)。fetch 时 MySQL 仍然会把每格的真实长度
                // 写进 length、是不是 NULL 写进 is_null，只是数据不搬——我们再按长度去取。
                std::vector<MYSQL_BIND> resBinds(ncols, MYSQL_BIND{});
                std::vector<unsigned long> cellLens(ncols, 0);
                std::unique_ptr<bool[]> isNull(new bool[ncols]());
                for (unsigned int i = 0; i < ncols; i++)
                {
                    resBinds[i].buffer_type = MYSQL_TYPE_STRING;
                    resBinds[i].buffer = nullptr;
                    resBinds[i].buffer_length = 0;
                    resBinds[i].length = &cellLens[i];
                    resBinds[i].is_null = &isNull[i];
                }

                if (mysql_stmt_bind_result(stmt, resBinds.data()) != 0)
                {
                    std::cerr << "[MySQLDAO][Select(params)] bind_result 失败: " << mysql_stmt_error(stmt) << "\n";
                    ok = false;
                }
                else if (mysql_stmt_store_result(stmt) != 0)
                {
                    std::cerr << "[MySQLDAO][Select(params)] store_result 失败: " << mysql_stmt_error(stmt) << "\n";
                    ok = false;
                }
                else
                {
                    while (ok)
                    {
                        int rc = mysql_stmt_fetch(stmt);
                        if (rc == MYSQL_NO_DATA) break;
                        // buffer 是空的，有数据的列都会报截断(MYSQL_DATA_TRUNCATED)：这是预期；
                        // 其它非 0 才是真错
                        if (rc != 0 && rc != MYSQL_DATA_TRUNCATED)
                        {
                            std::cerr << "[MySQLDAO][Select(params)] fetch 失败: " << mysql_stmt_error(stmt) << "\n";
                            ok = false;
                            break;
                        }

                        Row row;
                        row.reserve(ncols);
                        for (unsigned int i = 0; i < ncols; i++)
                        {
                            if (isNull[i])
                            {
                                row.emplace_back();   // NULL 列按空串给
                                continue;
                            }
                            std::string cell(cellLens[i], '\0');
                            if (cellLens[i] > 0)
                            {
                                // 按这一格的真实长度，把数据从当前行搬进 cell
                                MYSQL_BIND colBind{};
                                colBind.buffer_type = MYSQL_TYPE_STRING;
                                colBind.buffer = &cell[0];
                                colBind.buffer_length = cellLens[i];
                                colBind.length = &cellLens[i];
                                if (mysql_stmt_fetch_column(stmt, &colBind, i, 0) != 0)
                                {
                                    std::cerr << "[MySQLDAO][Select(params)] fetch_column 失败: "
                                              << mysql_stmt_error(stmt) << "\n";
                                    ok = false;
                                    break;
                                }
                            }
                            row.push_back(std::move(cell));
                        }
                        if (ok) rows.push_back(std::move(row));
                    }
                }
            }
        }
    }

    mysql_stmt_close(stmt);
    if (!ok)
    {
        return std::nullopt;
    }
    return rows;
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
