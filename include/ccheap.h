/*
**  LICENSE: BSD
**  Author: CandyMi[https://github.com/candymi]
**
**  A generic D-ary heap with an optional inlined comparator macro
**  and inline pointer array.
**
**  ccheap_node_t is an 8-byte union — the heap never accesses its
**  members.  The comparison callback defines what the field means:
**
**    node.priority  →  priority queue (scheduling, Dijkstra, …)
**    node.timeout   →  timer wheel  (event loop, network I/O, …)
**    node.cost      →  floating-point cost (A*, pathfinding, …)
**
**  ── Comparison ──
**
**    Return type is int64_t.  Convention:
**      f(a, b) > 0  →  a has higher priority (closer to root)
**      f(a, b) < 0  →  b has higher priority
**
**    Default:                ccheap_compare_t function pointer via ccheap_init().
**    CCHEAP_COMPARE(a, b):   macro, inlined at every comparison site —
**                            eliminates indirect call overhead.  ccheap_init()'s
**                            second argument is ignored when this is defined.
**
**    Function-pointer example (min-heap by timeout):
**      int64_t min_cmp(const ccheap_node_t *a, const ccheap_node_t *b) {
**          return (int64_t)b->timeout - (int64_t)a->timeout;
**      }
**
**    Subtraction is branchless and safe with int64_t for uint64_t keys.
**      Macro example (equivalent):
**        #define CCHEAP_COMPARE(a, b) \
**            ((int64_t)(b)->timeout - (int64_t)(a)->timeout)
**
**  ── Arity ──
**
**    CCHEAP_ARITY 2 (default) / 4 / 8.
**
**  ── Quick start: priority queue ──
**
**    #define CCHEAP_COMPARE(a, b) \
**        ((int64_t)(b)->priority - (int64_t)(a)->priority)
**    #include "ccheap.h"
**
**    ccheap_t h;  ccheap_init(&h, NULL);
**    ccheap_node_t jobs[] = {{.priority=5}, {.priority=1}, {.priority=3}};
**    for (int i = 0; i < 3; i++) ccheap_push(&h, &jobs[i]);
**    while (ccheap_size(&h)) printf("%lu\n", ccheap_pop(&h)->priority); // 1,3,5
**
**  ── Embedding for extra payload (container_of) ──
**
**    struct task {
**        ccheap_node_t node;      // embed the heap node
**        void (*cb)(void *);      // your payload
**        void *arg;
**    };
**
**    static int64_t cmp(const ccheap_node_t *a, const ccheap_node_t *b) {
**        struct task *ta = CCHEAP_CONTAINER(a, struct task, node);
**        struct task *tb = CCHEAP_CONTAINER(b, struct task, node);
**        return (int64_t)tb->node.priority - (int64_t)ta->node.priority;
**    }
**
**    ccheap_t h;  ccheap_init(&h, cmp);
**    struct task t = {{.priority = 42}, my_callback, NULL};
**    ccheap_push(&h, &t.node);
**    struct task *done = CCHEAP_CONTAINER(ccheap_pop(&h), struct task, node);
**    done->cb(done->arg);
**
**  ── Bulk construction (Floyd) ──
**
**    ccheap_build(&h, nodes, count) replaces all contents and builds
**    a heap from an arbitrary array of node pointers in O(count) via
**    Floyd's bottom-up sift-down — avoids the O(n log n) cost of n
**    individual ccheap_insert() calls.
**
**    Example:
**      ccheap_node_t *pool[1000];
**      for (int i = 0; i < 1000; i++) pool[i] = &entries[i].node;
**      ccheap_build(&h, pool, 1000);            // O(1000)
**      // vs. for (...) ccheap_insert(&h, ...)   // O(1000·log 1000)
**
**    ccheap_heapify(&h) re-heapifies current contents in place.
**    Used after bulk priority changes:
**      for (size_t i = 0; i < ccheap_size(&h); i++)
**          CCHEAP_CONTAINER(h.data[i], struct task, node)->cost *= 0.9;
**      ccheap_heapify(&h);
*/
#ifndef CCHEAP_H
#define CCHEAP_H

