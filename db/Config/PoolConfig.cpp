#include "Config/PoolConfig.h"
#include <nlohmann/json.hpp>
#include <fstream>
#include <iostream>

namespace {
bool readJson(const std::string& path, nlohmann::json& out)
{
    std::ifstream in(path, std::ios::in);
    if (!in.is_open())
    {
        std::cerr << "[PoolConfig] 打开失败: " << path << "\n";
        return false;
    }
    try
    {
        in >> out;   // 一步解析整个 JSON
    }
    catch (const nlohmann::json::parse_error& e)
    {
        std::cerr << "[PoolConfig] JSON 解析失败: " << e.what() << "\n";
        return false;
    }
    return true;
}
} // namespace

std::optional<PoolConfig> PoolConfig::load(const std::string& path)
{
    nlohmann::json cfg;
    if (!readJson(path, cfg)) return std::nullopt;

    PoolConfig conf;
    try
    {
        conf.initSize = cfg.at("pool").at("initSize").get<int>();
        conf.maxSize  = cfg.at("pool").at("maxSize").get<int>();

        conf.acquireTimeoutMs = std::chrono::milliseconds(
            cfg.at("timeout").at("acquireTimeoutMs").get<int>());
        conf.connectTimeoutSec = std::chrono::seconds(
            cfg.at("timeout").at("connectTimeoutSec").get<int>());

        conf.inspectIntervalSec = std::chrono::seconds(
            cfg.at("inspect").at("inspectIntervalSec").get<int>());
        conf.maxIdleSec = std::chrono::seconds(
            cfg.at("inspect").at("maxIdleSec").get<int>());

        // pingTimeoutSec：mysql 的老配置里没有这一段，缺了就用默认值 1s
        const auto& insp = cfg.at("inspect");
        if (insp.count("pingTimeoutSec") > 0)
        {
            conf.pingTimeoutSec = std::chrono::seconds(insp.at("pingTimeoutSec").get<int>());
        }
    }
    catch (const nlohmann::json::exception& e)
    {
        std::cerr << "[PoolConfig] 字段缺失或类型错误: " << e.what() << "\n";
        return std::nullopt;
    }

    if (conf.initSize <= 0 || conf.maxSize < conf.initSize)
    {
        std::cerr << "[PoolConfig] 参数非法: 要求 0 < initSize <= maxSize\n";
        return std::nullopt;
    }
    return conf;
}
