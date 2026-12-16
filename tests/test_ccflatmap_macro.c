/*
**  LICENSE: BSD
**  Author: CandyMi[https://github.com/candymi]
**
**  Test suite for ccflatmap (CCFLATMAP_COMPARE macro mode)
**  Build:  gcc -std=c99 -Wall -Wextra -o test_ccflatmap_macro test_ccflatmap_macro.c
*/
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>

#define CCFLATMAP_COMPARE(a, b) \
  (((int64_t)(a)->key) - ((int64_t)(b)->key))
#include "../include/ccflatmap.h"

/* ── test harness ─────────────────────────────────────────────────────── */
static int passed, failed;
#define TEST(name) static void test_##name(void)
#define ASSERT(cond) do { \
  if (!(cond)) { printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); failed++; } \
  else passed++; \
} while(0)
#define RUN(name) do { printf("  %s\n", #name); test_##name(); } while(0)

TEST(init_empty) {
  ccflatmap_t m;
  ASSERT(ccflatmap_init(&m, NULL) == 0);
  ASSERT(ccflatmap_size(&m) == 0);
  ASSERT(ccflatmap_empty(&m));
  ccflatmap_destroy(&m);
}

TEST(insert_find_duplicate) {
  ccflatmap_t m; ccflatmap_init(&m, NULL);
  for (int i = 0; i < 20; i++) {
    ccflatmap_node_t e = {i * 3, (uint64_t)i};
    ASSERT(ccflatmap_insert(&m, e, NULL) == 0);
  }
  ccflatmap_node_t probe = {12, 0};
  ccflatmap_node_t *f = ccflatmap_find(&m, &probe);
  ASSERT(f != NULL && f->key == 12 && f->value == 4);

  ccflatmap_node_t dup = {12, 99};
  ccflatmap_node_t *out = NULL;
  ASSERT(ccflatmap_insert(&m, dup, &out) == -1);
  ASSERT(out != NULL && out->key == 12 && out->value == 4);

  probe.key = 13;
  ASSERT(ccflatmap_find(&m, &probe) == NULL);
  probe.key = -1;
  ASSERT(ccflatmap_find(&m, &probe) == NULL);
  probe.key = 100;
  ASSERT(ccflatmap_find(&m, &probe) == NULL);
  ccflatmap_destroy(&m);
}

TEST(small_sizes) {
  for (int n = 0; n <= 33; n++) {
    ccflatmap_t m; ccflatmap_init(&m, NULL);
    for (int i = 0; i < n; i++) {
      ccflatmap_node_t e = {i * 2, (uint64_t)i};
      ASSERT(ccflatmap_insert(&m, e, NULL) == 0);
    }
    ASSERT((int)ccflatmap_size(&m) == n);
    for (int k = -2; k <= n * 2 + 2; k++) {
      ccflatmap_node_t probe = {k, 0};
      ccflatmap_node_t *f = ccflatmap_find(&m, &probe);
      int hit = (k >= 0 && (k & 1) == 0 && k / 2 < n);
      ASSERT((f != NULL) == hit);
      if (hit) ASSERT(f->key == k && f->value == (uint64_t)(k / 2));
    }
    ccflatmap_destroy(&m);
  }
}

TEST(erase_paths) {
  ccflatmap_t m; ccflatmap_init(&m, NULL);
  for (int i = 0; i < 25; i++) {
    ccflatmap_node_t e = {i, (uint64_t)i};
    ASSERT(ccflatmap_insert(&m, e, NULL) == 0);
  }
  ccflatmap_node_t probe = {7, 0};
  ccflatmap_erase(&m, &probe);
  ASSERT(ccflatmap_size(&m) == 24);
  ASSERT(ccflatmap_find(&m, &probe) == NULL);

  probe.key = 20;
  ccflatmap_erase_unordered(&m, &probe);
  ccflatmap_sort(&m);
  ASSERT(ccflatmap_size(&m) == 23);
  ASSERT(ccflatmap_find(&m, &probe) == NULL);
  ccflatmap_destroy(&m);
}

int main(void) {
  printf("ccflatmap macro-mode tests:\n");
  RUN(init_empty);
  RUN(insert_find_duplicate);
  RUN(small_sizes);
  RUN(erase_paths);
  printf("\n  %d passed, %d failed\n", passed, failed);
  return failed ? 1 : 0;
}
