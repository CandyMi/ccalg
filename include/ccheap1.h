/*
**  LICENSE: BSD
**  Author: CandyMi[https://github.com/candymi]
**
**  Value-type D-ary heap (priority queue).  Stores elements by value in
**  a contiguous array — auto-grows on insert.  Element type is controlled
**  by CCHEAP1_NODE_T (default: ccheap1_node_t, an 8-byte union).
**
**  Unlike ccheap (whose array holds pointers to user-owned nodes), this
**  container owns copies of the elements: insert copies the value in,
**  pop copies the root out.  No container_of / embedded node required.
**
**  ── Comparison ──
**
**    Return type is int64_t.  Convention:
**      f(a, b) > 0  →  a has higher priority (closer to root)
**      f(a, b) < 0  →  b has higher priority
**      f(a, b) == 0 →  equal
**
**    Default:                 ccheap1_cmp_t function pointer via ccheap1_init().
**    CCHEAP1_COMPARE(a, b):   macro, inlined at every comparison site;
**                             ccheap1_init()'s second argument is ignored.
**
**  ── Quick start: min-heap by priority ──
**
**    #define CCHEAP1_COMPARE(a, b) \
**        ((int64_t)(b)->priority - (int64_t)(a)->priority)
**    #include "ccheap1.h"
**
**    ccheap1_t h;  ccheap1_init(&h, NULL);
**    ccheap1_node_t n = {.priority = 3};
**    ccheap1_push(&h, n);
**    ccheap1_node_t out;
**    if (ccheap1_pop(&h, &out) == 0) printf("%lu\n", out.priority); // 3
**    ccheap1_destroy(&h);
**
**  ── Custom element type ──
**
**    #define CCHEAP1_NODE_T struct my_entry
**    struct my_entry { int key; double score; };
**    #define CCHEAP1_COMPARE(a, b) ((int64_t)(a)->key - (int64_t)(b)->key)
**    #include "ccheap1.h"
**
**    ccheap1_t h;  ccheap1_init(&h, NULL);
**    struct my_entry e = { 42, 3.14 };
**    ccheap1_push(&h, e);
**    struct my_entry out;  ccheap1_pop(&h, &out);
**
**  ── Bulk construction (Floyd) ──
**
**    ccheap1_build(&h, elems, count) replaces all contents and copies
**    elems[0..count-1] into the heap, then builds it in O(count) via
**    Floyd's bottom-up sift-down — avoids O(n log n) repeated inserts.
**
**  ── Arity ──
**
**    CCHEAP1_ARITY 2 (default) / 4 / 8 — same hole-based, arity-specialised
**    sift-down as ccheap, operating on copied values instead of pointers.
*/
#ifndef CCHEAP1_H
#define CCHEAP1_H

#include <stdint.h>
#include <stdlib.h>
#include <stddef.h>

/* ── branch hint ──────────────────────────────────────────────────────── */

#ifndef ccheap1_unlikely
  #if defined(__GNUC__) || defined(__clang__)
    #define ccheap1_unlikely(x) __builtin_expect(!!(x), 0)
  #else
    #define ccheap1_unlikely(x) (x)
  #endif
#endif

/* ── portable inline (C89 / MSVC compat) ─────────────────────────────── */

#if defined(__cplusplus) || (defined(__STDC_VERSION__) && __STDC_VERSION__ >= 199901L)
  #define CCHEAP1_INLINE static inline
#elif defined(_MSC_VER)
  #define CCHEAP1_INLINE static __inline
#elif defined(__GNUC__)
  #define CCHEAP1_INLINE static __inline__
#else
  #define CCHEAP1_INLINE static
#endif

#if defined(__cplusplus) && __cplusplus >= 201703L
  #define CCHEAP1_NOEXCEPT noexcept
#else
  #define CCHEAP1_NOEXCEPT
#endif

/* ── D-ary heap configuration ─────────────────────────────────────────── */

#ifndef CCHEAP1_ARITY
  #define CCHEAP1_ARITY 2
#endif

#if CCHEAP1_ARITY == 2
  #define CCHEAP1_ARITY_N 2
#elif CCHEAP1_ARITY == 4
  #define CCHEAP1_ARITY_N 4
