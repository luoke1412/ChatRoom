#pragma once
#include <chrono>
#include <optional>
#include <string>

/**
 * 连接池配置：池子自身的参数，和连接类型无关。
 * 纯数据结构，不做单例；由 main(组装根)用 load 读好，值传给 ConnectionPool。
 * 注意：运行时的连接计数(curentSize)不属于配置，住在 ConnectionPool 里
 */
struct PoolConfig
{
    // ============================================================
    // 均从配置文件中读
    // ============================================================
    int initSize = 0;                                  // 预建连接数
    int maxSize = 0;                                   // 连接总数上限

    std::chrono::seconds inspectIntervalSec{15};       // 巡检间隔时间
    std::chrono::milliseconds acquireTimeoutMs{3000};  // 借连接的最长等待
    std::chrono::seconds maxIdleSec{60};               // 最大空闲时间，超过就淘汰
    std::chrono::seconds connectTimeoutSec{2};         // 建连超时(给 factory 造连接用)
    std::chrono::seconds pingTimeoutSec{1};            // 探活超时

    /**
     * [C++17 特性 std::optional 说明] (详细说明见 RedisConfig.h)
     * 作用：成功返回一个 PoolConfig；失败返回 std::nullopt。
     * 适用场景：解析/查找这类失败是正常结果的函数。
     * 对比旧写法：bool + 输出参数容易忘判；返回指针要管堆内存；返回默认值分不清空与失败。
     *
     * 参数：path JSON 配置文件路径(读其中的 pool / inspect / timeout 三段)
     * 返回值：成功返回填好的配置；打开失败 / 解析失败 / 字段缺失或非法返回 std::nullopt
     * 函数作用：读 JSON，填池子参数
     */
    static std::optional<PoolConfig> load(const std::string& path);
};
