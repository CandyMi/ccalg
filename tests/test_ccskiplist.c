/*
**  LICENSE: BSD
**  Author: CandyMi[https://github.com/candymi]
**
**  Test suite for ccskiplist — MACRO COMPARE MODE
**
**  Defines CCSKIPLIST_COMPARE before #include so the header uses the
**  compile-time inline comparison path.
*/
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>

/* pre-define node type so the COMPARE macro can expand inside the header */
#define CCSKIPLIST_MAX_LEVEL 16
typedef struct ccskiplist_node {
  struct ccskiplist_node *forward[CCSKIPLIST_MAX_LEVEL];
  uint8_t                 level;
} ccskiplist_node_t;
#define CCSKIPLIST_NODE_T

struct entry {
  int               key;
  ccskiplist_node_t node;
};

#define CCSKIPLIST_COMPARE(a, b) \
  ((int64_t)CCSKIPLIST_CONTAINER((a), struct entry, node)->key - \
   (int64_t)CCSKIPLIST_CONTAINER((b), struct entry, node)->key)

#include "../include/ccskiplist.h"

/* ── helpers ──────────────────────────────────────────────────────────── */
static struct entry *E(const ccskiplist_node_t *n) {
  return CCSKIPLIST_CONTAINER(n, struct entry, node);
}

/* ── test harness ─────────────────────────────────────────────────────── */
static int passed, failed;
#define TEST(name) static void test_##name(void)
#define ASSERT(cond) do { \
  if (!(cond)) { printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); failed++; } \
  else passed++; \
} while(0)
#define RUN(name) do { printf("  %s\n", #name); test_##name(); } while(0)

/* ── deterministic LCG for shuffle / stress ───────────────────────────── */
static uint64_t _rng_state = 0xCAFEBABEDEADBEEFULL;
static uint64_t _rng(void) {
  _rng_state = _rng_state * 6364136223846793005ULL + 1442695040888963407ULL;
  return _rng_state;
}

/* ── helpers (public API only) ────────────────────────────────────────── */
static int count_forward(ccskiplist_t *m) {
  int n = 0;
  ccskiplist_node_t *c;
  for (c = ccskiplist_begin(m); c != ccskiplist_end(m); c = ccskiplist_next(c))
    n++;
  return n;
}

static int is_sorted_unique(ccskiplist_t *m) {
  ccskiplist_node_t *c = ccskiplist_begin(m);
  int last_key = 0;
  int have_last = 0;
  int count = 0;
  while (c) {
    int k = E(c)->key;
    if (have_last && k <= last_key) return 0;
    last_key = k;
    have_last = 1;
    count++;
    c = ccskiplist_next(c);
  }
  if ((size_t)count != ccskiplist_size(m)) return 0;
  if (ccskiplist_first(m) != ccskiplist_begin(m)) return 0;
  if (ccskiplist_first(m) && E(ccskiplist_first(m))->key > E(ccskiplist_last(m))->key)
    return 0;
  return 1;
}

/* ── tests ────────────────────────────────────────────────────────────── */

TEST(init_empty) {
  ccskiplist_t m;
  ccskiplist_init(&m, NULL);
  ASSERT(ccskiplist_size(&m) == 0);
  ASSERT(ccskiplist_empty(&m));
  ASSERT(ccskiplist_begin(&m) == NULL);
  ASSERT(ccskiplist_first(&m) == NULL);
  ASSERT(ccskiplist_last(&m) == NULL);
  ASSERT(ccskiplist_end(&m) == NULL);
  ASSERT(ccskiplist_height(&m) == 0);
}

