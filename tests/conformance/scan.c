/* The scan for registers in Erydan against the one in C, over random intervals:
   the same place for every value. What both say is then held to rules that are
   written down here and not taken from either: a place is a register that was
   lent or the frame, two values that live at the same time have not the same
   register, and none that a call may change holds a value across one. Tables
   that no function has are refused. */
#include "backend/native/native.h"
/* The same name in both files: here the second has one of its own. */
#define scan scan_erydan
bool scan(Work *, const Registers *);
#include "backend/native/scan_part.c"
#undef scan
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define REQUIRE(x)                                                             \
  do {                                                                         \
    if (!(x)) {                                                                \
      fprintf(stderr, "failed line %d: %s\n", __LINE__, #x);                   \
      exit(1);                                                                 \
    }                                                                          \
  } while (0)
enum { VALUES = 900, CODE = 300, ENDS = 2 * CODE + 3 };
static uint32_t from[VALUES], to[VALUES], weight[VALUES], near[VALUES],
    hint[VALUES], same[VALUES], next[VALUES], head[ENDS], calls[CODE + 1],
    left[VALUES], right[VALUES];
static unsigned char role[VALUES];
static Work w = {.from = from,
                 .to = to,
                 .weight = weight,
                 .near = near,
                 .hint = hint,
                 .same = same,
                 .next = next,
                 .head = head,
                 .calls = calls,
                 .role = role};
static uint64_t seed = 41;
static uint32_t below(uint32_t n) {
  seed = seed * UINT64_C(6364136223846793005) + 1442695040888963407u;
  return (uint32_t)(seed >> 33) % n;
}
static unsigned long spilled, across, liked, fitted;
static bool lent(const unsigned char *list, unsigned n, uint32_t reg) {
  return n && memchr(list, (int)reg, n);
}
/* Whether a call lies inside the interval: one whose reads come after the value
   is there, and whose writes come before its last read. */
static bool spans(uint32_t v) {
  for (uint32_t k = 0; k < w.instructions; k++)
    if (calls[k + 1] != calls[k] && from[v] < 2 * k + 3 && to[v] > 2 * k + 2)
      return true;
  return false;
}
static void rules(const Registers *r) {
  static uint32_t held[MACHINE][ENDS];
  memset(held, 0, sizeof held);
  for (uint32_t v = 0; v < w.values; v++) {
    const uint32_t p = left[v];
    if (role[v] != ROLE_PLACE) {
      REQUIRE(!p);
      continue;
    }
    if (p == PLACE_FRAME) {
      spilled++;
      continue;
    }
    REQUIRE(p >= PLACE_REG && p < PLACE_REG + MACHINE);
    const uint32_t reg = p - PLACE_REG;
    const bool kept = lent(r->kept, r->nkept, reg);
    REQUIRE(kept || lent(r->scratch, r->nscratch, reg));
    if (spans(v)) {
      across++;
      REQUIRE(kept);
    }
    for (uint32_t at = from[v]; at <= to[v]; at++) {
      REQUIRE(!held[reg][at]);
      held[reg][at] = v + 1;
    }
    liked += hint[v] == reg + 1;
    fitted++;
  }
}
static void tables(unsigned round) {
  const uint32_t most = round % 7 ? 60 : VALUES;
  w.values = 1 + below(most);
  w.instructions = 1 + below(round % 5 ? 40 : CODE);
  const uint32_t last = 2 * w.instructions + 2, often = 2 + below(12),
                 life = 1 + below(last);
  calls[0] = 0;
  for (uint32_t k = 0; k < w.instructions; k++)
    calls[k + 1] = calls[k] + !below(often);
  for (uint32_t v = 0; v < w.values; v++) {
    role[v] = (unsigned char)(below(5) ? ROLE_PLACE : below(ROLE_TURNED + 1));
    same[v] = below(w.values);
    from[v] = 1 + below(last);
    to[v] = from[v] + below(life);
    to[v] = to[v] > last ? last : to[v];
    weight[v] = below(8) ? below(40) : UINT32_MAX - below(3);
    near[v] = below(3) ? 0 : 1 + below(w.values);
    hint[v] = below(3) ? 0 : 1 + below(MACHINE);
  }
  memset(head, 0xff, sizeof head);
  for (uint32_t v = w.values; v-- > 0;)
    if (role[v] == ROLE_PLACE) {
      next[v] = head[from[v]];
      head[from[v]] = v;
    }
}
static uint64_t asks(const unsigned char *list, size_t n, const uint32_t *row,
                     size_t rows, size_t held, size_t places) {
  static uint32_t holds[HELD + 1], place[4];
  static const uint32_t none[3];
  uint64_t done = 0;
  memset(holds, 0, sizeof holds);
  memset(place, 0, sizeof place);
  ASK(done, registers_scan, list, n, row, rows, none, 3, holds, held, place,
      places);
  for (unsigned k = 0; done == rows + 1 && k < 4; k++)
    REQUIRE(!place[k]);
  return done;
}
static void refuses(void) {
  static const unsigned char list[] = {1, 1, 0, 3}, far[] = {1, 1, 0, MACHINE},
                             short_[] = {2, 1, 0, 3};
  static const uint32_t good[ROW] = {3, 1, 6, 1, 4, 27};
  REQUIRE(asks(list, 4, good, ROW, HELD, 4) == ROW);
  REQUIRE(asks(list, 4, good, 0, HELD, 4) == 0);
  REQUIRE(asks(list, 1, good, ROW, HELD, 4) == ROW + 1);
  REQUIRE(asks(far, 4, good, ROW, HELD, 4) == ROW + 1);
  REQUIRE(asks(short_, 4, good, ROW, HELD, 4) == ROW + 1);
  REQUIRE(asks(list, 4, good, ROW - 1, HELD, 4) == ROW);
  REQUIRE(asks(list, 4, good, ROW, HELD - 1, 4) == ROW + 1);
  REQUIRE(asks(list, 4, good, ROW, HELD + 1, 4) == ROW + 1);
  REQUIRE(asks(list, 4, good, ROW, HELD, 3) == ROW + 1);
  static const uint32_t bad[][ROW] = {
      {4, 1, 6, 1, 0, 0},
      {0, 3, 2, 1, 0, 0},
      {0, 1, 7, 1, 0, 0},
      {0, 1, 6, 1, 5, 0}};
  for (unsigned k = 0; k < sizeof bad / sizeof *bad; k++)
    REQUIRE(asks(list, 4, bad[k], ROW, HELD, 4) == ROW + 1);
}
int main(void) {
  static const unsigned char a[] = {5, 0, 26}, b[] = {7, 3, 19};
  static const Registers few = {a, b, a, 2, 1, 0, 0},
                         one = {a, b, a, 0, 1, 0, 0},
                         none = {a, b, a, 3, 0, 0, 0};
  const Registers *const of[] = {&x64_registers,   &x64_fewer_registers,
                                 &arm64_registers, &arm64_fewer_registers,
                                 &few,             &one,
                                 &none};
  refuses();
  for (unsigned round = 0; round < 40000; round++) {
    const Registers *r = of[round % (sizeof of / sizeof *of)];
    tables(round);
    memset(left, 0, sizeof left);
    memset(right, 0, sizeof right);
    w.place = left;
    REQUIRE(scan(&w, r));
    w.place = right;
    REQUIRE(scan_erydan(&w, r));
    REQUIRE(!memcmp(left, right, sizeof left));
    rules(r);
  }
  REQUIRE(spilled > 10000 && across > 10000);
  REQUIRE(liked > 10000 && fitted > 100000);
  return 0;
}
