cmake_minimum_required(VERSION 3.16)
project(reactor CXX)

# 统一 C++17 + 线程,跟你手搓的 -std=c++17 -pthread 对齐
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)  # 让 C/C++ 语言服务读 compile_commands.json 做补全/红线

# 两个 include 根:
#   .                         -> 解决 net/server.h, threadpool/threadpool.h, proto/myProto.h ...
#   ${CMAKE_CURRENT_SOURCE_DIR}/../../.. (= cppcode 根) -> 解决裸的 myhead.h(server.h 里写 #include"myhead.h")
# 用相对路径算出来,这样在 WSL 里从 /mnt/d/... 配的时候算出来是 /mnt/d/cppcode,
# VS 才能把编译参数里的 /mnt/d 映射回 D:\ 做 IntelliSense。
set(MYHEAD_DIR /home/lenovo/cppcode)

# ===== 主程序:server =====
add_executable(server
    main.cpp
    net/server.cpp
    service/service.cpp
    threadpool/threadpool.cpp
    proto/myProto.cpp
    db/Config/MySQLConfig.cpp
    db/Config/PoolConfig.cpp
    db/Config/RedisConfig.cpp
    db/Connection/MySQLConnection.cpp
    db/Connection/RedisConnection.cpp
    db/ConnectionPool/ConnectionPool.cpp
    db/DAO/MySQLDAO.cpp
    db/DAO/RedisDAO.cpp
)
# db/ 自己是一棵小树：db 里的头互相用 "Connection/AbstractConnection.h" 这种
# 相对 db 根的写法，所以 db 本身也要进 include 路径
target_include_directories(server PUBLIC . ${MYHEAD_DIR} db)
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
