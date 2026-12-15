/*
**  LICENSE: BSD
**  Author: CandyMi[https://github.com/candymi]
**
**  Intrusive red-black tree.  Embed `ccmap_node_t` in your struct.
**  No internal allocation — caller owns all node memory.
**  Color stored in parent pointer's low bit → 24 bytes per node (64-bit).
**
**  ── Comparison (choose one) ──
**
**    Default:   pass a `ccmap_cmp_t` function pointer to ccmap_init().
**    Optional:  define CCMAP_COMPARE(a, b) as a macro before #include
**               for inlined comparisons.
**
**  ── Container-of ──
**
**    CCMAP_CONTAINER(ptr, type, member) — offsetof-based cast.
*/
#ifndef CCMAP_H
#define CCMAP_H

#include <stdint.h>
#include <stddef.h>
#include <string.h>

/* ── branch hint ──────────────────────────────────────────────────────── */

#ifndef ccmap_unlikely
  #if defined(__GNUC__) || defined(__clang__)
    #define ccmap_unlikely(x) __builtin_expect(!!(x), 0)
  #else
    #define ccmap_unlikely(x) (x)
  #endif
#endif

/* ── prefetch (opt-in, multi-platform/arch) ───────────────────────────── */
/* Enable: #define CCMAP_PREFETCH before #include.
**
** Architecture coverage:
**   GCC/Clang (all arches):   __builtin_prefetch
**   MSVC    x86/x64:          _mm_prefetch  (requires <xmmintrin.h>)
**   MSVC    ARM64/ARM:        __prefetch    (requires <intrin.h>)
**   Other / disabled:         no-op
**
** locality: 1 = L2/L3 (avoid L1 pollution).  0=L1+L2+L3, 3=non-temporal.
** Use CCMAP_PREFETCH_R for read-only, CCMAP_PREFETCH_W for write. */
#ifdef CCMAP_PREFETCH
  #if defined(__GNUC__) || defined(__clang__)
    #define CCMAP_PREFETCH_R(addr)  __builtin_prefetch((addr), 0, 1)
    #define CCMAP_PREFETCH_W(addr)  __builtin_prefetch((addr), 1, 1)
  #elif defined(_MSC_VER)
    #if defined(_M_X64) || defined(_M_IX86)
      #ifndef __XMMINTRIN_H
        #include <xmmintrin.h>
      #endif
      #define CCMAP_PREFETCH_R(addr)  _mm_prefetch((const char *)(addr), _MM_HINT_T1)
      #define CCMAP_PREFETCH_W(addr)  _mm_prefetch((const char *)(addr), _MM_HINT_T1)
    #elif defined(_M_ARM64) || defined(_M_ARM)
      #include <intrin.h>
      #define CCMAP_PREFETCH_R(addr)  __prefetch((const void *)(addr))
      #define CCMAP_PREFETCH_W(addr)  __prefetch((const void *)(addr))
    #else
      #define CCMAP_PREFETCH_R(addr)  ((void)(addr))
      #define CCMAP_PREFETCH_W(addr)  ((void)(addr))
    #endif
  #else
    #define CCMAP_PREFETCH_R(addr)  ((void)(addr))
    #define CCMAP_PREFETCH_W(addr)  ((void)(addr))
  #endif
#else
  #define CCMAP_PREFETCH_R(addr)  ((void)(addr))
  #define CCMAP_PREFETCH_W(addr)  ((void)(addr))
#endif

#if defined(__cplusplus) || (defined(__STDC_VERSION__) && __STDC_VERSION__ >= 199901L)
  #define CCMAP_INLINE static inline
#elif defined(_MSC_VER)
  #define CCMAP_INLINE static __inline
#elif defined(__GNUC__)
  #define CCMAP_INLINE static __inline__
#else
  #define CCMAP_INLINE static
#endif

#if defined(__cplusplus) && __cplusplus >= 201703L
  #define CCMAP_NOEXCEPT noexcept
#else
  #define CCMAP_NOEXCEPT
#endif

#define CCMAP_CONTAINER(ptr, type, member) \
    ((type *)((uint8_t *)(ptr) - offsetof(type, member)))

#define CCMAP_RED   0
#define CCMAP_BLACK 1
#define CCMAP_LEFT  0
#define CCMAP_RIGHT 1

#ifdef CCMAP_COMPARE
  #define CCMAP_CMP(a, b) CCMAP_COMPARE((a), (b))
