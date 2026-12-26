cmake_minimum_required(VERSION 3.16)
project(reactor CXX)

# 统一 C++17 + 线程,跟你手搓的 -std=c++17 -pthread 对齐
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)  # 让 C/C++ 语言服务读 compile_commands.json 做补全/红线

# 源码根：server/code（源码都挪进 code/ 了）
set(SRC_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/code)

# include 根:
#   ${SRC_ROOT}       -> 解决 net/server.h, threadpool/threadpool.h, proto/myProto.h ...
#   ${SRC_ROOT}/db    -> db/ 自己是一棵小树，db 里的头互相用 "Connection/AbstractConnection.h" 这种相对 db 根的写法
#   ${MYHEAD_DIR}     -> 解决裸的 myhead.h(server.h 里写 #include"myhead.h")
set(MYHEAD_DIR /home/lenovo/cppcode)

# ===== 主程序:server =====
add_executable(server
    ${SRC_ROOT}/main.cpp
    ${SRC_ROOT}/net/server.cpp
    ${SRC_ROOT}/service/service.cpp
    ${SRC_ROOT}/threadpool/threadpool.cpp
    ${SRC_ROOT}/proto/myProto.cpp
    ${SRC_ROOT}/db/Config/MySQLConfig.cpp
    ${SRC_ROOT}/db/Config/PoolConfig.cpp
    ${SRC_ROOT}/db/Config/RedisConfig.cpp
    ${SRC_ROOT}/db/Connection/MySQLConnection.cpp
    ${SRC_ROOT}/db/Connection/RedisConnection.cpp
    ${SRC_ROOT}/db/ConnectionPool/ConnectionPool.cpp
    ${SRC_ROOT}/db/DAO/MySQLDAO.cpp
    ${SRC_ROOT}/db/DAO/RedisDAO.cpp
)
target_include_directories(server PUBLIC ${SRC_ROOT} ${MYHEAD_DIR} ${SRC_ROOT}/db)
target_link_directories(server PRIVATE /usr/local/lib /usr/lib64/mysql)
target_link_libraries(server PRIVATE pthread hiredis mysqlclient)
# hiredis 在 /usr/local/lib，不在默认动态库搜索路径里，运行时也带上
set_target_properties(server PROPERTIES BUILD_RPATH "/usr/local/lib")

# 调试期方便定位,等价于 Makefile 里的 -g -O0
if(CMAKE_BUILD_TYPE STREQUAL "Debug" OR CMAKE_BUILD_TYPE STREQUAL "")
    target_compile_options(server PRIVATE -g -O0)
endif()

# ===== 单元测试 =====
# 单测统一走 test/Makefile（make test01 ...），这里不再维护第二套构建。
# 原因：不同测试要链接不同模块（proto / server / db 池），在 CMake 里重复维护一遍
# 只会两套口径漂移（之前 test 段就是旧的，编不过）。
