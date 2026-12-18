# ============================================================
# reactor 单测
#
#   make test01     构建单个测试
#   make all        构建全部（代码没修好之前编不过，正常）
#   make clean
#
# 每个测试文件顶部的注释写了：测什么、前置条件、用例清单。
# 21-12 起 test 顺序 = 项目推进顺序，跑绿一个勾一个。
# ============================================================
CXX      ?= g++
CXXFLAGS ?= -std=c++17 -g -O0 -Wall -Wextra -fsanitize=address,undefined

SERVER_DIR := ..
REDIS_DIR  := ../../../../redis/RedisConnection

SERVER_SRCS := $(SERVER_DIR)/myProto.cpp $(SERVER_DIR)/threadpool.cpp \
               $(SERVER_DIR)/service.cpp $(SERVER_DIR)/server.cpp

POOL_INC  := -I$(REDIS_DIR) -I$(REDIS_DIR)/include
POOL_SRCS := $(REDIS_DIR)/src/RedisConnection.cpp \
             $(REDIS_DIR)/src/RedisConnectionPool.cpp \
             $(REDIS_DIR)/src/RedisDAO.cpp
HIREDIS   := -L/usr/local/lib -lhiredis -Wl,-rpath,/usr/local/lib

PROTO_TESTS  := test01 test02 test03
SERVER_TESTS := test04 test05 test06 test07 test08 test09 test10 test11 test12
POOL_TESTS   := test13 test14 test15 test16 test17 test18 test19 test20
ALL_TESTS    := $(PROTO_TESTS) $(SERVER_TESTS) $(POOL_TESTS)

all: $(ALL_TESTS)

$(PROTO_TESTS): %: %.cpp test_util.h
	$(CXX) $(CXXFLAGS) -I$(SERVER_DIR) $< $(SERVER_DIR)/myProto.cpp -o $@

$(SERVER_TESTS): %: %.cpp test_util.h
	$(CXX) $(CXXFLAGS) -I$(SERVER_DIR) $< $(SERVER_SRCS) -o $@

$(POOL_TESTS): %: %.cpp test_util.h
	$(CXX) $(CXXFLAGS) -I$(SERVER_DIR) $(POOL_INC) $< $(POOL_SRCS) $(HIREDIS) -o $@

clean:
	rm -f $(ALL_TESTS)

.PHONY: all clean
