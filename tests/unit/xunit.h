/* Xinux 主机侧测试框架（C，零依赖） */
#ifndef XUNIT_H
#define XUNIT_H
#include <stdio.h>
#include <stdlib.h>

extern int g_pass, g_fail;
extern const char *g_case;

#define CASE(name) do { g_case = name; printf("\n-- %s\n", name); } while (0)
#define CHECK(cond) do { \
    if (cond) { g_pass++; printf("   ok   %s\n", #cond); } \
    else { g_fail++; printf("   FAIL %s  (%s:%d)\n", #cond, __FILE__, __LINE__); } \
} while (0)
#define CHECK_EQ(a, b) do { \
    long long _a = (long long)(a), _b = (long long)(b); \
    if (_a == _b) { g_pass++; printf("   ok   %s == %s (%lld)\n", #a, #b, _a); } \
    else { g_fail++; printf("   FAIL %s == %s  (%lld != %lld) %s:%d\n", #a, #b, _a, _b, __FILE__, __LINE__); } \
} while (0)

#define RUN(fn) extern void fn(void); fn()

#endif
