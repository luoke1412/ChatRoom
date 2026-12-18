// ============================================================
// test_util.h — 零依赖迷你测试框架
//
// 不引第三方库，只有 printf 和几个宏。
//
// 每个测试文件的骨架：
//   #include "test_util.h"
//   static void run_tests() {
//       CHECK(1 + 1 == 2);
//       CHECK_EQ(status, 0);
//   }
//   int main() {
//       run_tests();
//       return TEST_SUMMARY();
//   }
//
// 失败时打印 文件:行号 + 条件原文，一眼能定位。
// ============================================================
#pragma once
#include <cstdio>

namespace testutil {
inline int& passed() { static int v = 0; return v; }
inline int& failed() { static int v = 0; return v; }
}  // namespace testutil

// 条件为真 → 通过；为假 → 打印位置和条件原文
#define CHECK(cond)                                                    \
    do {                                                               \
        if (cond) {                                                    \
            ++testutil::passed();                                      \
        } else {                                                       \
            ++testutil::failed();                                      \
            std::fprintf(stderr, "  [FAIL] %s:%d  %s\n",               \
                         __FILE__, __LINE__, #cond);                   \
        }                                                              \
    } while (0)

// 两边相等 → 通过；不等 → 打印两个表达式原文
#define CHECK_EQ(a, b)                                                 \
    do {                                                               \
        auto _va = (a);                                                \
        auto _vb = (b);                                                \
        if (_va == _vb) {                                              \
            ++testutil::passed();                                      \
        } else {                                                       \
            ++testutil::failed();                                      \
            std::fprintf(stderr, "  [FAIL] %s:%d  %s == %s\n",         \
                         __FILE__, __LINE__, #a, #b);                  \
        }                                                              \
    } while (0)

// main 的返回值：有失败 → 1，全过 → 0
#define TEST_SUMMARY()                                                 \
    (std::printf("[%s] passed=%d failed=%d\n",                         \
                 testutil::failed() ? "FAILED" : "OK",                 \
                 testutil::passed(), testutil::failed()),              \
     testutil::failed() ? 1 : 0)