#elif CCHEAP1_ARITY == 8
  #define CCHEAP1_ARITY_N 8
#else
  #error "CCHEAP1_ARITY must be 2, 4, or 8"
#endif

/* ── index helpers (D-ary) ────────────────────────────────────────────── */

#define CCHEAP1_PARENT(i)    (((i) - 1) / CCHEAP1_ARITY_N)
#define CCHEAP1_CHILD(i, k)  (CCHEAP1_ARITY_N * (i) + (k) + 1)

/* ── memory allocation hooks ──────────────────────────────────────────── */

#ifndef CCHEAP1_REALLOC
  #define CCHEAP1_REALLOC realloc
#endif
#ifndef CCHEAP1_MALLOC
  #define CCHEAP1_MALLOC(sz) CCHEAP1_REALLOC(NULL, (sz))
#endif
#ifndef CCHEAP1_FREE
  #define CCHEAP1_FREE(ptr) free(ptr)
#endif
#ifndef CCHEAP1_DEFAULT_CAP
  #define CCHEAP1_DEFAULT_CAP 8
#endif

/* ── comparison dispatch ──────────────────────────────────────────────── */

#ifdef CCHEAP1_COMPARE
  #define CCHEAP1_CMP(h, a, b) CCHEAP1_COMPARE((a), (b))
#else
  #define CCHEAP1_CMP(h, a, b) ((h)->f((a), (b)))
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* ── types ────────────────────────────────────────────────────────────── */

/**
 * @brief Default heap element; the heap never reads its fields — the
 *        comparison callback defines their meaning.
 */
#ifndef CCHEAP1_NODE_T
  #define CCHEAP1_NODE_T ccheap1_node_t
  typedef struct ccheap1_node {
    union {
      uint64_t priority;   /* integer priority (default)  */
      uint64_t timeout;    /* timer expiry                */
      double   cost;       /* floating-point cost (A*, …) */
    };
  } ccheap1_node_t;
#endif

typedef int64_t (*ccheap1_cmp_t)(const CCHEAP1_NODE_T *,
                                 const CCHEAP1_NODE_T *) CCHEAP1_NOEXCEPT;

typedef struct ccheap1 {
  CCHEAP1_NODE_T *data;   /* contiguous element array */
  size_t          len;    /* element count            */
  size_t          cap;    /* capacity                 */
#ifndef CCHEAP1_COMPARE
  ccheap1_cmp_t   f;      /* priority comparison      */
#endif
} ccheap1_t;

/* ── internal: reserve capacity ───────────────────────────────────────── */

CCHEAP1_INLINE int
_ccheap1_reserve(ccheap1_t *h, size_t cap) CCHEAP1_NOEXCEPT
{
  if (cap <= h->cap) return 0;
  if (cap > SIZE_MAX / sizeof(CCHEAP1_NODE_T)) return -1;
  CCHEAP1_NODE_T *nd = (CCHEAP1_NODE_T *)CCHEAP1_REALLOC(
      h->data, sizeof(CCHEAP1_NODE_T) * cap);
  if (!nd) return -1;
  h->data = nd;
  h->cap = cap;
  return 0;
}

/* ── internal: hole-based sift-down (value copies) ────────────────────── */

