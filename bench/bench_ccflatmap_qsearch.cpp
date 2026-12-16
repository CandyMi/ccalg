/*
**  LICENSE: BSD
**  Author: CandyMi[https://github.com/candymi]
**
**  Benchmark: binary / 4-ary / 8-ary lower_bound (ccflatmap uses 4-ary)
**  Build:  cmake --build build --target bench_ccflatmap_qsearch
*/
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <algorithm>
#include <chrono>
#include <random>
#include <vector>

/* ── ccflatmap (macro mode, inline comparison) ────────────────────────── */
#define CCFLATMAP_NODE_T struct bench_entry
struct bench_entry {
  int64_t  key;
  uint64_t value;
};
#define CCFLATMAP_COMPARE(a, b) \
  ((int64_t)(a)->key - (int64_t)(b)->key)
#include "../include/ccflatmap.h"

/* ── shared key comparator ────────────────────────────────────────────── */
static inline int64_t qs_cmp(const bench_entry *a, const bench_entry *b) {
  return (int64_t)a->key - (int64_t)b->key;
}

/* ── binary lower_bound: branchless baseline (no prefetch) ────────────── */
static inline size_t
binary_lower_bound(const bench_entry *b, size_t len,
                   const bench_entry *probe) {
  size_t lo = 0, n = len;
  while (n > 0) {
    size_t half = n >> 1;
    size_t mid  = lo + half;
    size_t gt, mask;
    gt   = (size_t)(qs_cmp(probe, &b[mid]) > 0);
    mask = (size_t)0 - gt;
    lo += (half + 1) & mask;
    n   = half + (mask & ((n & 1) - 1));
  }
  return lo;
}

/* ── 4-ary (quaternary) lower_bound ───────────────────────────────────── */
/* Split [lo, lo+n) into four parts, probe three interior points per level.
** Each level issues three independent loads (MLP=3) and halves the depth:
** log4(n) levels instead of log2(n).  Branchless mask selection mirrors
** the binary implementation; the last 0-3 elements use the binary tail. */
static inline size_t
quaternary_lower_bound(const bench_entry *b, size_t len,
                       const bench_entry *probe) {
  size_t lo = 0, n = len;
  while (n >= 4) {
    size_t q  = n >> 2;
    size_t m1 = lo + q;
    size_t m2 = lo + (n >> 1);
    size_t m3 = m2 + q;
    size_t g1 = (size_t)(qs_cmp(probe, &b[m1]) > 0);
    size_t g2 = (size_t)(qs_cmp(probe, &b[m2]) > 0);
    size_t g3 = (size_t)(qs_cmp(probe, &b[m3]) > 0);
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
    size_t gt   = (size_t)(qs_cmp(probe, &b[mid]) > 0);
    size_t mask = (size_t)0 - gt;
    lo += (half + 1) & mask;
    n   = half + (mask & ((n & 1) - 1));
  }
  return lo;
}

/* ── 8-ary (octary) lower_bound ───────────────────────────────────────── */
/* Split [lo, lo+n) into eight parts, probe seven interior points per level
** (MLP=7).  The monotone comparison flags sum to the selected segment 0..7:
**   k == 0    -> n' = q
**   1..6      -> lo' = lo + k*q + 1, n' = q - 1
**   k == 7    -> lo' = lo + 7*q + 1, n' = n - 7*q - 1
** Selection stays branchless via masks; the last 0-7 elements use the
** binary tail. */
static inline size_t
octary_lower_bound(const bench_entry *b, size_t len,
                   const bench_entry *probe) {
  size_t lo = 0, n = len;
  while (n >= 8) {
    size_t q  = n >> 3;
    size_t m1 = lo + q;
    size_t m2 = m1 + q;
    size_t m3 = m2 + q;
    size_t m4 = m3 + q;
    size_t m5 = m4 + q;
    size_t m6 = m5 + q;
    size_t m7 = m6 + q;
    size_t k  = (size_t)(qs_cmp(probe, &b[m1]) > 0)
              + (size_t)(qs_cmp(probe, &b[m2]) > 0)
              + (size_t)(qs_cmp(probe, &b[m3]) > 0)
              + (size_t)(qs_cmp(probe, &b[m4]) > 0)
              + (size_t)(qs_cmp(probe, &b[m5]) > 0)
              + (size_t)(qs_cmp(probe, &b[m6]) > 0)
              + (size_t)(qs_cmp(probe, &b[m7]) > 0);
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
    size_t gt   = (size_t)(qs_cmp(probe, &b[mid]) > 0);
    size_t mask = (size_t)0 - gt;
    lo += (half + 1) & mask;
    n   = half + (mask & ((n & 1) - 1));
  }
  return lo;
}

