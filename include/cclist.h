/*
**  LICENSE: BSD
**  Author: CandyMi[https://github.com/candymi]
**
**  Intrusive doubly-linked list.  Embed `cclist_node_t` in your struct.
**  No internal allocation — caller owns all node memory.
**
**  ── Container-of ──
**
**    CCLIST_CONTAINER(ptr, type, member) — offsetof-based cast.
*/
#ifndef CCLIST_H
#define CCLIST_H

#include <stddef.h>
#include <stdint.h>

/* ── branch hint ──────────────────────────────────────────────────────── */

#ifndef cclist_unlikely
  #if defined(__GNUC__) || defined(__clang__)
    #define cclist_unlikely(x) __builtin_expect(!!(x), 0)
  #else
    #define cclist_unlikely(x) (x)
  #endif
#endif

#if !defined(__cplusplus)
  #include <stdbool.h>
#endif

#if defined(__cplusplus) || (defined(__STDC_VERSION__) && __STDC_VERSION__ >= 199901L)
  #define CCLIST_INLINE static inline
#elif defined(_MSC_VER)
  #define CCLIST_INLINE static __inline
#elif defined(__GNUC__)
  #define CCLIST_INLINE static __inline__
#else
  #define CCLIST_INLINE static
#endif

#if defined(__cplusplus) && __cplusplus >= 201703L
  #define CCLIST_NOEXCEPT noexcept
#else
  #define CCLIST_NOEXCEPT
#endif

#define CCLIST_CONTAINER(ptr, type, member) \
    ((type *)((uint8_t *)(ptr) - offsetof(type, member)))