CCHEAP1_INLINE void
_ccheap1_sift_down(ccheap1_t *h, size_t sz, size_t i) CCHEAP1_NOEXCEPT
{
  CCHEAP1_NODE_T *d = h->data;          /* cache once; d[i] stores alias it */
  CCHEAP1_NODE_T  moved = d[i];
  size_t          start = i;

  for (;;) {
    size_t child = (size_t)CCHEAP1_ARITY_N * i + 1;
    size_t best;

    if (child >= sz) break;

#if CCHEAP1_ARITY_N == 2
    best = child;
    if (child + 1 < sz && CCHEAP1_CMP(h, &d[best], &d[child + 1]) < 0)
      best = child + 1;
#elif CCHEAP1_ARITY_N == 4
    if (child + 4 <= sz) {
      size_t b0 = CCHEAP1_CMP(h, &d[child],     &d[child + 1]) < 0 ? child + 1 : child;
      size_t b1 = CCHEAP1_CMP(h, &d[child + 2], &d[child + 3]) < 0 ? child + 3 : child + 2;
      best = CCHEAP1_CMP(h, &d[b0], &d[b1]) < 0 ? b1 : b0;
    } else {
      best = child;
      for (size_t c = child + 1; c < sz; c++)
        if (CCHEAP1_CMP(h, &d[best], &d[c]) < 0) best = c;
    }
#elif CCHEAP1_ARITY_N == 8
    if (child + 8 <= sz) {
      size_t b0 = CCHEAP1_CMP(h, &d[child],     &d[child + 1]) < 0 ? child + 1 : child;
      size_t b1 = CCHEAP1_CMP(h, &d[child + 2], &d[child + 3]) < 0 ? child + 3 : child + 2;
      size_t b2 = CCHEAP1_CMP(h, &d[child + 4], &d[child + 5]) < 0 ? child + 5 : child + 4;
      size_t b3 = CCHEAP1_CMP(h, &d[child + 6], &d[child + 7]) < 0 ? child + 7 : child + 6;
      size_t b01 = CCHEAP1_CMP(h, &d[b0], &d[b1]) < 0 ? b1 : b0;
      size_t b23 = CCHEAP1_CMP(h, &d[b2], &d[b3]) < 0 ? b3 : b2;
      best = CCHEAP1_CMP(h, &d[b01], &d[b23]) < 0 ? b23 : b01;
    } else {
      best = child;
      for (size_t c = child + 1; c < sz; c++)
        if (CCHEAP1_CMP(h, &d[best], &d[c]) < 0) best = c;
    }
#endif

    if (CCHEAP1_CMP(h, &moved, &d[best]) >= 0) break;

    d[i] = d[best];
    i = best;
  }

  if (i != start) d[i] = moved;
}

/* ── public API ─────────────────────────────────────────────────────────
 *
 *  Lifecycle:
 *    ccheap1_init       — allocate internal array (default cap 8)
 *    ccheap1_init_cap   — allocate internal array with explicit capacity
 *    ccheap1_destroy    — free internal array
 *    ccheap1_clear      — reset to empty (no free, no realloc)
 *
 *  Insert / Remove:
 *    ccheap1_push       — alias for ccheap1_insert
 *    ccheap1_insert     — copy one element in — O(log len)
 *    ccheap1_build      — replace & build from element array — O(count)
 *    ccheap1_pop        — remove the root into *out — O(log len)
 *    ccheap1_peek       — read root without removing — O(1)
 *    ccheap1_at         — direct index access (heap order not guaranteed)
 *
 *  Bulk rebuild:
 *    ccheap1_heapify    — re-heapify current data[] in place — O(len)
 *
 *  Capacity / Query:
 *    ccheap1_reserve    — grow capacity to at least new_cap
 *    ccheap1_size       — element count — O(1)
 *    ccheap1_empty      — true when empty
 */

/**
 * @brief Initialize an empty value heap with an explicit initial capacity.
 * @param heap  Heap to initialize (NULL is an error).
 * @param cap   Requested capacity; 0 falls back to CCHEAP1_DEFAULT_CAP.
 * @param f     Priority comparison callback; ignored when CCHEAP1_COMPARE
 *              is defined.
 * @return 0 on success, -1 on invalid argument or allocation failure.
 */
CCHEAP1_INLINE int
ccheap1_init_cap(ccheap1_t *heap, size_t cap, ccheap1_cmp_t f) CCHEAP1_NOEXCEPT
{
  if (ccheap1_unlikely(!heap)) return -1;
#ifndef CCHEAP1_COMPARE
  if (ccheap1_unlikely(!f)) return -1;
  heap->f = f;
#else
  (void)f;
#endif
  size_t c = cap > 0 ? cap : CCHEAP1_DEFAULT_CAP;
  if (c > SIZE_MAX / sizeof(CCHEAP1_NODE_T)) return -1;
  heap->len = 0;
  heap->cap = c;
  heap->data = (CCHEAP1_NODE_T *)CCHEAP1_MALLOC(sizeof(CCHEAP1_NODE_T) * c);
  if (!heap->data) return -1;
  return 0;
}

