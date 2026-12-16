/*
**  LICENSE: BSD
**  Author: CandyMi[https://github.com/candymi]
**
**  Test suite for ccheap1 (value-type D-ary heap, function-pointer mode)
**  Build:  gcc -std=c99 -Wall -Wextra -o test_ccheap1 test_ccheap1.c
*/
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>

#include "../include/ccheap1.h"

/* ── comparison functions (min-heap / max-heap by priority) ───────────── */

static int64_t min_cmp(const ccheap1_node_t *a, const ccheap1_node_t *b) {
  return (int64_t)b->priority - (int64_t)a->priority;
}

static int64_t max_cmp(const ccheap1_node_t *a, const ccheap1_node_t *b) {
  return (int64_t)a->priority - (int64_t)b->priority;
}

/* ── test harness ─────────────────────────────────────────────────────── */

static int passed, failed;
#define TEST(name) static void test_##name(void)
#define ASSERT(cond) do { \
  if (!(cond)) { printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); failed++; } \
  else passed++; \
} while(0)
#define RUN(name) do { printf("  %s\n", #name); test_##name(); } while(0)

/* ── tests ────────────────────────────────────────────────────────────── */

TEST(init_destroy) {
  ccheap1_t h;
  ASSERT(ccheap1_init(&h, min_cmp) == 0);
  ASSERT(ccheap1_size(&h) == 0);
  ASSERT(ccheap1_empty(&h));
  ASSERT(ccheap1_peek(&h) == NULL);
  ccheap1_destroy(&h);
  ASSERT(ccheap1_size(&h) == 0);
  ASSERT(ccheap1_peek(&h) == NULL);
}

TEST(init_cap) {
  ccheap1_t h;
  ASSERT(ccheap1_init_cap(&h, 64, min_cmp) == 0);
  ASSERT(ccheap1_size(&h) == 0);
  for (uint64_t i = 0; i < 32; i++) {
    ccheap1_node_t n = {0};
    n.priority = i;
    ASSERT(ccheap1_insert(&h, n) == 0);
  }
  ASSERT(ccheap1_size(&h) == 32);
  ccheap1_node_t out;
  ASSERT(ccheap1_pop(&h, &out) == 0 && out.priority == 0);
  ccheap1_destroy(&h);

  ccheap1_t h2;
  ASSERT(ccheap1_init_cap(&h2, 0, min_cmp) == 0);
  ASSERT(ccheap1_size(&h2) == 0);
  ccheap1_destroy(&h2);
}

TEST(null_safety) {
  ccheap1_node_t n = {0};
  n.priority = 1;
  ccheap1_node_t out = {0};
  ccheap1_t *np = NULL;

  ASSERT(ccheap1_init(np, min_cmp) == -1);
  ASSERT(ccheap1_init_cap(np, 8, min_cmp) == -1);
  ccheap1_t tmp;
  ASSERT(ccheap1_init(&tmp, NULL) == -1);
  ASSERT(ccheap1_insert(np, n) == -1);
  ASSERT(ccheap1_pop(np, &out) == -1);
  ASSERT(ccheap1_peek(np) == NULL);
  ASSERT(ccheap1_at(np, 0) == NULL);
  ASSERT(ccheap1_reserve(np, 16) == -1);
  ASSERT(ccheap1_build(np, &n, 1) == -1);
  ASSERT(ccheap1_heapify(np) == -1);
  ASSERT(ccheap1_size(np) == 0);
  ASSERT(ccheap1_empty(np));
  ccheap1_clear(np);
  ccheap1_destroy(np);

  ccheap1_t h; ccheap1_init(&h, min_cmp);
  ASSERT(ccheap1_pop(&h, NULL) == -1);
  ASSERT(ccheap1_pop(&h, &out) == -1);
  ASSERT(ccheap1_build(&h, NULL, 3) == -1);
  ASSERT(ccheap1_at(&h, 0) == NULL);
  ccheap1_destroy(&h);

  /* destroyed / uninitialized heap is rejected rather than crashing */
  ASSERT(ccheap1_insert(&h, n) == -1);
  ASSERT(ccheap1_build(&h, &n, 1) == -1);
  ASSERT(ccheap1_heapify(&h) == -1);
}

TEST(insert_peek_pop) {
  ccheap1_t h; ccheap1_init(&h, min_cmp);
  ccheap1_node_t n = {0};
  n.priority = 5;
  ASSERT(ccheap1_insert(&h, n) == 0);
  ASSERT(ccheap1_size(&h) == 1);
  const ccheap1_node_t *p = ccheap1_peek(&h);
  ASSERT(p != NULL && p->priority == 5);

  ccheap1_node_t out = {0};
  ASSERT(ccheap1_pop(&h, &out) == 0);
  ASSERT(out.priority == 5);
  ASSERT(ccheap1_size(&h) == 0);
  ASSERT(ccheap1_empty(&h));
  ASSERT(ccheap1_peek(&h) == NULL);
  ccheap1_destroy(&h);
}

TEST(pop_empty_leaves_out_untouched) {
  ccheap1_t h; ccheap1_init(&h, min_cmp);
  ccheap1_node_t out = {0};
  out.priority = 77;
  ASSERT(ccheap1_pop(&h, &out) == -1);
  ASSERT(out.priority == 77);
  ccheap1_destroy(&h);
}

