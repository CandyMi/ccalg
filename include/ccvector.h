/*
**  LICENSE: BSD
**  Author: CandyMi[https://github.com/candymi]
**
**  Dynamic array (vector).  Stores elements by value in a contiguous
**  array — auto-grows on push_back.  Element type is controlled by
**  CCVECTOR_NODE_T (default: ccvector_node_t, a uint32_t wrapper).
**
**  ── Usage ──
**
**    ccvector_t v;  ccvector_init(&v);
**    ccvector_node_t n = {42};
**    ccvector_push_back(&v, n);
**    printf("%u\n", ccvector_at(&v, 0)->value);
**    ccvector_destroy(&v);
**
**  ── Custom element type ──
**
**    #define CCVECTOR_NODE_T struct my_elem
**    struct my_elem { int x; int y; };
**    #include "ccvector.h"
**
**    ccvector_t v; ccvector_init(&v);
**    struct my_elem e = {1, 2};
**    ccvector_push_back(&v, e);
**    struct my_elem *p = ccvector_at(&v, 0);
*/
#ifndef CCVECTOR_H
#define CCVECTOR_H

#include <stdint.h>
#include <stdlib.h>
#include <stddef.h>
#include <string.h>

/* ── branch hint (cross-platform) ─────────────────────────────────────── */

#ifndef ccvector_unlikely
  #if defined(__GNUC__) || defined(__clang__)
    #define ccvector_unlikely(x) __builtin_expect(!!(x), 0)
  #else
    #define ccvector_unlikely(x) (x)
  #endif
#endif

/* ── portable inline (C89 / MSVC compat) ─────────────────────────────── */

#if defined(__cplusplus) || (defined(__STDC_VERSION__) && __STDC_VERSION__ >= 199901L)
  #define CCVECTOR_INLINE static inline
#elif defined(_MSC_VER)
  #define CCVECTOR_INLINE static __inline
#elif defined(__GNUC__)
  #define CCVECTOR_INLINE static __inline__
#else
  #define CCVECTOR_INLINE static
#endif

#if defined(__cplusplus) && __cplusplus >= 201703L
  #define CCVECTOR_NOEXCEPT noexcept
#else
  #define CCVECTOR_NOEXCEPT
#endif

/* ── allocator hooks ──────────────────────────────────────────────────── */

#ifndef CCVECTOR_REALLOC
  #define CCVECTOR_REALLOC realloc
#endif
#ifndef CCVECTOR_MALLOC
  #define CCVECTOR_MALLOC(sz) CCVECTOR_REALLOC(NULL, (sz))
#endif
#ifndef CCVECTOR_FREE
  #define CCVECTOR_FREE(ptr) free(ptr)
#endif
#ifndef CCVECTOR_DEFAULT_CAP
  #define CCVECTOR_DEFAULT_CAP 8
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* ── types ────────────────────────────────────────────────────────────── */

/**
 * @brief Default vector element wrapper holding a 32-bit value.
 */
#ifndef CCVECTOR_NODE_T
  #define CCVECTOR_NODE_T ccvector_node_t
  typedef struct ccvector_node {
    union { uint32_t value; };
  } ccvector_node_t;
#endif

/**
 * @brief Dynamic array container; owns its contiguous element buffer.
 */
typedef struct ccvector {
  CCVECTOR_NODE_T *buckets;
  size_t           len;
  size_t           cap;
} ccvector_t;

/* ── lifecycle ────────────────────────────────────────────────────────── */

/**
 * @brief Initialize an empty vector with the default capacity.
 * @param v  Vector to initialize (NULL is an error).
 * @return 0 on success, -1 on NULL argument or allocation failure.
 */
CCVECTOR_INLINE int
ccvector_init(ccvector_t *v) CCVECTOR_NOEXCEPT {
  if (!v) return -1;
  v->len = 0;
  v->cap = CCVECTOR_DEFAULT_CAP;
  v->buckets = (CCVECTOR_NODE_T *)CCVECTOR_MALLOC(
      sizeof(CCVECTOR_NODE_T) * CCVECTOR_DEFAULT_CAP);
  if (!v->buckets) return -1;
  return 0;
}

