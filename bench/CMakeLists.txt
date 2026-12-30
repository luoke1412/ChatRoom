# 压测客户端：独立工程，跟 server / client 互不干扰
# 协议层直接复用 client/proto/myproto.cpp（协议只维护两份：server 一份、client 一份）
# 压测前记得抬 fd 上限：ulimit -n 65535
# cmake -S . -B build && cmake --build build
# 压测要的是真数字，别用默认的 -g -O0：
#   cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build

cmake_minimum_required(VERSION 3.16)
project(bench CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# cppcode 根（拿到 myhead.h）
set(MYHEAD_DIR /home/lenovo/cppcode)

add_executable(bench
    main.cpp
    options.cpp
    stats.cpp
    worker.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../client/proto/myproto.cpp
)

# include 根：
#   .                        -> options.h / stats.h / conn.h / worker.h
#   ../client                -> 解决 proto/myproto.h
#   ${MYHEAD_DIR}            -> 解决 myhead.h
target_include_directories(bench PRIVATE
    .
    ${CMAKE_CURRENT_SOURCE_DIR}/../client
    ${MYHEAD_DIR}
)

# 纯 socket + pthread，不依赖 mysql / hiredis（建账号走协议注册，不直连数据库）
target_link_libraries(bench PRIVATE pthread)

if(CMAKE_BUILD_TYPE STREQUAL "Debug" OR CMAKE_BUILD_TYPE STREQUAL "")
    target_compile_options(bench PRIVATE -g -O0)
endif()
