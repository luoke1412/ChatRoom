#include "Config/RedisConfig.h"
#include <nlohmann/json.hpp>
#include <fstream>
#include <iostream>

std::optional<RedisConfig> RedisConfig::load(const std::string& path)
{
    std::ifstream in(path, std::ios::in);
    if (!in.is_open())
    {
        std::cerr << "[RedisConfig] 打开失败: " << path << "\n";
        return std::nullopt;
    }

    nlohmann::json cfg;
    try
    {
        in >> cfg;
    }
    catch (const nlohmann::json::parse_error& e)
    {
        std::cerr << "[RedisConfig] JSON 解析失败: " << e.what() << "\n";
        return std::nullopt;
    }

    RedisConfig conf;
    try
    {
        conf.host   = cfg.at("redis").at("host").get<std::string>();
        conf.port   = cfg.at("redis").at("port").get<uint16_t>();
        conf.passWd = cfg.at("redis").at("passWd").get<std::string>();
    }
    catch (const nlohmann::json::exception& e)
    {
        std::cerr << "[RedisConfig] 字段缺失或类型错误: " << e.what() << "\n";
        return std::nullopt;
    }
    return conf;
}