/**
 * @brief Initialize an empty vector with an explicit initial capacity.
 * @param v    Vector to initialize (NULL is an error).
 * @param cap  Requested capacity; 0 falls back to CCVECTOR_DEFAULT_CAP.
 * @return 0 on success, -1 on NULL argument or allocation failure.
 */
CCVECTOR_INLINE int
ccvector_init_cap(ccvector_t *v, size_t cap) CCVECTOR_NOEXCEPT {
  if (!v) return -1;
  size_t c = cap > 0 ? cap : CCVECTOR_DEFAULT_CAP;
  v->len = 0;
  v->cap = c;
  v->buckets = (CCVECTOR_NODE_T *)CCVECTOR_MALLOC(
      sizeof(CCVECTOR_NODE_T) * c);
  if (!v->buckets) return -1;
  return 0;
}

/**
 * @brief Free the internal storage and reset the vector.
 * @param v  Vector to destroy (NULL is a no-op).
 */
CCVECTOR_INLINE void
ccvector_destroy(ccvector_t *v) CCVECTOR_NOEXCEPT {
  if (!v) return;
  (void)CCVECTOR_FREE(v->buckets);
  v->buckets = NULL;
  v->len = v->cap = 0;
}

/**
 * @brief Reset the element count to zero without freeing storage.
 * @param v  Vector to clear (NULL is a no-op).
 */
CCVECTOR_INLINE void
ccvector_clear(ccvector_t *v) CCVECTOR_NOEXCEPT {
  if (!v) return;
  v->len = 0;
}

/* ── push / pop ───────────────────────────────────────────────────────── */

/**
 * @brief Append an element by value, growing storage as needed.
 * @param v     Target vector.
 * @param elem  Element value to append.
 * @return 0 on success, -1 on NULL/uninitialized vector or allocation failure.
 */
CCVECTOR_INLINE int
ccvector_push_back(ccvector_t *v, CCVECTOR_NODE_T elem) CCVECTOR_NOEXCEPT {
  if (!v || !v->buckets) return -1;

  if (v->len == v->cap) {
    if (v->cap > SIZE_MAX / 2 / sizeof(CCVECTOR_NODE_T)) return -1;
    size_t new_cap = v->cap * 2;
    CCVECTOR_NODE_T *nd = (CCVECTOR_NODE_T *)CCVECTOR_REALLOC(
        v->buckets, sizeof(CCVECTOR_NODE_T) * new_cap);
    if (!nd) return -1;
    v->buckets = nd;
    v->cap = new_cap;
  }

  v->buckets[v->len++] = elem;
  return 0;
}

/**
 * @brief Remove the last element.
 * @param v  Target vector.
 * @return 0 on success, -1 if the vector is NULL or empty.
 */
CCVECTOR_INLINE int
ccvector_pop_back(ccvector_t *v) CCVECTOR_NOEXCEPT {
  if (!v || v->len == 0) return -1;
  v->len--;
  return 0;
}

/* ── access ───────────────────────────────────────────────────────────── */

/**
 * @brief Return a pointer to the element at index i.
 * @param v  Target vector.
 * @param i  Zero-based element index.
 * @return Pointer to the element, or NULL if v is NULL or i is out of range.
 */
CCVECTOR_INLINE CCVECTOR_NODE_T *
ccvector_at(ccvector_t *v, size_t i) CCVECTOR_NOEXCEPT {
  if (ccvector_unlikely(!v || i >= v->len)) return NULL;
  return &v->buckets[i];
}

/**
 * @brief Return a pointer to the first element.
 * @param v  Target vector.
 * @return Pointer to the first element, or NULL if empty or v is NULL.
 */
CCVECTOR_INLINE CCVECTOR_NODE_T *
ccvector_front(ccvector_t *v) CCVECTOR_NOEXCEPT {
  return ccvector_at(v, 0);
}

/**
 * @brief Return a pointer to the last element.
 * @param v  Target vector.
 * @return Pointer to the last element, or NULL if empty or v is NULL.
 */
CCVECTOR_INLINE CCVECTOR_NODE_T *
ccvector_back(ccvector_t *v) CCVECTOR_NOEXCEPT {
  return v ? ccvector_at(v, v->len - 1) : NULL;
}

