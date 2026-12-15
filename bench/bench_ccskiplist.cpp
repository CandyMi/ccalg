/*
**  LICENSE: BSD
**  Author: CandyMi[https://github.com/candymi]
**
**  Benchmark: ccskiplist vs ccmap vs cctreap vs std::map
**  Build:  g++ -std=c++11 -O2 -o bench_ccskiplist bench_ccskiplist.cpp && ./bench_ccskiplist
*/
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <map>
#include <chrono>
#include <vector>
#include <stddef.h>

#ifdef BENCH_SKIP_MACRO
static int64_t skip_cmp_void(const void *a, const void *b) noexcept;
#define CCSKIPLIST_COMPARE(a, b) skip_cmp_void((a), (b))
#endif

#include "../include/ccmap.h"
#include "../include/cctreap.h"
#include "../include/ccskiplist.h"

/* ── entries ──────────────────────────────────────────────────────────── */
struct map_entry { int key; ccmap_node_t node; };
struct treap_entry { int key; cctreap_node_t node; };
struct skip_entry { int key; ccskiplist_node_t node; };
struct stl_entry { int key; };
struct stl_cmp {
  bool operator()(const stl_entry *a, const stl_entry *b) const {
    return a->key < b->key;
  }
};

static map_entry *me(const ccmap_node_t *n) {
  return CCMAP_CONTAINER(n, map_entry, node);
}
static treap_entry *te(const cctreap_node_t *n) {
  return CCTREAP_CONTAINER(n, treap_entry, node);
}
static skip_entry *se(const ccskiplist_node_t *n) {
  return CCSKIPLIST_CONTAINER(n, skip_entry, node);
}
#ifndef BENCH_SKIP_MACRO
struct skip_entry_after {
  ccskiplist_node_t node;
  int key;
};
static skip_entry_after *sea(const ccskiplist_node_t *n) {
  return CCSKIPLIST_CONTAINER(n, skip_entry_after, node);
}
static int64_t skip_cmp_after(const ccskiplist_node_t *a,
                              const ccskiplist_node_t *b) noexcept {
  return (int64_t)sea(a)->key - (int64_t)sea(b)->key;
}
#endif

static int64_t map_cmp(const ccmap_node_t *a, const ccmap_node_t *b) noexcept {
  return (int64_t)me(a)->key - (int64_t)me(b)->key;
}
static int64_t treap_cmp(const cctreap_node_t *a, const cctreap_node_t *b) noexcept {
  return (int64_t)te(a)->key - (int64_t)te(b)->key;
}
static int64_t skip_cmp(const ccskiplist_node_t *a, const ccskiplist_node_t *b) noexcept {
  return (int64_t)se(a)->key - (int64_t)se(b)->key;
}
#ifdef BENCH_SKIP_MACRO
static int64_t skip_cmp_void(const void *a, const void *b) noexcept {
  return skip_cmp((const ccskiplist_node_t *)a, (const ccskiplist_node_t *)b);
}
#endif

/* ── counting comparators (untimed comparison-count pass) ─────────────── */
static uint64_t g_cmp_count;
static int64_t map_cmp_count(const ccmap_node_t *a, const ccmap_node_t *b) noexcept {
  g_cmp_count++;
  return map_cmp(a, b);
}
static int64_t treap_cmp_count(const cctreap_node_t *a, const cctreap_node_t *b) noexcept {
  g_cmp_count++;
  return treap_cmp(a, b);
}
static int64_t skip_cmp_count(const ccskiplist_node_t *a, const ccskiplist_node_t *b) noexcept {
  g_cmp_count++;
  return skip_cmp(a, b);
}
struct stl_cmp_count {
  bool operator()(const stl_entry *a, const stl_entry *b) const {
    g_cmp_count++;
    return a->key < b->key;
  }
};

/* ── timer / stats ────────────────────────────────────────────────────── */
using clk = std::chrono::high_resolution_clock;
static double ms(clk::time_point s, clk::time_point e) {
  return std::chrono::duration<double, std::milli>(e - s).count();
}
static volatile long long sink;

/* one warm-up call + five timed calls, returns best (minimum) time */
template <typename F>
static double run_trials(F fn) {
  double t[5];
  double best;
  int i;
  fn();
  for (i = 0; i < 5; i++) t[i] = fn();
  best = t[0];
  for (i = 1; i < 5; i++) if (t[i] < best) best = t[i];
  return best;
}

