/*
**  LICENSE: BSD
**  Author: CandyMi[https://github.com/candymi]
**
**  Benchmark: ccheap1 (value-type heap) vs std::priority_queue
**
**  Build:
**    g++ -std=c++11 -O2 -o bench_ccheap1 bench_ccheap1.cpp && ./bench_ccheap1
**
**  Build (4-ary / 8-ary):
**    g++ -std=c++11 -O2 -DCCHEAP1_ARITY=4 -o bench_ccheap1 bench_ccheap1.cpp && ./bench_ccheap1
*/
#include <stdio.h>
#include <stdint.h>
#include <queue>
#include <vector>
#include <chrono>
#include <algorithm>
#include <random>

#include "../include/ccheap1.h"

using clk = std::chrono::high_resolution_clock;
static double ms(clk::time_point s, clk::time_point e) {
  return std::chrono::duration<double, std::milli>(e - s).count();
}

static int64_t min_cmp(const ccheap1_node_t *a, const ccheap1_node_t *b) noexcept {
  return (int64_t)b->priority - (int64_t)a->priority;
}

struct stl_item { uint32_t key; uint32_t payload; };
struct stl_cmp  { bool operator()(const stl_item &a, const stl_item &b) const {
    return a.key > b.key;
}};

static void run(int N) {
  std::vector<uint32_t> keys(N);
  for (int i = 0; i < N; i++) keys[i] = (uint32_t)i;
  std::mt19937 rng(42);
  std::shuffle(keys.begin(), keys.end(), rng);

  std::vector<ccheap1_node_t> nodes(N);
  std::vector<stl_item> items(N);
  for (int i = 0; i < N; i++) {
    nodes[i].priority      = keys[i];
    items[i].key           = keys[i];
    items[i].payload       = keys[i];
  }

  ccheap1_t h;
  ccheap1_init(&h, min_cmp);
  auto t0 = clk::now();
  for (int i = 0; i < N; i++) ccheap1_push(&h, nodes[i]);
  auto t1 = clk::now();
  printf("  push:     ccheap1           %8.2f ms\n", ms(t0, t1));

  std::priority_queue<stl_item, std::vector<stl_item>, stl_cmp> pq;
  auto t2 = clk::now();
  for (int i = 0; i < N; i++) pq.push(items[i]);
  auto t3 = clk::now();
  printf("            std::priority_q   %8.2f ms\n", ms(t2, t3));
  printf("            ratio             %8.2fx\n\n", ms(t0, t1) / ms(t2, t3));

  t0 = clk::now();
  for (int i = 0; i < N; i++) {
    ccheap1_node_t out;
    if (ccheap1_pop(&h, &out) != 0) break;
    volatile uint64_t v = out.priority;
    (void)v;
  }
  t1 = clk::now();
  printf("  pop:      ccheap1           %8.2f ms\n", ms(t0, t1));

  t2 = clk::now();
  for (int i = 0; i < N; i++) pq.pop();
  t3 = clk::now();
  printf("            std::priority_q   %8.2f ms\n", ms(t2, t3));
  printf("            ratio             %8.2fx\n\n", ms(t0, t1) / ms(t2, t3));

  ccheap1_destroy(&h);
}

int main() {
  enum { N = 200000 };
  printf("=== ccheap1 (value-type, function pointer) ===\n");
#ifdef CCHEAP1_ARITY
  printf("    arity = %d\n", CCHEAP1_ARITY);
#else
  printf("    arity = 2 (default)\n");
#endif
  printf("    %d elements\n\n", N);
  run(N);
  return 0;
}
