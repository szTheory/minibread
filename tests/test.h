#ifndef MB_TEST_H
#define MB_TEST_H

/*
 * MiniBread single-header assert harness.
 *
 * Each test binary is standalone: a failed assertion prints a line that
 * begins with "FAIL:" to stderr and returns 1 from the enclosing test
 * function. There is no external test framework.
 */

#include <stdio.h>
#include <string.h>

#define TEST_ASSERT_TRUE(cond)                                            \
    do {                                                                  \
        if (!(cond)) {                                                    \
            fprintf(stderr, "FAIL: %s:%d: expected true: %s\n",           \
                    __FILE__, __LINE__, #cond);                           \
            return 1;                                                     \
        }                                                                 \
    } while (0)

#define TEST_ASSERT_EQ(expected, actual)                                  \
    do {                                                                  \
        long long mb_test_expected = (long long)(expected);               \
        long long mb_test_actual = (long long)(actual);                   \
        if (mb_test_expected != mb_test_actual) {                         \
            fprintf(stderr, "FAIL: %s:%d: expected %lld, got %lld\n",     \
                    __FILE__, __LINE__, mb_test_expected, mb_test_actual);\
            return 1;                                                     \
        }                                                                 \
    } while (0)

#define TEST_ASSERT_MEM_EQ(expected, actual, len)                         \
    do {                                                                  \
        size_t mb_test_len = (size_t)(len);                               \
        if (memcmp((expected), (actual), mb_test_len) != 0) {             \
            fprintf(stderr,                                               \
                    "FAIL: %s:%d: memory differs over %lu bytes\n",       \
                    __FILE__, __LINE__, (unsigned long)mb_test_len);      \
            return 1;                                                     \
        }                                                                 \
    } while (0)

#define TEST_MAIN(fn) int main(void) { return (fn)(); }

#endif /* MB_TEST_H */