#include <stdint.h>
#include <stdlib.h>
#include <stddef.h>

/* ── branch hint ──────────────────────────────────────────────────────── */

#ifndef ccheap_unlikely
  #if defined(__GNUC__) || defined(__clang__)
    #define ccheap_unlikely(x) __builtin_expect(!!(x), 0)
  #else
    #define ccheap_unlikely(x) (x)
  #endif
#endif

/* ── portable inline (C89 / MSVC compat) ─────────────────────────────── */

#if defined(__cplusplus) || (defined(__STDC_VERSION__) && __STDC_VERSION__ >= 199901L)
  #define CCHEAP_INLINE static inline
#elif defined(_MSC_VER)
  #define CCHEAP_INLINE static __inline
#elif defined(__GNUC__)
  #define CCHEAP_INLINE static __inline__
#else
  #define CCHEAP_INLINE static
#endif

#if defined(__cplusplus) && __cplusplus >= 201703L
  #define CCHEAP_NOEXCEPT noexcept
#else
  #define CCHEAP_NOEXCEPT
#endif

/* ── D-ary heap configuration ─────────────────────────────────────────── */

#ifndef CCHEAP_ARITY
  #define CCHEAP_ARITY 2
#endif

#if CCHEAP_ARITY == 2
  #define CCHEAP_ARITY_N 2
#elif CCHEAP_ARITY == 4
  #define CCHEAP_ARITY_N 4
#elif CCHEAP_ARITY == 8
  #define CCHEAP_ARITY_N 8
#else
  #error "CCHEAP_ARITY must be 2, 4, or 8"
#endif

/* ── index helpers (D-ary) ────────────────────────────────────────────── */

#define CCHEAP_PARENT(i)    (((i) - 1) / CCHEAP_ARITY_N)
#define CCHEAP_CHILD(i, k)  (CCHEAP_ARITY_N * (i) + (k) + 1)

/* ── memory allocation hooks ──────────────────────────────────────────── */

#ifndef CCHEAP_REALLOC
  #define CCHEAP_REALLOC realloc
#endif
#ifndef CCHEAP_MALLOC
  #define CCHEAP_MALLOC(sz) CCHEAP_REALLOC(NULL, (sz))
#endif
#ifndef CCHEAP_FREE
  #define CCHEAP_FREE(ptr) free(ptr)
#endif
#ifndef CCHEAP_DEFAULT_CAP
  #define CCHEAP_DEFAULT_CAP 32
#endif

/* ── comparison dispatch ──────────────────────────────────────────────── */

#ifdef CCHEAP_COMPARE
  #define CCHEAP_CMP(h, a, b) CCHEAP_COMPARE((a), (b))
#else
  #define CCHEAP_CMP(h, a, b) ((h)->f((a), (b)))
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* ── types ────────────────────────────────────────────────────────────── */

#ifndef CCHEAP_NODE_T
#define CCHEAP_NODE_T ccheap_node_t
typedef struct ccheap_node {
  union {
    uint64_t  priority;   /* integer priority (default) */
    uint64_t  timeout;    /* timer expiry                */
    double    cost;       /* floating-point cost (A*, …) */
  };
#ifdef CCHEAP_NODE_INDEX
  size_t  CCHEAP_NODE_INDEX;  /* heap array position (update/decrease-key) */
#endif
} ccheap_node_t;
#endif

typedef int64_t (*ccheap_compare_t)(const CCHEAP_NODE_T *, const CCHEAP_NODE_T *) CCHEAP_NOEXCEPT;

typedef struct ccheap {
  ccheap_node_t   **data;   /* pointer array     */
  size_t            len;    /* element count     */
  size_t            cap;    /* capacity          */
#ifndef CCHEAP_COMPARE
  ccheap_compare_t f;
#endif
} ccheap_t;