/* ── query ────────────────────────────────────────────────────────────── */

/**
 * @brief Return the number of elements in the vector.
 * @param v  Vector to inspect.
 * @return Element count, or 0 if v is NULL.
 */
CCVECTOR_INLINE size_t
ccvector_size(const ccvector_t *v) CCVECTOR_NOEXCEPT {
  return v ? v->len : 0;
}

/**
 * @brief Return the current storage capacity in elements.
 * @param v  Vector to inspect.
 * @return Capacity, or 0 if v is NULL.
 */
CCVECTOR_INLINE size_t
ccvector_capacity(ccvector_t *v) CCVECTOR_NOEXCEPT {
  return v ? v->cap : 0;
}

/**
 * @brief Test whether the vector is empty.
 * @param v  Vector to inspect.
 * @return Non-zero if the vector is empty or NULL, zero otherwise.
 */
CCVECTOR_INLINE int
ccvector_empty(ccvector_t *v) CCVECTOR_NOEXCEPT {
  return !v || ccvector_size(v) == 0;
}

/* ── sort ──────────────────────────────────────────────────────────────── */

/**
 * @brief Comparison callback for ccvector_sort() (qsort-compatible).
 */
typedef int (*ccvector_qsort_cmp_t)(const void *, const void *) CCVECTOR_NOEXCEPT;

/**
 * @brief Sort the elements in place with qsort.
 * @param v    Vector to sort (NULL or fewer than 2 elements is a no-op).
 * @param cmp  qsort-compatible comparison callback.
 */
CCVECTOR_INLINE void
ccvector_sort(ccvector_t *v, ccvector_qsort_cmp_t cmp) CCVECTOR_NOEXCEPT {
  if (!v || !v->buckets || ccvector_size(v) < 2) return;
  qsort(v->buckets, ccvector_size(v), sizeof(CCVECTOR_NODE_T), cmp);
}

/* ── bsearch ──────────────────────────────────────────────────────────── */

/**
 * @brief Comparison callback for ccvector_bsearch() (bsearch-compatible).
 */
typedef int (*ccvector_bsearch_cmp_t)(const void *, const void *) CCVECTOR_NOEXCEPT;

/** @brief Binary search in a sorted vector.
 *
 *  Wraps the C standard bsearch() on the vector's contiguous array.
 *  The vector MUST be sorted in ascending order per @a cmp before calling.
 *
 *  @param v   Vector (must not be NULL, must be sorted).
 *  @param key Pointer to the search key (passed as first arg to @a cmp).
 *  @param cmp Comparator matching the sort order.
 *  @return    Pointer to the matching element, or NULL if not found.
 *             If multiple elements compare equal, which is returned is
 *             unspecified (std::bsearch convention). */
CCVECTOR_INLINE void *
ccvector_bsearch(ccvector_t *v, const void *key,
                 ccvector_bsearch_cmp_t cmp) CCVECTOR_NOEXCEPT {
  if (!v || !v->buckets || !key || !cmp || ccvector_size(v) == 0)
    return NULL;
  return bsearch(key, v->buckets, ccvector_size(v),
                 sizeof(CCVECTOR_NODE_T), cmp);
}

/* ── reserve ──────────────────────────────────────────────────────────── */

/**
 * @brief Grow the storage capacity to at least new_cap.
 * @param v        Target vector.
 * @param new_cap  Requested capacity; must exceed the current capacity.
 * @return 0 on success, -1 on NULL/uninitialized vector, new_cap not
 *         greater than the current capacity, or allocation failure.
 */
CCVECTOR_INLINE int
ccvector_reserve(ccvector_t *v, size_t new_cap) CCVECTOR_NOEXCEPT {
  if (!v || !v->buckets || new_cap <= v->cap) return -1;
  CCVECTOR_NODE_T *nd = (CCVECTOR_NODE_T *)CCVECTOR_REALLOC(
      v->buckets, sizeof(CCVECTOR_NODE_T) * new_cap);
  if (!nd) return -1;
  v->buckets = nd;
  v->cap = new_cap;
  return 0;
}

#ifdef __cplusplus
}
#endif

#endif /* CCVECTOR_H */