#else
  #define CCMAP_CMP(a, b) (cmp_fn((a), (b)))
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* ── packed parent+color ──────────────────────────────────────────────── */

#ifndef CCMAP_NODE_T
typedef struct ccmap_node {
  struct ccmap_node *child[2];  /* [CCMAP_LEFT]=left, [CCMAP_RIGHT]=right */
  uintptr_t                pc;  /* parent pointer | color (low bit) */
} ccmap_node_t;
#define CCMAP_NODE_T
#endif

/* accessors as macros — zero-overhead, compiler sees through to pc field */
#define CCMAP_RB_P(n)      ((ccmap_node_t *)((n)->pc & ~(uintptr_t)1))
#define CCMAP_RB_C(n)      ((int)((n)->pc & 1))
#define CCMAP_RB_RED(n)    ((n) && CCMAP_RB_C(n) == CCMAP_RED)
#define CCMAP_RB_SP(n, p)  ((n)->pc = ((n)->pc & 1) | (uintptr_t)(p))
#define CCMAP_RB_SC(n, c)  ((n)->pc = ((n)->pc & ~(uintptr_t)1) | (uintptr_t)(c))
#define CCMAP_RB_SPC(n, p, c) ((n)->pc = (uintptr_t)(p) | (uintptr_t)(c))

CCMAP_INLINE ccmap_node_t *_rb_min(ccmap_node_t *x) {
  while (x->child[CCMAP_LEFT]) {
    CCMAP_PREFETCH_R(x->child[CCMAP_LEFT]->child[CCMAP_LEFT]);
    x = x->child[CCMAP_LEFT];
  }
  return x;
}

/* ── forward-declare map_t for internal helpers ───────────────────────── */

typedef int64_t (*ccmap_cmp_t)(const ccmap_node_t *a, const ccmap_node_t *b) CCMAP_NOEXCEPT;

typedef struct map {
  ccmap_node_t    *root;
  ccmap_node_t    *first;
  ccmap_node_t    *last;
  size_t           size;
#ifndef CCMAP_COMPARE
  ccmap_cmp_t      cmp;
#endif
} ccmap_t;

/* transplant: replace `z` with `c` in the tree (c may be NULL).
** Branch 1 (c==NULL) and branch 2 (zp==NULL / z is root) are cold.
** Branch 3 (left vs right child) is 50/50 — replaced with setne-based
** index: zp->child[RIGHT]==z is 0 or 1, used directly as array index. */
CCMAP_INLINE void _rb_transplant(ccmap_t *m, ccmap_node_t *z, ccmap_node_t *c) {
  ccmap_node_t *zp = CCMAP_RB_P(z);
  if (c) CCMAP_RB_SP(c, zp);
  if (!zp) { m->root = c; return; }
  zp->child[zp->child[CCMAP_RIGHT] == z] = c;
}

/* ── rotations ────────────────────────────────────────────────────────── */

CCMAP_INLINE void _rb_rot_left(ccmap_t *m, ccmap_node_t *x) {
  ccmap_node_t *y  = x->child[CCMAP_RIGHT];
  ccmap_node_t *xp = CCMAP_RB_P(x);
  ccmap_node_t *yl = y->child[CCMAP_LEFT];
  x->child[CCMAP_RIGHT] = yl;
  if (yl) CCMAP_RB_SP(yl, x);
  CCMAP_RB_SP(y, xp);
  if (!xp) m->root = y;
  else     xp->child[xp->child[CCMAP_RIGHT] == x] = y;
  y->child[CCMAP_LEFT] = x; CCMAP_RB_SP(x, y);
}

CCMAP_INLINE void _rb_rot_right(ccmap_t *m, ccmap_node_t *x) {
  ccmap_node_t *y  = x->child[CCMAP_LEFT];
  ccmap_node_t *xp = CCMAP_RB_P(x);
  ccmap_node_t *yr = y->child[CCMAP_RIGHT];
  x->child[CCMAP_LEFT] = yr;
  if (yr) CCMAP_RB_SP(yr, x);
  CCMAP_RB_SP(y, xp);
  if (!xp) m->root = y;
  else     xp->child[xp->child[CCMAP_RIGHT] == x] = y;
  y->child[CCMAP_RIGHT] = x; CCMAP_RB_SP(x, y);
}

/* ── insert fixup ─────────────────────────────────────────────────────── */

