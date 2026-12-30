/* The planner in Erydan (tooling/erydan/plan.ery) against a reference of its
   own: over many small graphs, the closure of the goals, an order in which
   each action follows all that it needs, the cycles, what a change can reach
   and why an action is stale. */
#include "plan_part.h"
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define REQUIRE(x)                                                             \
  do {                                                                         \
    if (!(x)) {                                                                \
      fprintf(stderr, "failed line %d, graph %u: %s\n", __LINE__, graph, #x);  \
      exit(1);                                                                 \
    }                                                                          \
  } while (0)
#define ASK(result, name, ...) REQUIRE(!ery_##name(__VA_ARGS__, &(result)).code)

enum { MOST = 40, EDGES = MOST * MOST };
static unsigned graph, cycles, orders;
static uint32_t seed = 1;
static uint32_t roll(uint32_t below) {
  seed = seed * 1103515245u + 12345u;
  return (seed >> 8) % below;
}

typedef struct {
  uint32_t n, start[MOST + 1], deps[EDGES], goals[MOST], ngoals;
  bool need[MOST][MOST]; /* directly, then in the end */
} Graph;

static uint64_t ordered(Graph *g, uint32_t *order) {
  uint32_t mark[MOST] = {0}, stack[MOST], cursor[MOST];
  uint64_t count = 0;
  ASK(count, plan_order, g->start, g->n + 1, g->deps, g->start[g->n], g->goals,
      g->ngoals, mark, g->n, stack, g->n, cursor, g->n, order, g->n);
  return count;
}

static void one(uint32_t n, uint32_t density, bool acyclic) {
  static Graph g;
  memset(&g, 0, sizeof g);
  g.n = n;
  uint32_t edges = 0;
  for (uint32_t k = 0; k < n; k++) {
    g.start[k] = edges;
    for (uint32_t j = 0; j < (acyclic ? k : n); j++)
      if (roll(100) < density) {
        g.need[k][j] = true;
        g.deps[edges++] = j;
      }
  }
  g.start[n] = edges;
  g.ngoals = roll(n) + 1;
  for (uint32_t k = 0; k < g.ngoals; k++)
    g.goals[k] = roll(n);
  /* Warshall: what each needs in the end. */
  bool all[MOST][MOST];
  memcpy(all, g.need, sizeof all);
  for (uint32_t m = 0; m < n; m++)
    for (uint32_t i = 0; i < n; i++)
      for (uint32_t j = 0; j < n; j++)
        all[i][j] |= all[i][m] && all[m][j];
  bool wanted[MOST] = {false}, circle = false;
  for (uint32_t k = 0; k < g.ngoals; k++) {
    wanted[g.goals[k]] = true;
    for (uint32_t j = 0; j < n; j++)
      wanted[j] |= all[g.goals[k]][j];
  }
  uint32_t expected = 0;
  for (uint32_t k = 0; k < n; k++) {
    expected += wanted[k];
    circle |= wanted[k] && all[k][k];
  }
  uint32_t order[MOST];
  const uint64_t count = ordered(&g, order);
  if (circle) {
    REQUIRE(count > n && count <= 2 * n);
    const uint32_t on = (uint32_t)count - n - 1;
    REQUIRE(wanted[on] && all[on][on]);
    cycles++;
    return;
  }
  REQUIRE(count == expected);
  bool done[MOST] = {false};
  for (uint64_t k = 0; k < count; k++) {
    REQUIRE(order[k] < n && wanted[order[k]] && !done[order[k]]);
    for (uint32_t j = 0; j < n; j++)
      REQUIRE(!g.need[order[k]][j] || done[j]);
    done[order[k]] = true;
  }
  orders++;
  uint32_t dirty[MOST], first[MOST], marked = 0;
  for (uint32_t k = 0; k < n; k++)
    dirty[k] = first[k] = wanted[k] && !roll(4);
  uint64_t reach = 0;
  ASK(reach, plan_reach, g.start, n + 1, g.deps, edges, order, count, dirty, n);
  for (uint32_t k = 0; k < n; k++) {
    bool below = false;
    for (uint32_t j = 0; j < n; j++)
      below |= wanted[k] && all[k][j] && first[j];
    REQUIRE(dirty[k] == (first[k] ? 1u : below ? 2u : 0u));
    marked += dirty[k] != 0;
  }
  REQUIRE(reach == marked);
}

static void invalid_rows(void) {
  uint32_t mark[2], stack[2], cursor[2], order[2];
  uint32_t goal[1] = {0}, far[1] = {2}, deps[1] = {1}, wild[1] = {7};
  uint32_t fine[3] = {0, 1, 1}, down[3] = {1, 0, 0}, past[3] = {0, 2, 2};
  uint64_t count;
  struct {
    uint32_t *start, *deps, *goals;
    size_t starts, room;
  } const bad[] = {{fine, deps, far, 3, 2},  {fine, wild, goal, 3, 2},
                   {down, deps, goal, 3, 2}, {past, deps, goal, 3, 2},
                   {fine, deps, goal, 2, 2}, {fine, deps, goal, 3, 1}};
  for (unsigned k = 0; k < sizeof bad / sizeof *bad; k++) {
    memset(mark, 0, sizeof mark);
    ASK(count, plan_order, bad[k].start, bad[k].starts, bad[k].deps, 1,
        bad[k].goals, 1, mark, 2, stack, bad[k].room, cursor, 2, order, 2);
    REQUIRE(count == 5);
  }
  /* The empty graph has nothing to do. */
  uint32_t none[1] = {0};
  ASK(count, plan_order, none, 1, deps, 0, goal, 0, mark, 0, stack, 0, cursor,
      0, order, 0);
  REQUIRE(count == 0);
}

static void verdicts(void) {
  /* A rule, two inputs and one product. */
  uint64_t then[16], now[16], reason;
  for (unsigned k = 0; k < 16; k++)
    then[k] = now[k] = k + 1;
#define VERDICT(a, b, outputs, expected)                                       \
  do {                                                                         \
    ASK(reason, plan_stale, then, a, now, b, outputs);                         \
    REQUIRE(reason == (expected));                                             \
  } while (0)
  VERDICT(16, 16, 1, 0);
  VERDICT(0, 16, 1, 1);
  VERDICT(12, 16, 1, 2);
  VERDICT(16, 16, 5, 2);
  for (unsigned k = 0; k < 16; k++) {
    now[k]++;
    VERDICT(16, 16, 1, k < 4 ? 2 : k < 12 ? 3 : 4);
    now[k]--;
  }
  /* A file that is not there is never what was recorded, even as zeros. */
  memset(then + 8, 0, 4 * sizeof *then);
  memset(now + 8, 0, 4 * sizeof *now);
  VERDICT(16, 16, 1, 3);
}

int main(void) {
  for (graph = 0; graph < 6000; graph++)
    one(1 + roll(MOST), 1 + roll(12), graph % 2 == 0);
  invalid_rows();
  verdicts();
  REQUIRE(cycles > 500 && orders > 3000);
  printf("%u orders, %u cycles\n", orders, cycles);
  return 0;
}
