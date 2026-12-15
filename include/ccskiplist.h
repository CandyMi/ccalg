/*
**  LICENSE: BSD
**  Author: CandyMi[https://github.com/candymi]
**
**  Intrusive skip list (ordered map).  Embed `ccskiplist_node_t` in your struct.
**  No internal allocation — caller owns all node memory.
**
**  Each node carries a fixed-size forward pointer array of CCSKIPLIST_MAX_LEVEL
**  entries plus a container-managed `level` field.  Node levels are generated
**  internally on insert using SplitMix64 (overridable via CCSKIPLIST_RAND_*)
**  with promotion probability p = 1 / (1 << CCSKIPLIST_P_SHIFT).
**  Max-heap / key order is maintained by key comparison only — no rotations.
**
**  ── Comparison ──
**
**    Default:   pass a `ccskiplist_cmp_t` to ccskiplist_init().
**    Optional:  define CCSKIPLIST_COMPARE(a, b) before #include.
**    Convention: f(a, b) > 0  =>  a ordered after b (a > b);
**                f(a, b) < 0  =>  a ordered before b (a < b);
**                f(a, b) == 0 =>  equal key (duplicate).
**
**  ── Level / memory tuning ──
**
**    #define CCSKIPLIST_MAX_LEVEL n   max levels per node (default 16, 2..64)
**    #define CCSKIPLIST_P_SHIFT   n   p = 1 / (1 << n) (default 2 => p = 1/4)
**    Node size 64-bit = 8 * MAX_LEVEL + 8 bytes (136 B with defaults).
**    With p = 1/4 and MAX_LEVEL = 16 the expected capacity floor is ~4^16.
**
**  ── Prefetch (opt-in) ──
**
**    #define CCSKIPLIST_PREFETCH   enable read prefetch hints during descent
**                                  (off by default; benchmark on target workload)
**
**  ── RNG override ──
**
**    #define CCSKIPLIST_RAND_T             my_rng_state_t  (default uint64_t)
**    #define CCSKIPLIST_RAND_INIT(m, seed) my_rng_init(m, seed)
**    #define CCSKIPLIST_RAND_NEXT(state)   my_rng_next(state)
**    Default: uint64_t state + SplitMix64 step, seeded from (uintptr_t)m
**    (or an explicit seed via ccskiplist_init_seed()).
**    Not cryptographic; not hardened against adversarial workloads.
**
**  ── Iteration ──
**
**    Forward only: begin/end/next, first/last.  No prev/rbegin (nodes have
**    no backward pointers).  next() is O(1) worst-case: nodes are embedded.
**
**  ── Fast paths ──
**
**    The container caches each level's rightmost node (`tail[]`); the header
**    sentinel supplies each level's leftmost.  Inserting a new minimum or
**    maximum key takes O(level) with no search descent.  The container does
**    not keep separate first/last fields — they are head.forward[0] / tail[0].
**
**  ── Container-of ──
**
**    CCSKIPLIST_CONTAINER(ptr, type, member) — offsetof-based cast.
**
**  ── Quick start ──
**
**    struct my_entry { int key; ccskiplist_node_t node; };
**
**    static int64_t cmp(const ccskiplist_node_t *a, const ccskiplist_node_t *b) {
**      return (int64_t)CCSKIPLIST_CONTAINER(a, struct my_entry, node)->key -
**             (int64_t)CCSKIPLIST_CONTAINER(b, struct my_entry, node)->key;
**    }
**
**    ccskiplist_t m;  ccskiplist_init(&m, cmp);
**    struct my_entry e = { .key = 7 };
**    ccskiplist_insert(&m, &e.node, NULL);
**    struct my_entry *found = CCSKIPLIST_CONTAINER(
**        ccskiplist_find(&m, &probe.node), struct my_entry, node);
*/
#ifndef CCSKIPLIST_H
#define CCSKIPLIST_H

#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdbool.h>

/* ── tunables ─────────────────────────────────────────────────────────── */

#ifndef CCSKIPLIST_MAX_LEVEL
  #define CCSKIPLIST_MAX_LEVEL 16
#endif

#if CCSKIPLIST_MAX_LEVEL < 2 || CCSKIPLIST_MAX_LEVEL > 64
  #error "CCSKIPLIST_MAX_LEVEL must be between 2 and 64"
#endif

#ifndef CCSKIPLIST_P_SHIFT
  #define CCSKIPLIST_P_SHIFT 2
