/*
**  LICENSE: BSD
**  Author: CandyMi[https://github.com/candymi]
**
**  ccsearch.h — 2/4/8-ary branchless search on sorted contiguous arrays.
**
**  API-compatible with the C standard library bsearch():
**
**    void *ccsearch2(const void *key, const void *base, size_t nmemb,
**                    size_t size, ccsearch_cmp_t compar);
**    void *ccsearch4(const void *key, const void *base, size_t nmemb,
**                    size_t size, ccsearch_cmp_t compar);
**    void *ccsearch8(const void *key, const void *base, size_t nmemb,
**                    size_t size, ccsearch_cmp_t compar);
**
**  The comparator has the standard bsearch() convention:
**    compar(key, elem) < 0  -> key < elem
**    compar(key, elem) > 0  -> key > elem
**    compar(key, elem) == 0 -> key == elem
**  The array must be sorted ascending according to the same comparator.
**
**  When duplicate keys exist, the FIRST matching element is returned.
**  Returns NULL when the key is absent or arguments are invalid.
**
**  ── Comparison (choose one) ──
**
**    Default:  pass a bsearch-compatible function pointer to the function.
**    Optional: define CCSEARCH_COMPARE(a, b) as a macro before #include
**              for inlined comparisons (the compar parameter is still
**              accepted for signature compatibility but ignored).
**
**    #define CCSEARCH_COMPARE(a, b) \
**      (*(const int *)(a) - *(const int *)(b))
**    #include "ccsearch.h"
**
**    int key = 7;
**    int *p = (int *)ccsearch4(&key, arr, n, sizeof arr[0], NULL);
*/
#ifndef CCSEARCH_H
#define CCSEARCH_H

#include <stddef.h>

/* ── branch hint ──────────────────────────────────────────────────────── */

#if defined(__GNUC__) || defined(__clang__)
  #define CCSEARCH_UNLIKELY(x) __builtin_expect(!!(x), 0)
#else
  #define CCSEARCH_UNLIKELY(x) (x)
#endif

/* ── portable inline ──────────────────────────────────────────────────── */

#if defined(__cplusplus) || (defined(__STDC_VERSION__) && __STDC_VERSION__ >= 199901L)
  #define CCSEARCH_INLINE static inline
#elif defined(_MSC_VER)
  #define CCSEARCH_INLINE static __inline
#elif defined(__GNUC__)
  #define CCSEARCH_INLINE static __inline__
#else
  #define CCSEARCH_INLINE static
#endif

#if defined(__cplusplus) && __cplusplus >= 201703L
  #define CCSEARCH_NOEXCEPT noexcept
#else
  #define CCSEARCH_NOEXCEPT
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* ── types ────────────────────────────────────────────────────────────── */

/** @brief Comparison callback for ccsearch2/4/8 (bsearch-compatible).
 *  @param key   Search key (first argument, as in stdlib bsearch()).
 *  @param elem  Pointer to an array element.
 *  @return Negative if key < elem, zero if equal, positive if key > elem. */
typedef int (*ccsearch_cmp_t)(const void *key, const void *elem) CCSEARCH_NOEXCEPT;

/* ── comparison dispatch ──────────────────────────────────────────────── */

#ifdef CCSEARCH_COMPARE
  #define CCSEARCH_CMP(a, b) CCSEARCH_COMPARE((a), (b))
#else
  #define CCSEARCH_CMP(a, b) (compar((a), (b)))
#endif

/* ── internal: branchless 2-ary lower_bound ───────────────────────────── */

CCSEARCH_INLINE size_t
_ccsearch_lb2(const unsigned char *b, size_t size, size_t nmemb,
              const void *key, ccsearch_cmp_t compar) CCSEARCH_NOEXCEPT {
  size_t lo = 0, n = nmemb;
  (void)compar;
  while (n > 0) {
    size_t half = n >> 1;
    size_t mid  = lo + half;
    size_t gt   = (size_t)(CCSEARCH_CMP(key, b + mid * size) > 0);
    size_t mask = (size_t)0 - gt;
    lo += (half + 1) & mask;
    n   = half + (mask & ((n & 1) - 1));
  }
  return lo;
}

/* ── internal: branchless 4-ary lower_bound ───────────────────────────── */