TEST(null_safety) {
  struct entry e = { .key = 1 };
  struct entry probe = { .key = 1 };
  ASSERT(ccskiplist_size(NULL) == 0);
  ASSERT(ccskiplist_empty(NULL));
  ASSERT(ccskiplist_begin(NULL) == NULL);
  ASSERT(ccskiplist_first(NULL) == NULL);
  ASSERT(ccskiplist_last(NULL) == NULL);
  ASSERT(ccskiplist_end(NULL) == NULL);
  ASSERT(ccskiplist_next(NULL) == NULL);
  ASSERT(ccskiplist_height(NULL) == 0);
  ASSERT(ccskiplist_insert(NULL, &e.node, NULL) == -1);
  ASSERT(ccskiplist_find(NULL, &probe.node) == NULL);
  ASSERT(ccskiplist_lower_bound(NULL, &probe.node) == NULL);
  ASSERT(ccskiplist_upper_bound(NULL, &probe.node) == NULL);
  ccskiplist_erase(NULL, &e.node);
  ccskiplist_clear(NULL);
  ccskiplist_init(NULL, NULL);
  ccskiplist_init_seed(NULL, NULL, 1);

  ccskiplist_t m;
  ccskiplist_init(&m, NULL);
  ASSERT(ccskiplist_insert(&m, NULL, NULL) == -1);
  ASSERT(ccskiplist_find(&m, NULL) == NULL);
  ASSERT(ccskiplist_lower_bound(&m, NULL) == NULL);
  ASSERT(ccskiplist_upper_bound(&m, NULL) == NULL);
  ccskiplist_erase(&m, NULL);
  ASSERT(ccskiplist_size(&m) == 0);
}

TEST(insert_and_size) {
  ccskiplist_t m;
  struct entry e[5];
  int i;
  ccskiplist_init(&m, NULL);
  for (i = 0; i < 5; i++) {
    e[i].key = i * 10;
    ASSERT(ccskiplist_insert(&m, &e[i].node, NULL) == 0);
  }
  ASSERT(ccskiplist_size(&m) == 5);
  ASSERT(!ccskiplist_empty(&m));
  ASSERT(count_forward(&m) == 5);
  ASSERT(is_sorted_unique(&m));
}

TEST(insert_duplicate) {
  ccskiplist_t m;
  struct entry a = { .key = 10 }, b = { .key = 20 }, c = { .key = 30 };
  struct entry d1 = { .key = 10 }, d2 = { .key = 20 }, d3 = { .key = 30 };
  ccskiplist_node_t *out = NULL;
  ccskiplist_init_seed(&m, NULL, 42);
  ASSERT(ccskiplist_insert(&m, &a.node, &out) == 0 && out == &a.node);
  ASSERT(ccskiplist_insert(&m, &b.node, &out) == 0 && out == &b.node);
  ASSERT(ccskiplist_insert(&m, &c.node, &out) == 0 && out == &c.node);

  /* duplicate at min, middle, max all report existing in *out */
  out = NULL;
  ASSERT(ccskiplist_insert(&m, &d1.node, &out) == -1 && out == &a.node);
  out = NULL;
  ASSERT(ccskiplist_insert(&m, &d2.node, &out) == -1 && out == &b.node);
  out = NULL;
  ASSERT(ccskiplist_insert(&m, &d3.node, &out) == -1 && out == &c.node);
  ASSERT(ccskiplist_size(&m) == 3);
  ASSERT(is_sorted_unique(&m));
}

TEST(insert_fast_paths) {
  ccskiplist_t m;
  struct entry e[100];
  int i;
  ccskiplist_init_seed(&m, NULL, 7);

  /* single element */
  e[0].key = 50;
  ASSERT(ccskiplist_insert(&m, &e[0].node, NULL) == 0);
  ASSERT(ccskiplist_first(&m) == &e[0].node);
  ASSERT(ccskiplist_last(&m) == &e[0].node);

  /* ascending (tail fast path) */
  for (i = 1; i < 40; i++) {
    e[i].key = 50 + i;
    ASSERT(ccskiplist_insert(&m, &e[i].node, NULL) == 0);
  }
  ASSERT(E(ccskiplist_last(&m))->key == 89);
  ASSERT(is_sorted_unique(&m));

  /* descending (head fast path) */
  for (i = 40; i < 80; i++) {
    e[i].key = 50 - (i - 39);
    ASSERT(ccskiplist_insert(&m, &e[i].node, NULL) == 0);
  }
  ASSERT(E(ccskiplist_first(&m))->key == 10);
  ASSERT(is_sorted_unique(&m));

  /* mixed middle inserts */
  for (i = 80; i < 100; i++) {
    e[i].key = 90 + (i - 80) * 3;
    ASSERT(ccskiplist_insert(&m, &e[i].node, NULL) == 0);
  }
  ASSERT(ccskiplist_size(&m) == 100);
  ASSERT(is_sorted_unique(&m));
}

