/*
**  LICENSE: BSD
**  Author: CandyMi[https://github.com/candymi]
**
**  Test suite for ccheap1 (CCHEAP1_COMPARE macro mode + custom element type)
**  Build:  gcc -std=c99 -Wall -Wextra -o test_ccheap1_macro test_ccheap1_macro.c
*/
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>

#define CCHEAP1_NODE_T struct my_item
struct my_item {
  int64_t  key;
  uint32_t payload;
};

/* max-heap by key: larger key has higher priority (closer to root) */
#define CCHEAP1_COMPARE(a, b) ((int64_t)(a)->key - (int64_t)(b)->key)
#include "../include/ccheap1.h"

/* ── test harness ─────────────────────────────────────────────────────── */

static int passed, failed;
#define TEST(name) static void test_##name(void)
#define ASSERT(cond) do { \
  if (!(cond)) { printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); failed++; } \
  else passed++; \
} while(0)
#define RUN(name) do { printf("  %s\n", #name); test_##name(); } while(0)

/* ── tests ────────────────────────────────────────────────────────────── */

TEST(init_ignores_cmp) {
  ccheap1_t h;
  ASSERT(ccheap1_init(&h, NULL) == 0);
  ASSERT(ccheap1_size(&h) == 0);
  ASSERT(ccheap1_empty(&h));
  ccheap1_destroy(&h);
}

TEST(insert_pop_ordering) {
  ccheap1_t h; ccheap1_init(&h, NULL);
  struct my_item items[10];
  for (int i = 0; i < 10; i++) {
    items[i].key = (int64_t)((i * 7) % 10) - 3;
    items[i].payload = (uint32_t)i;
    ASSERT(ccheap1_insert(&h, items[i]) == 0);
  }
  ASSERT(ccheap1_size(&h) == 10);
  int64_t prev = 0;
  for (int i = 0; i < 10; i++) {
    struct my_item out = {0, 0};
    ASSERT(ccheap1_pop(&h, &out) == 0);
    if (i > 0) ASSERT(out.key <= prev);
    prev = out.key;
  }
  ASSERT(ccheap1_empty(&h));
  ccheap1_destroy(&h);
}

TEST(build_and_peek) {
  struct my_item items[5];
  for (int i = 0; i < 5; i++) {
    items[i].key = (int64_t)i * 2;
    items[i].payload = (uint32_t)i;
  }
  ccheap1_t h; ccheap1_init(&h, NULL);
  ASSERT(ccheap1_build(&h, items, 5) == 0);
  ASSERT(ccheap1_size(&h) == 5);
  const struct my_item *p = ccheap1_peek(&h);
  ASSERT(p != NULL && p->key == 8 && p->payload == 4);
  ccheap1_destroy(&h);
}

TEST(at_and_heapify) {
  struct my_item items[8];
  for (int i = 0; i < 8; i++) {
    items[i].key = (int64_t)i;
    items[i].payload = (uint32_t)i;
  }
  ccheap1_t h; ccheap1_init(&h, NULL);
  ASSERT(ccheap1_build(&h, items, 8) == 0);
  for (size_t i = 0; i < ccheap1_size(&h); i++) {
    struct my_item *p = ccheap1_at(&h, i);
    ASSERT(p != NULL);
    p->key = (int64_t)i;
  }
  ASSERT(ccheap1_heapify(&h) == 0);
  for (int i = 7; i >= 0; i--) {
    struct my_item out = {0, 0};
    ASSERT(ccheap1_pop(&h, &out) == 0);
    ASSERT(out.key == (int64_t)i);
  }
  ccheap1_destroy(&h);
}

int main(void) {
  printf("ccheap1 macro tests:\n");
  RUN(init_ignores_cmp);
  RUN(insert_pop_ordering);
  RUN(build_and_peek);
  RUN(at_and_heapify);
  printf("\n  %d passed, %d failed\n", passed, failed);
  return failed ? 1 : 0;
}
