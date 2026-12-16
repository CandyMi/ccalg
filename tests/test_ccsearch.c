/*
**  LICENSE: BSD
**  Author: CandyMi[https://github.com/candymi]
**
**  Test suite for ccsearch (2/4/8-ary sorted-array search, function-pointer mode)
**  Build:  gcc -std=c99 -Wall -Wextra -o test_ccsearch test_ccsearch.c && ./test_ccsearch
*/
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>

#include "../include/ccsearch.h"

/* ── test harness ─────────────────────────────────────────────────────── */
static int passed, failed;
#define TEST(name) static void test_##name(void)
#define ASSERT(cond) do { \
  if (!(cond)) { printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); failed++; } \
  else passed++; \
} while(0)
#define RUN(name) do { printf("  %s\n", #name); test_##name(); } while(0)

/* ── comparators ──────────────────────────────────────────────────────── */
static int cmp_int(const void *key, const void *elem) {
  int a = *(const int *)key;
  int b = *(const int *)elem;
  return (a > b) - (a < b);
}

struct rec {
  int      key;
  double   score;
  uint64_t tag;
};

static int cmp_rec(const void *key, const void *elem) {
  int a = *(const int *)key;
  int b = ((const struct rec *)elem)->key;
  return (a > b) - (a < b);
}

static int cmp_uchar(const void *key, const void *elem) {
  int a = *(const unsigned char *)key;
  int b = *(const unsigned char *)elem;
  return (a > b) - (a < b);
}

typedef void *(*search_fn_t)(const void *, const void *, size_t, size_t,
                             ccsearch_cmp_t);

static const search_fn_t fns[3] = { ccsearch2, ccsearch4, ccsearch8 };

/* ── tests ────────────────────────────────────────────────────────────── */

TEST(basic_find) {
  int arr[] = { 1, 3, 5, 7, 9, 11, 13, 15, 17 };
  enum { N = 9 };
  for (int f = 0; f < 3; f++) {
    for (int k = -2; k <= 20; k++) {
      int *p = (int *)fns[f](&k, arr, N, sizeof(int), cmp_int);
      int *expect = NULL;
      for (int i = 0; i < N; i++)
        if (arr[i] == k) expect = &arr[i];
      ASSERT(p == expect);
    }
  }
}

TEST(small_sizes) {
  int arr[40];
  for (int n = 0; n <= 40; n++) {
    for (int i = 0; i < n; i++) arr[i] = i * 2;
    for (int f = 0; f < 3; f++) {
      for (int k = -1; k <= n * 2 + 1; k++) {
        int *p = (int *)fns[f](&k, arr, (size_t)n, sizeof(int), cmp_int);
        int expect_idx = -1;
        if (k >= 0 && (k & 1) == 0 && k / 2 < n) expect_idx = k / 2;
        if (expect_idx < 0) ASSERT(p == NULL);
        else ASSERT(p == &arr[expect_idx]);
      }
    }
  }
}

TEST(duplicates_first_match) {
  int arr[] = { 1, 2, 2, 2, 3, 3, 5, 5, 5, 5, 8, 9, 9 };
  enum { N = sizeof(arr) / sizeof(arr[0]) };
  int probes[] = { 1, 2, 3, 5, 8, 9, 4, 0, 10 };
  int first_idx[] = { 0, 1, 4, 6, 10, 11, -1, -1, -1 };
  int qn = (int)(sizeof(probes) / sizeof(probes[0]));
  for (int f = 0; f < 3; f++) {
    for (int q = 0; q < qn; q++) {
      int k = probes[q];
      int *p = (int *)fns[f](&k, arr, N, sizeof(int), cmp_int);
      if (first_idx[q] < 0) ASSERT(p == NULL);
      else ASSERT(p == &arr[first_idx[q]]);
    }
  }
}

TEST(struct_elements) {
  struct rec arr[50];
  for (int i = 0; i < 50; i++) {
    arr[i].key = i * 3;
    arr[i].score = (double)i * 0.5;
    arr[i].tag = (uint64_t)i;
  }
  for (int f = 0; f < 3; f++) {
    for (int k = -1; k <= 150; k++) {
      struct rec *p = (struct rec *)fns[f](&k, arr, 50, sizeof(struct rec),
                                           cmp_rec);
      int hit = (k >= 0 && k % 3 == 0 && k / 3 < 50);
      if (!hit) ASSERT(p == NULL);
      else ASSERT(p == &arr[k / 3] && p->tag == (uint64_t)(k / 3));
    }
  }
}

TEST(byte_elements) {
  unsigned char arr[33];
  for (int i = 0; i < 33; i++) arr[i] = (unsigned char)(i * 2);
  for (int f = 0; f < 3; f++) {
    for (int k = 0; k <= 70; k++) {
      unsigned char key = (unsigned char)k;
      unsigned char *p = (unsigned char *)fns[f](&key, arr, 33, 1, cmp_uchar);
      int hit = (k <= 64 && (k & 1) == 0);
      if (!hit) ASSERT(p == NULL);
      else ASSERT(p == &arr[k / 2]);
    }
  }
}

TEST(bsearch_compat) {
  int arr[] = { -7, -1, 0, 4, 9, 12, 20, 41 };
  enum { N = 8 };
  for (int k = -10; k <= 45; k++) {
    void *ref = bsearch(&k, arr, N, sizeof(int), cmp_int);
    for (int f = 0; f < 3; f++) {
      void *got = fns[f](&k, arr, N, sizeof(int), cmp_int);
      ASSERT(got == ref);
    }
  }
}

TEST(null_safety) {
  int arr[] = { 1, 2, 3 };
  int key = 2;
  for (int f = 0; f < 3; f++) {
    ASSERT(fns[f](NULL, arr, 3, sizeof(int), cmp_int) == NULL);
    ASSERT(fns[f](&key, NULL, 3, sizeof(int), cmp_int) == NULL);
    ASSERT(fns[f](&key, arr, 0, sizeof(int), cmp_int) == NULL);
    ASSERT(fns[f](&key, arr, 3, 0, cmp_int) == NULL);
    ASSERT(fns[f](&key, arr, 3, sizeof(int), NULL) == NULL);
  }
}

TEST(large_array) {
  enum { N = 1000 };
  static int arr[N];
  for (int i = 0; i < N; i++) arr[i] = i * 2;
  for (int f = 0; f < 3; f++) {
    for (int k = -1; k <= N * 2 + 1; k++) {
      int *p = (int *)fns[f](&k, arr, N, sizeof(int), cmp_int);
      int hit = (k >= 0 && (k & 1) == 0 && k / 2 < N);
      if (!hit) ASSERT(p == NULL);
      else ASSERT(p == &arr[k / 2]);
    }
  }
}

/* ── main ─────────────────────────────────────────────────────────────── */
int main(void) {
  printf("ccsearch tests:\n");
  RUN(basic_find);
  RUN(small_sizes);
  RUN(duplicates_first_match);
  RUN(struct_elements);
  RUN(byte_elements);
  RUN(bsearch_compat);
  RUN(null_safety);
  RUN(large_array);
  printf("\n  %d passed, %d failed\n", passed, failed);
  return failed ? 1 : 0;
}