/**
 * @brief Initialize an empty value heap.
 * @param heap  Heap to initialize (NULL is an error).
 * @param f     Priority comparison callback; ignored when CCHEAP1_COMPARE
 *              is defined.
 * @return 0 on success, -1 on invalid argument or allocation failure.
 */
CCHEAP1_INLINE int
ccheap1_init(ccheap1_t *heap, ccheap1_cmp_t f) CCHEAP1_NOEXCEPT
{
  return ccheap1_init_cap(heap, CCHEAP1_DEFAULT_CAP, f);
}

/**
 * @brief Alias for ccheap1_insert(h, elem).
 * @param h     Target heap.
 * @param elem  Element value to insert.
 * @return 0 on success, -1 on failure.
 */
#define ccheap1_push(h, elem) ccheap1_insert((h), (elem))

/**
 * @brief Copy an element into the heap in O(log len).
 * @param heap  Target heap.
 * @param elem  Element value (shallow-copied into internal storage).
 * @return 0 on success, -1 on NULL heap, allocation failure, or size overflow.
 */
CCHEAP1_INLINE int
ccheap1_insert(ccheap1_t *heap, CCHEAP1_NODE_T elem) CCHEAP1_NOEXCEPT
{
  if (ccheap1_unlikely(!heap || !heap->data)) return -1;

  if (heap->len == heap->cap) {
    if (heap->cap > SIZE_MAX / 2 / sizeof(CCHEAP1_NODE_T)) return -1;
    size_t new_cap = heap->cap ? heap->cap * 2 : CCHEAP1_DEFAULT_CAP;
    if (_ccheap1_reserve(heap, new_cap) != 0) return -1;
  }

  CCHEAP1_NODE_T *d = heap->data;
  size_t i = heap->len++;

  while (i > 0) {
    size_t p = CCHEAP1_PARENT(i);
    if (CCHEAP1_CMP(heap, &d[p], &elem) >= 0) break;
    d[i] = d[p];
    i = p;
  }
  d[i] = elem;

  return 0;
}

/**
 * @brief Replace contents with elems[0..count-1] and build a heap in O(count).
 * @param heap   Target heap.
 * @param elems  Array of elements (copied); may be NULL when count == 0.
 * @param count  Number of elements; 0 empties the heap.
 * @return 0 on success, -1 on invalid argument or allocation failure.
 *
 * Uses Floyd's bottom-up sift-down, O(count) instead of O(count * log count)
 * for repeated ccheap1_insert() calls.
 */
CCHEAP1_INLINE int
ccheap1_build(ccheap1_t *heap, const CCHEAP1_NODE_T *elems, size_t count) CCHEAP1_NOEXCEPT
{
  if (ccheap1_unlikely(!heap || !heap->data || (!elems && count))) return -1;

  if (count == 0) { heap->len = 0; return 0; }

  if (_ccheap1_reserve(heap, count) != 0) return -1;

  for (size_t i = 0; i < count; i++)
    heap->data[i] = elems[i];
  heap->len = count;

  if (count > 1) {
    size_t i = CCHEAP1_PARENT(count - 1) + 1;
    while (i-- > 0)
      _ccheap1_sift_down(heap, count, i);
  }

  return 0;
}

/**
 * @brief Re-heapify the current data[0..len-1] in place in O(len).
 * @param heap  Target heap (NULL is an error).
 * @return 0 on success, -1 on NULL heap.
 *
 * Does not allocate, shrink, or change len/cap.  An empty or single-element
 * heap is a no-op (returns 0).
 */
CCHEAP1_INLINE int
ccheap1_heapify(ccheap1_t *heap) CCHEAP1_NOEXCEPT
{
  if (ccheap1_unlikely(!heap || !heap->data)) return -1;
  if (heap->len <= 1) return 0;

  size_t i = CCHEAP1_PARENT(heap->len - 1) + 1;
  while (i-- > 0)
    _ccheap1_sift_down(heap, heap->len, i);

  return 0;
}

/**
 * @brief Remove the root (highest-priority) element and copy it into *out.
 * @param heap  Target heap.
 * @param out   Destination for the root value (must not be NULL).
 * @return 0 on success, -1 if heap/out is NULL or the heap is empty.
 *
 * On failure *out is left untouched.
 */