/* ── container_of ─────────────────────────────────────────────────────── */

#define CCHEAP_CONTAINER(ptr, type, member) \
    ((type *)((uint8_t *)(ptr) - offsetof(type, member)))

/* ── internal: direct array access (no bounds check, for hot path) ───── */

#define CCHEAP_AT(h, i) ((h)->data[i])
#define CCHEAP_PEEK(h)   CCHEAP_AT(h, 0)

CCHEAP_INLINE void _hswap(ccheap_t *h, size_t a, size_t b) {
  ccheap_node_t *tmp = CCHEAP_AT(h, a);
  CCHEAP_AT(h, a) = CCHEAP_AT(h, b);
  CCHEAP_AT(h, b) = tmp;
#ifdef CCHEAP_NODE_INDEX
  CCHEAP_AT(h, a)->CCHEAP_NODE_INDEX = a;
  CCHEAP_AT(h, b)->CCHEAP_NODE_INDEX = b;
#endif
}

/* internal: sift down from index i (pop / update)
 *
 * Hole-based: moved is lifted out once and only the displaced child is
 * written into the parent slot, so each level costs one store instead of
 * a swap's two.  Child selection is specialised per arity: binary heaps
 * use a single child compare; 4/8-ary heaps split the full-node path
 * (tree reduction, log2(arity) dependency depth, cmov friendly) from the
 * single partial node at the end of the array. */
CCHEAP_INLINE void
_hsift_down(ccheap_t *h, size_t sz, size_t i) {
  ccheap_node_t **d = h->data;          /* cache once; d[i] stores alias it */
  ccheap_node_t  *moved = d[i];
  size_t          start = i;

  for (;;) {
    size_t child = (size_t)CCHEAP_ARITY_N * i + 1;
    size_t best;

    if (child >= sz) break;

#if CCHEAP_ARITY_N == 2
    best = child;
    if (child + 1 < sz && CCHEAP_CMP(h, d[best], d[child + 1]) < 0)
      best = child + 1;
#else
    if (child + CCHEAP_ARITY_N <= sz) {
      /* full node: tree reduction — parallel compares, cmov friendly */
#if CCHEAP_ARITY_N == 4
      size_t b0 = CCHEAP_CMP(h, d[child],     d[child + 1]) < 0 ? child + 1 : child;
      size_t b1 = CCHEAP_CMP(h, d[child + 2], d[child + 3]) < 0 ? child + 3 : child + 2;
      best = CCHEAP_CMP(h, d[b0], d[b1]) < 0 ? b1 : b0;
#elif CCHEAP_ARITY_N == 8
      size_t b0 = CCHEAP_CMP(h, d[child],     d[child + 1]) < 0 ? child + 1 : child;
      size_t b1 = CCHEAP_CMP(h, d[child + 2], d[child + 3]) < 0 ? child + 3 : child + 2;
      size_t b2 = CCHEAP_CMP(h, d[child + 4], d[child + 5]) < 0 ? child + 5 : child + 4;
      size_t b3 = CCHEAP_CMP(h, d[child + 6], d[child + 7]) < 0 ? child + 7 : child + 6;
      size_t b01 = CCHEAP_CMP(h, d[b0], d[b1]) < 0 ? b1 : b0;
      size_t b23 = CCHEAP_CMP(h, d[b2], d[b3]) < 0 ? b3 : b2;
      best = CCHEAP_CMP(h, d[b01], d[b23]) < 0 ? b23 : b01;
#endif
    } else {
      /* partial node (only the last internal node can have < arity children) */
      best = child;
      for (size_t c = child + 1; c < sz; c++)
        if (CCHEAP_CMP(h, d[best], d[c]) < 0) best = c;
    }
#endif

    if (CCHEAP_CMP(h, moved, d[best]) >= 0) break;

    d[i] = d[best];
#ifdef CCHEAP_NODE_INDEX
    d[i]->CCHEAP_NODE_INDEX = i;
#endif
    i = best;
  }

  if (i != start) {
    d[i] = moved;
#ifdef CCHEAP_NODE_INDEX
    moved->CCHEAP_NODE_INDEX = i;
#endif
  }
}

