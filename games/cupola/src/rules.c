/* Cupola: the rules (rules.h). */
#include "rules.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/core.h"

static void cu_fail(const char *what) { CW_FATAL("cupola rules: %s", what); }

/* ── the grid ────────────────────────────────────────────────────────── */

static int8_t NB[CU_CELLS][8];
static uint8_t NBN[CU_CELLS];
static bool nb_ready;
static void nb_init(void) {
  if (nb_ready) return;
  for (int c = 0; c < CU_CELLS; c++) {
    int r = c / CU_N, q = c % CU_N, n = 0;
    for (int dr = -1; dr <= 1; dr++)
      for (int dq = -1; dq <= 1; dq++) {
        if (!dr && !dq) continue;
        int rr = r + dr, qq = q + dq;
        if (rr < 0 || rr >= CU_N || qq < 0 || qq >= CU_N) continue;
        NB[c][n++] = (int8_t)(rr * CU_N + qq);
      }
    NBN[c] = (uint8_t)n;
  }
  nb_ready = true;
}

bool cu_adjacent(int a, int b) {
  if (a < 0 || b < 0 || a == b) return false;
  int dr = abs(a / CU_N - b / CU_N), dq = abs(a % CU_N - b % CU_N);
  return dr <= 1 && dq <= 1;
}

int cu_builder_at(const cu_state *s, int cell, int *side) {
  for (int sd = 0; sd < s->nsides; sd++)
    for (int b = 0; b < 2; b++)
      if (s->at[sd][b] == cell) {
        if (side) *side = sd;
        return b;
      }
  return -1;
}
static bool occupied(const cu_state *s, int cell) { return cu_builder_at(s, cell, NULL) >= 0; }

/* the cell straight beyond `to` seen from `from`, -1 off the terrace */
static int beyond(int from, int to) {
  int r = to / CU_N + (to / CU_N - from / CU_N), q = to % CU_N + (to % CU_N - from % CU_N);
  if (r < 0 || r >= CU_N || q < 0 || q >= CU_N) return -1;
  return r * CU_N + q;
}

/* ── setup ───────────────────────────────────────────────────────────── */

void cu_init(cu_state *s, int players, const uint8_t *gifts, int first_seat) {
  nb_init();
  if (players < 2 || players > 4) cu_fail("players must be 2, 3 or 4");
  memset(s, 0, sizeof *s);
  s->players = (uint8_t)players;
  s->nsides = (uint8_t)(players == 3 ? 3 : 2);
  for (int sd = 0; sd < CU_MAX_SIDES; sd++) s->at[sd][0] = s->at[sd][1] = -1;
  for (int i = 0; i < CU_MAX_SEATS; i++) s->gift[i] = gifts && i < players ? gifts[i] : 0;
  s->alive = (uint8_t)((1u << s->nsides) - 1);
  s->first = (uint8_t)(first_seat % players);
  s->seat = s->first;
  s->phase = CU_PH_PLACE;
  s->mover = s->start_cell = s->first_build = s->blocker = -1;
}

static uint64_t mix64(uint64_t x) {
  x += 0x9e3779b97f4a7c15ull;
  x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ull;
  x = (x ^ (x >> 27)) * 0x94d049bb133111ebull;
  return x ^ (x >> 31);
}

void cu_deal_gifts(uint64_t seed, int players, uint8_t out[CU_MAX_SEATS]) {
  int pool[CU_GIFTS - 1];
  for (int i = 0; i < CU_GIFTS - 1; i++) pool[i] = i + 1;
  uint64_t x = seed ^ 0x6769667473ull;
  for (int i = CU_GIFTS - 2; i > 0; i--) { /* a seeded shuffle */
    x = mix64(x);
    int j = (int)(x % (uint64_t)(i + 1)), t = pool[i];
    pool[i] = pool[j], pool[j] = t;
  }
  for (int i = 0; i < CU_MAX_SEATS; i++) out[i] = i < players ? (uint8_t)pool[i] : 0;
}

/* ── moving ──────────────────────────────────────────────────────────── */

typedef struct { cu_move *out; int n, cap; } mlist;
static void push(mlist *l, cu_move m) {
  if (l->n >= l->cap) cu_fail("move list overflow");
  l->out[l->n++] = m;
}

