// Pass/fail for the headless tests. A failed check says what was wrong; the test's exit status counts
// them. Limits are ranges, wide enough that ordinary tuning stays inside them.
#ifndef BEAMLITE_TEST_CHECK_H
#define BEAMLITE_TEST_CHECK_H
#include <stdio.h>

static int checks_run, checks_failed;
#define CHECK(cond, ...) do { checks_run++; if (!(cond)) { checks_failed++; printf("FAIL: " __VA_ARGS__); printf("   [%s:%d  %s]\n", __FILE__, __LINE__, #cond); } } while (0)
#define BETWEEN(v, lo, hi) CHECK((v) >= (lo) && (v) <= (hi), "%s = %.2f, expected %.2f to %.2f", #v, (double)(v), (double)(lo), (double)(hi))
// Use as main's return value.
static int check_summary(const char *name) {
    fprintf(stderr, "%s: %d checks, %d failed\n", name, checks_run, checks_failed);
    return checks_failed != 0;
}
#endif