/* interleaved A/B trials (warm-up + 7 alternating rounds), returns best of each */
template <typename F1, typename F2>
static void run_pair(F1 fa, F2 fb, double &ra, double &rb) {
  double best_a = 1e30, best_b = 1e30;
  int i;
  fa(); fb();
  for (i = 0; i < 7; i++) {
    double a, b;
    if (i & 1) {
      b = fb(); a = fa();
    } else {
      a = fa(); b = fb();
    }
    if (a < best_a) best_a = a;
    if (b < best_b) best_b = b;
  }
  ra = best_a;
  rb = best_b;
}

static void print_row(const char *name, const double r[4]) {
  printf("  %-18s %8.2f %9.2f %12.2f %10.2f\n",
         name, r[0], r[1], r[2], r[3]);
}

int main() {
  const int N = 100000;
  printf("=== ccskiplist benchmark  (N=%d, MAX_LEVEL=%d, P_SHIFT=%d) ===\n\n",
         N, CCSKIPLIST_MAX_LEVEL, CCSKIPLIST_P_SHIFT);

  printf("  layout (64-bit):\n");
  printf("\tccmap      node %3zu B   container %3zu B\n",
         sizeof(ccmap_node_t), sizeof(ccmap_t));
  printf("\tcctreap    node %3zu B   container %3zu B\n",
         sizeof(cctreap_node_t), sizeof(cctreap_t));
  printf("\tccskiplist node %3zu B   container %3zu B\n\n",
         sizeof(ccskiplist_node_t), sizeof(ccskiplist_t));

  std::vector<map_entry>   m_entries(N);
  std::vector<treap_entry> t_entries(N);
  std::vector<skip_entry>  s_entries(N);
  std::vector<stl_entry>   st_entries(N);
  std::vector<map_entry>   m_miss(N);
  std::vector<treap_entry> t_miss(N);
  std::vector<skip_entry>  s_miss(N);
  std::vector<stl_entry>   st_miss(N);
  int i;
  for (i = 0; i < N; i++) {
    m_entries[i].key = i; t_entries[i].key = i;
    s_entries[i].key = i; st_entries[i].key = i;
    m_miss[i].key = N + i; t_miss[i].key = N + i;
    s_miss[i].key = N + i; st_miss[i].key = N + i;
  }

  std::vector<int> perm(N);
  for (i = 0; i < N; i++) perm[i] = i;
  {
    uint64_t r = 0xCAFEBABEDEADBEEFULL;
    for (i = N - 1; i > 0; i--) {
      r = r * 6364136223846793005ULL + 1442695040888963407ULL;
      int j = (int)(r % (uint64_t)(i + 1));
      int tmp = perm[i]; perm[i] = perm[j]; perm[j] = tmp;
    }
  }

  const uint64_t seed = 0x123456789ABCDEFULL;
  double row[4];

  printf("  best ms (1 warm-up + 5 timed trials), ratio to ccmap:\n");
  printf("  %-18s %8s %9s %12s %10s\n",
         "operation", "ccmap", "cctreap", "ccskiplist", "stl::map");

  /* ── ascending insert ─────────────────────────────────────────────── */
  row[0] = run_trials([&]() -> double {
    ccmap_t cm; ccmap_init(&cm, map_cmp);
    auto t0 = clk::now();
    for (int k = 0; k < N; k++) ccmap_insert(&cm, &m_entries[k].node, NULL);
    auto t1 = clk::now();
    return ms(t0, t1);
  });
  row[1] = run_trials([&]() -> double {
    cctreap_t ct; cctreap_init(&ct, treap_cmp);
    auto t0 = clk::now();
    for (int k = 0; k < N; k++) cctreap_insert(&ct, &t_entries[k].node, NULL);
    auto t1 = clk::now();
    return ms(t0, t1);
  });
  row[2] = run_trials([&]() -> double {
    ccskiplist_t cs; ccskiplist_init_seed(&cs, skip_cmp, seed);
    auto t0 = clk::now();
    for (int k = 0; k < N; k++) ccskiplist_insert(&cs, &s_entries[k].node, NULL);
    auto t1 = clk::now();
    return ms(t0, t1);
  });
  row[3] = run_trials([&]() -> double {
    std::map<stl_entry*, int, stl_cmp> sm;
    auto t0 = clk::now();
    for (int k = 0; k < N; k++) sm[&st_entries[k]] = k;
    auto t1 = clk::now();
    return ms(t0, t1);
  });
  print_row("ascending insert", row);
  {
    double base = row[0];
    printf("  %-18s %8.2f %9.2f %12.2f %10.2f\n", "  (ratio)",
           row[0] / base, row[1] / base, row[2] / base, row[3] / base);
  }

  /* ── descending insert ────────────────────────────────────────────── */
  row[0] = run_trials([&]() -> double {
    ccmap_t cm; ccmap_init(&cm, map_cmp);
    auto t0 = clk::now();
    for (int k = N - 1; k >= 0; k--) ccmap_insert(&cm, &m_entries[k].node, NULL);
    auto t1 = clk::now();
    return ms(t0, t1);
  });
  row[1] = run_trials([&]() -> double {
    cctreap_t ct; cctreap_init(&ct, treap_cmp);
    auto t0 = clk::now();
    for (int k = N - 1; k >= 0; k--) cctreap_insert(&ct, &t_entries[k].node, NULL);
    auto t1 = clk::now();
    return ms(t0, t1);
  });
  row[2] = run_trials([&]() -> double {
    ccskiplist_t cs; ccskiplist_init_seed(&cs, skip_cmp, seed);
    auto t0 = clk::now();
    for (int k = N - 1; k >= 0; k--) ccskiplist_insert(&cs, &s_entries[k].node, NULL);
    auto t1 = clk::now();
    return ms(t0, t1);
  });
  row[3] = run_trials([&]() -> double {
    std::map<stl_entry*, int, stl_cmp> sm;
    auto t0 = clk::now();
    for (int k = N - 1; k >= 0; k--) sm[&st_entries[k]] = k;
    auto t1 = clk::now();
    return ms(t0, t1);
  });
  print_row("descending insert", row);
  {
    double base = row[0];
    printf("  %-18s %8.2f %9.2f %12.2f %10.2f\n", "  (ratio)",
           row[0] / base, row[1] / base, row[2] / base, row[3] / base);
  }

  /* ── random insert ────────────────────────────────────────────────── */
  row[0] = run_trials([&]() -> double {
    ccmap_t cm; ccmap_init(&cm, map_cmp);
    auto t0 = clk::now();
    for (int k = 0; k < N; k++) ccmap_insert(&cm, &m_entries[perm[k]].node, NULL);
    auto t1 = clk::now();
    return ms(t0, t1);
  });
  row[1] = run_trials([&]() -> double {
    cctreap_t ct; cctreap_init(&ct, treap_cmp);
    auto t0 = clk::now();
    for (int k = 0; k < N; k++) cctreap_insert(&ct, &t_entries[perm[k]].node, NULL);
    auto t1 = clk::now();
    return ms(t0, t1);
  });
  row[2] = run_trials([&]() -> double {
    ccskiplist_t cs; ccskiplist_init_seed(&cs, skip_cmp, seed);
    auto t0 = clk::now();
    for (int k = 0; k < N; k++) ccskiplist_insert(&cs, &s_entries[perm[k]].node, NULL);
    auto t1 = clk::now();
    return ms(t0, t1);
  });
  row[3] = run_trials([&]() -> double {
    std::map<stl_entry*, int, stl_cmp> sm;
    auto t0 = clk::now();
    for (int k = 0; k < N; k++) sm[&st_entries[perm[k]]] = k;
    auto t1 = clk::now();
    return ms(t0, t1);
  });
  print_row("random insert", row);
  {
    double base = row[0];
    printf("  %-18s %8.2f %9.2f %12.2f %10.2f\n", "  (ratio)",
           row[0] / base, row[1] / base, row[2] / base, row[3] / base);
  }

  /* ── find hit ─────────────────────────────────────────────────────── */
  row[0] = run_trials([&]() -> double {
    ccmap_t cm; ccmap_init(&cm, map_cmp);
    for (int k = 0; k < N; k++) ccmap_insert(&cm, &m_entries[k].node, NULL);
    sink = 0;
    auto t0 = clk::now();
    for (int k = 0; k < N; k++)
      sink += (long long)(uintptr_t)ccmap_find(&cm, &m_entries[perm[k]].node);
    auto t1 = clk::now();
    return ms(t0, t1);
  });
  row[1] = run_trials([&]() -> double {
    cctreap_t ct; cctreap_init(&ct, treap_cmp);
    for (int k = 0; k < N; k++) cctreap_insert(&ct, &t_entries[k].node, NULL);
    sink = 0;
    auto t0 = clk::now();
    for (int k = 0; k < N; k++)
      sink += (long long)(uintptr_t)cctreap_find(&ct, &t_entries[perm[k]].node);
    auto t1 = clk::now();
    return ms(t0, t1);
  });
  row[2] = run_trials([&]() -> double {
    ccskiplist_t cs; ccskiplist_init_seed(&cs, skip_cmp, seed);
    for (int k = 0; k < N; k++) ccskiplist_insert(&cs, &s_entries[k].node, NULL);
    sink = 0;
    auto t0 = clk::now();
    for (int k = 0; k < N; k++)
      sink += (long long)(uintptr_t)ccskiplist_find(&cs, &s_entries[perm[k]].node);
    auto t1 = clk::now();
    return ms(t0, t1);
  });
  row[3] = run_trials([&]() -> double {
    std::map<stl_entry*, int, stl_cmp> sm;
    for (int k = 0; k < N; k++) sm[&st_entries[k]] = k;
    sink = 0;
    auto t0 = clk::now();
    for (int k = 0; k < N; k++) {
      auto it = sm.find(&st_entries[perm[k]]);
      sink += (long long)(uintptr_t)&*it;
    }
    auto t1 = clk::now();
    return ms(t0, t1);
  });
  print_row("find hit", row);
  {
    double base = row[0];
    printf("  %-18s %8.2f %9.2f %12.2f %10.2f\n", "  (ratio)",
           row[0] / base, row[1] / base, row[2] / base, row[3] / base);
  }

  /* ── find miss (out of range) ─────────────────────────────────────── */
  row[0] = run_trials([&]() -> double {
    ccmap_t cm; ccmap_init(&cm, map_cmp);
    for (int k = 0; k < N; k++) ccmap_insert(&cm, &m_entries[k].node, NULL);
    sink = 0;
    auto t0 = clk::now();
    for (int k = 0; k < N; k++)
      sink += (long long)(uintptr_t)ccmap_find(&cm, &m_miss[k].node);
    auto t1 = clk::now();
    return ms(t0, t1);
  });
  row[1] = run_trials([&]() -> double {
    cctreap_t ct; cctreap_init(&ct, treap_cmp);
    for (int k = 0; k < N; k++) cctreap_insert(&ct, &t_entries[k].node, NULL);
    sink = 0;
    auto t0 = clk::now();
    for (int k = 0; k < N; k++)
      sink += (long long)(uintptr_t)cctreap_find(&ct, &t_miss[k].node);
    auto t1 = clk::now();
    return ms(t0, t1);
  });
  row[2] = run_trials([&]() -> double {
    ccskiplist_t cs; ccskiplist_init_seed(&cs, skip_cmp, seed);
    for (int k = 0; k < N; k++) ccskiplist_insert(&cs, &s_entries[k].node, NULL);
    sink = 0;
    auto t0 = clk::now();
    for (int k = 0; k < N; k++)
      sink += (long long)(uintptr_t)ccskiplist_find(&cs, &s_miss[k].node);
    auto t1 = clk::now();
    return ms(t0, t1);
  });
  row[3] = run_trials([&]() -> double {
    std::map<stl_entry*, int, stl_cmp> sm;
    for (int k = 0; k < N; k++) sm[&st_entries[k]] = k;
    sink = 0;
    auto t0 = clk::now();
    for (int k = 0; k < N; k++) {
      auto it = sm.find(&st_miss[k]);
      sink += (long long)(uintptr_t)&*it;
    }
    auto t1 = clk::now();
    return ms(t0, t1);
  });
  print_row("find miss (out)", row);
  {
    double base = row[0];
    printf("  %-18s %8.2f %9.2f %12.2f %10.2f\n", "  (ratio)",
           row[0] / base, row[1] / base, row[2] / base, row[3] / base);
  }

  /* ── traversal ────────────────────────────────────────────────────── */
  row[0] = run_trials([&]() -> double {
    ccmap_t cm; ccmap_init(&cm, map_cmp);
    for (int k = 0; k < N; k++) ccmap_insert(&cm, &m_entries[k].node, NULL);
    sink = 0;
    auto t0 = clk::now();
    for (ccmap_node_t *n = ccmap_begin(&cm); n != ccmap_end(&cm); n = ccmap_next(n))
      sink += me(n)->key;
    auto t1 = clk::now();
    return ms(t0, t1);
  });
  row[1] = run_trials([&]() -> double {
    cctreap_t ct; cctreap_init(&ct, treap_cmp);
    for (int k = 0; k < N; k++) cctreap_insert(&ct, &t_entries[k].node, NULL);
    sink = 0;
    auto t0 = clk::now();
    for (cctreap_node_t *n = cctreap_begin(&ct); n != cctreap_end(&ct); n = cctreap_next(n))
      sink += te(n)->key;
    auto t1 = clk::now();
    return ms(t0, t1);
  });
  row[2] = run_trials([&]() -> double {
    ccskiplist_t cs; ccskiplist_init_seed(&cs, skip_cmp, seed);
    for (int k = 0; k < N; k++) ccskiplist_insert(&cs, &s_entries[k].node, NULL);
    sink = 0;
    auto t0 = clk::now();
    for (ccskiplist_node_t *n = ccskiplist_begin(&cs); n != ccskiplist_end(&cs); n = ccskiplist_next(n))
      sink += se(n)->key;
    auto t1 = clk::now();
    return ms(t0, t1);
  });
  row[3] = run_trials([&]() -> double {
    std::map<stl_entry*, int, stl_cmp> sm;
    for (int k = 0; k < N; k++) sm[&st_entries[k]] = k;
    sink = 0;
    auto t0 = clk::now();
    for (auto &kv : sm) sink += kv.second;
    auto t1 = clk::now();
    return ms(t0, t1);
  });
  print_row("traversal", row);
  {
    double base = row[0];
    printf("  %-18s %8.2f %9.2f %12.2f %10.2f\n", "  (ratio)",
           row[0] / base, row[1] / base, row[2] / base, row[3] / base);
  }

  /* ── erase all (random order) ─────────────────────────────────────── */
  row[0] = run_trials([&]() -> double {
    ccmap_t cm; ccmap_init(&cm, map_cmp);
    for (int k = 0; k < N; k++) ccmap_insert(&cm, &m_entries[perm[k]].node, NULL);
    auto t0 = clk::now();
    for (int k = 0; k < N; k++) ccmap_erase(&cm, &m_entries[perm[k]].node);
    auto t1 = clk::now();
    return ms(t0, t1);
  });
  row[1] = run_trials([&]() -> double {
    cctreap_t ct; cctreap_init(&ct, treap_cmp);
    for (int k = 0; k < N; k++) cctreap_insert(&ct, &t_entries[perm[k]].node, NULL);
    auto t0 = clk::now();
    for (int k = 0; k < N; k++) cctreap_erase(&ct, &t_entries[perm[k]].node);
    auto t1 = clk::now();
    return ms(t0, t1);
  });
  row[2] = run_trials([&]() -> double {
    ccskiplist_t cs; ccskiplist_init_seed(&cs, skip_cmp, seed);
    for (int k = 0; k < N; k++) ccskiplist_insert(&cs, &s_entries[perm[k]].node, NULL);
    auto t0 = clk::now();
    for (int k = 0; k < N; k++) ccskiplist_erase(&cs, &s_entries[perm[k]].node);
    auto t1 = clk::now();
    return ms(t0, t1);
  });
  row[3] = run_trials([&]() -> double {
    std::map<stl_entry*, int, stl_cmp> sm;
    for (int k = 0; k < N; k++) sm[&st_entries[k]] = k;
    auto t0 = clk::now();
    for (int k = 0; k < N; k++) sm.erase(&st_entries[perm[k]]);
    auto t1 = clk::now();
    return ms(t0, t1);
  });
  print_row("erase all", row);
  {
    double base = row[0];
    printf("  %-18s %8.2f %9.2f %12.2f %10.2f\n", "  (ratio)",
           row[0] / base, row[1] / base, row[2] / base, row[3] / base);
  }

  /* ── lower_bound (api only on skiplist / stl::map) ────────────────── */
  {
    double sl = run_trials([&]() -> double {
      ccskiplist_t cs; ccskiplist_init_seed(&cs, skip_cmp, seed);
      for (int k = 0; k < N; k++) ccskiplist_insert(&cs, &s_entries[k].node, NULL);
      std::vector<skip_entry> probes(N);
      for (int k = 0; k < N; k++) probes[k].key = perm[k] * 2;
      sink = 0;
      auto t0 = clk::now();
      for (int k = 0; k < N; k++)
        sink += (long long)(uintptr_t)ccskiplist_lower_bound(&cs, &probes[k].node);
      auto t1 = clk::now();
      return ms(t0, t1);
    });
    double sm = run_trials([&]() -> double {
      std::map<stl_entry*, int, stl_cmp> m;
      for (int k = 0; k < N; k++) m[&st_entries[k]] = k;
      std::vector<stl_entry> probes(N);
      for (int k = 0; k < N; k++) probes[k].key = perm[k] * 2;
      sink = 0;
      auto t0 = clk::now();
      for (int k = 0; k < N; k++) {
        auto it = m.lower_bound(&probes[k]);
        sink += (long long)(uintptr_t)&*it;
      }
      auto t1 = clk::now();
      return ms(t0, t1);
    });
    printf("  %-18s %8s %9s %12.2f %10.2f\n", "lower_bound", "-", "-", sl, sm);
  }

  /* ── comparison counts per op (untimed) ───────────────────────────── */
  {
    ccmap_t cm; ccmap_init(&cm, map_cmp_count);
    cctreap_t ct; cctreap_init(&ct, treap_cmp_count);
    ccskiplist_t cs; ccskiplist_init_seed(&cs, skip_cmp_count, seed);
    std::map<stl_entry*, int, stl_cmp_count> sm;
    for (i = 0; i < N; i++) {
      ccmap_insert(&cm, &m_entries[i].node, NULL);
      cctreap_insert(&ct, &t_entries[i].node, NULL);
      ccskiplist_insert(&cs, &s_entries[i].node, NULL);
      sm[&st_entries[i]] = i;
    }

    printf("\n  avg comparator calls per op (N=%d):\n", N);
    g_cmp_count = 0;
    for (i = 0; i < N; i++) ccmap_find(&cm, &m_entries[perm[i]].node);
    double ch = (double)g_cmp_count / N;
    g_cmp_count = 0;
    for (i = 0; i < N; i++) cctreap_find(&ct, &t_entries[perm[i]].node);
    double th = (double)g_cmp_count / N;
    g_cmp_count = 0;
    for (i = 0; i < N; i++) ccskiplist_find(&cs, &s_entries[perm[i]].node);
    double sh = (double)g_cmp_count / N;
    g_cmp_count = 0;
    for (i = 0; i < N; i++) sm.find(&st_entries[perm[i]]);
    double mh = (double)g_cmp_count / N;
    printf("  %-18s %8.2f %9.2f %12.2f %10.2f\n", "find hit", ch, th, sh, mh);

    g_cmp_count = 0;
    for (i = 0; i < N; i++) ccmap_find(&cm, &m_miss[i].node);
    double cm2 = (double)g_cmp_count / N;
    g_cmp_count = 0;
    for (i = 0; i < N; i++) cctreap_find(&ct, &t_miss[i].node);
    double tm2 = (double)g_cmp_count / N;
    g_cmp_count = 0;
    for (i = 0; i < N; i++) ccskiplist_find(&cs, &s_miss[i].node);
    double sm2 = (double)g_cmp_count / N;
    g_cmp_count = 0;
    for (i = 0; i < N; i++) sm.find(&st_miss[i]);
    double mm2 = (double)g_cmp_count / N;
    printf("  %-18s %8.2f %9.2f %12.2f %10.2f\n", "find miss (out)", cm2, tm2, sm2, mm2);
    printf("\t(ccskiplist height = %d)\n", ccskiplist_height(&cs));
  }

#ifndef BENCH_SKIP_MACRO
  /* ── key placement layout comparison (skiplist only) ──────────────── */
  {
    std::vector<skip_entry_after> s_after(N);
    for (i = 0; i < N; i++) s_after[i].key = i;

    double before[3], after[3];

    /* random insert */
    run_pair(
      [&]() -> double {
        ccskiplist_t cs; ccskiplist_init_seed(&cs, skip_cmp, seed);
        auto t0 = clk::now();
        for (int k = 0; k < N; k++) ccskiplist_insert(&cs, &s_entries[perm[k]].node, NULL);
        auto t1 = clk::now();
        return ms(t0, t1);
      },
      [&]() -> double {
        ccskiplist_t cs; ccskiplist_init_seed(&cs, skip_cmp_after, seed);
        auto t0 = clk::now();
        for (int k = 0; k < N; k++) ccskiplist_insert(&cs, &s_after[perm[k]].node, NULL);
        auto t1 = clk::now();
        return ms(t0, t1);
      },
      before[0], after[0]);

    /* find hit */
    run_pair(
      [&]() -> double {
        ccskiplist_t cs; ccskiplist_init_seed(&cs, skip_cmp, seed);
        for (int k = 0; k < N; k++) ccskiplist_insert(&cs, &s_entries[k].node, NULL);
        sink = 0;
        auto t0 = clk::now();
        for (int k = 0; k < N; k++)
          sink += (long long)(uintptr_t)ccskiplist_find(&cs, &s_entries[perm[k]].node);
        auto t1 = clk::now();
        return ms(t0, t1);
      },
      [&]() -> double {
        ccskiplist_t cs; ccskiplist_init_seed(&cs, skip_cmp_after, seed);
        for (int k = 0; k < N; k++) ccskiplist_insert(&cs, &s_after[k].node, NULL);
        sink = 0;
        auto t0 = clk::now();
        for (int k = 0; k < N; k++)
          sink += (long long)(uintptr_t)ccskiplist_find(&cs, &s_after[perm[k]].node);
        auto t1 = clk::now();
        return ms(t0, t1);
      },
      before[1], after[1]);

    /* traversal */
    run_pair(
      [&]() -> double {
        ccskiplist_t cs; ccskiplist_init_seed(&cs, skip_cmp, seed);
        for (int k = 0; k < N; k++) ccskiplist_insert(&cs, &s_entries[k].node, NULL);
        sink = 0;
        auto t0 = clk::now();
        for (ccskiplist_node_t *n = ccskiplist_begin(&cs); n != ccskiplist_end(&cs); n = ccskiplist_next(n))
          sink += se(n)->key;
        auto t1 = clk::now();
        return ms(t0, t1);
      },
      [&]() -> double {
        ccskiplist_t cs; ccskiplist_init_seed(&cs, skip_cmp_after, seed);
        for (int k = 0; k < N; k++) ccskiplist_insert(&cs, &s_after[k].node, NULL);
        sink = 0;
        auto t0 = clk::now();
        for (ccskiplist_node_t *n = ccskiplist_begin(&cs); n != ccskiplist_end(&cs); n = ccskiplist_next(n))
          sink += sea(n)->key;
        auto t1 = clk::now();
        return ms(t0, t1);
      },
      before[2], after[2]);

    printf("\n  key layout comparison (ccskiplist, MAX_LEVEL=%d, P_SHIFT=%d, interleaved A/B best-of-7):\n",
           CCSKIPLIST_MAX_LEVEL, CCSKIPLIST_P_SHIFT);
    printf("  %-16s %8s %10s %12s %9s %10s\n",
           "layout", "entry", "key_off", "random_ins", "find_hit", "traversal");
    printf("  %-16s %8zu %10zu %10.2fms %7.2fms %8.2fms\n",
           "key before node", sizeof(skip_entry), offsetof(skip_entry, key),
           before[0], before[1], before[2]);
    printf("  %-16s %8zu %10zu %10.2fms %7.2fms %8.2fms\n",
           "key after node", sizeof(skip_entry_after), offsetof(skip_entry_after, key),
           after[0], after[1], after[2]);
    printf("  %-16s %8s %10s %10.2fms %7.2fms %8.2fms\n",
           "delta (after/before)", "-", "-",
           after[0] / before[0], after[1] / before[1], after[2] / before[2]);
  }
#endif

  return 0;
}
