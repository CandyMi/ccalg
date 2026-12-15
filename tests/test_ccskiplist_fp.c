/*
**  LICENSE: BSD
**  Author: CandyMi[https://github.com/candymi]
**
**  Test suite for ccskiplist — FUNCTION POINTER MODE
**
**  Intentionally does NOT define CCSKIPLIST_COMPARE — tests the default
**  path where the comparison callback is passed to ccskiplist_init().
*/
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>

#include "../include/ccskiplist.h"

/* ── test entry ───────────────────────────────────────────────────────── */
struct entry {
  int               key;
  ccskiplist_node_t node;
};
static struct entry *E(const ccskiplist_node_t *n) {
  return CCSKIPLIST_CONTAINER(n, struct entry, node);
}

static int64_t cmp_fn(const ccskiplist_node_t *a, const ccskiplist_node_t *b) {
  return (int64_t)E(a)->key - (int64_t)E(b)->key;
}

/* ── test harness ─────────────────────────────────────────────────────── */
static int passed, failed;
#define TEST(name) static void test_##name(void)
#define ASSERT(cond) do { \
  if (!(cond)) { printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); failed++; } \
  else passed++; \
} while(0)
#define RUN(name) do { printf("  %s\n", #name); test_##name(); } while(0)

/* ── helpers ──────────────────────────────────────────────────────────── */
static int count_forward(ccskiplist_t *m) {
  int n = 0;
  ccskiplist_node_t *c;
  for (c = ccskiplist_begin(m); c != ccskiplist_end(m); c = ccskiplist_next(c))
    n++;
  return n;
}

/* ── tests ────────────────────────────────────────────────────────────── */

TEST(init_empty) {
  ccskiplist_t m;
  ccskiplist_init(&m, cmp_fn);
  ASSERT(ccskiplist_size(&m) == 0);
  ASSERT(ccskiplist_empty(&m));
  ASSERT(ccskiplist_begin(&m) == NULL);
  ASSERT(ccskiplist_first(&m) == NULL);
  ASSERT(ccskiplist_last(&m) == NULL);
  ASSERT(ccskiplist_end(&m) == NULL);
  ASSERT(ccskiplist_height(&m) == 0);
}

TEST(insert_find_duplicate) {
  ccskiplist_t m;
  struct entry e[5];
  struct entry d = { .key = 30 };
  struct entry probe;
  ccskiplist_node_t *out = NULL;
  int i;
  ccskiplist_init_seed(&m, cmp_fn, 123);
  for (i = 0; i < 5; i++) {
    e[i].key = (i + 1) * 10;
    ASSERT(ccskiplist_insert(&m, &e[i].node, &out) == 0);
    ASSERT(out == &e[i].node);
  }
  ASSERT(ccskiplist_size(&m) == 5);
  ASSERT(count_forward(&m) == 5);
  ASSERT(E(ccskiplist_first(&m))->key == 10);
  ASSERT(E(ccskiplist_last(&m))->key == 50);

  ASSERT(ccskiplist_insert(&m, &d.node, &out) == -1);
  ASSERT(out == &e[2].node);
  ASSERT(ccskiplist_size(&m) == 5);

  for (i = 0; i < 5; i++) {
    probe.key = (i + 1) * 10;
    ASSERT(ccskiplist_find(&m, &probe.node) == &e[i].node);
  }
  probe.key = 35;
  ASSERT(ccskiplist_find(&m, &probe.node) == NULL);
  probe.key = 0;
  ASSERT(ccskiplist_find(&m, &probe.node) == NULL);
}

TEST(bounds_erase_clear) {
  ccskiplist_t m;
  struct entry e[4] = {{.key=10},{.key=20},{.key=30},{.key=40}};
  struct entry q;
  int i;
  ccskiplist_init_seed(&m, cmp_fn, 456);
  for (i = 0; i < 4; i++) ccskiplist_insert(&m, &e[i].node, NULL);

  q.key = 15;
  ASSERT(ccskiplist_lower_bound(&m, &q.node) == &e[1].node);
  ASSERT(ccskiplist_upper_bound(&m, &q.node) == &e[1].node);
  q.key = 20;
  ASSERT(ccskiplist_lower_bound(&m, &q.node) == &e[1].node);
  ASSERT(ccskiplist_upper_bound(&m, &q.node) == &e[2].node);
  q.key = 50;
  ASSERT(ccskiplist_lower_bound(&m, &q.node) == NULL);
  ASSERT(ccskiplist_upper_bound(&m, &q.node) == NULL);

  ccskiplist_erase(&m, &e[0].node);
  ASSERT(ccskiplist_size(&m) == 3);
  ASSERT(E(ccskiplist_first(&m))->key == 20);
  ccskiplist_erase(&m, &e[3].node);
  ASSERT(ccskiplist_size(&m) == 2);
  ASSERT(E(ccskiplist_last(&m))->key == 30);
  ccskiplist_erase(&m, &e[1].node);
  ccskiplist_erase(&m, &e[2].node);
  ASSERT(ccskiplist_size(&m) == 0);
  ASSERT(ccskiplist_height(&m) == 0);

  ccskiplist_insert(&m, &e[0].node, NULL);
  ccskiplist_clear(&m);
  ASSERT(ccskiplist_size(&m) == 0);
  ASSERT(ccskiplist_begin(&m) == NULL);
  ASSERT(ccskiplist_last(&m) == NULL);
}

TEST(deterministic_seed) {
  ccskiplist_t m1, m2;
  struct entry e1[128], e2[128];
  int i;
  ccskiplist_init_seed(&m1, cmp_fn, 0x11223344ULL);
  ccskiplist_init_seed(&m2, cmp_fn, 0x11223344ULL);
  for (i = 0; i < 128; i++) {
    e1[i].key = 127 - i;
    e2[i].key = 127 - i;
    ccskiplist_insert(&m1, &e1[i].node, NULL);
    ccskiplist_insert(&m2, &e2[i].node, NULL);
  }
  ASSERT(ccskiplist_height(&m1) == ccskiplist_height(&m2));
  ASSERT(ccskiplist_size(&m1) == 128);
  ASSERT(ccskiplist_size(&m2) == 128);
}

int main(void) {
  printf("ccskiplist (function pointer) tests:\n");
  RUN(init_empty);
  RUN(insert_find_duplicate);
  RUN(bounds_erase_clear);
  RUN(deterministic_seed);
  printf("\n  %d passed, %d failed\n", passed, failed);
  return failed ? 1 : 0;
}