/* ── find wrappers (same semantics as ccflatmap_find) ─────────────────── */
static inline const bench_entry *
qsearch_find(const bench_entry *b, size_t len, const bench_entry *probe) {
  if (!b || !probe || !len) return NULL;
  size_t pos = quaternary_lower_bound(b, len, probe);
  if (pos < len && qs_cmp(probe, &b[pos]) == 0) return &b[pos];
  return NULL;
}

static inline const bench_entry *
osearch_find(const bench_entry *b, size_t len, const bench_entry *probe) {
  if (!b || !probe || !len) return NULL;
  size_t pos = octary_lower_bound(b, len, probe);
  if (pos < len && qs_cmp(probe, &b[pos]) == 0) return &b[pos];
  return NULL;
}

/* ── timer ─────────────────────────────────────────────────────────────── */
using clk = std::chrono::high_resolution_clock;
static volatile uint64_t sink;

enum { PROBES = 1 << 19, TRIALS = 5 };

template <typename Fn>
static double time_ops(Fn fn, const std::vector<int64_t> &keys) {
  double total = 0;
  for (int t = 0; t <= TRIALS; t++) {
    uint64_t acc = 0;
    auto t0 = clk::now();
    for (size_t i = 0; i < keys.size(); i++) {
      bench_entry probe = { keys[i], 0 };
      acc += fn(&probe);
    }
    auto t1 = clk::now();
    double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
    if (t > 0) total += ms;   /* t == 0 is warm-up */
    sink = acc;
  }
  return total / TRIALS * 1e6 / (double)keys.size();
}

/* ── correctness check ─────────────────────────────────────────────────── */
static void validate(void) {
  int ok = 1;
  for (int dup = 0; dup < 2; dup++) {
    for (size_t N = 1; N <= 257; N += 17) {
      std::vector<bench_entry> a(N);
      for (size_t i = 0; i < N; i++) {
        a[i].key   = dup ? (int64_t)(i / 3) : (int64_t)(i * 2);
        a[i].value = (uint64_t)i;
      }
      ccflatmap_t fm;
      ccflatmap_init(&fm, NULL);
      ccflatmap_reserve(&fm, N);
      for (size_t i = 0; i < N; i++) ccflatmap_push_back(&fm, a[i]);

      int hi = dup ? (int)(N / 3) + 3 : (int)(2 * N) + 3;
      for (int k = -3; k <= hi; k++) {
        bench_entry probe = { k, 0 };
        size_t pb = binary_lower_bound(a.data(), N, &probe);
        size_t pq = quaternary_lower_bound(a.data(), N, &probe);
        size_t po = octary_lower_bound(a.data(), N, &probe);
        if (pb != pq || pb != po) {
          printf("  FAIL N=%zu key=%d: binary=%zu 4-ary=%zu 8-ary=%zu\n",
                 N, k, pb, pq, po);
          ok = 0;
        }
        if (po > N || (po < N && a[po].key < probe.key) ||
            (po > 0 && a[po - 1].key >= probe.key)) {
          printf("  FAIL N=%zu key=%d: invalid lower_bound pos=%zu\n",
                 N, k, po);
          ok = 0;
        }
        const bench_entry *qf = qsearch_find(a.data(), N, &probe);
        const bench_entry *of = osearch_find(a.data(), N, &probe);
        bench_entry *cf = ccflatmap_find(&fm, &probe);
        if ((qf == NULL) != (cf == NULL) || (of == NULL) != (cf == NULL)) {
          printf("  FAIL N=%zu key=%d: find mismatch\n", N, k);
          ok = 0;
        } else if (qf && (qf->key != cf->key || qf->value != cf->value ||
                          of->key != cf->key || of->value != cf->value)) {
          printf("  FAIL N=%zu key=%d: value mismatch\n", N, k);
          ok = 0;
        }
      }
      ccflatmap_destroy(&fm);
    }
  }
  printf("  validate: %s\n", ok ? "OK" : "FAILED");
  if (!ok) exit(1);
}

