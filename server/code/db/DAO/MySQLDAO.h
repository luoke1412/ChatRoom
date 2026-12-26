/**
 * 1.为什么不抽象DAO--->它们两个增删改查的差异太大了
 * 2.DAO外部只拿得到抽象的连接，那么是选择把DAO内部的成员也变成抽象的，还是说进来过后强转？
 * --->强转。 
 * 一是坑：
 * 把增删改查做成 AbstractConnection 的虚函数，等于要求 Redis 连接也实现「查找 / 修改」：

- MySQL 说的是 SQL 语句，Redis 说的是 键值命令（SET/GET/LPUSH），这俩没有共同行为。硬塞进一个基类，只能是胖接口——Redis 那边的方法永远返回空/抛异常，或者
- 结果类型也得抽象（MYSQL_RES* 和 redisReply* 根本不是一个东西）——
你那条「返回值同理还是要抽象」说到一半其实就卡住了，最后就会变成虚函数内部 dynamic_cast 回来。
转型没消失，只是被埋进了连接类里，外面看着干净，底下还是转。
- 还有一层：DAO 的职责是「业务语义 → 协议操作」的翻译（注册就是 INSERT、在线态就是 SET）。全扔给连接，DAO 就真的只剩一张皮了。
-  再加一条判据：抽象基类里该放的是「所有子类都真有的行为」——现在只有 Ping / free / isAlive / 时间戳，
这些是连接生命周期和健康的事。CRUD 不是

 *关于二内部强转破坏抽象这件事：
 抽象没有规定「谁都不许转型」。它只对不想知道具体类型的人负责
 池子把 ConPtr 交出来的时候类型被擦掉了，这没关系——谁接过来、谁知道要干什么，谁就把它还原回去
 一句话：连接池只用认识AbstactConnection，它要同时管 Redis 和 MySQL 两种连接，它才是多态的受益人
        而MysqlDAO和RedisDAO认识各自的连接本来就是天经地义的
        抽象不是禁止转型，是让不需要知道具体类型的人不必知道。
池子不知道自己是 Redis 还是 MySQL 池 → 它用基类；DAO 不知道就干不了活 → 它用具体类。
中间那一下转型，收在边界一处，有检查。
*/
#pragma once
#include"Connection/MySQLConnection.h"
#include<vector>
#include<memory>
#include<optional>
#include<string>
 //MYSQL_RES 必须用 mysql_free_result 释放，不能 delete —— 给它配个自定义删除器
struct MysqlResDeleter
{
    void operator()(MYSQL_RES* res) const
    {
        if (res != nullptr) mysql_free_result(res);
    }
};
using resRtr=std::unique_ptr<MYSQL_RES,MysqlResDeleter>;
// 预处理查询的结果：一行 = 各列的值(按真实字节长度取成 string，NULL 列给空串)
using Row=std::vector<std::string>;
using Rows=std::vector<Row>;
class MySQLDAO
{

private:
    MySQLConnection& con;
    uint32_t last_errno=0;   // 缓存最近一次操作的错误码
public:
    /**
     * 参数：con 借来的连接(引用，不拥有)
     * 返回值：无
     * 函数作用：构造 DAO，只借用连接；顺带保证当前线程已做过 MySQL 线程级初始化
     */
    explicit MySQLDAO(AbstractConnection& con);

    /**
     * 参数：无
     * 返回值：无
     * 函数作用：析构；什么都不做(连接归池子管，这里不能释放)
     */
    ~MySQLDAO();

    /**
     * 参数：sql 一条增删改 SQL
     * 返回值：true 执行成功；false 连接无效或执行失败
     * 函数作用：执行单条 SQL(mysql_query)
     */
    bool Update(std::string sql);

    /**
     * 参数1：sql —— 带 ? 占位的 SQL(骨架，值不参加拼串)
     * 参数2：params —— 按顺序填给各个 ? 的值(个数必须和 ? 的个数一致)
     * 返回值：true 执行成功；false 连接无效 / 占位符个数对不上 / prepare 或 execute 失败
     * 函数作用：预处理语句版 Update：mysql_stmt_prepare 把 SQL 骨架解析好，
     *          每个 ? 用 mysql_stmt_bind_param 单独绑定后 execute。
     *          值里的引号、反斜杠只是普通数据，拼不进 SQL 语法(没有注入)
     */
    bool Update(const std::string& sql,const std::vector<std::string>& params);

    /**
     * 参数：无
     * 返回值：最近一次 MySQL API 调用失败时的错误码(mysql_errno)；连接无效或没出过错返回 0
     * 函数作用：给上层区分失败原因用，例如 1062(ER_DUP_ENTRY) = 唯一键冲突
     */
    unsigned int LastErrno() const;

    /**
     * 参数：sql 一条查询 SQL
     * 返回值：结果集智能指针(自动 mysql_free_result)；失败返回空
     * 函数作用：执行查询并取出结果集(mysql_store_result)
     */
    resRtr Select(std::string sql);

    /**
     * 参数1：sql —— 带 ? 占位的查询 SQL
     * 参数2：params —— 按顺序填给各个 ? 的值
     * 返回值：有值 = 结果集(0 行就是空 Rows)；
     *        nullopt = 查询本身出错(连接坏 / SQL 错 / prepare 或 execute 失败)
     * 函数作用：预处理语句版 Select：执行后把每行每列按真实字节长度取成 std::string
     */
    std::optional<Rows> Select(const std::string& sql,const std::vector<std::string>& params);

    /**
     * 参数：sqls 要原子执行的一组 SQL
     * 返回值：true 全部成功并提交；false 任一条失败(已回滚)
     * 函数作用：事务包裹：BEGIN → 逐条执行 → 全部成功 COMMIT，任一条失败 ROLLBACK。
     *          用 SQL 发 BEGIN/COMMIT/ROLLBACK，不动 autocommit 开关，连接状态原样回池
     */
    bool Update(std::vector<std::string>);

    /**
     * 参数：sql 要重复执行的 SQL
     * 参数：n 执行次数(必须大于 0)
     * 返回值：true 全部成功并提交；false 参数非法或任一次失败(已回滚)
     * 函数作用：事务包裹下执行同一条 SQL 共 n 次：全成 COMMIT，任一失败 ROLLBACK
     */
    bool Update(std::string sql,int n);
};
