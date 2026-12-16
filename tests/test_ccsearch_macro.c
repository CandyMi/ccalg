/*
**  LICENSE: BSD
**  Author: CandyMi[https://github.com/candymi]
**
**  Test suite for ccsearch (CCSEARCH_COMPARE macro mode)
**  Build:  gcc -std=c99 -Wall -Wextra -o test_ccsearch_macro test_ccsearch_macro.c && ./test_ccsearch_macro
*/
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>

static int cmp_int_raw(const void *a, const void *b) {
  int x = *(const int *)a;
  int y = *(const int *)b;
  return (x > y) - (x < y);
}

#define CCSEARCH_COMPARE(a, b) cmp_int_raw((a), (b))
#include "../include/ccsearch.h"

#ifdef CCSEARCH_CMP
#error "CCSEARCH_CMP leaked into user TU"
#endif
#ifdef CCSEARCH_UNLIKELY
#error "CCSEARCH_UNLIKELY leaked into user TU"
#endif

/* ── test harness ─────────────────────────────────────────────────────── */
static int passed, failed;
#define TEST(name) static void test_##name(void)
#define ASSERT(cond) do { \
  if (!(cond)) { printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); failed++; } \
  else passed++; \
} while(0)
#define RUN(name) do { printf("  %s\n", #name); test_##name(); } while(0)

typedef void *(*search_fn_t)(const void *, const void *, size_t, size_t,
                             ccsearch_cmp_t);
static const search_fn_t fns[3] = { ccsearch2, ccsearch4, ccsearch8 };

/* ── tests ────────────────────────────────────────────────────────────── */

TEST(macro_small_sizes) {
  int arr[40];
  for (int n = 0; n <= 40; n++) {
    for (int i = 0; i < n; i++) arr[i] = i * 2;
    for (int f = 0; f < 3; f++) {
      for (int k = -1; k <= n * 2 + 1; k++) {
        /* compar parameter is ignored in macro mode; NULL must be accepted */
        int *p = (int *)fns[f](&k, arr, (size_t)n, sizeof(int), NULL);
        int expect_idx = -1;
        if (k >= 0 && (k & 1) == 0 && k / 2 < n) expect_idx = k / 2;
        if (expect_idx < 0) ASSERT(p == NULL);
        else ASSERT(p == &arr[expect_idx]);
      }
    }
  }
}

TEST(macro_duplicates) {
  int arr[] = { 1, 2, 2, 2, 3, 3, 5, 5, 5, 5, 8, 9, 9 };
  enum { N = sizeof(arr) / sizeof(arr[0]) };
  int probes[] = { 1, 2, 3, 5, 8, 9, 4, 0, 10 };
  int first_idx[] = { 0, 1, 4, 6, 10, 11, -1, -1, -1 };
  int qn = (int)(sizeof(probes) / sizeof(probes[0]));
  for (int f = 0; f < 3; f++) {
    for (int q = 0; q < qn; q++) {
      int k = probes[q];
      int *p = (int *)fns[f](&k, arr, N, sizeof(int), NULL);
      if (first_idx[q] < 0) ASSERT(p == NULL);
      else ASSERT(p == &arr[first_idx[q]]);
    }
  }
}

TEST(macro_libc_compat) {
  int arr[] = { -7, -1, 0, 4, 9, 12, 20, 41 };
  enum { N = 8 };
  for (int k = -10; k <= 45; k++) {
    void *ref = bsearch(&k, arr, N, sizeof(int), cmp_int_raw);
    for (int f = 0; f < 3; f++) {
      void *got = fns[f](&k, arr, N, sizeof(int), NULL);
      ASSERT(got == ref);
    }
  }
}

TEST(macro_null_safety) {
  int arr[] = { 1, 2, 3 };
  int key = 2;
  for (int f = 0; f < 3; f++) {
    ASSERT(fns[f](NULL, arr, 3, sizeof(int), NULL) == NULL);
    ASSERT(fns[f](&key, NULL, 3, sizeof(int), NULL) == NULL);
    ASSERT(fns[f](&key, arr, 0, sizeof(int), NULL) == NULL);
    ASSERT(fns[f](&key, arr, 3, 0, NULL) == NULL);
    ASSERT(fns[f](&key, arr, 3, sizeof(int), NULL) == &arr[1]);
  }
}

/* ── main ─────────────────────────────────────────────────────────────── */
int main(void) {
  printf("ccsearch macro-mode tests:\n");
  RUN(macro_small_sizes);
  RUN(macro_duplicates);
  RUN(macro_libc_compat);
  RUN(macro_null_safety);
  printf("\n  %d passed, %d failed\n", passed, failed);
  return failed ? 1 : 0;
}
