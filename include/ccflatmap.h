/*
**  LICENSE: BSD
**  Author: CandyMi[https://github.com/candymi]
**
**  Sorted-array map (flat map).  Stores key-value pairs by value in a
**  contiguous, sorted array — binary-search find, memmove-based insert.
**
**  ── Comparison (choose one) ──
**
**    Default:   pass a `ccflatmap_cmp_t` function pointer to init().
**    Optional:  define CCFLATMAP_COMPARE(a, b) as a macro before #include
**               for inlined comparisons.
**
**  ── Custom element type ──
**
**    #define CCFLATMAP_NODE_T struct my_pair
**    struct my_pair { int id; double score; };
**    #define CCFLATMAP_COMPARE(a, b) ((int64_t)(a)->id - (int64_t)(b)->id)
**    #include "ccflatmap.h"
**
**    ccflatmap_t m; ccflatmap_init(&m, NULL);
**    struct my_pair e = {42, 3.14};
**    ccflatmap_insert(&m, e, NULL);
**    struct my_pair *f = ccflatmap_find(&m, &e);
**
**  ── Iteration ──
**
**    for (size_t i = 0; i < ccflatmap_size(&m); i++) {
**        CCFLATMAP_NODE_T *p = ccflatmap_at(&m, i);
**        // ...
**    }
**
**    // or pointer-based:
**    for (CCFLATMAP_NODE_T *p = ccflatmap_begin(&m);
**         p != ccflatmap_end(&m);
**         p = ccflatmap_next(&m, p)) { ... }
*/
#ifndef CCFLATMAP_H
#define CCFLATMAP_H

#include <stdint.h>
#include <stdlib.h>
#include <stddef.h>
#include <string.h>

/* ── branch hint ──────────────────────────────────────────────────────── */

#ifndef ccflatmap_unlikely
  #if defined(__GNUC__) || defined(__clang__)
    #define ccflatmap_unlikely(x) __builtin_expect(!!(x), 0)
  #else
    #define ccflatmap_unlikely(x) (x)
  #endif
#endif

/* ── portable inline ──────────────────────────────────────────────────── */

#if defined(__cplusplus) || (defined(__STDC_VERSION__) && __STDC_VERSION__ >= 199901L)
  #define CCFLATMAP_INLINE static inline
#elif defined(_MSC_VER)
  #define CCFLATMAP_INLINE static __inline
#elif defined(__GNUC__)
  #define CCFLATMAP_INLINE static __inline__
#else
  #define CCFLATMAP_INLINE static
#endif

#if defined(__cplusplus) && __cplusplus >= 201703L
  #define CCFLATMAP_NOEXCEPT noexcept
#else
  #define CCFLATMAP_NOEXCEPT
#endif

/* ── allocator hooks ──────────────────────────────────────────────────── */

#ifndef CCFLATMAP_REALLOC
  #define CCFLATMAP_REALLOC realloc
#endif
#ifndef CCFLATMAP_MALLOC
  #define CCFLATMAP_MALLOC(sz) CCFLATMAP_REALLOC(NULL, (sz))
#endif
#ifndef CCFLATMAP_FREE
  #define CCFLATMAP_FREE(ptr) free(ptr)
#endif
#ifndef CCFLATMAP_DEFAULT_CAP
  #define CCFLATMAP_DEFAULT_CAP 8
#endif

/* ── prefetch (enabled by default, multi-platform/arch) ───────────────── */
/* The branchless binary search prefetches the next level's two candidate
** slots to keep memory-level parallelism on large arrays.
** Define CCFLATMAP_PREFETCH 0 before #include to disable.
**
** Architecture coverage:
**   GCC/Clang (all arches):   __builtin_prefetch
**   MSVC    x86/x64:          _mm_prefetch  (requires <xmmintrin.h>)
**   MSVC    ARM64/ARM:        __prefetch    (requires <intrin.h>)
**   Other / disabled:         no-op
**
** locality: 1 = L2/L3 (avoid L1 pollution).  0=L1+L2+L3, 3=non-temporal. */
#ifndef CCFLATMAP_PREFETCH
  #define CCFLATMAP_PREFETCH 1