#ifdef CCHEAP_NODE_INDEX
/* ── decrease-key / update ──────────────────────────────────────────── */
/**
 * @brief Rebalance a node after its priority has changed.
 * @param heap  Target heap (must have been built with CCHEAP_NODE_INDEX).
 * @param n     Node whose priority changed and whose index is current.
 * @return 0 on success, -1 on NULL arguments or a stale/out-of-range index.
 *
 * Only available when CCHEAP_NODE_INDEX is defined before inclusion.
 */
CCHEAP_INLINE int
ccheap_update(ccheap_t *heap, CCHEAP_NODE_T *n) CCHEAP_NOEXCEPT
{
  if (ccheap_unlikely(!heap || !n)) return -1;

  size_t i = n->CCHEAP_NODE_INDEX;
  if (ccheap_unlikely(i >= heap->len || CCHEAP_AT(heap, i) != n))
    return -1;

  size_t start = i;

  /* bubble up if priority increased (or cost decreased) */
  while (i > 0) {
    size_t p = CCHEAP_PARENT(i);
    if (CCHEAP_CMP(heap, CCHEAP_AT(heap, p), CCHEAP_AT(heap, i)) >= 0)
      break;
    _hswap(heap, p, i);
    i = p;
  }

  /* sift down only if no bubble-up happened (priority decreased) */
  if (i == start)
    _hsift_down(heap, heap->len, i);
  return 0;
}
#endif /* CCHEAP_NODE_INDEX */

/* ── public API ─────────────────────────────────────────────────────────
 *
 *  Lifecycle:
 *    ccheap_init       — allocate internal array (default cap 32)
 *    ccheap_destroy    — free internal array
 *    ccheap_clear      — reset to empty (no free, no realloc)
 *
 *  Insert / Remove:
 *    ccheap_push       — alias for ccheap_insert
 *    ccheap_insert     — push one node — O(log len)
 *    ccheap_build      — replace & build from pointer array — O(count)
 *    ccheap_pop        — remove and return the root — O(log len)
 *    ccheap_peek       — read root without removing — O(1)
 *
 *  Bulk rebuild:
 *    ccheap_heapify    — re-heapify current data[] in place — O(len)
 *
 *  Update (only with CCHEAP_NODE_INDEX):
 *    ccheap_update     — rebalance after priority change — O(log len)
 *
 *  Query:
 *    ccheap_size       — element count — O(1)
 */

/**
 * @brief Access a named field of a heap node.
 * @param n     Node pointer.
 * @param name  Field name to read.
 * @return Value of field @p name.
 */
#define ccheap_node_get(n, name) (n)->name
/**
 * @brief Assign a named field of a heap node.
 * @param n    Node pointer.
 * @param name Field name to write.
 * @param val  Value to store.
 */
#define ccheap_node_set(n, name, val) ccheap_node_get(n, name) = (val)

/**
 * @brief Initialize an empty D-ary heap.
 * @param heap  Heap to initialize (NULL is an error).
 * @param f     Priority comparison callback; ignored when CCHEAP_COMPARE is defined.
 * @return 0 on success, -1 on invalid argument or allocation failure.
 */
CCHEAP_INLINE int
ccheap_init(ccheap_t *heap, ccheap_compare_t f) CCHEAP_NOEXCEPT
{
  if (ccheap_unlikely(!heap)) return -1;
#ifndef CCHEAP_COMPARE
  if (ccheap_unlikely(!f)) return -1;
  heap->f = f;
#else
  (void)f;
#endif
  heap->len = 0;
  heap->cap = CCHEAP_DEFAULT_CAP;
  heap->data = (ccheap_node_t **)CCHEAP_MALLOC(
      sizeof(ccheap_node_t *) * CCHEAP_DEFAULT_CAP);
  if (!heap->data) return -1;
  return 0;
}

