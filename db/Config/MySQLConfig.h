#pragma once
#include <cstdint>
#include <optional>
#include <string>

// 设计笔记(2026-12-17)：
// 配置不做抽象、不做单例。多态表达行为，配置只是数据，用结构体表达就够。
// 抽象成 AbstractConfig 会逼 initConnection 接基类引用，子类里还得 dynamic_cast 转回具体类型——
// 调用方明明知道具体类型，这层虚函数就白挂了。
// 「只有池子认识配置」靠的是不把配置对象递给别人(不进公共接口、不给 getter)，
// 不是靠 friend / private 关键字。

/**
 * MySQL 连接配置：只有建 MySQLConnection 的地方(即 main 里的 factory 闭包)用它。
 * 纯数据，不抽象、不做单例
 */
struct MySQLConfig
{
    std::string host;
    uint16_t port = 3306;
    std::string user;
    std::string passwd;
    std::string db;
    std::string character_set;

    /**
     * [C++17 特性 std::optional 说明] (详细说明见 RedisConfig.h)
     * 作用：可能返回一个配置，也可能什么都没有(std::nullopt)。
     * 适用场景：解析/查找这类失败是正常结果的函数。
     * 对比旧写法：bool + 输出参数容易忘判；返回指针要管堆内存；返回默认值分不清空与失败。
     *
     * 参数：path JSON 配置文件路径(读其中的 mysql 段)
     * 返回值：成功返回填好的配置；打开失败 / 解析失败 / 字段缺失返回 std::nullopt
     * 函数作用：读 JSON，填 MySQL 连接参数
     */
    static std::optional<MySQLConfig> load(const std::string& path);
};