CCHEAP1_INLINE int
ccheap1_pop(ccheap1_t *heap, CCHEAP1_NODE_T *out) CCHEAP1_NOEXCEPT
{
  if (ccheap1_unlikely(!heap || !out || heap->len == 0)) return -1;

  *out = heap->data[0];
  heap->len--;

  if (heap->len > 0) {
    heap->data[0] = heap->data[heap->len];
    _ccheap1_sift_down(heap, heap->len, 0);
  }

  return 0;
}

/**
 * @brief Return a pointer to the root (highest-priority) element.
 * @param heap  Target heap.
 * @return Pointer to the root element, or NULL if the heap is NULL or empty.
 *
 * The returned pointer is const: mutating the root in place would break
 * the heap invariant.  Pop and re-insert instead.
 */
CCHEAP1_INLINE const CCHEAP1_NODE_T *
ccheap1_peek(const ccheap1_t *heap) CCHEAP1_NOEXCEPT
{
  if (ccheap1_unlikely(!heap || heap->len == 0)) return NULL;
  return &heap->data[0];
}

/**
 * @brief Return a pointer to the element at index i.
 * @param heap  Target heap.
 * @param i     Zero-based heap-array index.
 * @return Pointer to the element, or NULL if heap is NULL or i is out of range.
 *
 * Direct array access in heap order (index 0 is the root, children of i are
 * CCHEAP1_ARITY*i+1 ..).  Writing through this pointer does not repair the
 * heap: call ccheap1_heapify() after mutating elements.
 */
CCHEAP1_INLINE CCHEAP1_NODE_T *
ccheap1_at(ccheap1_t *heap, size_t i) CCHEAP1_NOEXCEPT
{
  if (ccheap1_unlikely(!heap || i >= heap->len)) return NULL;
  return &heap->data[i];
}

/**
 * @brief Ensure the storage capacity is at least new_cap.
 * @param heap     Target heap.
 * @param new_cap  Requested capacity.
 * @return 0 on success (including when new_cap is already satisfied),
 *         -1 on NULL heap or allocation failure.
 */
CCHEAP1_INLINE int
ccheap1_reserve(ccheap1_t *heap, size_t new_cap) CCHEAP1_NOEXCEPT
{
  if (ccheap1_unlikely(!heap)) return -1;
  return _ccheap1_reserve(heap, new_cap);
}

/**
 * @brief Return the number of elements in the heap.
 * @param heap  Heap to inspect.
 * @return Element count, or 0 if heap is NULL.
 */
CCHEAP1_INLINE size_t
ccheap1_size(const ccheap1_t *heap) CCHEAP1_NOEXCEPT
{
  if (ccheap1_unlikely(!heap)) return 0;
  return heap->len;
}

/**
 * @brief Test whether the heap is empty.
 * @param heap  Heap to inspect.
 * @return Non-zero if the heap is empty or NULL, zero otherwise.
 */
CCHEAP1_INLINE int
ccheap1_empty(const ccheap1_t *heap) CCHEAP1_NOEXCEPT
{
  return !heap || ccheap1_size(heap) == 0;
}

/**
 * @brief Reset the heap to empty without freeing the internal array.
 * @param heap  Heap to clear (NULL is a no-op).
 */
CCHEAP1_INLINE void
ccheap1_clear(ccheap1_t *heap) CCHEAP1_NOEXCEPT
{
  if (ccheap1_unlikely(!heap)) return;
  heap->len = 0;
}

/**
 * @brief Free the internal element array and reset the heap.
 * @param heap  Heap to destroy (NULL is a no-op).
 */
CCHEAP1_INLINE void
ccheap1_destroy(ccheap1_t *heap) CCHEAP1_NOEXCEPT
{
  if (ccheap1_unlikely(!heap)) return;
  if (heap->data) CCHEAP1_FREE(heap->data);
  heap->data = NULL;
  heap->len = heap->cap = 0;
#ifndef CCHEAP1_COMPARE
  heap->f = NULL;
#endif
}

#ifdef __cplusplus
}
#endif

/* ── internal implementation macros (must not leak into user TUs) ─────── */

#undef CCHEAP1_PARENT
#undef CCHEAP1_CHILD
#undef CCHEAP1_ARITY_N
#undef CCHEAP1_CMP

#endif /* CCHEAP1_H */
