#pragma once
#include <cstdint>
#include <optional>
#include <string>

/**
 * Redis 连接配置：只有建 RedisConnection 的地方(即 main 里的 factory 闭包)用它。
 * 纯数据，不抽象、不做单例
 */
struct RedisConfig
{
    std::string host;
    uint16_t port = 6379;
    std::string passWd;

    /**
     * [C++17 特性 std::optional 说明]
     * 作用：表示「可能有值，也可能没有值」—— 读成功返回装着配置的 optional；
     *      失败返回 std::nullopt(空)。
     * 适用场景：解析配置、查表、搜索这类「查不到是正常结果」的函数，用它当返回值。
     * 对比旧写法(17 以前)：
     *   - bool load(path, Config& out)：输出参数，调用方要先造对象再判 bool，容易漏判；
     *   - 返回 Config* / unique_ptr：值得放堆上，要管释放；
     *   - 返回一个默认 Config：分不清「没读到」和「读到一个空配置」。
     * optional 是值语义(值在栈上)，判空就 if (!cfg)，取值 *cfg / cfg->host。
     *
     * 参数：path JSON 配置文件路径(读其中的 redis 段)
     * 返回值：成功返回填好的配置；打开失败 / 解析失败 / 字段缺失返回 std::nullopt
     * 函数作用：读 JSON，填 Redis 连接参数
     */
    static std::optional<RedisConfig> load(const std::string& path);
};