#endif

#if CCSKIPLIST_P_SHIFT < 1 || CCSKIPLIST_P_SHIFT > 4
  #error "CCSKIPLIST_P_SHIFT must be between 1 and 4"
#endif

/* ── branch hint ──────────────────────────────────────────────────────── */

#ifndef ccskiplist_unlikely
  #if defined(__GNUC__) || defined(__clang__)
    #define ccskiplist_unlikely(x) __builtin_expect(!!(x), 0)
  #else
    #define ccskiplist_unlikely(x) (x)
  #endif
#endif

/* ── prefetch (opt-in, multi-platform/arch) ───────────────────────────── */
#ifdef CCSKIPLIST_PREFETCH
  #if defined(__GNUC__) || defined(__clang__)
    #define CCSKIPLIST_PREFETCH_R(addr)  __builtin_prefetch((addr), 0, 1)
  #elif defined(_MSC_VER)
    #if defined(_M_X64) || defined(_M_IX86)
      #ifndef __XMMINTRIN_H
        #include <xmmintrin.h>
      #endif
      #define CCSKIPLIST_PREFETCH_R(addr)  _mm_prefetch((const char *)(addr), _MM_HINT_T1)
    #elif defined(_M_ARM64) || defined(_M_ARM)
      #include <intrin.h>
      #define CCSKIPLIST_PREFETCH_R(addr)  __prefetch((const void *)(addr))
    #else
      #define CCSKIPLIST_PREFETCH_R(addr)  ((void)(addr))
    #endif
  #else
    #define CCSKIPLIST_PREFETCH_R(addr)  ((void)(addr))
  #endif
#else
  #define CCSKIPLIST_PREFETCH_R(addr)  ((void)(addr))
#endif

/* ── portable inline / noexcept ───────────────────────────────────────── */

#if defined(__cplusplus) || (defined(__STDC_VERSION__) && __STDC_VERSION__ >= 199901L)
  #define CCSKIPLIST_INLINE static inline
#elif defined(_MSC_VER)
  #define CCSKIPLIST_INLINE static __inline
#elif defined(__GNUC__)
  #define CCSKIPLIST_INLINE static __inline__
#else
  #define CCSKIPLIST_INLINE static
#endif

#if defined(__cplusplus) && __cplusplus >= 201703L
  #define CCSKIPLIST_NOEXCEPT noexcept
#else
  #define CCSKIPLIST_NOEXCEPT
#endif

#define CCSKIPLIST_CONTAINER(ptr, type, member) \
    ((type *)((uint8_t *)(ptr) - offsetof(type, member)))

/* ── comparison dispatch ──────────────────────────────────────────────── */

#ifdef CCSKIPLIST_COMPARE
  #define CCSKIPLIST_CMP(a, b) CCSKIPLIST_COMPARE((a), (b))
#else
  #define CCSKIPLIST_CMP(a, b) (cmp_fn((a), (b)))
#endif

/* ── random-level source (overridable) ────────────────────────────────── */

#ifndef CCSKIPLIST_RAND_T
  #define CCSKIPLIST_RAND_T uint64_t
#endif

CCSKIPLIST_INLINE uint64_t _ccskiplist_splitmix64(uint64_t *state) CCSKIPLIST_NOEXCEPT {
  uint64_t z = (*state += 0x9E3779B97F4A7C15ULL);
  z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
  z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
  return z ^ (z >> 31);
}

#ifndef CCSKIPLIST_RAND_INIT
  #define CCSKIPLIST_RAND_INIT(m, seed) ((m)->state = (seed))
#endif

#ifndef CCSKIPLIST_RAND_NEXT
  #define CCSKIPLIST_RAND_NEXT(state) _ccskiplist_splitmix64(state)
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* ── node ─────────────────────────────────────────────────────────────── */

#ifndef CCSKIPLIST_NODE_T
typedef struct ccskiplist_node {
  struct ccskiplist_node *forward[CCSKIPLIST_MAX_LEVEL];  /* [0] = level-0 link */
  uint8_t                 level;                          /* managed by container */
} ccskiplist_node_t;
#define CCSKIPLIST_NODE_T
#endif

/* ── container ────────────────────────────────────────────────────────── */

typedef int64_t (*ccskiplist_cmp_t)(const ccskiplist_node_t *a,
                                    const ccskiplist_node_t *b) CCSKIPLIST_NOEXCEPT;