/* may side step from `from` to `to`? 0 no, 1 an open space, 2 a swap (Tide), 3 a push (Surf) */
static int step_kind(const cu_state *s, int side, int gift, int from, int to, bool rivals_ok) {
  if (s->h[to] == CU_DOME) return 0;
  if (s->h[to] > s->h[from] + 1) return 0;
  if (s->h[to] > s->h[from] && (s->no_up || (s->up_blocked >> side & 1))) return 0;
  int os = -1, ob = cu_builder_at(s, to, &os);
  if (ob < 0) return 1;
  if (os == side || !rivals_ok) return 0;
  if (gift == CU_TIDE) return 2;
  if (gift == CU_SURF) {
    int b = beyond(from, to);
    if (b < 0 || s->h[b] == CU_DOME || occupied(s, b)) return 0;
    return 3;
  }
  return 0;
}

/* the step itself (and the rival it swaps or pushes); true when it wins */
static bool do_step(cu_state *s, int side, int b, int from, int to) {
  int os = -1, ob = cu_builder_at(s, to, &os);
  if (ob >= 0) {
    if (os == side) cu_fail("a step onto a builder of the same side");
    int g = s->gift[s->seat];
    if (g == CU_TIDE) s->at[os][ob] = (int8_t)from;
    else if (g == CU_SURF) {
      int bc = beyond(from, to);
      if (bc < 0) cu_fail("a push off the terrace");
      s->at[os][ob] = (int8_t)bc;
    } else cu_fail("a step onto a rival without the gift for it");
  }
  s->at[side][b] = (int8_t)to;
  if (s->h[to] > s->h[from]) s->moved_up = 1;
  if (s->h[from] == 2 && s->h[to] == 3) { s->win_how = CU_WIN_CLIMB; return true; }
  if (s->gift[s->seat] == CU_DIVER && s->h[from] - s->h[to] >= 2) { s->win_how = CU_WIN_DIVE; return true; }
  return false;
}

/* can the builder standing at `cell` build somewhere (the seat's gift taken into account)? */
static bool can_build_from(const cu_state *s, int cell) {
  for (int i = 0; i < NBN[cell]; i++) {
    int n = NB[cell][i];
    if (s->h[n] < CU_DOME && !occupied(s, n)) return true;
  }
  return s->gift[s->seat] == CU_KEEPER && s->h[cell] < 3;
}

static void gen_steps(const cu_state *s, mlist *l, bool second);
static bool can_build_from(const cu_state *s, int cell);

/* the steps of the seat to move in CU_PH_MOVE (and Rigger's builds first) */
static void gen_move(const cu_state *s, mlist *l) {
  int side = cu_side_of(s, s->seat), g = s->gift[s->seat];
  for (int b = 0; b < 2; b++) {
    int c = s->at[side][b];
    if (c < 0 || (s->mover >= 0 && b != s->mover)) continue;
    for (int i = 0; i < NBN[c]; i++) {
      int n = NB[c][i];
      if (!step_kind(s, side, g, c, n, true)) continue;
      cu_state t = *s;
      bool ok = do_step(&t, side, b, c, n) || can_build_from(&t, n);
      if (!ok && g == CU_GULL) { /* a second step may still reach a space to build from */
        t.mover = (int8_t)b, t.start_cell = (int8_t)c;
        cu_move tmp[CU_MAX_MOVES];
        mlist tl = { tmp, 0, CU_MAX_MOVES };
        gen_steps(&t, &tl, true);
        ok = tl.n > 0;
      }
      if (ok) push(l, cu_move_make(CU_MK_MOVE, b, c, n));
    }
  }
  if (g == CU_RIGGER && s->mover < 0) {
    for (int b = 0; b < 2; b++) {
      int c = s->at[side][b];
      if (c < 0) continue;
      for (int i = 0; i < NBN[c]; i++) {
        int n = NB[c][i];
        if (s->h[n] == CU_DOME || occupied(s, n)) continue;
        cu_state t = *s;
        t.h[n]++;
        t.no_up = 1;
        t.mover = (int8_t)b;
        cu_move tmp[CU_MAX_MOVES];
        mlist tl = { tmp, 0, CU_MAX_MOVES };
        gen_move(&t, &tl);
        if (tl.n > 0) push(l, cu_move_make(CU_MK_PREBUILD, b, c, n));
      }
    }
  }
}