CCSEARCH_INLINE size_t
_ccsearch_lb4(const unsigned char *b, size_t size, size_t nmemb,
              const void *key, ccsearch_cmp_t compar) CCSEARCH_NOEXCEPT {
  size_t lo = 0, n = nmemb;
  (void)compar;
  while (n >= 4) {
    size_t q  = n >> 2;
    size_t m1 = lo + q;
    size_t m2 = lo + (n >> 1);
    size_t m3 = m2 + q;
    size_t g1 = (size_t)(CCSEARCH_CMP(key, b + m1 * size) > 0);
    size_t g2 = (size_t)(CCSEARCH_CMP(key, b + m2 * size) > 0);
    size_t g3 = (size_t)(CCSEARCH_CMP(key, b + m3 * size) > 0);
    size_t k1 = (size_t)0 - g1;
    size_t k2 = (size_t)0 - g2;
    size_t k3 = (size_t)0 - g3;
    size_t n1 = m2 - m1 - 1;
    size_t n2 = m3 - m2 - 1;
    size_t n3 = n - (m3 - lo + 1);
    size_t nlo = lo, nn = q;
    nlo = ((m1 + 1) & k1) | (nlo & ~k1);
    nn  = (n1 & k1) | (nn & ~k1);
    nlo = ((m2 + 1) & k2) | (nlo & ~k2);
    nn  = (n2 & k2) | (nn & ~k2);
    nlo = ((m3 + 1) & k3) | (nlo & ~k3);
    nn  = (n3 & k3) | (nn & ~k3);
    lo = nlo;
    n  = nn;
  }
  while (n > 0) {
    size_t half = n >> 1;
    size_t mid  = lo + half;
    size_t gt   = (size_t)(CCSEARCH_CMP(key, b + mid * size) > 0);
    size_t mask = (size_t)0 - gt;
    lo += (half + 1) & mask;
    n   = half + (mask & ((n & 1) - 1));
  }
  return lo;
}

/* ── internal: branchless 8-ary lower_bound ───────────────────────────── */

CCSEARCH_INLINE size_t
_ccsearch_lb8(const unsigned char *b, size_t size, size_t nmemb,
              const void *key, ccsearch_cmp_t compar) CCSEARCH_NOEXCEPT {
  size_t lo = 0, n = nmemb;
  (void)compar;
  while (n >= 8) {
    size_t q  = n >> 3;
    size_t m1 = lo + q;
    size_t m2 = m1 + q;
    size_t m3 = m2 + q;
    size_t m4 = m3 + q;
    size_t m5 = m4 + q;
    size_t m6 = m5 + q;
    size_t m7 = m6 + q;
    size_t k  = (size_t)(CCSEARCH_CMP(key, b + m1 * size) > 0)
              + (size_t)(CCSEARCH_CMP(key, b + m2 * size) > 0)
              + (size_t)(CCSEARCH_CMP(key, b + m3 * size) > 0)
              + (size_t)(CCSEARCH_CMP(key, b + m4 * size) > 0)
              + (size_t)(CCSEARCH_CMP(key, b + m5 * size) > 0)
              + (size_t)(CCSEARCH_CMP(key, b + m6 * size) > 0)
              + (size_t)(CCSEARCH_CMP(key, b + m7 * size) > 0);
    size_t nz  = (size_t)(k != 0);
    size_t knz = (size_t)0 - nz;
    size_t kk7 = (size_t)0 - (size_t)(k == 7);
    size_t nn  = (q & ~knz) | ((q - 1) & knz);
    nn = (nn & ~kk7) | ((n - 7 * q - 1) & kk7);
    lo += k * q + nz;
    n   = nn;
  }
  while (n > 0) {
    size_t half = n >> 1;
    size_t mid  = lo + half;
    size_t gt   = (size_t)(CCSEARCH_CMP(key, b + mid * size) > 0);
    size_t mask = (size_t)0 - gt;
    lo += (half + 1) & mask;
    n   = half + (mask & ((n & 1) - 1));
  }
  return lo;
}

/* ── public: 2/4/8-ary search ─────────────────────────────────────────── */

