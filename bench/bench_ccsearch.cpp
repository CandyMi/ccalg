/*
**  LICENSE: BSD
**  Author: CandyMi[https://github.com/candymi]
**
**  Benchmark: ccsearch 2/4/8-ary vs libc bsearch vs std::lower_bound
**  Build:  cmake --build build --target bench_ccsearch bench_ccsearch_macro
*/
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <algorithm>
#include <chrono>
#include <random>
#include <vector>

struct bench_entry {
  int64_t  key;
  uint64_t value;
};

static int cmp_entry(const void *a, const void *b) {
  const bench_entry *ea = (const bench_entry *)a;
  const bench_entry *eb = (const bench_entry *)b;
  return (ea->key > eb->key) - (ea->key < eb->key);
}

#ifdef CCSEARCH_MACRO_MODE
  #define CCSEARCH_COMPARE(a, b) \
    ((((const bench_entry *)(a))->key > ((const bench_entry *)(b))->key) - \
     (((const bench_entry *)(a))->key < ((const bench_entry *)(b))->key))
#endif
#include "../include/ccsearch.h"

/* ── timer: 1 warm-up + average of TRIALS runs ────────────────────────── */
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
    if (t > 0) total += ms;
    sink = acc;
  }
  return total / TRIALS * 1e6 / (double)keys.size();
}

/* ── correctness check ─────────────────────────────────────────────────── */
static int validate(void) {
  enum { N = 257 };
  static bench_entry arr[N];
  for (int i = 0; i < N; i++) {
    arr[i].key = i * 2;
    arr[i].value = (uint64_t)i;
  }
  for (int k = -2; k <= N * 2 + 2; k++) {
    bench_entry probe = { k, 0 };
    const bench_entry *ref = std::lower_bound(
        arr, arr + N, probe,
        [](const bench_entry &a, const bench_entry &b) { return a.key < b.key; });
    if (ref == arr + N || ref->key != k) ref = NULL;
    const void *res[3] = {
      ccsearch2(&probe, arr, N, sizeof(bench_entry), cmp_entry),
      ccsearch4(&probe, arr, N, sizeof(bench_entry), cmp_entry),
      ccsearch8(&probe, arr, N, sizeof(bench_entry), cmp_entry)
    };
    for (int f = 0; f < 3; f++) {
      if (res[f] != (const void *)ref) {
        printf("  FAIL key=%d search=%d\n", k, f);
        return 0;
      }
    }
  }
  /* duplicate keys: first matching element must be returned */
  bench_entry dup[12];
  for (int i = 0; i < 12; i++) {
    dup[i].key = i / 3;
    dup[i].value = (uint64_t)i;
  }
  for (int k = 0; k <= 4; k++) {
    bench_entry probe = { k, 0 };
    const void *expect = (k <= 3) ? (const void *)&dup[k * 3] : NULL;
    if (ccsearch2(&probe, dup, 12, sizeof(bench_entry), cmp_entry) != expect ||
        ccsearch4(&probe, dup, 12, sizeof(bench_entry), cmp_entry) != expect ||
        ccsearch8(&probe, dup, 12, sizeof(bench_entry), cmp_entry) != expect) {
      printf("  FAIL duplicate key=%d\n", k);
      return 0;
    }
  }
  return 1;
}

int main() {
#ifdef CCSEARCH_MACRO_MODE
  const char *mode = "CCSEARCH_COMPARE macro mode";
#else
  const char *mode = "function-pointer mode";
#endif
  printf("=== ccsearch 2/4/8-ary vs bsearch vs std::lower_bound (%s) ===\n", mode);
  printf("  %d random probes, 1 warm-up + average of %d trials\n\n",
         PROBES, TRIALS);
  if (!validate()) {
    printf("  validate: FAILED\n");
    return 1;
  }
  printf("  validate: OK\n\n");

  static const size_t sizes[] = {
    1u << 10, 1u << 14, 1u << 18, 1u << 20, 1u << 22
  };
  const size_t nsizes = sizeof(sizes) / sizeof(sizes[0]);

  printf("  %-9s %8s  %10s  %10s  %10s  %10s  %10s  %7s  %7s\n",
         "N", "size", "bsearch", "std::lb", "2-ary", "4-ary", "8-ary",
         "4/bs", "8/bs");
  printf("  %-9s %8s  %10s  %10s  %10s  %10s  %10s  %7s  %7s\n",
         "---------", "--------", "----------", "----------", "----------",
         "----------", "----------", "-------", "-------");

  for (size_t s = 0; s < nsizes; s++) {
    size_t N = sizes[s];
    std::vector<bench_entry> arr(N);
    for (size_t i = 0; i < N; i++) {
      arr[i].key = (int64_t)i;
      arr[i].value = (uint64_t)i;
    }
    std::vector<int64_t> keys(PROBES);
    std::mt19937_64 rng(12345 + s);
    for (size_t i = 0; i < PROBES; i++)
      keys[i] = (int64_t)(rng() % (uint64_t)(2 * N));

    double t_bs = time_ops([&](const bench_entry *p) -> uint64_t {
      return (uint64_t)(uintptr_t)bsearch(p, arr.data(), N,
                                          sizeof(bench_entry), cmp_entry);
    }, keys);
    double t_std = time_ops([&](const bench_entry *p) -> uint64_t {
      auto it = std::lower_bound(
          arr.data(), arr.data() + N, *p,
          [](const bench_entry &a, const bench_entry &b) {
            return a.key < b.key;
          });
      if (it == arr.data() + N || it->key != p->key) return 0;
      return (uint64_t)(uintptr_t)&*it;
    }, keys);
    double t2 = time_ops([&](const bench_entry *p) -> uint64_t {
      return (uint64_t)(uintptr_t)ccsearch2(
          p, arr.data(), N, sizeof(bench_entry), cmp_entry);
    }, keys);
    double t4 = time_ops([&](const bench_entry *p) -> uint64_t {
      return (uint64_t)(uintptr_t)ccsearch4(
          p, arr.data(), N, sizeof(bench_entry), cmp_entry);
    }, keys);
    double t8 = time_ops([&](const bench_entry *p) -> uint64_t {
      return (uint64_t)(uintptr_t)ccsearch8(
          p, arr.data(), N, sizeof(bench_entry), cmp_entry);
    }, keys);

    char sz[32];
    snprintf(sz, sizeof(sz), "%zu KB", N * sizeof(bench_entry) / 1024);
    printf("  %-9zu %8s  %8.2f ns  %8.2f ns  %8.2f ns  %8.2f ns  %8.2f ns  %6.2fx  %6.2fx\n",
           N, sz, t_bs, t_std, t2, t4, t8, t4 / t_bs, t8 / t_bs);
  }

  printf("\n  ratio < 1.00 means 4-ary / 8-ary is faster than libc bsearch\n");
  return 0;
}