/* Gull's second step (CU_PH_MOVE2): never back to where the builder started; a skip always */
static void gen_steps(const cu_state *s, mlist *l, bool second) {
  (void)second;
  int side = cu_side_of(s, s->seat), b = s->mover, c = s->at[side][b];
  for (int i = 0; i < NBN[c]; i++) {
    int n = NB[c][i];
    if (n == s->start_cell || !step_kind(s, side, CU_GULL, c, n, false)) continue;
    cu_state t = *s;
    if (do_step(&t, side, b, c, n) || can_build_from(&t, n)) push(l, cu_move_make(CU_MK_MOVE, b, c, n));
  }
}

static void gen_build(const cu_state *s, mlist *l) {
  int side = cu_side_of(s, s->seat), g = s->gift[s->seat], c = s->at[side][s->mover];
  for (int i = 0; i < NBN[c]; i++) {
    int n = NB[c][i];
    if (s->h[n] == CU_DOME || occupied(s, n)) continue;
    push(l, cu_move_make(CU_MK_BUILD, s->mover, c, n));
    if (g == CU_REEF && s->h[n] < 3) push(l, cu_move_make(CU_MK_DOME, s->mover, c, n));
  }
  if (g == CU_KEEPER && s->h[c] < 3) push(l, cu_move_make(CU_MK_BUILD, s->mover, c, c));
}

static void gen_build2(const cu_state *s, mlist *l) {
  int side = cu_side_of(s, s->seat), g = s->gift[s->seat], c = s->at[side][s->mover];
  if (g == CU_MASON) {
    int f = s->first_build;
    if (f >= 0 && s->h[f] < 3 && f != c) push(l, cu_move_make(CU_MK_BUILD, s->mover, c, f));
  } else if (g == CU_POTTER) {
    for (int i = 0; i < NBN[c]; i++) {
      int n = NB[c][i];
      if (n == s->first_build || s->h[n] == CU_DOME || occupied(s, n)) continue;
      push(l, cu_move_make(CU_MK_BUILD, s->mover, c, n));
    }
  }
  push(l, cu_move_make(CU_MK_SKIP, 0, CU_NO_CELL, CU_NO_CELL));
}

int cu_moves(const cu_state *s, cu_move *out, int cap) {
  nb_init();
  mlist l = { out, 0, cap };
  switch (s->phase) {
  case CU_PH_PLACE:
    for (int c = 0; c < CU_CELLS; c++)
      if (!occupied(s, c)) push(&l, cu_move_make(CU_MK_PLACE, 0, CU_NO_CELL, c));
    break;
  case CU_PH_MOVE: gen_move(s, &l); break;
  case CU_PH_MOVE2: {
    gen_steps(s, &l, true);
    int side = cu_side_of(s, s->seat);
    if (can_build_from(s, s->at[side][s->mover])) push(&l, cu_move_make(CU_MK_SKIP, 0, CU_NO_CELL, CU_NO_CELL));
    break;
  }
  case CU_PH_BUILD: gen_build(s, &l); break;
  case CU_PH_BUILD2: gen_build2(s, &l); break;
  default: break;
  }
  return l.n;
}

bool cu_is_legal(const cu_state *s, cu_move m) {
  cu_move list[CU_MAX_MOVES];
  int n = cu_moves(s, list, CU_MAX_MOVES);
  for (int i = 0; i < n; i++)
    if (list[i] == m) return true;
  return false;
}

/* ── turns ───────────────────────────────────────────────────────────── */

static int alive_count(const cu_state *s) {
  int n = 0;
  for (int sd = 0; sd < s->nsides; sd++) n += s->alive >> sd & 1;
  return n;
}
static int next_seat(const cu_state *s, int seat) {
  for (int k = 1; k <= s->players; k++) {
    int n = (seat + k) % s->players;
    if (s->alive >> cu_side_of(s, n) & 1) return n;
  }
  return seat;
}
static void finish(cu_state *s, int side, int how) {
  s->winner = (uint8_t)(side + 1);
  if (how) s->win_how = (uint8_t)how;
  s->phase = CU_PH_OVER;
}