TEST(find) {
  ccskiplist_t m;
  struct entry e[5];
  struct entry probe;
  int i;
  ccskiplist_init_seed(&m, NULL, 99);
  for (i = 0; i < 5; i++) {
    e[i].key = (i + 1) * 10;
    ccskiplist_insert(&m, &e[i].node, NULL);
  }
  for (i = 0; i < 5; i++) {
    probe.key = (i + 1) * 10;
    ASSERT(ccskiplist_find(&m, &probe.node) == &e[i].node);
  }
  probe.key = 0;
  ASSERT(ccskiplist_find(&m, &probe.node) == NULL);
  probe.key = 15;
  ASSERT(ccskiplist_find(&m, &probe.node) == NULL);
  probe.key = 55;
  ASSERT(ccskiplist_find(&m, &probe.node) == NULL);
  probe.key = 100;
  ASSERT(ccskiplist_find(&m, &probe.node) == NULL);
  /* boundary equality fast paths */
  probe.key = 10;
  ASSERT(ccskiplist_find(&m, &probe.node) == &e[0].node);
  probe.key = 50;
  ASSERT(ccskiplist_find(&m, &probe.node) == &e[4].node);
}

TEST(erase) {
  ccskiplist_t m;
  struct entry e[5];
  int i;
  ccskiplist_init_seed(&m, NULL, 3);
  for (i = 0; i < 5; i++) {
    e[i].key = i;
    ccskiplist_insert(&m, &e[i].node, NULL);
  }
  ccskiplist_erase(&m, &e[2].node);          /* middle */
  ASSERT(ccskiplist_size(&m) == 4);
  ASSERT(ccskiplist_find(&m, &e[2].node) == NULL);
  ASSERT(is_sorted_unique(&m));

  ccskiplist_erase(&m, &e[0].node);          /* first */
  ASSERT(ccskiplist_size(&m) == 3);
  ASSERT(E(ccskiplist_first(&m))->key == 1);
  ASSERT(is_sorted_unique(&m));

  ccskiplist_erase(&m, &e[4].node);          /* last */
  ASSERT(ccskiplist_size(&m) == 2);
  ASSERT(E(ccskiplist_last(&m))->key == 3);
  ASSERT(is_sorted_unique(&m));

  ccskiplist_erase(&m, &e[1].node);
  ccskiplist_erase(&m, &e[3].node);
  ASSERT(ccskiplist_size(&m) == 0);
  ASSERT(ccskiplist_empty(&m));
  ASSERT(ccskiplist_first(&m) == NULL);
  ASSERT(ccskiplist_last(&m) == NULL);
  ASSERT(ccskiplist_height(&m) == 0);
}

TEST(erase_edges) {
  ccskiplist_t m;
  struct entry a = { .key = 10 }, b = { .key = 20 }, c = { .key = 30 };
  struct entry ghost = { .key = 20 };   /* not in map, key collides */
  struct entry missing = { .key = 25 }; /* not in map, key absent */
  ccskiplist_init_seed(&m, NULL, 11);
  ccskiplist_insert(&m, &a.node, NULL);
  ccskiplist_insert(&m, &b.node, NULL);
  ccskiplist_insert(&m, &c.node, NULL);

  ccskiplist_erase(&m, &ghost.node);    /* pointer mismatch -> no-op */
  ASSERT(ccskiplist_size(&m) == 3);
  ASSERT(ccskiplist_find(&m, &b.node) == &b.node);
  ASSERT(ccskiplist_find(&m, &c.node) == &c.node);

  ccskiplist_erase(&m, &missing.node);  /* absent key -> no-op */
  ASSERT(ccskiplist_size(&m) == 3);

  ccskiplist_clear(&m);
  ccskiplist_erase(&m, &a.node);        /* empty -> no-op */
  ASSERT(ccskiplist_size(&m) == 0);
}

TEST(lower_upper_bound) {
  ccskiplist_t m;
  struct entry e[4] = {{.key=10},{.key=20},{.key=30},{.key=40}};
  struct entry q;
  int i;
  ccskiplist_init_seed(&m, NULL, 5);
  for (i = 0; i < 4; i++) ccskiplist_insert(&m, &e[i].node, NULL);

  q.key = 5;
  ASSERT(ccskiplist_lower_bound(&m, &q.node) == &e[0].node);
  ASSERT(ccskiplist_upper_bound(&m, &q.node) == &e[0].node);
  q.key = 10;
  ASSERT(ccskiplist_lower_bound(&m, &q.node) == &e[0].node);
  ASSERT(ccskiplist_upper_bound(&m, &q.node) == &e[1].node);
  q.key = 25;
  ASSERT(ccskiplist_lower_bound(&m, &q.node) == &e[2].node);
  ASSERT(ccskiplist_upper_bound(&m, &q.node) == &e[2].node);
  q.key = 40;
  ASSERT(ccskiplist_lower_bound(&m, &q.node) == &e[3].node);
  ASSERT(ccskiplist_upper_bound(&m, &q.node) == NULL);
  q.key = 41;
  ASSERT(ccskiplist_lower_bound(&m, &q.node) == NULL);
  ASSERT(ccskiplist_upper_bound(&m, &q.node) == NULL);

  ccskiplist_clear(&m);
  ASSERT(ccskiplist_lower_bound(&m, &q.node) == NULL);
  ASSERT(ccskiplist_upper_bound(&m, &q.node) == NULL);
}