CCMAP_INLINE void _rb_ins_fix(ccmap_t *m, ccmap_node_t *z) {
  ccmap_node_t *p = CCMAP_RB_P(z);
  while (CCMAP_RB_RED(p)) {
    ccmap_node_t *g = CCMAP_RB_P(p);
    if (p == g->child[CCMAP_LEFT]) {
      ccmap_node_t *u = g->child[CCMAP_RIGHT];
      if (CCMAP_RB_RED(u)) {
        CCMAP_RB_SC(p, CCMAP_BLACK); CCMAP_RB_SC(u, CCMAP_BLACK); CCMAP_RB_SC(g, CCMAP_RED);
        z = g; p = CCMAP_RB_P(g);
      } else {
        if (z == p->child[CCMAP_RIGHT]) { _rb_rot_left(m, p); z = p; p = CCMAP_RB_P(z); }
        CCMAP_RB_SC(p, CCMAP_BLACK); CCMAP_RB_SC(g, CCMAP_RED); _rb_rot_right(m, g);
        break;
      }
    } else {
      ccmap_node_t *u = g->child[CCMAP_LEFT];
      if (CCMAP_RB_RED(u)) {
        CCMAP_RB_SC(p, CCMAP_BLACK); CCMAP_RB_SC(u, CCMAP_BLACK); CCMAP_RB_SC(g, CCMAP_RED);
        z = g; p = CCMAP_RB_P(g);
      } else {
        if (z == p->child[CCMAP_LEFT]) { _rb_rot_right(m, p); z = p; p = CCMAP_RB_P(z); }
        CCMAP_RB_SC(p, CCMAP_BLACK); CCMAP_RB_SC(g, CCMAP_RED); _rb_rot_left(m, g);
        break;
      }
    }
  }
  CCMAP_RB_SC(m->root, CCMAP_BLACK);
}

/* ── delete fixup ─────────────────────────────────────────────────────── */

CCMAP_INLINE void _rb_del_fix(ccmap_t *m, ccmap_node_t *x, ccmap_node_t *xp) {
  while (x != m->root && !CCMAP_RB_RED(x)) {
    if (xp->child[CCMAP_LEFT] == x) {
      ccmap_node_t *w = xp->child[CCMAP_RIGHT];
      if (CCMAP_RB_RED(w)) {
        CCMAP_RB_SC(w, CCMAP_BLACK); CCMAP_RB_SC(xp, CCMAP_RED); _rb_rot_left(m, xp); w = xp->child[CCMAP_RIGHT];
      }
      if (!CCMAP_RB_RED(w->child[CCMAP_LEFT]) && !CCMAP_RB_RED(w->child[CCMAP_RIGHT])) {
        CCMAP_RB_SC(w, CCMAP_RED); x = xp; xp = CCMAP_RB_P(xp);
      } else {
        if (!CCMAP_RB_RED(w->child[CCMAP_RIGHT])) {
          if (w->child[CCMAP_LEFT]) CCMAP_RB_SC(w->child[CCMAP_LEFT], CCMAP_BLACK);
          CCMAP_RB_SC(w, CCMAP_RED); _rb_rot_right(m, w); w = xp->child[CCMAP_RIGHT];
        }
        CCMAP_RB_SC(w, CCMAP_RB_C(xp)); CCMAP_RB_SC(xp, CCMAP_BLACK);
        if (w->child[CCMAP_RIGHT]) CCMAP_RB_SC(w->child[CCMAP_RIGHT], CCMAP_BLACK);
        _rb_rot_left(m, xp); x = m->root;
      }
    } else {
      ccmap_node_t *w = xp->child[CCMAP_LEFT];
      if (CCMAP_RB_RED(w)) {
        CCMAP_RB_SC(w, CCMAP_BLACK); CCMAP_RB_SC(xp, CCMAP_RED); _rb_rot_right(m, xp); w = xp->child[CCMAP_LEFT];
      }
      if (!CCMAP_RB_RED(w->child[CCMAP_RIGHT]) && !CCMAP_RB_RED(w->child[CCMAP_LEFT])) {
        CCMAP_RB_SC(w, CCMAP_RED); x = xp; xp = CCMAP_RB_P(xp);
      } else {
        if (!CCMAP_RB_RED(w->child[CCMAP_LEFT])) {
          if (w->child[CCMAP_RIGHT]) CCMAP_RB_SC(w->child[CCMAP_RIGHT], CCMAP_BLACK);
          CCMAP_RB_SC(w, CCMAP_RED); _rb_rot_left(m, w); w = xp->child[CCMAP_LEFT];
        }
        CCMAP_RB_SC(w, CCMAP_RB_C(xp)); CCMAP_RB_SC(xp, CCMAP_BLACK);
        if (w->child[CCMAP_LEFT]) CCMAP_RB_SC(w->child[CCMAP_LEFT], CCMAP_BLACK);
        _rb_rot_right(m, xp); x = m->root;
      }
    }
  }
  if (x) CCMAP_RB_SC(x, CCMAP_BLACK);
}