/* a seat's turn begins: a side that cannot make a whole turn is out */
static void start_turn(cu_state *s, int seat) {
  for (int guard = 0; guard < 8; guard++) {
    s->seat = (uint8_t)seat;
    if (s->blocker == seat) s->up_blocked = 0, s->blocker = -1;
    s->phase = CU_PH_MOVE;
    s->mover = s->start_cell = s->first_build = -1;
    s->no_up = s->moved_up = 0;
    cu_move tmp[CU_MAX_MOVES];
    if (cu_moves(s, tmp, CU_MAX_MOVES) > 0) return;
    int side = cu_side_of(s, seat);
    s->alive &= (uint8_t)~(1u << side);
    s->at[side][0] = s->at[side][1] = -1;
    s->out_order++;
    if (s->blocker >= 0 && cu_side_of(s, s->blocker) == side) s->up_blocked = 0, s->blocker = -1;
    if (alive_count(s) == 1) {
      for (int sd = 0; sd < s->nsides; sd++)
        if (s->alive >> sd & 1) finish(s, sd, s->nsides == 2 ? CU_WIN_BLOCKED : CU_WIN_LAST);
      return;
    }
    seat = next_seat(s, seat);
  }
  cu_fail("no seat could start a turn");
}

static void end_turn(cu_state *s) {
  int side = cu_side_of(s, s->seat);
  if (s->gift[s->seat] == CU_SIROCCO && s->moved_up) {
    s->up_blocked = (uint8_t)(((1u << s->nsides) - 1) & ~(1u << side));
    s->blocker = (int8_t)s->seat;
  }
  s->turns++;
  start_turn(s, next_seat(s, s->seat));
}

static void after_build(cu_state *s) {
  int g = s->gift[s->seat];
  if (s->phase == CU_PH_BUILD && (g == CU_MASON || g == CU_POTTER)) {
    s->phase = CU_PH_BUILD2;
    cu_move tmp[CU_MAX_MOVES];
    if (cu_moves(s, tmp, CU_MAX_MOVES) > 1) return; /* more than the skip */
  }
  end_turn(s);
}

void cu_apply(cu_state *s, cu_move m) {
  nb_init();
  if (s->phase == CU_PH_OVER) cu_fail("apply on a finished game");
  int k = cu_mk(m), b = cu_mb(m), to = cu_mto(m), side = cu_side_of(s, s->seat);
  s->ply++;
  switch (s->phase) {
  case CU_PH_PLACE: {
    if (k != CU_MK_PLACE || to >= CU_CELLS || occupied(s, to)) cu_fail("a bad placement");
    int slot = s->at[side][0] < 0 ? 0 : 1;
    if (s->at[side][slot] >= 0) cu_fail("a side placed a third builder");
    s->at[side][slot] = (int8_t)to;
    bool all = true;
    for (int sd = 0; sd < s->nsides; sd++) all = all && s->at[sd][0] >= 0 && s->at[sd][1] >= 0;
    if (all) { start_turn(s, s->first); return; }
    if (s->players == 4 || slot == 1) s->seat = (uint8_t)((s->seat + 1) % s->players);
    return;
  }
  case CU_PH_MOVE:
    if (k == CU_MK_PREBUILD) {
      if (s->h[to] >= CU_DOME) cu_fail("a build on a cupola");
      if (s->h[to] == 3) s->under[to] = 3;
      s->h[to]++;
      s->mover = (int8_t)b;
      s->no_up = 1;
      s->start_cell = s->at[side][b];
      return;
    }
    if (k != CU_MK_MOVE) cu_fail("a move phase decision that is not a step");
    s->mover = (int8_t)b;
    s->start_cell = (int8_t)cu_mfrom(m);
    if (do_step(s, side, b, cu_mfrom(m), to)) { finish(s, side, 0); return; }
    if (s->gift[s->seat] == CU_GULL) {
      s->phase = CU_PH_MOVE2;
      cu_move tmp[CU_MAX_MOVES];
      int n = cu_moves(s, tmp, CU_MAX_MOVES);
      if (n == 0) cu_fail("Gull stopped with nowhere to go and nothing to build");
      if (n > 1 || cu_mk(tmp[0]) != CU_MK_SKIP) return;
    }
    s->phase = CU_PH_BUILD;
    return;
  case CU_PH_MOVE2:
    if (k == CU_MK_MOVE) {
      if (do_step(s, side, b, cu_mfrom(m), to)) { finish(s, side, 0); return; }
    } else if (k != CU_MK_SKIP) cu_fail("a second step that is neither a step nor a skip");
    s->phase = CU_PH_BUILD;
    return;
  case CU_PH_BUILD:
  case CU_PH_BUILD2:
    if (k == CU_MK_SKIP) {
      if (s->phase != CU_PH_BUILD2) cu_fail("a skipped build");
      end_turn(s);
      return;
    }
    if (k == CU_MK_DOME) s->under[to] = s->h[to], s->h[to] = CU_DOME;
    else if (k == CU_MK_BUILD) {
      if (s->h[to] >= CU_DOME) cu_fail("a build on a cupola");
      if (s->h[to] == 3) s->under[to] = 3;
      s->h[to]++;
    } else cu_fail("a build phase decision that is not a build");
    s->first_build = (int8_t)to;
    after_build(s);
    return;
  default: cu_fail("apply in no phase");
  }
}

