#include <stdio.h>
#include <setjmp.h>

#include "unity.h"

#define MAX_TESTS 32

typedef struct {
    const char *name;
    test_function_t function;
} test_entry_t;

static test_entry_t tests[MAX_TESTS];
static int test_count = 0;
static int passed = 0;
static int failed = 0;
static jmp_buf test_environment;

void register_test(const char *name, test_function_t function)
{
    if (test_count < MAX_TESTS) {
        tests[test_count].name = name;
        tests[test_count].function = function;
        test_count++;
    }
}

void unity_fail(const char *expression, const char *file, int line)
{
    printf("    FAILED: %s (%s:%d)\n", expression, file, line);
    longjmp(test_environment, 1);
}

void unity_run_all_tests(void)
{
    printf("\nRunning AQI calculation tests\n\n");

    for (int i = 0; i < test_count; i++) {
        printf("%-45s", tests[i].name);

        if (setjmp(test_environment) == 0) {
            tests[i].function();
            printf("PASS\n");
            passed++;
        } else {
            printf("FAIL\n");
            failed++;
        }
    }

    printf("\n--------------------------------------\n");
    printf("Total tests : %d\n", test_count);
    printf("Passed      : %d\n", passed);
    printf("Failed      : %d\n", failed);
    printf("--------------------------------------\n");
}

int main(void)
{
    unity_run_all_tests();
    return failed == 0 ? 0 : 1;
}