/* ── public API ───────────────────────────────────────────────────────── */

/**
 * @brief Initialize an empty red-black tree map.
 * @param m    Map to initialize (NULL is a no-op).
 * @param cmp  Key comparison callback; ignored if CCMAP_COMPARE is defined.
 */
CCMAP_INLINE void ccmap_init(ccmap_t *m, ccmap_cmp_t cmp) CCMAP_NOEXCEPT {
  if (ccmap_unlikely(!m)) return;
  m->root  = NULL;
  m->first = NULL;
  m->last  = NULL;
  m->size  = 0;
#ifndef CCMAP_COMPARE
  m->cmp = cmp;
#else
  (void)cmp;
#endif
}

/**
 * @brief Insert a node into the map.
 * @param m     Target map.
 * @param node  Node to insert; key ordering is determined by the comparator.
 * @param out   Optional output pointer. On success receives @p node; on a
 *              duplicate key receives the existing node; may be NULL.
 * @return 0 on success, -1 on duplicate key or invalid argument.
 */
CCMAP_INLINE int ccmap_insert(ccmap_t *m, ccmap_node_t *node, ccmap_node_t **out) CCMAP_NOEXCEPT {
  if (ccmap_unlikely(!m || !node)) return -1;
  node->child[CCMAP_LEFT] = node->child[CCMAP_RIGHT] = NULL;
  CCMAP_RB_SPC(node, NULL, CCMAP_RED);
#ifndef CCMAP_COMPARE
  ccmap_cmp_t cmp_fn = m->cmp;
#endif
  /* fast path: smaller than current minimum → insert as new first */
  if (m->first && CCMAP_CMP(node, m->first) < 0) {
    m->first->child[CCMAP_LEFT] = node;
    CCMAP_RB_SP(node, m->first);
    _rb_ins_fix(m, node);
    m->first = node;
    m->size++;
    if (out) *out = node;
    return 0;
  }
  /* fast path: larger than current maximum → insert as new last */
  if (m->last && CCMAP_CMP(node, m->last) > 0) {
    m->last->child[CCMAP_RIGHT] = node;
    CCMAP_RB_SP(node, m->last);
    _rb_ins_fix(m, node);
    m->last = node;
    m->size++;
    if (out) *out = node;
    return 0;
  }

  /* normal BST insert from root */
  ccmap_node_t *y = NULL, *x = m->root;
  while (x) {
    y = x;
    int64_t c = CCMAP_CMP(node, x);
    if (c == 0) { if (out) *out = x; return -1; }
    CCMAP_PREFETCH_R(x->child[CCMAP_LEFT]);
    CCMAP_PREFETCH_R(x->child[CCMAP_RIGHT]);
    x = x->child[c > 0];
  }
  CCMAP_RB_SP(node, y);
  if (!y) { m->root = m->first = m->last = node; }
  else {
    int64_t c = CCMAP_CMP(node, y);
    y->child[c > 0] = node;
  }

  _rb_ins_fix(m, node);
  m->size++;
  if (!m->first || CCMAP_CMP(node, m->first) < 0)
    m->first = node;
  if (!m->last || CCMAP_CMP(node, m->last) > 0)
    m->last = node;
  if (out) *out = node;
  return 0;
}

/**
 * @brief Find a node whose key equals the probe.
 * @param m      Map to search.
 * @param probe  Node carrying the key to look up.
 * @return Matching node pointer, or NULL if not found or arguments are NULL.
 */