typedef struct ccskiplist {
  ccskiplist_node_t  head;                         /* sentinel; forward[i] = level-i first */
  ccskiplist_node_t *tail[CCSKIPLIST_MAX_LEVEL];   /* level-i last node, NULL if layer empty */
  size_t             size;
  uint8_t            level;                        /* highest non-empty level (0 = empty) */
#ifndef CCSKIPLIST_COMPARE
  ccskiplist_cmp_t   cmp;
#endif
  CCSKIPLIST_RAND_T  state;                        /* RNG state */
} ccskiplist_t;

/* ── internal helpers ─────────────────────────────────────────────────── */

CCSKIPLIST_INLINE uint8_t _ccskiplist_random_level(uint64_t r) CCSKIPLIST_NOEXCEPT {
  uint8_t level = 1;
  while (level < (uint8_t)CCSKIPLIST_MAX_LEVEL &&
         (r & ((((uint64_t)1) << CCSKIPLIST_P_SHIFT) - 1)) == 0) {
    level++;
    r >>= CCSKIPLIST_P_SHIFT;
  }
  return level;
}

/* Descend from the top level, recording each level's last predecessor
** (key strictly < probe) in update[] when non-NULL.
** Returns the first level-0 node with key >= probe (or NULL).
** A candidate rejected at one level is remembered (`rej`); the same node
** often reappears at every lower level and can be skipped without
** re-running the comparator. */
CCSKIPLIST_INLINE ccskiplist_node_t *_ccskiplist_descent(ccskiplist_t *m,
    const ccskiplist_node_t *probe, ccskiplist_node_t **update) CCSKIPLIST_NOEXCEPT {
#ifndef CCSKIPLIST_COMPARE
  ccskiplist_cmp_t cmp_fn = m->cmp;
#endif
  ccskiplist_node_t *cur = &m->head;
  ccskiplist_node_t *rej = NULL;
  int i;
  for (i = (int)m->level - 1; i >= 0; i--) {
    ccskiplist_node_t *c = cur->forward[i];
    while (c) {
      if (c == rej) break;
#ifdef CCSKIPLIST_PREFETCH
      {
        ccskiplist_node_t *nh = c->forward[i];
        if (nh) CCSKIPLIST_PREFETCH_R(nh);
      }
#endif
      if (CCSKIPLIST_CMP(probe, c) <= 0) { rej = c; break; }
      cur = c;
      c = cur->forward[i];
    }
    if (update) update[i] = cur;
#ifdef CCSKIPLIST_PREFETCH
    if (i > 0) {
      ccskiplist_node_t *pf = cur->forward[i - 1];
      if (pf) CCSKIPLIST_PREFETCH_R(pf);
    }
#endif
  }
  return cur->forward[0];
}

/* lower_bound (strict == 0) / upper_bound (strict != 0). */
CCSKIPLIST_INLINE ccskiplist_node_t *_ccskiplist_bound(ccskiplist_t *m,
    const ccskiplist_node_t *probe, int strict) CCSKIPLIST_NOEXCEPT {
#ifndef CCSKIPLIST_COMPARE
  ccskiplist_cmp_t cmp_fn = m->cmp;
#endif
  ccskiplist_node_t *first, *last, *cur;
  int64_t c;
  int i;

  first = m->head.forward[0];
  if (!first) return NULL;

  c = CCSKIPLIST_CMP(probe, first);
  if (c < 0 || (!strict && c == 0)) return first;

  last = m->tail[0];
  c = CCSKIPLIST_CMP(probe, last);
  if (c > 0 || (strict && c == 0)) return NULL;

  cur = &m->head;
  {
    ccskiplist_node_t *rej = NULL;
    for (i = (int)m->level - 1; i >= 0; i--) {
      ccskiplist_node_t *x = cur->forward[i];
      while (x) {
        if (x == rej) break;
#ifdef CCSKIPLIST_PREFETCH
        {
          ccskiplist_node_t *nh = x->forward[i];
          if (nh) CCSKIPLIST_PREFETCH_R(nh);
        }
#endif
        c = CCSKIPLIST_CMP(probe, x);
        if (c > 0 || (strict && c == 0)) {
          cur = x;
          x = cur->forward[i];
        } else {
          rej = x;
          break;
        }
      }
#ifdef CCSKIPLIST_PREFETCH
      if (i > 0) {
        ccskiplist_node_t *pf = cur->forward[i - 1];
        if (pf) CCSKIPLIST_PREFETCH_R(pf);
      }
#endif
    }
  }
  return cur->forward[0];
}