/* ── evaluation ──────────────────────────────────────────────────────── */

static const float CENT[CU_CELLS] = {
  0, 1, 1, 1, 0,
  1, 2.5f, 3, 2.5f, 1,
  1, 3, 3.5f, 3, 1,
  1, 2.5f, 3, 2.5f, 1,
  0, 1, 1, 1, 0,
};

int cu_threats(const cu_state *s, int side) {
  nb_init();
  int t = 0;
  if (s->up_blocked >> side & 1) return 0;
  for (int b = 0; b < 2; b++) {
    int c = s->at[side][b];
    if (c < 0 || s->h[c] != 2) continue;
    for (int i = 0; i < NBN[c]; i++) {
      int n = NB[c][i];
      if (s->h[n] == 3 && !occupied(s, n)) { t++; break; }
    }
  }
  return t;
}

static float side_value(const cu_state *s, int side) {
  static const float HW[5] = { 0, 9, 24, 34, 0 };
  static const float NW[5] = { 0.4f, 1.2f, 2.6f, 4.0f, 0 };
  float v = 0;
  for (int b = 0; b < 2; b++) {
    int c = s->at[side][b];
    if (c < 0) continue;
    int hh = s->h[c];
    v += HW[hh] + CENT[c] * 1.4f;
    int mob = 0;
    for (int i = 0; i < NBN[c]; i++) {
      int n = NB[c][i];
      if (s->h[n] == CU_DOME || occupied(s, n)) continue;
      if (s->h[n] <= hh + 1) {
        mob++;
        v += NW[s->h[n]];
      }
    }
    if (mob == 0) v -= 14; /* boxed in */
  }
  return v;
}

void cu_evaluate(const cu_state *s, float score[CU_MAX_SEATS]) {
  for (int i = 0; i < CU_MAX_SEATS; i++) score[i] = 0;
  if (s->phase == CU_PH_OVER) {
    float w = CW_SEARCH_WIN - (float)s->ply;
    for (int i = 0; i < s->players; i++) score[i] = cu_side_of(s, i) + 1 == s->winner ? w : -w;
    return;
  }
  float v[CU_MAX_SIDES] = { 0, 0, 0 };
  int turn_side = cu_side_of(s, s->seat);
  for (int sd = 0; sd < s->nsides; sd++) {
    if (!(s->alive >> sd & 1)) { v[sd] = -5000; continue; }
    v[sd] = side_value(s, sd);
    if (s->phase != CU_PH_PLACE) {
      int t = cu_threats(s, sd);
      if (t) {
        bool mine = sd == turn_side && (s->phase == CU_PH_MOVE || s->phase == CU_PH_MOVE2);
        v[sd] += mine ? 300.0f : 28.0f * (float)t + (t >= 2 ? 60.0f : 0);
      }
    }
  }
  for (int i = 0; i < s->players; i++) {
    int sd = cu_side_of(s, i);
    float best = -1e9f;
    for (int o = 0; o < s->nsides; o++)
      if (o != sd && (s->alive >> o & 1) && v[o] > best) best = v[o];
    score[i] = v[sd] - (best > -1e8f ? best : 0);
  }
}

float cu_priority(const cu_state *s, cu_move m) {
  int k = cu_mk(m), from = cu_mfrom(m), to = cu_mto(m);
  if (k == CU_MK_MOVE) {
    if (s->h[from] == 2 && s->h[to] == 3) return 1000;
    return 10.0f * (float)(s->h[to] - s->h[from]) + 2.0f * (float)s->h[to] + CENT[to];
  }
  if (k == CU_MK_BUILD || k == CU_MK_DOME || k == CU_MK_PREBUILD) {
    /* capping a tower a rival on level 2 could climb comes first */
    int side = cu_side_of(s, s->seat);
    bool capped = k == CU_MK_DOME || s->h[to] == 3;
    float v = 0;
    for (int sd = 0; sd < s->nsides; sd++)
      for (int b = 0; b < 2; b++) {
        int c = s->at[sd][b];
        if (c < 0 || !cu_adjacent(c, to)) continue;
        if (sd != side && s->h[c] >= 2 && s->h[to] >= 2) v += capped ? 60 : -30;
        if (sd == side && s->h[to] <= s->h[c] && !capped) v += 3;
      }
    return v;
  }
  if (k == CU_MK_PLACE) return CENT[to];
  return 0;
}