#ifdef __cplusplus
extern "C" {
#endif

/* ── types ────────────────────────────────────────────────────────────── */

typedef struct cclist_node {
  struct cclist_node *next;
  struct cclist_node *prev;
} cclist_node_t;

typedef struct cclist {
  cclist_node_t *head;
  cclist_node_t *tail;
  size_t         size;
} cclist_t;

/* ── internals (not part of public API) ────────────────────────────────── */

/* Link n between prev and next. prev/next may be NULL (end of list). */
CCLIST_INLINE void _cclist_link(cclist_t *l, cclist_node_t *n,
                                 cclist_node_t *prev, cclist_node_t *next) {
  n->prev = prev;
  n->next = next;
  if (prev) prev->next = n; else l->head = n;
  if (next) next->prev = n; else l->tail = n;
  l->size++;
}

/* Unlink n from list and clear its pointers. */
CCLIST_INLINE void _cclist_unlink(cclist_t *l, cclist_node_t *n) {
  if (n->prev) n->prev->next = n->next; else l->head = n->next;
  if (n->next) n->next->prev = n->prev; else l->tail = n->prev;
  l->size--;
  n->prev = n->next = NULL;
}

/* ── read-only API ────────────────────────────────────────────────────── */

/**
 * @brief Initialize an empty doubly-linked list.
 * @param l  List to initialize (NULL is a no-op).
 */
CCLIST_INLINE void cclist_init(cclist_t *l) CCLIST_NOEXCEPT {
  if (!l) return;
  l->head = l->tail = NULL;
  l->size = 0;
}

/**
 * @brief Return the number of nodes in the list.
 * @param l  List to inspect.
 * @return Node count, or 0 if l is NULL.
 */
CCLIST_INLINE size_t cclist_size(const cclist_t *l) CCLIST_NOEXCEPT { return l ? l->size : 0; }
/**
 * @brief Test whether the list is empty.
 * @param l  List to inspect.
 * @return true if the list is empty or NULL, false otherwise.
 */
CCLIST_INLINE bool   cclist_empty(const cclist_t *l) CCLIST_NOEXCEPT { return !l || cclist_size(l) == 0; }

/**
 * @brief Return the first node in the list.
 * @param l  List to inspect.
 * @return Head node, or NULL if the list is empty or NULL.
 */
CCLIST_INLINE cclist_node_t *cclist_begin(const cclist_t *l) CCLIST_NOEXCEPT  { return l ? l->head : NULL; }
/**
 * @brief Return the end sentinel.
 * @param l  List (ignored; may be NULL).
 * @return Always NULL.
 */
CCLIST_INLINE cclist_node_t *cclist_end(const cclist_t *l) CCLIST_NOEXCEPT    { (void)l; return NULL; }
/**
 * @brief Return the last node in the list.
 * @param l  List to inspect.
 * @return Tail node, or NULL if the list is empty or NULL.
 */
CCLIST_INLINE cclist_node_t *cclist_rbegin(const cclist_t *l) CCLIST_NOEXCEPT { return l ? l->tail : NULL; }

/**
 * @brief Return the next node in the list.
 * @param n  Current node.
 * @return Next node, or NULL if n is NULL or is the last node.
 */
CCLIST_INLINE cclist_node_t *cclist_next(const cclist_node_t *n) CCLIST_NOEXCEPT { return n ? n->next : NULL; }
/**
 * @brief Return the previous node in the list.
 * @param n  Current node.
 * @return Previous node, or NULL if n is NULL or is the first node.
 */
CCLIST_INLINE cclist_node_t *cclist_prev(const cclist_node_t *n) CCLIST_NOEXCEPT { return n ? n->prev : NULL; }

/**
 * @brief Return the first node in the list (alias of cclist_begin).
 * @param l  List to inspect.
 * @return Head node, or NULL if the list is empty or NULL.
 */
CCLIST_INLINE cclist_node_t *cclist_front(const cclist_t *l) CCLIST_NOEXCEPT { return cclist_begin(l); }
/**
 * @brief Return the last node in the list (alias of cclist_rbegin).
 * @param l  List to inspect.
 * @return Tail node, or NULL if the list is empty or NULL.
 */
CCLIST_INLINE cclist_node_t *cclist_back(const cclist_t *l) CCLIST_NOEXCEPT  { return cclist_rbegin(l); }

/* ── push / pop ───────────────────────────────────────────────────────── */

/**
 * @brief Insert a node at the front of the list.
 * @param l  Target list.
 * @param n  Node to insert (caller owns its memory); NULL is a no-op.
 */
CCLIST_INLINE void cclist_push_front(cclist_t *l, cclist_node_t *n) CCLIST_NOEXCEPT {
  if (cclist_unlikely(!l || !n)) return;
  _cclist_link(l, n, NULL, l->head);
}

/**
 * @brief Insert a node at the back of the list.
 * @param l  Target list.
 * @param n  Node to insert (caller owns its memory); NULL is a no-op.
 */
CCLIST_INLINE void cclist_push_back(cclist_t *l, cclist_node_t *n) CCLIST_NOEXCEPT {
  if (cclist_unlikely(!l || !n)) return;
  _cclist_link(l, n, l->tail, NULL);
}

/**
 * @brief Remove and return the first node.
 * @param l  Target list.
 * @return Removed head node, or NULL if the list is empty or NULL.
 */
CCLIST_INLINE cclist_node_t *cclist_pop_front(cclist_t *l) CCLIST_NOEXCEPT {
  if (cclist_unlikely(!l || !l->head)) return NULL;
  cclist_node_t *n = l->head;
  _cclist_unlink(l, n);
  return n;
}

/**
 * @brief Remove and return the last node.
 * @param l  Target list.
 * @return Removed tail node, or NULL if the list is empty or NULL.
 */
CCLIST_INLINE cclist_node_t *cclist_pop_back(cclist_t *l) CCLIST_NOEXCEPT {
  if (cclist_unlikely(!l || !l->tail)) return NULL;
  cclist_node_t *n = l->tail;
  _cclist_unlink(l, n);
  return n;
}

/* ── insert / remove ──────────────────────────────────────────────────── */

/**
 * @brief Insert a node before an existing node.
 * @param l    Target list.
 * @param pos  Existing node to insert before; NULL is a no-op.
 * @param n    Node to insert; NULL is a no-op.
 */
CCLIST_INLINE void cclist_insert_before(cclist_t *l, cclist_node_t *pos, cclist_node_t *n) CCLIST_NOEXCEPT {
  if (cclist_unlikely(!l || !pos || !n)) return;
  _cclist_link(l, n, pos->prev, pos);
}

/**
 * @brief Insert a node after an existing node.
 * @param l    Target list.
 * @param pos  Existing node to insert after; NULL is a no-op.
 * @param n    Node to insert; NULL is a no-op.
 */
CCLIST_INLINE void cclist_insert_after(cclist_t *l, cclist_node_t *pos, cclist_node_t *n) CCLIST_NOEXCEPT {
  if (cclist_unlikely(!l || !pos || !n)) return;
  _cclist_link(l, n, pos, pos->next);
}

/**
 * @brief Remove a node from the list without freeing its memory.
 * @param l  Target list.
 * @param n  Node to remove (must be a member of l); NULL is a no-op.
 */
CCLIST_INLINE void cclist_remove(cclist_t *l, cclist_node_t *n) CCLIST_NOEXCEPT {
  if (cclist_unlikely(!l || !n)) return;
  _cclist_unlink(l, n);
}

/* ── splice / move ────────────────────────────────────────────────────── */

/**
 * @brief Move all nodes from src to the end of dst in O(1).
 * @param dst  Destination list.
 * @param src  Source list; becomes empty after the operation.
 */
CCLIST_INLINE void cclist_splice_back(cclist_t *dst, cclist_t *src) CCLIST_NOEXCEPT {
  if (!dst || !src || cclist_empty(src)) return;
  if (cclist_empty(dst)) {
    dst->head = src->head;
    dst->tail = src->tail;
  } else {
    dst->tail->next = src->head;
    src->head->prev = dst->tail;
    dst->tail = src->tail;
  }
  dst->size += src->size;
  cclist_init(src);
}

/**
 * @brief Transfer all nodes from `from` to the end of `to`, then reset `from`.
 * @param to    Destination list.
 * @param from  Source list.
 * @return 0 on success, -1 if either list is NULL, -2 if `from` is empty,
 *         -3 if `to == from`.
 */
CCLIST_INLINE int cclist_move(cclist_t *to, cclist_t *from) CCLIST_NOEXCEPT {
  if (!to || !from)       return -1;
  if (to == from)         return -3;
  if (cclist_empty(from)) return -2;
  cclist_splice_back(to, from);
  return 0;
}

/* ── clear ────────────────────────────────────────────────────────────── */

/**
 * @brief Reset the list to empty without freeing node memory.
 * @param l  List to clear (NULL is a no-op; caller owns node memory).
 */
CCLIST_INLINE void cclist_clear(cclist_t *l) CCLIST_NOEXCEPT { cclist_init(l); }

/* ── debug ────────────────────────────────────────────────────────────── */

/**
 * @brief Detect whether the list contains a cycle (Floyd's algorithm).
 * @param l  List to inspect.
 * @return true if a cycle is found, false otherwise (NULL/empty is false).
 */
CCLIST_INLINE bool cclist_has_cycle(const cclist_t *l) CCLIST_NOEXCEPT {
  if (!l || !cclist_begin(l)) return false;
  cclist_node_t *slow = cclist_begin(l);
  cclist_node_t *fast = cclist_begin(l);
  while (fast && fast->next) {
    slow = slow->next;
    fast = fast->next->next;
    if (slow == fast) return true;
  }
  return false;
}

typedef enum {
  CCLIST_UNKNOWN = -1,
  CCLIST_NOERROR,
  CCLIST_ISNULL,
  CCLIST_NOHEAD,
  CCLIST_NONEXT,
  CCLIST_HASCYCLE,
  CCLIST_MISSPREV,
  CCLIST_SIZEERROR,
  /* ERROR MAX VALUE */
  CCLIST_ERRMAX,
} cclist_ecode_t ;

typedef struct cclist_error {
  cclist_ecode_t code;
  const char *err;
} cclist_error_t;

static const cclist_error_t cclist_errors[] = {
  {CCLIST_NOERROR,     "No Error."},
  {CCLIST_ISNULL,      "it's nullptr."},
  {CCLIST_NOHEAD,      "head->prev != NULL"},
  {CCLIST_NONEXT,      "tail->next != NULL"},
  {CCLIST_HASCYCLE,    "cycle detected"},
  {CCLIST_MISSPREV,    "prev-link mismatch (n->prev != previous node)"},
  {CCLIST_SIZEERROR,   "size != actual count"},
};

/**
 * @brief Look up the descriptive error record for an error code.
 * @param code  Error code to translate.
 * @return Pointer to the static error record, or NULL for an invalid code.
 */
CCLIST_INLINE const cclist_error_t *cclist_get_error(cclist_ecode_t code) CCLIST_NOEXCEPT {
  if (code <= CCLIST_UNKNOWN || code >= CCLIST_ERRMAX) return NULL;
  return &cclist_errors[code];
}

/**
 * @brief Verify the doubly-linked list invariants.
 * @param l  List to verify (NULL is an error).
 * @return CCLIST_NOERROR on success, or the first violated error code:
 *         CCLIST_ISNULL, CCLIST_NOHEAD, CCLIST_NONEXT, CCLIST_HASCYCLE,
 *         CCLIST_MISSPREV, or CCLIST_SIZEERROR.
 */
CCLIST_INLINE cclist_ecode_t cclist_verify(const cclist_t *l) CCLIST_NOEXCEPT {
  if (!l) return CCLIST_ISNULL;
  if (!l->head != !l->tail) return CCLIST_ISNULL;  /* one NULL, the other not */
  if (l->head && l->head->prev) return CCLIST_NOHEAD;
  if (l->tail && l->tail->next) return CCLIST_NONEXT;
  if (cclist_has_cycle(l))     return CCLIST_HASCYCLE;
  size_t count = 0;
  const cclist_node_t *prev = NULL;
  for (const cclist_node_t *n = l->head; n; prev = n, n = n->next) {
    if (n->prev != prev) return CCLIST_MISSPREV;
    count++;
  }
  if (count != l->size) return CCLIST_SIZEERROR;
  return CCLIST_NOERROR;
}

#ifdef __cplusplus
}
#endif

#endif /* CCLIST_H */
