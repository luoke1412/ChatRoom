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
)
target_include_directories(server PUBLIC . ${MYHEAD_DIR})
target_link_libraries(server PRIVATE pthread)

# 调试期方便定位,等价于 Makefile 里的 -g -O0
if(CMAKE_BUILD_TYPE STREQUAL "Debug" OR CMAKE_BUILD_TYPE STREQUAL "")
    target_compile_options(server PRIVATE -g -O0)
endif()

# ===== 单元测试(test01..test20 按需开) =====
# 用法:cmake -DENABLE_TESTS=ON ...   或 只建单个:make test01
option(ENABLE_TESTS "build the test* binaries" OFF)
if(ENABLE_TESTS)
    enable_testing()
    file(GLOB TEST_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/test/test*.cpp)
    foreach(src ${TEST_SOURCES})
        get_filename_component(name ${src} NAME_WE)
        add_executable(${name} ${src})
        target_include_directories(${name} PRIVATE . ${MYHEAD_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/test)
        target_link_libraries(${name} PRIVATE pthread)
        add_test(NAME ${name} COMMAND ${name})
    endforeach()
endif()