/* ── names ───────────────────────────────────────────────────────────── */

static const char *const GIFT_NAME[CU_GIFTS] = { "No gift", "Gull", "Mason", "Potter", "Diver", "Tide", "Surf", "Reef", "Rigger", "Keeper", "Sirocco" };
static const char *const GIFT_TEXT[CU_GIFTS] = {
  "Plays by the plain rules",
  "May take a second step, but not back to where it began",
  "May build a second level on the same space, never a cupola",
  "May build a second time on a different space",
  "Also wins by stepping down two or more levels at once",
  "May step onto a rival builder, who moves to the space left",
  "May step onto a rival builder and push it one space straight on",
  "May build a cupola on any level",
  "May build before stepping too, but that step may not go up",
  "May build under its own builder, up to level 3",
  "After stepping up, rivals may not step up until its next turn",
};
const char *cu_gift_name(int g) { return g >= 0 && g < CU_GIFTS ? GIFT_NAME[g] : "?"; }
const char *cu_gift_text(int g) { return g >= 0 && g < CU_GIFTS ? GIFT_TEXT[g] : "?"; }

void cu_move_label(const cu_state *s, cu_move m, char *buf, size_t cap) {
  (void)s;
  static const char *const K[] = { "?", "place", "step", "build", "cupola", "skip", "build first" };
  int k = cu_mk(m);
  snprintf(buf, cap, "%s b%d %d>%d", k >= 0 && k <= 6 ? K[k] : "?", cu_mb(m), cu_mfrom(m), cu_mto(m));
}

/* ── the kit's rules interface ────────────────────────────────────────── */

static int moves_cb(const void *st, bk_move *out, int cap, void *u) { (void)u; return cu_moves(st, out, cap); }
static void apply_cb(void *st, bk_move m, void *u) { (void)u; cu_apply(st, m); }
static int turn_cb(const void *st, void *u) { (void)u; return ((const cu_state *)st)->seat; }
static bool terminal_cb(const void *st, void *u) { (void)u; return cu_terminal(st); }
static void evaluate_cb(const void *st, float score[BK_MAX_SEATS], void *u) { (void)u; cu_evaluate(st, score); }
static float priority_cb(const void *st, bk_move m, void *u) { (void)u; return cu_priority(st, m); }

const bk_game *cupola_bk_game(int players) {
  nb_init();
  if (players < 2 || players > 4) cu_fail("players must be 2, 3 or 4");
  /* one game per seat count: two seats search with alpha-beta, three paranoid, four (two teams) max-n */
#define CU_GAME(P) { .players = P, .state_size = sizeof(cu_state), .moves = moves_cb, .apply = apply_cb, .turn = turn_cb, \
                     .terminal = terminal_cb, .evaluate = evaluate_cb, .priority = priority_cb }
  static const bk_game games[3] = { CU_GAME(2), CU_GAME(3), CU_GAME(4) };
  return &games[players - 2];
}

void cupola_level_options(int level, int players, cw_search_options *o) {
  cw_search_level_options(level, CW_SEARCH_MINIMAX, o);
  int l = level < 0 ? 0 : level > 2 ? 2 : level;
  /* depth counts decisions: a plain turn is two (a step, a build). Tuned by the level ladder in tests/test_rules.c */
  static const int depth2[3] = { 2, 4, 8 }, depthn[3] = { 2, 4, 7 };
  static const float mistake[3] = { 0.30f, 0.08f, 0 };
  static const int64_t nodes[3] = { 6000, 60000, 500000 };
  o->max_depth = players == 2 ? depth2[l] : depthn[l];
  o->mistake = mistake[l];
  o->mistake_spread = l == 0 ? 4 : 2;
  o->max_nodes = nodes[l];
  o->tt_entries = 1 << 16;
  o->paranoid = players == 3; /* three seats: me against the rest (max-n measured weaker and slower) */
}
