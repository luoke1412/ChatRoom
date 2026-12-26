#include "Config/MySQLConfig.h"
#include <nlohmann/json.hpp>
#include <fstream>
#include <iostream>
std::optional<MySQLConfig> MySQLConfig::load(const std::string& path)
{
    std::ifstream in(path, std::ios::in);
    if (!in.is_open())
    {
        std::cerr << "[MySQLConfig] 打开失败: " << path << "\n";
        return std::nullopt;
    }

    nlohmann::json cfg;
    try
    {
        in >> cfg;
    }
    catch (const nlohmann::json::parse_error& e)
    {
        std::cerr << "[MySQLConfig] JSON 解析失败: " << e.what() << "\n";
        return std::nullopt;
    }

    MySQLConfig conf;
    try
    {
        conf.host          = cfg.at("mysql").at("host").get<std::string>();
        conf.port          = cfg.at("mysql").at("port").get<uint16_t>();
        conf.user          = cfg.at("mysql").at("user").get<std::string>();
        conf.passwd        = cfg.at("mysql").at("passwd").get<std::string>();
        conf.db            = cfg.at("mysql").at("db").get<std::string>();
        conf.character_set = cfg.at("mysql").at("character_set").get<std::string>();
    }
    catch (const nlohmann::json::exception& e)
    {
        std::cerr << "[MySQLConfig] 字段缺失或类型错误: " << e.what() << "\n";
        return std::nullopt;
    }
    return conf;
}