#endif
#if CCFLATMAP_PREFETCH
  #if defined(__GNUC__) || defined(__clang__)
    #define CCFLATMAP_PREFETCH_R(addr)  __builtin_prefetch((addr), 0, 1)
  #elif defined(_MSC_VER)
    #if defined(_M_X64) || defined(_M_IX86)
      #ifndef __XMMINTRIN_H
        #include <xmmintrin.h>
      #endif
      #define CCFLATMAP_PREFETCH_R(addr)  _mm_prefetch((const char *)(addr), _MM_HINT_T1)
    #elif defined(_M_ARM64) || defined(_M_ARM)
      #include <intrin.h>
      #define CCFLATMAP_PREFETCH_R(addr)  __prefetch((const void *)(addr))
    #else
      #define CCFLATMAP_PREFETCH_R(addr)  ((void)(addr))
    #endif
  #else
    #define CCFLATMAP_PREFETCH_R(addr)  ((void)(addr))
  #endif
#else
  #define CCFLATMAP_PREFETCH_R(addr)  ((void)(addr))
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* ── types ────────────────────────────────────────────────────────────── */

#ifndef CCFLATMAP_NODE_T
  #define CCFLATMAP_NODE_T ccflatmap_node_t
  typedef struct ccflatmap_node {
    int64_t  key;
    uint64_t value;
  } ccflatmap_node_t;
#endif

typedef int64_t (*ccflatmap_cmp_t)(const CCFLATMAP_NODE_T *a,
                                   const CCFLATMAP_NODE_T *b) CCFLATMAP_NOEXCEPT;

typedef struct ccflatmap {
  CCFLATMAP_NODE_T *buckets;
  size_t            len;
  size_t            cap;
#ifndef CCFLATMAP_COMPARE
  ccflatmap_cmp_t   cmp;
#endif
} ccflatmap_t;

/* ── comparison dispatch ──────────────────────────────────────────────── */

#ifdef CCFLATMAP_COMPARE
  #define CCFLATMAP_CMP(a, b) CCFLATMAP_COMPARE((a), (b))
#else
  #define CCFLATMAP_CMP(a, b) (cmp_fn((a), (b)))
#endif

/* ── internal: binary search (single-branch lower_bound) ──────────────── */

/* Returns the first index where buckets[pos] >= probe.
** Caller checks for exact match with CMP(probe, &buckets[pos]) == 0. */
/* Branchless binary search — `cmp > 0` becomes a 0/full mask via integer
** arithmetic, so the index/size updates contain no data-dependent branch.
** The only branch left is the loop exit, which depends solely on len.
** The next level's two candidate slots are prefetched before the compare
** (CCFLATMAP_PREFETCH_R, on by default) to keep memory-level parallelism. */
CCFLATMAP_INLINE size_t
_ccflatmap_lower_bound(const ccflatmap_t *m,
                       const CCFLATMAP_NODE_T *probe) {
  CCFLATMAP_NODE_T *b = m->buckets;
  size_t lo = 0, n = m->len;
#ifndef CCFLATMAP_COMPARE
  ccflatmap_cmp_t cmp_fn = m->cmp;
#endif
  while (n > 0) {
    size_t half = n >> 1;
    size_t mid  = lo + half;
    size_t gt, mask;
#if CCFLATMAP_PREFETCH
    if (n >= 4) {
      size_t nh = n - half - 1;
      CCFLATMAP_PREFETCH_R(&b[lo + (half >> 1)]);
      CCFLATMAP_PREFETCH_R(&b[mid + 1 + (nh >> 1)]);
    }
#endif
    gt   = (size_t)(CCFLATMAP_CMP(probe, &b[mid]) > 0);
    mask = (size_t)0 - gt;                   /* 0 or all-ones */
    lo += (half + 1) & mask;                 /* gt ? mid + 1 : lo */
    n   = half + (mask & ((n & 1) - 1));     /* gt ? n - half - 1 : half */
  }
  return lo;
}

/* ── internal: grow ──────────────────────────────────────────────────── */

CCFLATMAP_INLINE int
_ccflatmap_grow(ccflatmap_t *m) {
  if (m->cap > SIZE_MAX / 2 / sizeof(CCFLATMAP_NODE_T)) return -1;
  size_t new_cap = m->cap * 2;
  CCFLATMAP_NODE_T *nd = (CCFLATMAP_NODE_T *)CCFLATMAP_REALLOC(
      m->buckets, sizeof(CCFLATMAP_NODE_T) * new_cap);
  if (!nd) return -1;
  m->buckets = nd;
  m->cap = new_cap;
  return 0;
}