TEST(min_heap_ordering) {
  ccheap1_t h; ccheap1_init(&h, min_cmp);
  for (int i = 9; i >= 1; i--) {
    ccheap1_node_t n = {0};
    n.priority = (uint64_t)i;
    ASSERT(ccheap1_push(&h, n) == 0);
  }
  ASSERT(ccheap1_size(&h) == 9);
  for (int i = 1; i <= 9; i++) {
    ccheap1_node_t out = {0};
    ASSERT(ccheap1_pop(&h, &out) == 0);
    ASSERT(out.priority == (uint64_t)i);
  }
  ASSERT(ccheap1_empty(&h));
  ccheap1_destroy(&h);
}

TEST(max_heap_ordering) {
  ccheap1_t h; ccheap1_init(&h, max_cmp);
  for (int i = 1; i <= 9; i++) {
    ccheap1_node_t n = {0};
    n.priority = (uint64_t)i;
    ASSERT(ccheap1_push(&h, n) == 0);
  }
  for (int i = 9; i >= 1; i--) {
    ccheap1_node_t out = {0};
    ASSERT(ccheap1_pop(&h, &out) == 0);
    ASSERT(out.priority == (uint64_t)i);
  }
  ccheap1_destroy(&h);
}

TEST(duplicates_and_growth) {
  enum { N = 1000 };
  ccheap1_t h; ccheap1_init(&h, min_cmp);
  for (int i = 0; i < N; i++) {
    ccheap1_node_t n = {0};
    n.priority = (uint64_t)((i * 37) % 100);
    ASSERT(ccheap1_push(&h, n) == 0);
  }
  ASSERT(ccheap1_size(&h) == N);
  uint64_t prev = 0;
  for (int i = 0; i < N; i++) {
    ccheap1_node_t out = {0};
    ASSERT(ccheap1_pop(&h, &out) == 0);
    if (i > 0) ASSERT(out.priority >= prev);
    prev = out.priority;
  }
  ASSERT(ccheap1_empty(&h));
  ccheap1_destroy(&h);
}

TEST(build_floyd) {
  enum { N = 123 };
  ccheap1_node_t elems[N];
  for (int i = 0; i < N; i++) {
    elems[i].priority = (uint64_t)((i * 53) % 211);
  }

  ccheap1_t h; ccheap1_init(&h, min_cmp);
  ASSERT(ccheap1_build(&h, elems, N) == 0);
  ASSERT(ccheap1_size(&h) == N);
  uint64_t prev = 0;
  for (int i = 0; i < N; i++) {
    ccheap1_node_t out = {0};
    ASSERT(ccheap1_pop(&h, &out) == 0);
    if (i > 0) ASSERT(out.priority >= prev);
    prev = out.priority;
  }
  ASSERT(ccheap1_empty(&h));

  ASSERT(ccheap1_build(&h, NULL, 0) == 0);
  ASSERT(ccheap1_empty(&h));
  ASSERT(ccheap1_build(&h, elems, 1) == 0);
  ASSERT(ccheap1_size(&h) == 1);
  ASSERT(ccheap1_peek(&h) != NULL && ccheap1_peek(&h)->priority == elems[0].priority);
  ccheap1_destroy(&h);
}

TEST(heapify_after_mutation) {
  ccheap1_node_t elems[50];
  for (int i = 0; i < 50; i++) elems[i].priority = (uint64_t)i;

  ccheap1_t h; ccheap1_init(&h, min_cmp);
  ASSERT(ccheap1_build(&h, elems, 50) == 0);

  /* scramble the internal array through the public accessor */
  for (size_t i = 0; i < ccheap1_size(&h); i++) {
    ccheap1_node_t *p = ccheap1_at(&h, i);
    ASSERT(p != NULL);
    p->priority = 49 - (uint64_t)i;
  }
  ASSERT(ccheap1_at(&h, 50) == NULL);

  ASSERT(ccheap1_heapify(&h) == 0);
  for (int i = 0; i < 50; i++) {
    ccheap1_node_t out = {0};
    ASSERT(ccheap1_pop(&h, &out) == 0);
    ASSERT(out.priority == (uint64_t)i);
  }
  ASSERT(ccheap1_heapify(&h) == 0);
  ccheap1_destroy(&h);
}

TEST(reserve_and_clear) {
  ccheap1_t h; ccheap1_init(&h, min_cmp);
  ASSERT(ccheap1_reserve(&h, 128) == 0);
  ASSERT(ccheap1_reserve(&h, 64) == 0);
  for (int i = 0; i < 100; i++) {
    ccheap1_node_t n = {0};
    n.priority = (uint64_t)i;
    ASSERT(ccheap1_insert(&h, n) == 0);
  }
  ASSERT(ccheap1_size(&h) == 100);
  ccheap1_clear(&h);
  ASSERT(ccheap1_size(&h) == 0);
  ASSERT(ccheap1_empty(&h));

  ccheap1_node_t n = {0};
  n.priority = 7;
  ASSERT(ccheap1_insert(&h, n) == 0);
  ccheap1_node_t out = {0};
  ASSERT(ccheap1_pop(&h, &out) == 0 && out.priority == 7);
  ccheap1_destroy(&h);
}

int main(void) {
  printf("ccheap1 tests:\n");
  RUN(init_destroy);
  RUN(init_cap);
  RUN(null_safety);
  RUN(insert_peek_pop);
  RUN(pop_empty_leaves_out_untouched);
  RUN(min_heap_ordering);
  RUN(max_heap_ordering);
  RUN(duplicates_and_growth);
  RUN(build_floyd);
  RUN(heapify_after_mutation);
  RUN(reserve_and_clear);
  printf("\n  %d passed, %d failed\n", passed, failed);
  return failed ? 1 : 0;
}