/* ── lifecycle ────────────────────────────────────────────────────────── */

/**
 * @brief Initialize an empty skip list with an explicit RNG seed.
 * @param m     Skip list to initialize (NULL is a no-op).
 * @param cmp   Key comparison callback; ignored if CCSKIPLIST_COMPARE is defined.
 * @param seed  Seed for the internal random level generator.
 */
CCSKIPLIST_INLINE void ccskiplist_init_seed(ccskiplist_t *m, ccskiplist_cmp_t cmp,
    uint64_t seed) CCSKIPLIST_NOEXCEPT {
  int i;
  if (ccskiplist_unlikely(!m)) return;
  m->head.level = 0;
  for (i = 0; i < CCSKIPLIST_MAX_LEVEL; i++) {
    m->head.forward[i] = NULL;
    m->tail[i] = NULL;
  }
  m->size  = 0;
  m->level = 0;
#ifndef CCSKIPLIST_COMPARE
  m->cmp = cmp;
#else
  (void)cmp;
#endif
  CCSKIPLIST_RAND_INIT(m, seed);
}

/**
 * @brief Initialize an empty skip list (RNG seeded from the container address).
 * @param m    Skip list to initialize (NULL is a no-op).
 * @param cmp  Key comparison callback; ignored if CCSKIPLIST_COMPARE is defined.
 */
CCSKIPLIST_INLINE void ccskiplist_init(ccskiplist_t *m, ccskiplist_cmp_t cmp) CCSKIPLIST_NOEXCEPT {
  ccskiplist_init_seed(m, cmp, (uint64_t)(uintptr_t)m);
}

/**
 * @brief Remove all nodes from the skip list without freeing node memory.
 * @param m  Skip list to clear (NULL is a no-op; caller owns node memory).
 */
CCSKIPLIST_INLINE void ccskiplist_clear(ccskiplist_t *m) CCSKIPLIST_NOEXCEPT {
  int i;
  if (ccskiplist_unlikely(!m)) return;
  m->head.level = 0;
  for (i = 0; i < CCSKIPLIST_MAX_LEVEL; i++) {
    m->head.forward[i] = NULL;
    m->tail[i] = NULL;
  }
  m->size  = 0;
  m->level = 0;
}

/* ── insert ───────────────────────────────────────────────────────────── */

/**
 * @brief Insert a node into the skip list.
 * @param m     Target skip list.
 * @param node  Node to insert; its level is generated internally.
 * @param out   Optional output: on success receives @p node; on a duplicate
 *              key receives the existing node; may be NULL.
 * @return 0 on success, -1 on duplicate key or invalid argument.
 */
