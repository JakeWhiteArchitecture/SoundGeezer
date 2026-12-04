// A tiny stand-in for the Unity test library, so the core tests can be run
// with nothing but g++ (see run_core_tests.sh).  `pio test -e native` uses the
// real Unity instead and never sees this file.
#pragma once

#include <stdio.h>
#include <string.h>

static int sg_tests_run = 0;
static int sg_tests_failed = 0;
static int sg_current_failed = 0;

#define SG_FAIL(...) \
    do { \
        printf("  FAIL %s:%d: ", __FILE__, __LINE__); \
        printf(__VA_ARGS__); \
        printf("\n"); \
        sg_current_failed = 1; \
    } while (0)

#define TEST_ASSERT_TRUE(x) do { if (!(x)) SG_FAIL("expected true: %s", #x); } while (0)
#define TEST_ASSERT_FALSE(x) do { if (x) SG_FAIL("expected false: %s", #x); } while (0)
#define TEST_ASSERT_EQUAL(expected, actual) \
    do { long long e_ = (long long)(expected), a_ = (long long)(actual); \
         if (e_ != a_) SG_FAIL("%s: expected %lld, got %lld", #actual, e_, a_); } while (0)
#define TEST_ASSERT_EQUAL_INT(expected, actual) TEST_ASSERT_EQUAL(expected, actual)
#define TEST_ASSERT_EQUAL_UINT32(expected, actual) TEST_ASSERT_EQUAL(expected, actual)
#define TEST_ASSERT_EQUAL_INT64(expected, actual) TEST_ASSERT_EQUAL(expected, actual)
#define TEST_ASSERT_EQUAL_STRING(expected, actual) \
    do { const char* e_ = (expected); const char* a_ = (actual); \
         if (strcmp(e_, a_) != 0) SG_FAIL("%s: expected \"%s\", got \"%s\"", #actual, e_, a_); } while (0)
#define TEST_ASSERT_EQUAL_MEMORY(expected, actual, len) \
    do { if (memcmp((expected), (actual), (len)) != 0) SG_FAIL("%s: memory differs", #actual); } while (0)

#define UNITY_BEGIN() (sg_tests_run = 0, sg_tests_failed = 0)
#define RUN_TEST(fn) \
    do { sg_current_failed = 0; setUp(); fn(); tearDown(); sg_tests_run++; \
         if (sg_current_failed) sg_tests_failed++; \
         printf("%s %s\n", sg_current_failed ? "FAIL" : "ok  ", #fn); } while (0)
#define UNITY_END() \
    (printf("\n%d tests, %d failed\n", sg_tests_run, sg_tests_failed), sg_tests_failed)

void setUp(void);
void tearDown(void);
