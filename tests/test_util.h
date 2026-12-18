#pragma once
#include <cstdio>
#include <string>

extern int g_failures;
extern int g_checks;

// 极简断言：失败时打印位置，继续跑后面的检查
#define CHECK(cond)                                                            \
    do {                                                                       \
        ++g_checks;                                                            \
        if (!(cond)) {                                                         \
            ++g_failures;                                                      \
            std::printf("  FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);     \
        }                                                                      \
    } while (0)

#define TEST(name) std::printf("[test] %s\n", name)