TEST(lower_upper_bound_single) {
  ccskiplist_t m;
  struct entry e = { .key = 7 };
  struct entry q;
  ccskiplist_init_seed(&m, NULL, 17);
  ccskiplist_insert(&m, &e.node, NULL);
  q.key = 7;
  ASSERT(ccskiplist_lower_bound(&m, &q.node) == &e.node);
  ASSERT(ccskiplist_upper_bound(&m, &q.node) == NULL);
  q.key = 6;
  ASSERT(ccskiplist_lower_bound(&m, &q.node) == &e.node);
  ASSERT(ccskiplist_upper_bound(&m, &q.node) == &e.node);
  q.key = 8;
  ASSERT(ccskiplist_lower_bound(&m, &q.node) == NULL);
  ASSERT(ccskiplist_upper_bound(&m, &q.node) == NULL);
}

TEST(iteration_order) {
  enum { N = 1000 };
  ccskiplist_t m;
  struct entry *e = (struct entry *)calloc(N, sizeof(*e));
  int i, prev = -1;
  ccskiplist_node_t *c;
  ccskiplist_init_seed(&m, NULL, 0x1234);
  for (i = 0; i < N; i++) {
    e[i].key = i;
    ccskiplist_insert(&m, &e[i].node, NULL);
  }
  ASSERT(ccskiplist_size(&m) == N);
  ASSERT(is_sorted_unique(&m));
  for (c = ccskiplist_begin(&m); c; c = ccskiplist_next(c)) {
    ASSERT(E(c)->key > prev);
    prev = E(c)->key;
  }
  ASSERT(prev == N - 1);
  free(e);
}

TEST(clear_reuse) {
  ccskiplist_t m;
  struct entry e[10];
  int i;
  ccskiplist_init_seed(&m, NULL, 21);
  for (i = 0; i < 10; i++) {
    e[i].key = i;
    ccskiplist_insert(&m, &e[i].node, NULL);
  }
  ccskiplist_clear(&m);
  ASSERT(ccskiplist_size(&m) == 0);
  ASSERT(ccskiplist_empty(&m));
  ASSERT(ccskiplist_begin(&m) == NULL);
  ASSERT(ccskiplist_last(&m) == NULL);
  ASSERT(ccskiplist_height(&m) == 0);

  /* reinsert after clear */
  for (i = 0; i < 10; i++) {
    ASSERT(ccskiplist_insert(&m, &e[i].node, NULL) == 0);
  }
  ASSERT(ccskiplist_size(&m) == 10);
  ASSERT(is_sorted_unique(&m));
}

TEST(height_bounds) {
  enum { N = 4096 };
  ccskiplist_t m;
  struct entry *e = (struct entry *)calloc(N, sizeof(*e));
  int i;
  ccskiplist_init_seed(&m, NULL, 0xABCDEF);
  for (i = 0; i < N; i++) {
    e[i].key = i;
    ccskiplist_insert(&m, &e[i].node, NULL);
  }
  ASSERT(ccskiplist_height(&m) >= 2);
  ASSERT(ccskiplist_height(&m) <= CCSKIPLIST_MAX_LEVEL);
  ASSERT(is_sorted_unique(&m));

  /* erase all -> height returns to 0 */
  for (i = 0; i < N; i++) {
    ccskiplist_erase(&m, &e[i].node);
  }
  ASSERT(ccskiplist_size(&m) == 0);
  ASSERT(ccskiplist_height(&m) == 0);
  ASSERT(ccskiplist_first(&m) == NULL);
  ASSERT(ccskiplist_last(&m) == NULL);
  free(e);
}