int main() {
  printf("=== binary / 4-ary / 8-ary lower_bound (ccflatmap uses 4-ary) ===\n");
  printf("  %d random probes, 1 warm-up + average of %d trials\n\n",
         PROBES, TRIALS);
  validate();

  static const size_t sizes[] = {
    1u << 10, 1u << 14, 1u << 18, 1u << 20, 1u << 22
  };
  const size_t nsizes = sizeof(sizes) / sizeof(sizes[0]);

  printf("  %-9s %8s  %11s  %11s  %11s  %8s  %8s\n",
         "N", "size", "binary LB", "4-ary LB", "8-ary LB", "4ary/bin", "8ary/bin");
  printf("  %-9s %8s  %11s  %11s  %11s  %8s  %8s\n",
         "---------", "--------", "-----------", "-----------", "-----------",
         "--------", "--------");

  double find_bin[8], find_q[8], find_o[8];

  for (size_t s = 0; s < nsizes; s++) {
    size_t N = sizes[s];
    std::vector<bench_entry> arr(N);
    for (size_t i = 0; i < N; i++) {
      arr[i].key   = (int64_t)i;
      arr[i].value = (uint64_t)i;
    }
    ccflatmap_t fm;
    ccflatmap_init(&fm, NULL);
    ccflatmap_reserve(&fm, N);
    for (size_t i = 0; i < N; i++) ccflatmap_push_back(&fm, arr[i]);

    std::vector<int64_t> keys(PROBES);
    std::mt19937_64 rng(12345 + s);
    for (size_t i = 0; i < PROBES; i++)
      keys[i] = (int64_t)(rng() % (uint64_t)(2 * N));

    double t_bin = time_ops([&](const bench_entry *p) -> uint64_t {
      return (uint64_t)binary_lower_bound(arr.data(), N, p);
    }, keys);
    double t_q4 = time_ops([&](const bench_entry *p) -> uint64_t {
      return (uint64_t)quaternary_lower_bound(arr.data(), N, p);
    }, keys);
    double t_q8 = time_ops([&](const bench_entry *p) -> uint64_t {
      return (uint64_t)octary_lower_bound(arr.data(), N, p);
    }, keys);
    find_bin[s] = time_ops([&](const bench_entry *p) -> uint64_t {
      return (uint64_t)(uintptr_t)ccflatmap_find(&fm, p);
    }, keys);
    find_q[s] = time_ops([&](const bench_entry *p) -> uint64_t {
      return (uint64_t)(uintptr_t)qsearch_find(arr.data(), N, p);
    }, keys);
    find_o[s] = time_ops([&](const bench_entry *p) -> uint64_t {
      return (uint64_t)(uintptr_t)osearch_find(arr.data(), N, p);
    }, keys);

    char sz[32];
    snprintf(sz, sizeof(sz), "%zu KB", N * sizeof(bench_entry) / 1024);
    printf("  %-9zu %8s  %9.2f ns  %9.2f ns  %9.2f ns  %6.2fx  %6.2fx\n",
           N, sz, t_bin, t_q4, t_q8, t_q4 / t_bin, t_q8 / t_bin);

    ccflatmap_destroy(&fm);
  }

  printf("\n=== find (public API): ccflatmap_find (4-ary) vs 4-ary / 8-ary find ===\n");
  printf("  %-9s %10s  %10s  %10s  %8s  %8s\n",
         "N", "ccflatmap", "4-ary", "8-ary", "4ary/cc", "8ary/cc");
  printf("  %-9s %10s  %10s  %10s  %8s  %8s\n",
         "---------", "----------", "----------", "----------",
         "--------", "--------");
  for (size_t s = 0; s < nsizes; s++)
    printf("  %-9zu %8.2f ns  %8.2f ns  %8.2f ns  %6.2fx  %6.2fx\n",
           sizes[s], find_bin[s], find_q[s], find_o[s],
           find_q[s] / find_bin[s], find_o[s] / find_bin[s]);

  printf("\n  ratio < 1.00 means 4-ary / 8-ary is faster\n");
  return 0;
}