CCSKIPLIST_INLINE int ccskiplist_insert(ccskiplist_t *m, ccskiplist_node_t *node,
    ccskiplist_node_t **out) CCSKIPLIST_NOEXCEPT {
#ifndef CCSKIPLIST_COMPARE
  ccskiplist_cmp_t cmp_fn = m->cmp;
#endif
  ccskiplist_node_t *update[CCSKIPLIST_MAX_LEVEL];
  ccskiplist_node_t *first, *last, *cand;
  int64_t  c;
  uint8_t  lvl;
  int      i;

  if (ccskiplist_unlikely(!m || !node)) return -1;

  /* empty list: single link, no comparisons */
  if (m->size == 0) {
    lvl = _ccskiplist_random_level((uint64_t)CCSKIPLIST_RAND_NEXT(&m->state));
    node->level = lvl;
    for (i = 0; i < (int)lvl; i++) {
      node->forward[i]  = NULL;
      m->head.forward[i] = node;
      m->tail[i]         = node;
    }
    m->level = lvl;
    m->size  = 1;
    if (out) *out = node;
    return 0;
  }

  /* fast path: smaller than current minimum -> O(level), no descent */
  first = m->head.forward[0];
  c = CCSKIPLIST_CMP(node, first);
  if (c == 0) {
    if (out) *out = first;
    return -1;
  }
  if (c < 0) {
    lvl = _ccskiplist_random_level((uint64_t)CCSKIPLIST_RAND_NEXT(&m->state));
    node->level = lvl;
    for (i = 0; i < (int)lvl; i++) {
      node->forward[i]   = m->head.forward[i];
      m->head.forward[i] = node;
      if (i >= (int)m->level) m->tail[i] = node;
    }
    if (lvl > m->level) m->level = lvl;
    m->size++;
    if (out) *out = node;
    return 0;
  }

  /* fast path: larger than current maximum -> O(level), no descent */
  last = m->tail[0];
  c = CCSKIPLIST_CMP(node, last);
  if (c == 0) {
    if (out) *out = last;
    return -1;
  }
  if (c > 0) {
    lvl = _ccskiplist_random_level((uint64_t)CCSKIPLIST_RAND_NEXT(&m->state));
    node->level = lvl;
    for (i = 0; i < (int)lvl; i++) {
      node->forward[i] = NULL;
      if (i < (int)m->level) m->tail[i]->forward[i] = node;
      else                   m->head.forward[i]   = node;
      m->tail[i] = node;
    }
    if (lvl > m->level) m->level = lvl;
    m->size++;
    if (out) *out = node;
    return 0;
  }

  /* middle insert: descent records predecessors per level */
  cand = _ccskiplist_descent(m, node, update);
  if (cand && CCSKIPLIST_CMP(node, cand) == 0) {
    if (out) *out = cand;
    return -1;
  }
  lvl = _ccskiplist_random_level((uint64_t)CCSKIPLIST_RAND_NEXT(&m->state));
  node->level = lvl;
  for (i = 0; i < (int)lvl; i++) {
    ccskiplist_node_t *prev = (i < (int)m->level) ? update[i] : &m->head;
    node->forward[i] = prev->forward[i];
    prev->forward[i] = node;
    if (i >= (int)m->level) m->tail[i] = node;
  }
  if (lvl > m->level) m->level = lvl;
  m->size++;
  if (out) *out = node;
  return 0;
}

/* ── find ─────────────────────────────────────────────────────────────── */

/**
 * @brief Find a node whose key equals the probe.
 * @param m      Skip list to search.
 * @param probe  Node carrying the key to look up.
 * @return Matching node pointer, or NULL if not found or arguments are NULL.
 */
CCSKIPLIST_INLINE ccskiplist_node_t *ccskiplist_find(ccskiplist_t *m,
    const ccskiplist_node_t *probe) CCSKIPLIST_NOEXCEPT {
#ifndef CCSKIPLIST_COMPARE
  ccskiplist_cmp_t cmp_fn = m->cmp;
#endif
  ccskiplist_node_t *first, *last, *cand;
  int64_t c;

  if (ccskiplist_unlikely(!m || !probe || m->size == 0)) return NULL;

  first = m->head.forward[0];
  c = CCSKIPLIST_CMP(probe, first);
  if (c < 0) return NULL;
  if (c == 0) return first;

  last = m->tail[0];
  c = CCSKIPLIST_CMP(probe, last);
  if (c > 0) return NULL;
  if (c == 0) return last;

  cand = _ccskiplist_descent(m, probe, NULL);
  if (cand && CCSKIPLIST_CMP(probe, cand) == 0) return cand;
  return NULL;
}

/* ── lower_bound / upper_bound ────────────────────────────────────────── */

/**
 * @brief Return the first node with key >= probe.
 * @param m      Skip list to search.
 * @param probe  Node carrying the key to compare.
 * @return First node whose key is not less than probe, or NULL.
 */
CCSKIPLIST_INLINE ccskiplist_node_t *ccskiplist_lower_bound(ccskiplist_t *m,
    const ccskiplist_node_t *probe) CCSKIPLIST_NOEXCEPT {
  if (ccskiplist_unlikely(!m || !probe || m->size == 0)) return NULL;
  return _ccskiplist_bound(m, probe, 0);
}

/**
 * @brief Return the first node with key > probe.
 * @param m      Skip list to search.
 * @param probe  Node carrying the key to compare.
 * @return First node whose key is strictly greater than probe, or NULL.
 */
CCSKIPLIST_INLINE ccskiplist_node_t *ccskiplist_upper_bound(ccskiplist_t *m,
    const ccskiplist_node_t *probe) CCSKIPLIST_NOEXCEPT {
  if (ccskiplist_unlikely(!m || !probe || m->size == 0)) return NULL;
  return _ccskiplist_bound(m, probe, 1);
}

/* ── erase ────────────────────────────────────────────────────────────── */