/**
 * @brief Alias for ccheap_insert(h, n).
 * @param h  Target heap.
 * @param n  Node pointer to insert.
 * @return 0 on success, -1 on failure.
 */
#define ccheap_push(h, n) ccheap_insert((h), (n))
/**
 * @brief Insert a node pointer into the heap in O(log len).
 * @param heap  Target heap.
 * @param n     Node pointer to insert (caller owns the node memory).
 * @return 0 on success, -1 on NULL arguments or allocation failure.
 */
CCHEAP_INLINE int
ccheap_insert(ccheap_t *heap, CCHEAP_NODE_T *n) CCHEAP_NOEXCEPT
{
  if (ccheap_unlikely(!heap || !n)) return -1;

  /* grow if needed */
  if (heap->len == heap->cap) {
    if (heap->cap > SIZE_MAX / 2 / sizeof(ccheap_node_t *)) return -1;
    size_t new_cap = heap->cap * 2;
    ccheap_node_t **nd = (ccheap_node_t **)CCHEAP_REALLOC(
        heap->data, sizeof(ccheap_node_t *) * new_cap);
    if (!nd) return -1;
    heap->data = nd;
    heap->cap = new_cap;
  }

  heap->data[heap->len] = n;
#ifdef CCHEAP_NODE_INDEX
  n->CCHEAP_NODE_INDEX = heap->len;
#endif
  heap->len++;
  size_t i = heap->len - 1;

  while (i > 0) {
    size_t p = CCHEAP_PARENT(i);
    if (CCHEAP_CMP(heap, CCHEAP_AT(heap, p), CCHEAP_AT(heap, i)) >= 0)
      break;
    _hswap(heap, p, i);
    i = p;
  }

  return 0;
}

/* ── Floyd heap construction ────────────────────────────────────────── */

/**
 * @brief Replace contents with nodes[0..count-1] and build a heap in O(count).
 * @param heap   Target heap.
 * @param nodes  Array of node pointers (shallow-copied); may be NULL when count == 0.
 * @param count  Number of nodes; 0 empties the heap.
 * @return 0 on success, -1 on invalid argument or allocation failure.
 *
 * Uses Floyd's bottom-up sift-down, which is O(count) instead of the
 * O(count * log count) cost of repeated ccheap_insert() calls.  Node
 * memory is neither allocated nor freed.  When CCHEAP_NODE_INDEX is
 * defined, every node's index is refreshed.
 */
CCHEAP_INLINE int
ccheap_build(ccheap_t *heap, CCHEAP_NODE_T **nodes, size_t count) CCHEAP_NOEXCEPT
{
  if (ccheap_unlikely(!heap || (!nodes && count))) return -1;

  if (count == 0) { heap->len = 0; return 0; }

  /* grow internal array if needed */
  if (heap->cap < count) {
    ccheap_node_t **nd = (ccheap_node_t **)CCHEAP_REALLOC(
        heap->data, sizeof(ccheap_node_t *) * count);
    if (!nd) return -1;
    heap->data = nd;
    heap->cap = count;
  }

  /* copy pointers */
  for (size_t i = 0; i < count; i++)
    heap->data[i] = nodes[i];
  heap->len = count;

#ifdef CCHEAP_NODE_INDEX
  for (size_t i = 0; i < count; i++)
    heap->data[i]->CCHEAP_NODE_INDEX = i;
#endif

  /* Floyd's algorithm: sift down from the last parent to 0 — O(n) */
  if (count > 1) {
    size_t i = CCHEAP_PARENT(count - 1) + 1;
    while (i-- > 0)
      _hsift_down(heap, count, i);
  }

  return 0;
}