/** @brief Binary (2-ary) search in a sorted array.
 *  @param key    Pointer to the search key (first argument to @a compar).
 *  @param base   Pointer to the first element of a sorted array.
 *  @param nmemb  Number of elements in the array.
 *  @param size   Size of each element in bytes.
 *  @param compar Comparator matching bsearch() convention; ignored when
 *                CCSEARCH_COMPARE is defined (may be NULL then).
 *  @return Pointer to the first matching element, or NULL if not found
 *          or on invalid arguments. */
CCSEARCH_INLINE void *
ccsearch2(const void *key, const void *base, size_t nmemb, size_t size,
          ccsearch_cmp_t compar) CCSEARCH_NOEXCEPT {
  const unsigned char *b;
  size_t pos;
#ifdef CCSEARCH_COMPARE
  (void)compar;
  if (CCSEARCH_UNLIKELY(!key || !base || !size || nmemb == 0)) return NULL;
#else
  if (CCSEARCH_UNLIKELY(!key || !base || !size || nmemb == 0 || !compar))
    return NULL;
#endif
  b = (const unsigned char *)base;
  pos = _ccsearch_lb2(b, size, nmemb, key, compar);
  if (pos < nmemb && CCSEARCH_CMP(key, b + pos * size) == 0)
    return (void *)(b + pos * size);
  return NULL;
}

/** @brief Quaternary (4-ary) search in a sorted array.
 *  @param key    Pointer to the search key (first argument to @a compar).
 *  @param base   Pointer to the first element of a sorted array.
 *  @param nmemb  Number of elements in the array.
 *  @param size   Size of each element in bytes.
 *  @param compar Comparator matching bsearch() convention; ignored when
 *                CCSEARCH_COMPARE is defined (may be NULL then).
 *  @return Pointer to the first matching element, or NULL if not found
 *          or on invalid arguments. */
CCSEARCH_INLINE void *
ccsearch4(const void *key, const void *base, size_t nmemb, size_t size,
          ccsearch_cmp_t compar) CCSEARCH_NOEXCEPT {
  const unsigned char *b;
  size_t pos;
#ifdef CCSEARCH_COMPARE
  (void)compar;
  if (CCSEARCH_UNLIKELY(!key || !base || !size || nmemb == 0)) return NULL;
#else
  if (CCSEARCH_UNLIKELY(!key || !base || !size || nmemb == 0 || !compar))
    return NULL;
#endif
  b = (const unsigned char *)base;
  pos = _ccsearch_lb4(b, size, nmemb, key, compar);
  if (pos < nmemb && CCSEARCH_CMP(key, b + pos * size) == 0)
    return (void *)(b + pos * size);
  return NULL;
}

/** @brief Octary (8-ary) search in a sorted array.
 *  @param key    Pointer to the search key (first argument to @a compar).
 *  @param base   Pointer to the first element of a sorted array.
 *  @param nmemb  Number of elements in the array.
 *  @param size   Size of each element in bytes.
 *  @param compar Comparator matching bsearch() convention; ignored when
 *                CCSEARCH_COMPARE is defined (may be NULL then).
 *  @return Pointer to the first matching element, or NULL if not found
 *          or on invalid arguments. */
CCSEARCH_INLINE void *
ccsearch8(const void *key, const void *base, size_t nmemb, size_t size,
          ccsearch_cmp_t compar) CCSEARCH_NOEXCEPT {
  const unsigned char *b;
  size_t pos;
#ifdef CCSEARCH_COMPARE
  (void)compar;
  if (CCSEARCH_UNLIKELY(!key || !base || !size || nmemb == 0)) return NULL;
#else
  if (CCSEARCH_UNLIKELY(!key || !base || !size || nmemb == 0 || !compar))
    return NULL;
#endif
  b = (const unsigned char *)base;
  pos = _ccsearch_lb8(b, size, nmemb, key, compar);
  if (pos < nmemb && CCSEARCH_CMP(key, b + pos * size) == 0)
    return (void *)(b + pos * size);
  return NULL;
}

#ifdef __cplusplus
}
#endif

/* ── internal implementation macros (must not leak into user TUs) ─────── */

#undef CCSEARCH_UNLIKELY
#undef CCSEARCH_CMP

#endif /* CCSEARCH_H */