TEST(deterministic_seed) {
  enum { N = 512 };
  ccskiplist_t m1, m2;
  struct entry *e1 = (struct entry *)calloc(N, sizeof(*e1));
  struct entry *e2 = (struct entry *)calloc(N, sizeof(*e2));
  size_t order[N];
  int i;
  uint64_t r = 0x13579BDFULL;
  for (i = 0; i < N; i++) order[i] = (size_t)i;
  for (i = N - 1; i > 0; i--) {
    size_t j;
    size_t tmp;
    r = r * 6364136223846793005ULL + 1442695040888963407ULL;
    j = (size_t)(r % (uint64_t)(i + 1));
    tmp = order[i]; order[i] = order[j]; order[j] = tmp;
  }
  ccskiplist_init_seed(&m1, NULL, 0xDEADBEEFULL);
  ccskiplist_init_seed(&m2, NULL, 0xDEADBEEFULL);
  for (i = 0; i < N; i++) {
    size_t idx = order[i];
    e1[idx].key = (int)idx;
    e2[idx].key = (int)idx;
    ccskiplist_insert(&m1, &e1[idx].node, NULL);
    ccskiplist_insert(&m2, &e2[idx].node, NULL);
  }
  ASSERT(ccskiplist_height(&m1) == ccskiplist_height(&m2));
  ASSERT(is_sorted_unique(&m1));
  ASSERT(is_sorted_unique(&m2));
  ASSERT(ccskiplist_size(&m1) == ccskiplist_size(&m2));
  {
    ccskiplist_node_t *c1 = ccskiplist_begin(&m1);
    ccskiplist_node_t *c2 = ccskiplist_begin(&m2);
    while (c1 && c2) {
      ASSERT(E(c1)->key == E(c2)->key);
      c1 = ccskiplist_next(c1);
      c2 = ccskiplist_next(c2);
    }
    ASSERT(c1 == NULL && c2 == NULL);
  }
  free(e1);
  free(e2);
}

TEST(random_stress) {
  enum { N = 2048, OPS = 30000 };
  ccskiplist_t m;
  struct entry *e = (struct entry *)calloc(N, sizeof(*e));
  unsigned char *present = (unsigned char *)calloc(N, 1);
  int i;
  size_t expected = 0;
  uint64_t r = 0xFEEDFACECAFEBEEFULL;
  for (i = 0; i < N; i++) e[i].key = i;
  ccskiplist_init_seed(&m, NULL, 0x55AA);

  for (i = 0; i < OPS; i++) {
    r = r * 6364136223846793005ULL + 1442695040888963407ULL;
    {
      int k = (int)((r >> 16) % N);
      struct entry *p = &e[k];
      if ((r & 3u) == 0) {
        /* erase (maybe absent) */
        ccskiplist_erase(&m, &p->node);
        if (present[k]) {
          ASSERT(ccskiplist_find(&m, &p->node) == NULL);
          present[k] = 0;
          expected--;
        } else {
          /* node was not in map; table unchanged */
          ASSERT(ccskiplist_size(&m) == expected);
        }
      } else {
        /* insert */
        ccskiplist_node_t *out = NULL;
        int rc = ccskiplist_insert(&m, &p->node, &out);
        if (present[k]) {
          ASSERT(rc == -1);
          ASSERT(out == &p->node);
        } else {
          ASSERT(rc == 0);
          ASSERT(out == &p->node);
          present[k] = 1;
          expected++;
        }
        ASSERT(ccskiplist_find(&m, &p->node) == &p->node);
      }
      ASSERT(ccskiplist_size(&m) == expected);
    }
    if ((i % 1024) == 1023) {
      ASSERT(is_sorted_unique(&m));
    }
  }
  ASSERT(is_sorted_unique(&m));
  ASSERT(count_forward(&m) == (int)expected);
  free(present);
  free(e);
}

int main(void) {
  printf("ccskiplist (macro) tests:\n");
  RUN(init_empty);
  RUN(null_safety);
  RUN(insert_and_size);
  RUN(insert_duplicate);
  RUN(insert_fast_paths);
  RUN(find);
  RUN(erase);
  RUN(erase_edges);
  RUN(lower_upper_bound);
  RUN(lower_upper_bound_single);
  RUN(iteration_order);
  RUN(clear_reuse);
  RUN(height_bounds);
  RUN(deterministic_seed);
  RUN(random_stress);
  printf("\n  %d passed, %d failed\n", passed, failed);
  return failed ? 1 : 0;
}