/* ── lifecycle ────────────────────────────────────────────────────────── */

/**
 * @brief Initialize an empty flat map.
 * @param m    Map to initialize (NULL is an error).
 * @param cmp  Key comparison callback; ignored if CCFLATMAP_COMPARE is defined.
 * @return 0 on success, -1 on NULL argument or allocation failure.
 */
CCFLATMAP_INLINE int
ccflatmap_init(ccflatmap_t *m, ccflatmap_cmp_t cmp) CCFLATMAP_NOEXCEPT {
  if (ccflatmap_unlikely(!m)) return -1;
  m->len = 0;
  m->cap = CCFLATMAP_DEFAULT_CAP;
  m->buckets = (CCFLATMAP_NODE_T *)CCFLATMAP_MALLOC(
      sizeof(CCFLATMAP_NODE_T) * CCFLATMAP_DEFAULT_CAP);
  if (!m->buckets) return -1;
#ifndef CCFLATMAP_COMPARE
  m->cmp = cmp;
#else
  (void)cmp;
#endif
  return 0;
}

/**
 * @brief Free the internal storage and reset the map.
 * @param m  Map to destroy (NULL is a no-op).
 */
CCFLATMAP_INLINE void
ccflatmap_destroy(ccflatmap_t *m) CCFLATMAP_NOEXCEPT {
  if (!m) return;
  CCFLATMAP_FREE(m->buckets);
  m->buckets = NULL;
  m->len = m->cap = 0;
}

/**
 * @brief Reset the element count to zero without freeing storage.
 * @param m  Map to clear (NULL is a no-op).
 */
CCFLATMAP_INLINE void
ccflatmap_clear(ccflatmap_t *m) CCFLATMAP_NOEXCEPT {
  if (m) m->len = 0;
}

/* ── insert ───────────────────────────────────────────────────────────── */

/**
 * @brief Insert an element while keeping the array sorted.
 * @param m     Target map.
 * @param elem  Element to insert (copied by value).
 * @param out   Optional output: on success receives the inserted slot; on a
 *              duplicate key receives the existing slot; may be NULL.
 * @return 0 on success, -1 on duplicate key, invalid argument, or allocation failure.
 */
CCFLATMAP_INLINE int
ccflatmap_insert(ccflatmap_t *m, CCFLATMAP_NODE_T elem,
                 CCFLATMAP_NODE_T **out) CCFLATMAP_NOEXCEPT {
  if (ccflatmap_unlikely(!m || !m->buckets)) return -1;

#ifndef CCFLATMAP_COMPARE
  ccflatmap_cmp_t cmp_fn = m->cmp;
#endif

  size_t pos = _ccflatmap_lower_bound(m, &elem);

  /* duplicate check before grow — saves realloc on dup */
  if (pos < m->len && CCFLATMAP_CMP(&elem, &m->buckets[pos]) == 0) {
    if (out) *out = &m->buckets[pos];
    return -1;
  }

  if (ccflatmap_unlikely(m->len == m->cap)) {
    if (_ccflatmap_grow(m) != 0) return -1;
  }

  /* reload buckets — may have moved after grow */
  CCFLATMAP_NODE_T *b = m->buckets;
  if (pos < m->len)
    memmove(&b[pos + 1], &b[pos],
            (m->len - pos) * sizeof(CCFLATMAP_NODE_T));
  b[pos] = elem;
  m->len++;

  if (out) *out = &b[pos];
  return 0;
}

/* ── find ─────────────────────────────────────────────────────────────── */

/**
 * @brief Binary-search for an element matching the probe key.
 * @param m      Map to search.
 * @param probe  Node carrying the key to look up.
 * @return Pointer to the matching element, or NULL if not found or invalid arguments.
 */
CCFLATMAP_INLINE CCFLATMAP_NODE_T *
ccflatmap_find(ccflatmap_t *m, const CCFLATMAP_NODE_T *probe) CCFLATMAP_NOEXCEPT {
  if (ccflatmap_unlikely(!m || !probe || !m->len)) return NULL;
#ifndef CCFLATMAP_COMPARE
  ccflatmap_cmp_t cmp_fn = m->cmp;
#endif
  size_t pos = _ccflatmap_lower_bound(m, probe);
  if (pos < m->len && CCFLATMAP_CMP(probe, &m->buckets[pos]) == 0)
    return &m->buckets[pos];
  return NULL;
}

