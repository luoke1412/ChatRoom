#客户端单独一个工程，跟 server 互不干扰
#协议层（proto/myproto.*）是客户端自己的一份副本，不引用 server 仓的
#cmake -S . -B build && cmake --build build

cmake_minimum_required(VERSION 3.16)
project(client CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

#cppcode 根（拿到 myhead.h）
set(MYHEAD_DIR /home/lenovo/cppcode)

add_executable(client
    main.cpp
    client/client.cpp
    session/session.cpp
    ui/ui.cpp
    proto/myproto.cpp
)

#两个 include 根：
#  1) 本目录（client 根）：解决 client/client.h / session/session.h / ui/ui.h / proto/myproto.h
#  2) cppcode 根：解决 myhead.h
target_include_directories(client PRIVATE . ${MYHEAD_DIR})

#纯 socket + pthread，不依赖 mysql / hiredis（数据层是服务端的事）
target_link_libraries(client PRIVATE pthread)

if(CMAKE_BUILD_TYPE STREQUAL "Debug" OR CMAKE_BUILD_TYPE STREQUAL "")
    target_compile_options(client PRIVATE -g -O0)
endif()
