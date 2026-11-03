#ifndef UNITY_H
#define UNITY_H

#include <stdint.h>
#include <stddef.h>
#include <setjmp.h>

typedef void (*test_function_t)(void);

void register_test(const char *name, test_function_t function);
void unity_run_all_tests(void);
void unity_fail(const char *expression, const char *file, int line);

#define UNITY_JOIN_INNER(a, b) a##b
#define UNITY_JOIN(a, b) UNITY_JOIN_INNER(a, b)

#define TEST_CASE(name, tag) \
    TEST_CASE_IMPL(name, __COUNTER__)

#define TEST_CASE_IMPL(name, id) \
    static void UNITY_JOIN(test_function_, id)(void); \
    static void __attribute__((constructor)) UNITY_JOIN(register_function_, id)(void) \
    { \
        register_test(name, UNITY_JOIN(test_function_, id)); \
    } \
    static void UNITY_JOIN(test_function_, id)(void)

#define TEST_ASSERT_EQUAL(expected, actual) \
    do { \
        if ((expected) != (actual)) \
            unity_fail(#actual, __FILE__, __LINE__); \
    } while (0)

#define TEST_ASSERT_EQUAL_UINT16(expected, actual) \
    do { \
        if ((uint16_t)(expected) != (uint16_t)(actual)) \
            unity_fail(#actual, __FILE__, __LINE__); \
    } while (0)

#endif