/* ── erase ────────────────────────────────────────────────────────────── */

/**
 * @brief Remove the element matching the probe key, preserving sorted order.
 * @param m      Target map.
 * @param probe  Node carrying the key to remove; NULL or absent is a no-op.
 */
CCFLATMAP_INLINE void
ccflatmap_erase(ccflatmap_t *m, const CCFLATMAP_NODE_T *probe) CCFLATMAP_NOEXCEPT {
  if (ccflatmap_unlikely(!m || !probe || !m->len)) return;
#ifndef CCFLATMAP_COMPARE
  ccflatmap_cmp_t cmp_fn = m->cmp;
#endif
  CCFLATMAP_NODE_T *b = m->buckets;
  size_t pos = _ccflatmap_lower_bound(m, probe);
  if (pos >= m->len || CCFLATMAP_CMP(probe, &b[pos]) != 0) return;
  if (pos < m->len - 1)
    memmove(&b[pos], &b[pos + 1],
            (m->len - pos - 1) * sizeof(CCFLATMAP_NODE_T));
  m->len--;
}

/**
 * @brief Erase the element at index pos, preserving sorted order.
 * @param m    Target map.
 * @param pos  Element index (usually obtained from a prior find()).
 *
 * Skips binary search when the position is already known and performs an
 * O(n) memmove, same as erase-by-key.  Out-of-range/NULL is a no-op.
 */
CCFLATMAP_INLINE void
ccflatmap_erase_at(ccflatmap_t *m, size_t pos) CCFLATMAP_NOEXCEPT {
  if (ccflatmap_unlikely(!m || pos >= m->len)) return;
  CCFLATMAP_NODE_T *b = m->buckets;
  if (pos < m->len - 1)
    memmove(&b[pos], &b[pos + 1],
            (m->len - pos - 1) * sizeof(CCFLATMAP_NODE_T));
  m->len--;
}

/**
 * @brief Erase by key without preserving sorted order.
 * @param m      Target map.
 * @param probe  Node carrying the key to remove; NULL or absent is a no-op.
 *
 * Swaps the target with the last element and then pops.  O(log n) find plus
 * O(1) swap, but the array is no longer sorted; call ccflatmap_sort() after
 * a batch of unordered erases to restore ordering.
 */
CCFLATMAP_INLINE void
ccflatmap_erase_unordered(ccflatmap_t *m,
                          const CCFLATMAP_NODE_T *probe) CCFLATMAP_NOEXCEPT {
  if (ccflatmap_unlikely(!m || !probe || !m->len)) return;
#ifndef CCFLATMAP_COMPARE
  ccflatmap_cmp_t cmp_fn = m->cmp;
#endif
  CCFLATMAP_NODE_T *b = m->buckets;
  size_t pos = _ccflatmap_lower_bound(m, probe);
  if (pos >= m->len || CCFLATMAP_CMP(probe, &b[pos]) != 0) return;
  if (pos < m->len - 1)
    b[pos] = b[m->len - 1];
  m->len--;
}

/* ── access ───────────────────────────────────────────────────────────── */

/**
 * @brief Return a pointer to the element at index i.
 * @param m  Target map.
 * @param i  Zero-based element index.
 * @return Pointer to the element, or NULL if m is NULL or i is out of range.
 */
CCFLATMAP_INLINE CCFLATMAP_NODE_T *
ccflatmap_at(ccflatmap_t *m, size_t i) CCFLATMAP_NOEXCEPT {
  if (ccflatmap_unlikely(!m || i >= m->len)) return NULL;
  return &m->buckets[i];
}

/* ── iteration ────────────────────────────────────────────────────────── */

/**
 * @brief Return a pointer to the first (lowest-key) element.
 * @param m  Map to inspect.
 * @return First element pointer, or NULL if the map is empty or NULL.
 */
CCFLATMAP_INLINE CCFLATMAP_NODE_T *
ccflatmap_begin(ccflatmap_t *m) CCFLATMAP_NOEXCEPT {
  return (m && m->len) ? &m->buckets[0] : NULL;
}