/**
 * @brief Remove a node from the skip list.
 * @param m  Target skip list.
 * @param z  Node to remove; must match the node found by key, NULL is a no-op.
 *
 * Updates per-level links, tail[] and level; caller retains ownership of z.
 */
CCSKIPLIST_INLINE void ccskiplist_erase(ccskiplist_t *m, ccskiplist_node_t *z) CCSKIPLIST_NOEXCEPT {
  ccskiplist_node_t *update[CCSKIPLIST_MAX_LEVEL];
  ccskiplist_node_t *cand;
  int i;

  if (ccskiplist_unlikely(!m || !z || m->size == 0)) return;

  /* locate predecessors by key; no-op unless z is the node found */
  cand = _ccskiplist_descent(m, z, update);
  if (cand != z) return;

  for (i = 0; i < (int)z->level; i++) {
    ccskiplist_node_t *prev = update[i];
    prev->forward[i] = z->forward[i];
    if (m->tail[i] == z)
      m->tail[i] = (prev == &m->head) ? NULL : prev;
  }
  while (m->level > 0 && m->head.forward[(int)m->level - 1] == NULL)
    m->level--;
  m->size--;
}

/* ── iteration / size / diagnostic ────────────────────────────────────── */

/**
 * @brief Return the minimum-key node.
 * @param m  Skip list to inspect.
 * @return Minimum node, or NULL if the list is empty or NULL.
 */
CCSKIPLIST_INLINE ccskiplist_node_t *ccskiplist_first(ccskiplist_t *m) CCSKIPLIST_NOEXCEPT {
  return m ? m->head.forward[0] : NULL;
}
/**
 * @brief Return the minimum-key node (alias of ccskiplist_first).
 * @param m  Skip list to inspect.
 * @return Minimum node, or NULL if the list is empty or NULL.
 */
CCSKIPLIST_INLINE ccskiplist_node_t *ccskiplist_begin(ccskiplist_t *m) CCSKIPLIST_NOEXCEPT {
  return ccskiplist_first(m);
}
/**
 * @brief Return the end sentinel.
 * @param m  Skip list (ignored; may be NULL).
 * @return Always NULL.
 */
CCSKIPLIST_INLINE ccskiplist_node_t *ccskiplist_end(ccskiplist_t *m) CCSKIPLIST_NOEXCEPT {
  (void)m;
  return NULL;
}
/**
 * @brief Return the maximum-key node.
 * @param m  Skip list to inspect.
 * @return Maximum node, or NULL if the list is empty or NULL.
 */
CCSKIPLIST_INLINE ccskiplist_node_t *ccskiplist_last(ccskiplist_t *m) CCSKIPLIST_NOEXCEPT {
  return m ? m->tail[0] : NULL;
}
/**
 * @brief Return the forward successor of a node.
 * @param x  Node to step from.
 * @return Next node, or NULL if x is NULL or is the last node.
 */
CCSKIPLIST_INLINE ccskiplist_node_t *ccskiplist_next(ccskiplist_node_t *x) CCSKIPLIST_NOEXCEPT {
  return x ? x->forward[0] : NULL;
}

/**
 * @brief Return the number of nodes in the skip list.
 * @param m  Skip list to inspect.
 * @return Node count, or 0 if m is NULL.
 */
CCSKIPLIST_INLINE size_t ccskiplist_size(const ccskiplist_t *m) CCSKIPLIST_NOEXCEPT {
  return m ? m->size : 0;
}
/**
 * @brief Test whether the skip list is empty.
 * @param m  Skip list to inspect.
 * @return true if the list is empty or NULL, false otherwise.
 */
CCSKIPLIST_INLINE bool ccskiplist_empty(const ccskiplist_t *m) CCSKIPLIST_NOEXCEPT {
  return !m || m->size == 0;
}
/**
 * @brief Return the current number of levels (O(1)).
 * @param m  Skip list to inspect.
 * @return Highest non-empty level count, or 0 if empty or NULL.
 */
CCSKIPLIST_INLINE int ccskiplist_height(const ccskiplist_t *m) CCSKIPLIST_NOEXCEPT {
  return m ? (int)m->level : 0;
}

#ifdef __cplusplus
}
#endif

/* ── internal implementation macros (must not leak into user TUs) ─────── */

#undef CCSKIPLIST_CMP
#undef CCSKIPLIST_PREFETCH_R

#endif /* CCSKIPLIST_H */