/**
 * @brief Re-heapify the current data[0..len-1] in place in O(len).
 * @param heap  Target heap (NULL is an error).
 * @return 0 on success, -1 on NULL heap.
 *
 * Does not allocate, shrink, or change len/cap.  An empty or single-element
 * heap is a no-op (returns 0).  When CCHEAP_NODE_INDEX is defined, nodes
 * that are never sifted retain their old index; use ccheap_build() if
 * stale indices are unacceptable.
 */
CCHEAP_INLINE int
ccheap_heapify(ccheap_t *heap) CCHEAP_NOEXCEPT
{
  if (ccheap_unlikely(!heap)) return -1;
  if (heap->len <= 1) return 0;

  size_t i = CCHEAP_PARENT(heap->len - 1) + 1;
  while (i-- > 0)
    _hsift_down(heap, heap->len, i);

  return 0;
}

/**
 * @brief Remove and return the root (highest-priority) node in O(log len).
 * @param heap  Target heap.
 * @return Root node pointer, or NULL if the heap is empty or NULL.
 */
CCHEAP_INLINE CCHEAP_NODE_T *
ccheap_pop(ccheap_t *heap) CCHEAP_NOEXCEPT
{
  if (ccheap_unlikely(!heap || heap->len == 0)) return NULL;

  CCHEAP_NODE_T *result = CCHEAP_AT(heap, 0);

  if (heap->len == 1) {
    heap->len--;
    return result;
  }

  /* move last to root, then pop */
  CCHEAP_AT(heap, 0) = CCHEAP_AT(heap, heap->len - 1);
#ifdef CCHEAP_NODE_INDEX
  CCHEAP_AT(heap, 0)->CCHEAP_NODE_INDEX = 0;
#endif
  heap->len--;

  _hsift_down(heap, heap->len, 0);

  return result;
}

/**
 * @brief Return the root (highest-priority) node without removing it.
 * @param heap  Target heap.
 * @return Root node pointer, or NULL if the heap is empty or NULL.
 */
CCHEAP_INLINE CCHEAP_NODE_T *
ccheap_peek(ccheap_t *heap) CCHEAP_NOEXCEPT
{
  if (ccheap_unlikely(!heap || heap->len == 0)) return NULL;
  return CCHEAP_PEEK(heap);
}

/**
 * @brief Return the number of elements in the heap.
 * @param heap  Heap to inspect.
 * @return Element count, or 0 if heap is NULL.
 */
CCHEAP_INLINE size_t
ccheap_size(const ccheap_t *heap) CCHEAP_NOEXCEPT
{
  if (ccheap_unlikely(!heap)) return 0;
  return heap->len;
}

/**
 * @brief Reset the heap to empty without freeing the internal array or nodes.
 * @param heap  Heap to clear (NULL is a no-op).
 */
CCHEAP_INLINE void
ccheap_clear(ccheap_t *heap) CCHEAP_NOEXCEPT
{
  if (ccheap_unlikely(!heap)) return;
  heap->len = 0;
}

/**
 * @brief Free the internal pointer array and reset the heap.
 * @param heap  Heap to destroy (NULL is a no-op).
 *
 * Node memory is caller-owned and is not freed.
 */
CCHEAP_INLINE void
ccheap_destroy(ccheap_t *heap) CCHEAP_NOEXCEPT
{
  if (ccheap_unlikely(!heap)) return;
  if (heap->data) CCHEAP_FREE(heap->data);
  heap->data = NULL;
  heap->len = heap->cap = 0;
#ifndef CCHEAP_COMPARE
  heap->f = NULL;
#endif
}

#ifdef __cplusplus
}
#endif

/* ── internal implementation macros (must not leak into user TUs) ─────── */

#undef CCHEAP_AT
#undef CCHEAP_PEEK
#undef CCHEAP_PARENT
#undef CCHEAP_CHILD
#undef CCHEAP_ARITY_N
#undef CCHEAP_CMP

#endif /* CCHEAP_H */