CCMAP_INLINE ccmap_node_t *ccmap_find(ccmap_t *m, const ccmap_node_t *probe) CCMAP_NOEXCEPT {
  if (ccmap_unlikely(!m || !probe)) return NULL;
  ccmap_node_t *x = m->root;
#ifndef CCMAP_COMPARE
  ccmap_cmp_t cmp_fn = m->cmp;
#endif
  while (x) {
    int64_t c = CCMAP_CMP(probe, x);
    if (c == 0) return x;
    CCMAP_PREFETCH_R(x->child[CCMAP_LEFT]);
    CCMAP_PREFETCH_R(x->child[CCMAP_RIGHT]);
    x = x->child[c > 0];
  }
  return NULL;
}

/**
 * @brief Remove a node from the map and rebalance the tree.
 * @param m  Target map.
 * @param z  Node to remove (caller retains ownership of its memory);
 *           NULL is a no-op.
 */
CCMAP_INLINE void ccmap_erase(ccmap_t *m, ccmap_node_t *z) CCMAP_NOEXCEPT {
  if (ccmap_unlikely(!m || !z)) return;
  ccmap_node_t *y = z, *x = NULL, *xp = NULL;
  int yc = CCMAP_RB_C(y);
  int is_first = (z == m->first);
  int is_last  = (z == m->last);

  if (!z->child[CCMAP_LEFT]) {
    x = z->child[CCMAP_RIGHT]; xp = CCMAP_RB_P(z);
    _rb_transplant(m, z, x);
  } else if (!z->child[CCMAP_RIGHT]) {
    x = z->child[CCMAP_LEFT]; xp = CCMAP_RB_P(z);
    _rb_transplant(m, z, x);
  } else {
    y = _rb_min(z->child[CCMAP_RIGHT]); yc = CCMAP_RB_C(y); x = y->child[CCMAP_RIGHT];
    if (CCMAP_RB_P(y) == z) { xp = y; if (x) CCMAP_RB_SP(x, y); }
    else { xp = CCMAP_RB_P(y); if (x) CCMAP_RB_SP(x, xp); xp->child[CCMAP_LEFT] = x;
           y->child[CCMAP_RIGHT] = z->child[CCMAP_RIGHT]; CCMAP_RB_SP(z->child[CCMAP_RIGHT], y); }
    _rb_transplant(m, z, y);
    y->child[CCMAP_LEFT] = z->child[CCMAP_LEFT]; CCMAP_RB_SP(z->child[CCMAP_LEFT], y); CCMAP_RB_SC(y, CCMAP_RB_C(z));
  }
  if (is_first) {
    if (z->child[CCMAP_RIGHT]) { m->first = z->child[CCMAP_RIGHT]; while (m->first->child[CCMAP_LEFT]) m->first = m->first->child[CCMAP_LEFT]; }
    else { ccmap_node_t *p = CCMAP_RB_P(z); while (p && z == p->child[CCMAP_RIGHT]) { z = p; p = CCMAP_RB_P(p); } m->first = p; }
  }
  if (is_last) {
    if (z->child[CCMAP_LEFT]) { m->last = z->child[CCMAP_LEFT]; while (m->last->child[CCMAP_RIGHT]) m->last = m->last->child[CCMAP_RIGHT]; }
    else { ccmap_node_t *p = CCMAP_RB_P(z); while (p && z == p->child[CCMAP_LEFT]) { z = p; p = CCMAP_RB_P(p); } m->last = p; }
  }
  m->size--;
  if (yc == CCMAP_BLACK) _rb_del_fix(m, x, xp);
}

/**
 * @brief Return the minimum-key node (cached for O(1) access).
 * @param m  Map to inspect.
 * @return Minimum node, or NULL if the map is empty or NULL.
 */
CCMAP_INLINE ccmap_node_t *ccmap_first(ccmap_t *m) CCMAP_NOEXCEPT  { return m ? m->first : NULL; }
/**
 * @brief Return the minimum-key node (alias of ccmap_first).
 * @param m  Map to inspect.
 * @return Minimum node, or NULL if the map is empty or NULL.
 */
CCMAP_INLINE ccmap_node_t *ccmap_begin(ccmap_t *m) CCMAP_NOEXCEPT   { return m ? m->first : NULL; }
/**
 * @brief Return the end sentinel.
 * @param m  Map (ignored; may be NULL).
 * @return Always NULL.
 */
CCMAP_INLINE ccmap_node_t *ccmap_end(ccmap_t *m) CCMAP_NOEXCEPT     { (void)m; return NULL; }
/**
 * @brief Return the maximum-key node (cached for O(1) access).
 * @param m  Map to inspect.
 * @return Maximum node, or NULL if the map is empty or NULL.
 */