/**
 * @brief Return the end sentinel.
 * @param m  Map (ignored; may be NULL).
 * @return Always NULL.
 */
CCFLATMAP_INLINE CCFLATMAP_NODE_T *
ccflatmap_end(ccflatmap_t *m) CCFLATMAP_NOEXCEPT {
  (void)m;
  return NULL;
}

/**
 * @brief Return a pointer to the last (highest-key) element.
 * @param m  Map to inspect.
 * @return Last element pointer, or NULL if the map is empty or NULL.
 */
CCFLATMAP_INLINE CCFLATMAP_NODE_T *
ccflatmap_rbegin(ccflatmap_t *m) CCFLATMAP_NOEXCEPT {
  return (m && m->len) ? &m->buckets[m->len - 1] : NULL;
}

/**
 * @brief Return the next element after p.
 * @param m  Map that owns p (needed for bounds).
 * @param p  Current element pointer.
 * @return Next element pointer, or NULL at the end or on invalid arguments.
 */
CCFLATMAP_INLINE CCFLATMAP_NODE_T *
ccflatmap_next(ccflatmap_t *m, CCFLATMAP_NODE_T *p) CCFLATMAP_NOEXCEPT {
  if (!m || !p || (size_t)(p - m->buckets) >= m->len - 1) return NULL;
  return p + 1;
}

/**
 * @brief Return the element preceding p.
 * @param m  Map that owns p (needed for bounds).
 * @param p  Current element pointer.
 * @return Previous element pointer, or NULL at the start or on invalid arguments.
 */
CCFLATMAP_INLINE CCFLATMAP_NODE_T *
ccflatmap_prev(ccflatmap_t *m, CCFLATMAP_NODE_T *p) CCFLATMAP_NOEXCEPT {
  if (!m || !p || p <= m->buckets) return NULL;
  return p - 1;
}

/* ── query ────────────────────────────────────────────────────────────── */

/**
 * @brief Return the number of elements in the map.
 * @param m  Map to inspect.
 * @return Element count, or 0 if m is NULL.
 */
CCFLATMAP_INLINE size_t
ccflatmap_size(const ccflatmap_t *m) CCFLATMAP_NOEXCEPT {
  return m ? m->len : 0;
}

/**
 * @brief Test whether the map is empty.
 * @param m  Map to inspect.
 * @return Non-zero if the map is empty or NULL, zero otherwise.
 */
CCFLATMAP_INLINE int
ccflatmap_empty(ccflatmap_t *m) CCFLATMAP_NOEXCEPT {
  return !m || m->len == 0;
}

/**
 * @brief Return the current storage capacity in elements.
 * @param m  Map to inspect.
 * @return Capacity, or 0 if m is NULL.
 */
CCFLATMAP_INLINE size_t
ccflatmap_capacity(ccflatmap_t *m) CCFLATMAP_NOEXCEPT {
  return m ? m->cap : 0;
}

/* ── reserve ──────────────────────────────────────────────────────────── */

/**
 * @brief Grow the storage capacity to at least new_cap.
 * @param m        Target map.
 * @param new_cap  Requested capacity; must exceed the current capacity.
 * @return 0 on success, -1 on NULL/uninitialized map, new_cap not greater
 *         than the current capacity, or allocation failure.
 */
CCFLATMAP_INLINE int
ccflatmap_reserve(ccflatmap_t *m, size_t new_cap) CCFLATMAP_NOEXCEPT {
  if (!m || !m->buckets || new_cap <= m->cap) return -1;
  CCFLATMAP_NODE_T *nd = (CCFLATMAP_NODE_T *)CCFLATMAP_REALLOC(
      m->buckets, sizeof(CCFLATMAP_NODE_T) * new_cap);
  if (!nd) return -1;
  m->buckets = nd;
  m->cap = new_cap;
  return 0;
}

/* ── bulk insert ──────────────────────────────────────────────────────── */

/**
 * @brief Append an element without maintaining sorted order in O(1) amortized.
 * @param m     Target map.
 * @param elem  Element to append (copied by value).
 * @return 0 on success, -1 on NULL/uninitialized map or allocation failure.
 *
 * Use ccflatmap_sort() afterwards to restore order.  Typical bulk pattern:
 * reserve(N), loop push_back(), then sort() once.
 */