CCMAP_INLINE ccmap_node_t *ccmap_rbegin(ccmap_t *m) CCMAP_NOEXCEPT  { return m ? m->last : NULL; }
/**
 * @brief Return the maximum-key node (alias of ccmap_rbegin).
 * @param m  Map to inspect.
 * @return Maximum node, or NULL if the map is empty or NULL.
 */
CCMAP_INLINE ccmap_node_t *ccmap_last(ccmap_t *m) CCMAP_NOEXCEPT    { return ccmap_rbegin(m); }

/**
 * @brief Return the in-order successor of a node.
 * @param x  Node to step from.
 * @return Next node, or NULL if x is NULL or is the last node.
 */
CCMAP_INLINE ccmap_node_t *ccmap_next(ccmap_node_t *x) CCMAP_NOEXCEPT {
  if (!x) return NULL;
  if (x->child[CCMAP_RIGHT]) return _rb_min(x->child[CCMAP_RIGHT]);
  ccmap_node_t *p = CCMAP_RB_P(x);
  while (p && x == p->child[CCMAP_RIGHT]) {
    x = p; p = CCMAP_RB_P(p);
    CCMAP_PREFETCH_R(p);
  }
  return p;
}
/**
 * @brief Return the in-order predecessor of a node.
 * @param x  Node to step from.
 * @return Previous node, or NULL if x is NULL or is the first node.
 */
CCMAP_INLINE ccmap_node_t *ccmap_prev(ccmap_node_t *x) CCMAP_NOEXCEPT {
  if (!x) return NULL;
  if (x->child[CCMAP_LEFT]) { x = x->child[CCMAP_LEFT]; while (x->child[CCMAP_RIGHT]) { CCMAP_PREFETCH_R(x->child[CCMAP_RIGHT]); x = x->child[CCMAP_RIGHT]; } return x; }
  ccmap_node_t *p = CCMAP_RB_P(x);
  while (p && x == p->child[CCMAP_LEFT]) {
    x = p; p = CCMAP_RB_P(p);
    CCMAP_PREFETCH_R(p);
  }
  return p;
}

/**
 * @brief Return the number of elements in the map.
 * @param m  Map to inspect.
 * @return Element count, or 0 if m is NULL.
 */
CCMAP_INLINE size_t ccmap_size(const ccmap_t *m) CCMAP_NOEXCEPT { return m ? m->size : 0; }
/**
 * @brief Remove all elements from the map without freeing node memory.
 * @param m  Map to clear (NULL is a no-op; caller owns node memory).
 */
CCMAP_INLINE void   ccmap_clear(ccmap_t *m) CCMAP_NOEXCEPT { if (m) { m->root = NULL; m->first = NULL; m->last = NULL; m->size = 0; } }

/* ── diagnostic ───────────────────────────────────────────────────────── */

#ifndef NDEBUG
/* Actual tree height via DFS traversal (debug mode). */
static int _rb_height(const ccmap_node_t *n) {
  if (!n) return 0;
  int l = _rb_height(n->child[CCMAP_LEFT]);
  int r = _rb_height(n->child[CCMAP_RIGHT]);
  return 1 + (l > r ? l : r);
}
#endif

/**
 * @brief Return the tree height.
 * @param m  Map to inspect.
 * @return Tree height; 0 for an empty map. Debug builds (NDEBUG undefined)
 *         traverse the tree for the exact height; release builds return an
 *         O(1) upper-bound estimate from the element count.
 */
CCMAP_INLINE int ccmap_height(const ccmap_t *m) CCMAP_NOEXCEPT {
  if (!m || !ccmap_size(m)) return 0;
#ifndef NDEBUG
  return _rb_height(m->root);
#else
  size_t n = ccmap_size(m);
  int h = 0;
  do { h++; } while (n >>= 1);
  return h * 2;
#endif
}

#ifdef __cplusplus
}
#endif

/* ── internal implementation macros (must not leak into user TUs) ─────── */

#undef CCMAP_RB_P
#undef CCMAP_RB_C
#undef CCMAP_RB_RED
#undef CCMAP_RB_SP
#undef CCMAP_RB_SC
#undef CCMAP_RB_SPC
#undef CCMAP_CMP
#undef CCMAP_RED
#undef CCMAP_BLACK
#undef CCMAP_PREFETCH_R
#undef CCMAP_PREFETCH_W

#endif /* CCMAP_H */