CCFLATMAP_INLINE int
ccflatmap_push_back(ccflatmap_t *m, CCFLATMAP_NODE_T elem) CCFLATMAP_NOEXCEPT {
  if (ccflatmap_unlikely(!m || !m->buckets)) return -1;
  if (ccflatmap_unlikely(m->len == m->cap)) {
    if (_ccflatmap_grow(m) != 0) return -1;
  }
  m->buckets[m->len++] = elem;
  return 0;
}

/* ── internal: quicksort (in-place, C-portable) ──────────────────────── */

CCFLATMAP_INLINE void
_ccflatmap_swap(CCFLATMAP_NODE_T *a, CCFLATMAP_NODE_T *b) {
  CCFLATMAP_NODE_T t = *a; *a = *b; *b = t;
}

/* median-of-three pivot selection */
CCFLATMAP_INLINE CCFLATMAP_NODE_T *
_ccflatmap_med3(CCFLATMAP_NODE_T *a, CCFLATMAP_NODE_T *b, CCFLATMAP_NODE_T *c
#ifndef CCFLATMAP_COMPARE
                , ccflatmap_cmp_t cmp_fn
#endif
) {
  if (CCFLATMAP_CMP(a, b) > 0) { /* a < b */ _ccflatmap_swap(a, b); }
  if (CCFLATMAP_CMP(b, c) > 0) { /* b < c */
    _ccflatmap_swap(b, c);
    if (CCFLATMAP_CMP(a, b) > 0) _ccflatmap_swap(a, b);
  }
  return b;
}

CCFLATMAP_INLINE void
_ccflatmap_qsort(CCFLATMAP_NODE_T *lo, CCFLATMAP_NODE_T *hi
#ifndef CCFLATMAP_COMPARE
                 , ccflatmap_cmp_t cmp_fn
#endif
) {
  /* insertion sort for small partitions */
  ptrdiff_t n = hi - lo + 1;
  if (n <= 16) {
    for (CCFLATMAP_NODE_T *i = lo + 1; i <= hi; i++) {
      CCFLATMAP_NODE_T tmp = *i;
      CCFLATMAP_NODE_T *j = i;
      while (j > lo && CCFLATMAP_CMP(j - 1, &tmp) > 0) {
        *j = *(j - 1); j--;
      }
      *j = tmp;
    }
    return;
  }

  CCFLATMAP_NODE_T *piv = _ccflatmap_med3(lo, lo + n / 2, hi
#ifndef CCFLATMAP_COMPARE
    , cmp_fn
#endif
  );
  CCFLATMAP_NODE_T pv = *piv;

  /* Hoare partition */
  CCFLATMAP_NODE_T *i = lo - 1, *j = hi + 1;
  for (;;) {
    do { i++; } while (CCFLATMAP_CMP(i, &pv) < 0);
    do { j--; } while (CCFLATMAP_CMP(&pv, j) < 0);
    if (i >= j) break;
    _ccflatmap_swap(i, j);
  }

  _ccflatmap_qsort(lo, j
#ifndef CCFLATMAP_COMPARE
    , cmp_fn
#endif
  );
  _ccflatmap_qsort(j + 1, hi
#ifndef CCFLATMAP_COMPARE
    , cmp_fn
#endif
  );
}

/* ── sort ─────────────────────────────────────────────────────────────── */

/**
 * @brief Sort the elements in place using the configured comparison.
 * @param m  Map to sort (NULL or fewer than 2 elements is a no-op).
 */
CCFLATMAP_INLINE void
ccflatmap_sort(ccflatmap_t *m) CCFLATMAP_NOEXCEPT {
  if (!m || ccflatmap_size(m) <= 1) return;
#ifndef CCFLATMAP_COMPARE
  ccflatmap_cmp_t cmp_fn = m->cmp;
#endif
  _ccflatmap_qsort(m->buckets, m->buckets + ccflatmap_size(m) - 1
#ifndef CCFLATMAP_COMPARE
    , cmp_fn
#endif
  );
}

#ifdef __cplusplus
}
#endif

/* ── internal implementation macros (must not leak into user TUs) ─────── */

#undef CCFLATMAP_CMP
#undef CCFLATMAP_PREFETCH_R

#endif /* CCFLATMAP_H */
