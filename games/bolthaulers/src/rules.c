/* Bolt Haulers: the rules (rules.h). Pure: no engine calls but CW_FATAL; chance only through outcomes(). */
#include "rules.h"

#include <string.h>

/* ── the tiles ───────────────────────────────────────────────────────────────────────────────────── */

#define D(k, n, e, s, w, cap, count) { k, { n, e, s, w }, cap, count }
const bh_design bh_designs[BH_DESIGNS] = {
  D(BH_K_COCKPIT, 3, 3, 3, 3, 2, 0),
  /* bunks: two crew each */
  D(BH_K_CABIN, 1, 1, 1, 1, 2, 2), D(BH_K_CABIN, 2, 2, 2, 2, 2, 2), D(BH_K_CABIN, 3, 1, 0, 1, 2, 2),
  D(BH_K_CABIN, 1, 2, 1, 3, 2, 2), D(BH_K_CABIN, 2, 1, 2, 1, 2, 2), D(BH_K_CABIN, 0, 3, 1, 1, 2, 2),
  D(BH_K_CABIN, 3, 1, 2, 0, 2, 2), D(BH_K_CABIN, 1, 2, 1, 2, 2, 2),
  /* thrusters: the nozzle on the south side */
  D(BH_K_ENGINE, 1, 1, 0, 1, 0, 3), D(BH_K_ENGINE, 3, 1, 0, 2, 0, 3), D(BH_K_ENGINE, 2, 2, 0, 2, 0, 3),
  D(BH_K_ENGINE, 1, 0, 0, 1, 0, 3), D(BH_K_ENGINE, 3, 0, 0, 3, 0, 3), D(BH_K_ENGINE, 2, 1, 0, 0, 0, 3),
  D(BH_K_ENGINE2, 3, 1, 0, 1, 0, 2), D(BH_K_ENGINE2, 1, 2, 0, 2, 0, 2), D(BH_K_ENGINE2, 2, 1, 0, 3, 0, 2),
  /* cannons: the barrel on the north side at turn 0 */
  D(BH_K_CANNON, 0, 1, 1, 1, 0, 3), D(BH_K_CANNON, 0, 2, 3, 2, 0, 3), D(BH_K_CANNON, 0, 1, 1, 0, 0, 3),
  D(BH_K_CANNON, 0, 2, 2, 1, 0, 3), D(BH_K_CANNON, 0, 3, 1, 3, 0, 3), D(BH_K_CANNON, 0, 0, 3, 1, 0, 3),
  D(BH_K_CANNON2, 0, 1, 3, 1, 0, 2), D(BH_K_CANNON2, 0, 2, 1, 2, 0, 2), D(BH_K_CANNON2, 0, 3, 2, 1, 0, 2),
  /* deflectors: cover the north and east sides at turn 0 */
  D(BH_K_SHIELD, 1, 1, 1, 3, 0, 2), D(BH_K_SHIELD, 1, 0, 2, 1, 0, 2), D(BH_K_SHIELD, 2, 3, 1, 2, 0, 2),
  D(BH_K_SHIELD, 3, 1, 1, 0, 0, 2),
  /* batteries */
  D(BH_K_BATTERY, 1, 1, 1, 0, 2, 2), D(BH_K_BATTERY, 3, 2, 0, 2, 2, 2), D(BH_K_BATTERY, 0, 1, 2, 1, 2, 2),
  D(BH_K_BATTERY, 2, 3, 2, 3, 2, 2), D(BH_K_BATTERY, 1, 2, 3, 0, 3, 2), D(BH_K_BATTERY, 0, 2, 1, 1, 3, 2),
  /* holds */
  D(BH_K_HOLD, 1, 1, 3, 1, 2, 2), D(BH_K_HOLD, 2, 1, 2, 0, 2, 2), D(BH_K_HOLD, 1, 3, 0, 3, 2, 2),
  D(BH_K_HOLD, 0, 1, 1, 2, 2, 2), D(BH_K_HOLD, 3, 2, 1, 0, 2, 2), D(BH_K_HOLD, 1, 1, 1, 0, 3, 1),
  D(BH_K_HOLD, 3, 3, 1, 0, 3, 1),
  /* girders */
  D(BH_K_GIRDER, 3, 3, 3, 3, 0, 2), D(BH_K_GIRDER, 1, 2, 1, 2, 0, 2), D(BH_K_GIRDER, 2, 0, 1, 3, 0, 2),
  D(BH_K_GIRDER, 1, 1, 1, 0, 0, 2),
};
#undef D

/* ── the route cards ─────────────────────────────────────────────────────────────────────────────── */

#define BIG BH_SHOT_BIG
const bh_card bh_cards[BH_NCARDS] = {
  { BH_C_CLEAR, 7, 0, 0, 0, 0, 0, {0}, 0, {{0}}, "Clear Lane" },
  { BH_C_CLEAR, 7, 0, 0, 0, 0, 0, {0}, 0, {{0}}, "Open Drift" },
  { BH_C_CLEAR, 7, 0, 0, 0, 0, 0, {0}, 0, {{0}}, "Long Glide" },
  { BH_C_CLEAR, 3, 0, 0, 0, 0, 0, {0}, 0, {{0}}, "Tailwind" },
  { BH_C_CLEAR, 6, 0, 0, 0, 0, 0, {0}, 0, {{0}}, "Slipstream" },
  { BH_C_ROCKS, 7, 0, 0, 0, 0, 3, { BH_N, BH_E, BH_WEST }, 0, {{0}}, "Gravel Gust" },
  { BH_C_ROCKS, 3, 0, 0, 0, 0, 3, { BH_N, BH_N, BH_N | BIG }, 0, {{0}}, "Rock Squall" },
  { BH_C_ROCKS, 6, 0, 0, 0, 0, 2, { BH_N | BIG, BH_S }, 0, {{0}}, "Boulder Line" },
  { BH_C_ROCKS, 6, 0, 0, 0, 0, 3, { BH_E, BH_WEST, BH_E | BIG }, 0, {{0}}, "Side Shower" },
  { BH_C_ROCKS, 4, 0, 0, 0, 0, 4, { BH_N | BIG, BH_WEST | BIG, BH_N, BH_E }, 0, {{0}}, "Stone Torrent" },
  { BH_C_ROCKS, 1, 0, 0, 0, 0, 2, { BH_N, BH_S }, 0, {{0}}, "Pebble Rain" },
  { BH_C_RAIDERS, 1, 3, 3, 1, 0, 2, { BH_N, BH_N | BIG }, 0, {{0}}, "Rust Raiders" },
  { BH_C_RAIDERS, 2, 5, 5, 2, 0, 2, { BH_N | BIG, BH_N }, 0, {{0}}, "Scrap Corsairs" },
  { BH_C_RAIDERS, 4, 7, 8, 2, 0, 3, { BH_N | BIG, BH_N | BIG, BH_WEST }, 0, {{0}}, "Iron Reavers" },
  { BH_C_PRESS, 1, 3, 3, 1, 1, 0, {0}, 0, {{0}}, "Press Gang" },
  { BH_C_PRESS, 2, 5, 5, 1, 2, 0, {0}, 0, {{0}}, "Crimp Crew" },
  { BH_C_PRESS, 4, 7, 7, 2, 3, 0, {0}, 0, {{0}}, "Bunk Snatchers" },
  { BH_C_DEPOT, 1, 3, 0, 1, 0, 0, {0}, 1, {{ 1, 1, 0, 0 }}, "Derelict Depot" },
  { BH_C_DEPOT, 3, 4, 0, 1, 0, 0, {0}, 1, {{ 0, 1, 1, 0 }}, "Silent Silo" },
  { BH_C_DEPOT, 6, 5, 0, 2, 0, 0, {0}, 1, {{ 0, 0, 1, 1 }}, "Cold Vault" },
  { BH_C_HULK, 1, 2, 3, 1, 0, 0, {0}, 0, {{0}}, "Drifting Hulk" },
  { BH_C_HULK, 2, 3, 5, 1, 0, 0, {0}, 0, {{0}}, "Ghost Barge" },
  { BH_C_HULK, 4, 4, 7, 2, 0, 0, {0}, 0, {{0}}, "Empty Liner" },
  { BH_C_MOONS, 1, 0, 0, 1, 0, 0, {0}, 2, {{ 1, 1, 0, 0 }, { 0, 0, 1, 0 }}, "Twin Moons" },
  { BH_C_MOONS, 3, 0, 0, 2, 0, 0, {0}, 3, {{ 0, 0, 0, 1 }, { 0, 2, 0, 0 }, { 3, 0, 0, 0 }}, "Market Moons" },
  { BH_C_MOONS, 6, 0, 0, 2, 0, 0, {0}, 4, {{ 0, 0, 1, 1 }, { 0, 1, 1, 0 }, { 1, 1, 0, 0 }, { 1, 0, 0, 0 }}, "Bright Moons" },
  { BH_C_MOONS, 4, 0, 0, 3, 0, 0, {0}, 3, {{ 0, 0, 0, 2 }, { 0, 0, 2, 0 }, { 0, 3, 0, 0 }}, "Far Moons" },
  { BH_C_FOG, 7, 0, 0, 0, 0, 0, {0}, 0, {{0}}, "Static Fog" },
  { BH_C_FOG, 6, 0, 0, 0, 0, 0, {0}, 0, {{0}}, "Ion Haze" },
  { BH_C_FEVER, 6, 0, 0, 0, 0, 0, {0}, 0, {{0}}, "Bunk Fever" },
};
#undef BIG

/* ── the frames ──────────────────────────────────────────────────────────────────────────────────── */

static const char *const FRAME[BH_ROUNDS][BH_H] = {
  { "...X...", "..XXX..", "..XXX..", ".XXXXX.", "......." },
  { "...X...", "..XXX..", ".XXXXX.", ".XXXXX.", ".XX.XX." },
  { "..XXX..", ".XXXXX.", "XXXXXXX", "XXXXXXX", "XX.X.XX" },
};

bool bh_in_frame(int round, int cell) {
  if (round < 0 || round >= BH_ROUNDS || cell < 0 || cell >= BH_CELLS) return false;
  return FRAME[round][cell / BH_W][cell % BH_W] == 'X';
}
int bh_frame_cells(int round) {
  int n = 0;
  for (int c = 0; c < BH_CELLS; c++) n += bh_in_frame(round, c);
  return n;
}

static int neighbour(int cell, int dir) {
  int r = cell / BH_W, c = cell % BH_W;
  switch (dir) {
  case BH_N: r--; break;
  case BH_E: c++; break;
  case BH_S: r++; break;
  default: c--; break;
  }
  if (r < 0 || r >= BH_H || c < 0 || c >= BH_W) return -1;
  return r * BH_W + c;
}

static int design_side(int design, int turn, int dir) { return bh_designs[design].side[(dir - turn) & 3]; }
static int design_barrel(int design, int turn) {
  int k = bh_designs[design].kind;
  if (k == BH_K_CANNON || k == BH_K_CANNON2) return turn & 3;
  if (k == BH_K_ENGINE || k == BH_K_ENGINE2) return BH_S;
  return -1;
}

int bh_side_of(const bh_cell *c, int dir) { return c->design == BH_NONE ? BH_SMOOTH : design_side(c->design, c->turn, dir); }
int bh_barrel_dir(const bh_cell *c) { return c->design == BH_NONE ? -1 : design_barrel(c->design, c->turn); }
int bh_shield_covers(const bh_cell *c) {
  if (c->design == BH_NONE || bh_designs[c->design].kind != BH_K_SHIELD) return 0;
  return (1 << (c->turn & 3)) | (1 << ((c->turn + 1) & 3));
}

/* a smooth side meets only a smooth side; any clamp bolts to any clamp */
static bool fits(int a, int b) { return (a == BH_SMOOTH) == (b == BH_SMOOTH); }
static bool joins(int a, int b) { return a != BH_SMOOTH && b != BH_SMOOTH && fits(a, b); }

bool bh_joined(const bh_seat *p, int a, int dir) {
  int b = neighbour(a, dir);
  if (b < 0 || p->cell[a].design == BH_NONE || p->cell[b].design == BH_NONE) return false;
  return joins(bh_side_of(&p->cell[a], dir), bh_side_of(&p->cell[b], (dir + 2) & 3));
}

bool bh_can_place(const bh_state *st, int seat, int design, int cell, int turn) {
  const bh_seat *p = &st->s[seat];
  if (design < 1 || design >= BH_DESIGNS || turn < 0 || turn > 3) return false;
  if (!bh_in_frame(st->round, cell) || p->cell[cell].design != BH_NONE) return false;
  int kind = bh_designs[design].kind;
  if ((kind == BH_K_ENGINE || kind == BH_K_ENGINE2) && turn != 0) return false;
  int barrel = design_barrel(design, turn), joined = 0;
  for (int d = 0; d < 4; d++) {
    int nb = neighbour(cell, d);
    if (nb < 0 || p->cell[nb].design == BH_NONE) continue;
    if (d == barrel) return false;                        /* the cell past a nozzle or barrel stays open */
    if (bh_barrel_dir(&p->cell[nb]) == ((d + 2) & 3)) return false; /* the neighbour's nozzle or barrel points here */
    int mine = design_side(design, turn, d), theirs = bh_side_of(&p->cell[nb], (d + 2) & 3);
    if (!fits(mine, theirs)) return false;
    joined += joins(mine, theirs);
  }
  return joined > 0;
}

/* two turns of a design are the same placement when they leave the same sides and the same aim */
static bool same_turn(int design, int a, int b) {
  if (design_barrel(design, a) != design_barrel(design, b)) return false;
  if (bh_designs[design].kind == BH_K_SHIELD && a != b) return false;
  for (int d = 0; d < 4; d++)
    if (design_side(design, a, d) != design_side(design, b, d)) return false;
  return true;
}

int bh_place_options(const bh_state *st, int seat, int design, bk_move *out, int cap) {
  int n = 0;
  for (int c = 0; c < BH_CELLS; c++)
    for (int t = 0; t < 4; t++) {
      bool dup = false;
      for (int u = 0; u < t && !dup; u++) dup = same_turn(design, u, t);
      if (dup || !bh_can_place(st, seat, design, c, t)) continue;
      if (n < cap) out[n] = bh_mv(BH_MV_PLACE, c, t);
      n++;
    }
  return n;
}

/* ── hull figures ────────────────────────────────────────────────────────────────────────────────── */

int bh_good_value(int kind) { return kind + 1; }

int bh_exposed(const bh_seat *p) {
  int n = 0;
  for (int c = 0; c < BH_CELLS; c++) {
    if (p->cell[c].design == BH_NONE) continue;
    for (int d = 0; d < 4; d++) {
      if (bh_side_of(&p->cell[c], d) == BH_SMOOTH) continue;
      int nb = neighbour(c, d);
      if (nb < 0 || p->cell[nb].design == BH_NONE) n++;
    }
  }
  return n;
}

void bh_hull_stats(const bh_seat *p, bh_stats *o) {
  memset(o, 0, sizeof *o);
  for (int c = 0; c < BH_CELLS; c++) {
    const bh_cell *x = &p->cell[c];
    if (x->design == BH_NONE) continue;
    const bh_design *d = &bh_designs[x->design];
    o->tiles++;
    switch (d->kind) {
    case BH_K_COCKPIT:
    case BH_K_CABIN: o->crew += x->crew; o->bunks += d->cap; break;
    case BH_K_ENGINE: o->thrust1++; o->engines++; break;
    case BH_K_ENGINE2: o->engines2++; o->engines++; break;
    case BH_K_CANNON: o->fire_half += bh_barrel_dir(x) == BH_N ? 2 : 1; break;
    case BH_K_CANNON2: o->cannons2++; o->cannons2_fwd += bh_barrel_dir(x) == BH_N; break;
    case BH_K_SHIELD: o->shield_mask |= bh_shield_covers(x); break;
    case BH_K_BATTERY: o->charges += x->charge; break;
    case BH_K_HOLD:
      o->holds += d->cap;
      for (int i = 0; i < d->cap; i++)
        if (x->cargo[i]) o->cargo_value += bh_good_value(x->cargo[i] - 1);
      break;
    default: break;
    }
  }
  o->exposed = bh_exposed(p);
}

int bh_place_reward(int round, int place) {
  static const int R[4] = { 4, 3, 2, 1 };
  return place >= 0 && place < 4 ? R[place] * (round + 1) : 0;
}
int bh_tidy_reward(int round) { return 2 * (round + 1); }
int bh_route_cards(int round) { return 6 + round; }
int bh_lock_tiles(int round) { return bh_frame_cells(round) / 3; }
bool bh_can_lock(const bh_state *st, int seat) {
  bh_stats h;
  bh_hull_stats(&st->s[seat], &h);
  return h.engines > 0 && h.tiles >= bh_lock_tiles(st->round);
}
int bh_max_turns(int round) { return bh_frame_cells(round) - 1; }

int bh_line_of(int side, int total) {
  if (side == BH_N || side == BH_S) return total >= 4 && total <= 10 ? total - 4 : -1; /* a column: 7 is the middle */
  return total >= 5 && total <= 9 ? total - 5 : -1;                                     /* a row */
}

int bh_first_hit(const bh_seat *p, int side, int line) {
  if (line < 0) return -1;
  for (int k = 0; k < (side == BH_N || side == BH_S ? BH_H : BH_W); k++) {
    int r, c;
    switch (side) {
    case BH_N: r = k, c = line; break;
    case BH_S: r = BH_H - 1 - k, c = line; break;
    case BH_E: r = line, c = BH_W - 1 - k; break;
    default: r = line, c = k; break;
    }
    if (p->cell[r * BH_W + c].design != BH_NONE) return r * BH_W + c;
  }
  return -1;
}

/* ── setup ───────────────────────────────────────────────────────────────────────────────────────── */

static void lock_seat(bh_state *st, int seat) {
  bh_seat *p = &st->s[seat];
  if (p->locked) return;
  p->locked = 1;
  p->lock_rank = st->nlocked++;
}

static void build_begin(bh_state *st) {
  for (int s = 0; s < st->players; s++) {
    bh_seat *p = &st->s[s];
    int16_t credits = p->credits;
    int16_t pp = p->pay_place, pt = p->pay_tidy, pc = p->pay_cargo, pl = p->pay_lost;
    memset(p, 0, sizeof *p);
    p->credits = credits, p->pay_place = pp, p->pay_tidy = pt, p->pay_cargo = pc, p->pay_lost = pl;
    for (int c = 0; c < BH_CELLS; c++) p->cell[c].design = BH_NONE;
    p->cell[BH_COCKPIT_CELL].design = BH_D_COCKPIT;
    p->catchup = BH_NONE;
    p->lock_rank = BH_NONE;
  }
  for (int d = 0; d < BH_DESIGNS; d++) st->bag[d] = bh_designs[d].count;
  memset(st->yard, BH_NONE, sizeof st->yard);
  st->nlocked = 0;
  st->scrapped = 0;
  st->held = BH_NONE, st->held_slot = BH_NONE;
  st->card = BH_NONE;
  st->ask = 0;
  st->seat = (uint8_t)(st->round % st->players);
  st->refill_slot = 0;
  st->opening = 1;
  st->phase = BH_P_REFILL;
}

void bh_new(bh_state *st, int players) {
  if (players < 2 || players > BK_MAX_SEATS) CW_FATAL("bolthaulers: %d players (2 to 4)", players);
  memset(st, 0, sizeof *st);
  st->players = (uint8_t)players;
  st->round = 0;
  for (int s = 0; s < BK_MAX_SEATS; s++) st->order[s] = (uint8_t)s;
  build_begin(st);
}

static int bag_total(const bh_state *st) {
  int n = 0;
  for (int d = 0; d < BH_DESIGNS; d++) n += st->bag[d];
  return n;
}
static int yard_count(const bh_state *st) {
  int n = 0;
  for (int i = 0; i < BH_YARD; i++) n += st->yard[i] != BH_NONE;
  return n;
}
static int empty_yard_slot(const bh_state *st) {
  for (int i = 0; i < BH_YARD; i++)
    if (st->yard[i] == BH_NONE) return i;
  return -1;
}

/* ── flight helpers ──────────────────────────────────────────────────────────────────────────────── */

static int total_crew(const bh_seat *p) {
  int n = 0;
  for (int c = 0; c < BH_CELLS; c++)
    if (p->cell[c].design != BH_NONE) n += p->cell[c].crew;
  return n;
}
static int total_charges(const bh_seat *p) {
  int n = 0;
  for (int c = 0; c < BH_CELLS; c++)
    if (p->cell[c].design != BH_NONE) n += p->cell[c].charge;
  return n;
}
static bool spend_charge(bh_seat *p) {
  for (int c = 0; c < BH_CELLS; c++)
    if (p->cell[c].design != BH_NONE && p->cell[c].charge) { p->cell[c].charge--; return true; }
  return false;
}
static void remove_crew(bh_seat *p, int n) {
  for (int c = BH_CELLS - 1; c >= 0 && n > 0; c--)
    while (n > 0 && p->cell[c].design != BH_NONE && p->cell[c].crew) p->cell[c].crew--, n--;
}
static void drop_out(bh_seat *p, int why) {
  if (!p->flying) return;
  p->flying = 0;
  p->out = (uint8_t)why;
}
static void check_crew(bh_seat *p) {
  if (p->flying && total_crew(p) == 0) drop_out(p, BH_OUT_CREW);
}

/* goods into the holds, the dearest first; a full hold swaps out a cheaper good */
static void load_goods(bh_seat *p, const uint8_t goods[BH_GOODS]) {
  for (int k = BH_GOODS - 1; k >= 0; k--)
    for (int n = 0; n < goods[k]; n++) {
      int empty = -1, cheap = -1, cheap_slot = 0, cheap_v = 99;
      for (int c = 0; c < BH_CELLS && empty < 0; c++) {
        const bh_cell *x = &p->cell[c];
        if (x->design == BH_NONE || bh_designs[x->design].kind != BH_K_HOLD) continue;
        for (int i = 0; i < bh_designs[x->design].cap; i++) {
          if (!x->cargo[i]) { empty = c * 4 + i; break; }
          if (x->cargo[i] - 1 < cheap_v) cheap_v = x->cargo[i] - 1, cheap = c, cheap_slot = i;
        }
      }
      if (empty >= 0) p->cell[empty / 4].cargo[empty % 4] = (uint8_t)(k + 1);
      else if (cheap >= 0 && cheap_v < k) p->cell[cheap].cargo[cheap_slot] = (uint8_t)(k + 1);
    }
}

/* knock a tile off; whatever no longer joins the cockpit drifts away */
static void knock_off(bh_state *st, int seat, int cell) {
  bh_seat *p = &st->s[seat];
  if (p->cell[cell].design == BH_NONE) CW_FATAL("bolthaulers: knocking off an empty cell");
  bool cockpit = p->cell[cell].design == BH_D_COCKPIT;
  memset(&p->cell[cell], 0, sizeof p->cell[cell]);
  p->cell[cell].design = BH_NONE;
  p->lost++, st->knocks++;
  if (cockpit) { drop_out(p, BH_OUT_COCKPIT); return; }
  uint8_t seen[BH_CELLS] = { 0 };
  int stack[BH_CELLS], n = 0;
  stack[n++] = BH_COCKPIT_CELL;
  seen[BH_COCKPIT_CELL] = 1;
  while (n) {
    int a = stack[--n];
    for (int d = 0; d < 4; d++) {
      int b = neighbour(a, d);
      if (b >= 0 && !seen[b] && bh_joined(p, a, d)) seen[b] = 1, stack[n++] = b;
    }
  }
  for (int c = 0; c < BH_CELLS; c++)
    if (p->cell[c].design != BH_NONE && !seen[c]) {
      memset(&p->cell[c], 0, sizeof p->cell[c]);
      p->cell[c].design = BH_NONE;
      p->lost++, st->knocks++;
    }
  check_crew(p);
}

static void reorder(bh_state *st) {
  for (int i = 1; i < st->players; i++)
    for (int j = i; j > 0; j--) {
      const bh_seat *a = &st->s[st->order[j - 1]], *b = &st->s[st->order[j]];
      bool swap = (b->flying && !a->flying) || (b->flying == a->flying && b->pos > a->pos);
      if (!swap) break;
      uint8_t t = st->order[j]; st->order[j] = st->order[j - 1]; st->order[j - 1] = t;
    }
}

static void flight_begin(bh_state *st) {
  /* the launch order is the lock order */
  for (int s = 0; s < st->players; s++) st->order[st->s[s].lock_rank] = (uint8_t)s;
  static const int START[4] = { 6, 4, 2, 0 };
  for (int s = 0; s < st->players; s++) {
    bh_seat *p = &st->s[s];
    p->pos = (int16_t)START[p->lock_rank];
    p->flying = 1;
    p->out = 0;
    for (int c = 0; c < BH_CELLS; c++) {
      bh_cell *x = &p->cell[c];
      if (x->design == BH_NONE) continue;
      int k = bh_designs[x->design].kind;
      if (k == BH_K_CABIN || k == BH_K_COCKPIT) x->crew = bh_designs[x->design].cap;
      if (k == BH_K_BATTERY) x->charge = bh_designs[x->design].cap;
    }
  }
  st->cards_left = 0;
  for (int i = 0; i < BH_NCARDS; i++) {
    st->deck[i] = (bh_cards[i].round_mask >> st->round) & 1;
    st->cards_left += st->deck[i];
  }
  if (st->cards_left > bh_route_cards(st->round)) st->cards_left = (uint8_t)bh_route_cards(st->round);
  st->card = BH_NONE;
  st->phase = BH_P_DRAW;
}

static void payday(bh_state *st) {
  int best = 999;
  for (int s = 0; s < st->players; s++)
    if (st->s[s].flying) { int e = bh_exposed(&st->s[s]); if (e < best) best = e; }
  int place = 0;
  for (int i = 0; i < st->players; i++) {
    int s = st->order[i];
    bh_seat *p = &st->s[s];
    bh_stats h;
    bh_hull_stats(p, &h);
    p->pay_place = (int16_t)(p->flying ? bh_place_reward(st->round, place++) : 0);
    p->pay_tidy = (int16_t)(p->flying && bh_exposed(p) == best ? bh_tidy_reward(st->round) : 0);
    p->pay_cargo = (int16_t)(p->flying ? h.cargo_value : h.cargo_value / 2);
    p->pay_lost = (int16_t)-p->lost;
    p->credits = (int16_t)(p->credits + p->pay_place + p->pay_tidy + p->pay_cargo + p->pay_lost);
  }
  st->round++;
  if (st->round >= BH_ROUNDS) { st->phase = BH_P_OVER; st->card = BH_NONE; return; }
  build_begin(st);
}

static void end_card(bh_state *st) {
  reorder(st);
  st->card = BH_NONE;
  st->ask = 0;
  int flying = 0;
  for (int s = 0; s < st->players; s++) flying += st->s[s].flying, st->s[st->order[s]].loser = 0;
  if (st->cards_left == 0 || flying == 0) payday(st);
  else st->phase = BH_P_DRAW;
}

static void ask(bh_state *st, int seat, int what) {
  st->phase = BH_P_DECIDE;
  st->seat = (uint8_t)seat;
  st->ask = (uint8_t)what;
}

static void note_hit(bh_state *st, int seat, int cell, int kind) {
  bh_seat *p = &st->s[seat];
  p->hit_kind = (uint8_t)kind;
  p->hit_cell = (uint8_t)(cell < 0 ? BH_NONE : cell);
  p->hit_serial++;
}

/* a rock or shot reaching this seat: resolved here, or a defence decision asked (true) */
static bool shot_at(bh_state *st, int seat) {
  const bh_card *cd = &bh_cards[st->card];
  int shot = cd->shot[st->fl_shot], side = shot & 3;
  bool big = (shot & BH_SHOT_BIG) != 0;
  bh_seat *p = &st->s[seat];
  int line = bh_line_of(side, st->fl_line), cell = bh_first_hit(p, side, line);
  if (cell < 0) { note_hit(st, seat, -1, BH_HIT_MISS); return false; }
  bh_stats h;
  bh_hull_stats(p, &h);
  if (!big) {
    if (bh_side_of(&p->cell[cell], side) == BH_SMOOTH) { note_hit(st, seat, cell, BH_HIT_GLANCE); return false; }
    if ((h.shield_mask >> side & 1) && h.charges > 0) { st->fl_cell = (uint8_t)cell; ask(st, seat, BH_ASK_DEFEND); return true; }
    note_hit(st, seat, cell, BH_HIT_KNOCK);
    knock_off(st, seat, cell);
    return false;
  }
  bool twin = false;
  for (int k = 0; k < (side == BH_N || side == BH_S ? BH_H : BH_W); k++) {
    int c = side == BH_N || side == BH_S ? k * BH_W + line : line * BH_W + k;
    const bh_cell *x = &p->cell[c];
    if (x->design == BH_NONE || bh_barrel_dir(x) != side) continue;
    if (bh_designs[x->design].kind == BH_K_CANNON) { note_hit(st, seat, cell, BH_HIT_SHOT_DOWN); return false; }
    if (bh_designs[x->design].kind == BH_K_CANNON2) twin = true;
  }
  if (twin && h.charges > 0) { st->fl_cell = (uint8_t)cell; ask(st, seat, BH_ASK_DEFEND); return true; }
  note_hit(st, seat, cell, BH_HIT_KNOCK);
  knock_off(st, seat, cell);
  return false;
}

static int fire_half(const bh_seat *p, int k) {
  bh_stats h;
  bh_hull_stats(p, &h);
  int fwd = k < h.cannons2_fwd ? k : h.cannons2_fwd;
  return h.fire_half + 4 * fwd + 2 * (k - fwd);
}

static int free_moons(const bh_state *st) {
  int n = 0;
  for (int i = 0; i < bh_cards[st->card].nmoons; i++) n += !(st->fl_moons >> i & 1);
  return n;
}

/* run the card in play until a crew must decide, a die must roll, or the card ends */
static void resolve(bh_state *st) {
  const bh_card *cd = &bh_cards[st->card];
  bh_stats h;
  switch (cd->type) {
  case BH_C_CLEAR:
    for (; st->fl_i < st->players; st->fl_i++) {
      int s = st->order[st->fl_i];
      bh_seat *p = &st->s[s];
      if (!p->flying) continue;
      bh_hull_stats(p, &h);
      if (h.engines2 && h.charges) { ask(st, s, BH_ASK_THRUST); return; }
      if (h.thrust1 == 0) drop_out(p, BH_OUT_THRUST);
      else p->pos = (int16_t)(p->pos + h.thrust1);
    }
    break;
  case BH_C_RAIDERS:
  case BH_C_PRESS:
    if (st->fl_sub == 0) {
      for (; st->fl_i < st->players; st->fl_i++) {
        int s = st->order[st->fl_i];
        bh_seat *p = &st->s[s];
        if (!p->flying) continue;
        bh_hull_stats(p, &h);
        if (h.cannons2 && h.charges) { ask(st, s, BH_ASK_FIRE); return; }
        int f = fire_half(p, 0);
        if (f > 2 * cd->strength) { ask(st, s, BH_ASK_TAKE); return; }
        if (f < 2 * cd->strength) {
          p->loser = 1;
          if (cd->type == BH_C_PRESS) { remove_crew(p, cd->penalty); check_crew(p); }
        }
      }
      st->fl_sub = 1, st->fl_i = 0, st->fl_shot = 0, st->fl_line = 0;
    }
    if (cd->type == BH_C_PRESS) break;
    /* fall through to the shots at the losers */
    /* FALLTHROUGH */
  case BH_C_ROCKS:
    for (; st->fl_shot < cd->nshots; st->fl_shot++, st->fl_i = 0, st->fl_line = 0) {
      if (st->fl_line == 0) {
        bool any = false;
        for (int i = 0; i < st->players; i++) {
          const bh_seat *p = &st->s[st->order[i]];
          any |= p->flying && (cd->type == BH_C_ROCKS || p->loser);
        }
        if (!any) break;
        st->phase = BH_P_ROLL;
        return;
      }
      for (; st->fl_i < st->players; st->fl_i++) {
        int s = st->order[st->fl_i];
        const bh_seat *p = &st->s[s];
        if (!p->flying || (cd->type != BH_C_ROCKS && !p->loser)) continue;
        if (shot_at(st, s)) return;
      }
    }
    break;
  case BH_C_DEPOT:
  case BH_C_HULK:
    for (; st->fl_i < st->players; st->fl_i++) {
      int s = st->order[st->fl_i];
      bh_seat *p = &st->s[s];
      if (!p->flying) continue;
      int crew = total_crew(p);
      if (cd->type == BH_C_DEPOT ? crew >= cd->strength : crew > cd->strength) {
        bh_hull_stats(p, &h);
        if (cd->type == BH_C_DEPOT && h.holds == 0) continue; /* nowhere to put the cargo */
        ask(st, s, BH_ASK_TAKE);
        return;
      }
    }
    break;
  case BH_C_MOONS:
    for (; st->fl_i < st->players; st->fl_i++) {
      int s = st->order[st->fl_i];
      bh_seat *p = &st->s[s];
      if (!p->flying || !free_moons(st)) continue;
      bh_hull_stats(p, &h);
      if (h.holds == 0) continue;
      ask(st, s, BH_ASK_MOON);
      return;
    }
    for (int s = 0; s < st->players; s++)
      if (st->s[s].loser) st->s[s].pos = (int16_t)(st->s[s].pos - cd->days);
    break;
  case BH_C_FOG:
    for (int i = st->players - 1; i >= 0; i--) {
      bh_seat *p = &st->s[st->order[i]];
      if (p->flying) p->pos = (int16_t)(p->pos - bh_exposed(p));
    }
    break;
  case BH_C_FEVER:
    for (int s = 0; s < st->players; s++) {
      bh_seat *p = &st->s[s];
      if (!p->flying) continue;
      uint8_t sick[BH_CELLS] = { 0 };
      for (int c = 0; c < BH_CELLS; c++) {
        if (p->cell[c].design == BH_NONE || !p->cell[c].crew) continue;
        for (int d = 0; d < 4; d++) {
          int nb = neighbour(c, d);
          if (nb >= 0 && bh_joined(p, c, d) && p->cell[nb].crew) sick[c] = 1;
        }
      }
      for (int c = 0; c < BH_CELLS; c++)
        if (sick[c]) p->cell[c].crew--;
      check_crew(p);
    }
    break;
  default: CW_FATAL("bolthaulers: card type %d", cd->type);
  }
  end_card(st);
}

/* ── the build turn ──────────────────────────────────────────────────────────────────────────────── */

static int unlocked(const bh_state *st, int *last) {
  int n = 0;
  for (int s = 0; s < st->players; s++)
    if (!st->s[s].locked) n++, *last = s;
  return n;
}

static void next_builder(bh_state *st) {
  int last = -1, u = unlocked(st, &last);
  if (u == 1 && st->s[last].catchup == BH_NONE && st->players > 1) st->s[last].catchup = BH_CATCHUP;
  if (u && !yard_count(st) && !bag_total(st))
    for (int s = 0; s < st->players; s++) lock_seat(st, s), u = 0; /* nothing left to build with */
  if (u == 0) { flight_begin(st); return; }
  for (int k = 1; k <= st->players; k++) {
    int s = (st->seat + k) % st->players;
    if (!st->s[s].locked) { st->seat = (uint8_t)s; break; }
  }
  st->phase = BH_P_PICK;
}

static void end_build_turn(bh_state *st) {
  bh_seat *p = &st->s[st->seat];
  p->turns++;
  if (!p->locked && p->catchup != BH_NONE && --p->catchup == 0) lock_seat(st, st->seat);
  if (!p->locked && p->turns >= bh_max_turns(st->round)) lock_seat(st, st->seat);
  st->held = BH_NONE, st->held_slot = BH_NONE;
  next_builder(st);
}

/* ── the bk_game callbacks ───────────────────────────────────────────────────────────────────────── */

int bh_turn(const void *state, void *user) {
  (void)user;
  const bh_state *st = state;
  return st->phase == BH_P_REFILL || st->phase == BH_P_DRAW || st->phase == BH_P_ROLL ? BK_CHANCE : st->seat;
}
bool bh_terminal(const void *state, void *user) { (void)user; return ((const bh_state *)state)->phase == BH_P_OVER; }

int bh_moves(const void *state, bk_move *out, int cap, void *user) {
  (void)user;
  const bh_state *st = state;
  int n = 0;
  bh_stats h;
  const bh_seat *p = &st->s[st->seat];
  switch (st->phase) {
  case BH_P_PICK:
    for (int i = 0; i < BH_YARD; i++)
      if (st->yard[i] != BH_NONE && n < cap) out[n++] = bh_mv(BH_MV_PICK, i, 0);
    if ((bh_can_lock(st, st->seat) || n == 0) && n < cap) out[n++] = bh_mv(BH_MV_PASS, 0, 0);
    break;
  case BH_P_PLACE:
    n = bh_place_options(st, st->seat, st->held, out, cap - 1);
    if (n > cap - 1) n = cap - 1;
    out[n++] = bh_mv(BH_MV_SCRAP, 0, 0);
    break;
  case BH_P_DECIDE:
    bh_hull_stats(p, &h);
    if (st->ask == BH_ASK_THRUST || st->ask == BH_ASK_FIRE) {
      int k = st->ask == BH_ASK_THRUST ? h.engines2 : h.cannons2;
      if (k > h.charges) k = h.charges;
      for (int i = 0; i <= k && n < cap; i++) out[n++] = bh_mv(BH_MV_CHARGE, i, 0);
    } else if (st->ask == BH_ASK_TAKE || st->ask == BH_ASK_DEFEND) {
      out[n++] = bh_mv(BH_MV_YES, 0, 0);
      out[n++] = bh_mv(BH_MV_NO, 0, 0);
    } else if (st->ask == BH_ASK_MOON) {
      for (int i = 0; i < bh_cards[st->card].nmoons; i++)
        if (!(st->fl_moons >> i & 1)) out[n++] = bh_mv(BH_MV_MOON, i, 0);
      out[n++] = bh_mv(BH_MV_NO, 0, 0);
    }
    break;
  default: break;
  }
  return n;
}

static bk_move tile_code(int d) { return bh_mv(BH_MV_TILE, d, 0); }

int bh_outcomes(const void *state, bk_move *out, uint32_t *w, int cap, void *user) {
  (void)user;
  const bh_state *st = state;
  int n = 0;
  if (st->phase == BH_P_REFILL) return bk_bag_outcomes(st->bag, BH_DESIGNS, out, w, cap, tile_code);
  if (st->phase == BH_P_DRAW) {
    for (int i = 0; i < BH_NCARDS && n < cap; i++)
      if (st->deck[i]) out[n] = bh_mv(BH_MV_CARD, i, 0), w[n++] = 1;
    return n;
  }
  if (st->phase == BH_P_ROLL) {
    for (int t = 2; t <= 12 && n < cap; t++) out[n] = bh_mv(BH_MV_LINE, t, 0), w[n++] = (uint32_t)(t <= 7 ? t - 1 : 13 - t);
    return n;
  }
  return 0;
}

void bh_apply(void *state, bk_move m, void *user) {
  (void)user;
  bh_state *st = state;
  int kind = bh_mv_kind(m), a = bk_move_field(m, 1), b = bk_move_field(m, 2);
  bh_seat *p = &st->s[st->seat];
  switch (st->phase) {
  case BH_P_REFILL: {
    if (kind != BH_MV_TILE || a >= BH_DESIGNS || !st->bag[a]) CW_FATAL("bolthaulers: refill %d", a);
    st->bag[a]--;
    if (st->opening) {
      st->yard[empty_yard_slot(st)] = (uint8_t)a;
      if (empty_yard_slot(st) < 0 || !bag_total(st)) st->opening = 0, st->phase = BH_P_PICK;
    } else {
      st->yard[st->refill_slot] = (uint8_t)a;
      end_build_turn(st);
    }
    return;
  }
  case BH_P_DRAW:
    if (kind != BH_MV_CARD || a >= BH_NCARDS || !st->deck[a]) CW_FATAL("bolthaulers: draw %d", a);
    st->deck[a] = 0;
    st->cards_left--;
    st->card = (uint8_t)a;
    st->fl_sub = st->fl_i = st->fl_shot = st->fl_line = st->fl_moons = 0;
    for (int s = 0; s < st->players; s++) st->s[s].loser = 0;
    st->phase = BH_P_DECIDE; /* resolve() sets the real phase */
    st->ask = 0;
    resolve(st);
    return;
  case BH_P_ROLL:
    if (kind != BH_MV_LINE || a < 2 || a > 12) CW_FATAL("bolthaulers: roll %d", a);
    st->fl_line = (uint8_t)a;
    st->shot_serial++;
    st->phase = BH_P_DECIDE;
    st->ask = 0;
    resolve(st);
    return;
  default: break;
  }
  st->moves++;
  switch (st->phase) {
  case BH_P_PICK:
    if (kind == BH_MV_PASS) {
      if (!bh_can_lock(st, st->seat) && yard_count(st)) CW_FATAL("bolthaulers: locking a hull that may not lock yet");
      lock_seat(st, st->seat);
      st->held = BH_NONE;
      next_builder(st);
      return;
    }
    if (kind != BH_MV_PICK || a >= BH_YARD || st->yard[a] == BH_NONE) CW_FATAL("bolthaulers: pick %d", a);
    st->held = st->yard[a];
    st->held_slot = (uint8_t)a;
    st->yard[a] = BH_NONE;
    st->phase = BH_P_PLACE;
    return;
  case BH_P_PLACE:
    if (kind == BH_MV_PLACE) {
      if (!bh_can_place(st, st->seat, st->held, a, b)) CW_FATAL("bolthaulers: place %d at %d turn %d", st->held, a, b);
      bh_cell *x = &p->cell[a];
      memset(x, 0, sizeof *x);
      x->design = st->held;
      x->turn = (uint8_t)b;
    } else if (kind == BH_MV_SCRAP) st->scrapped++;
    else CW_FATAL("bolthaulers: move %d while placing", kind);
    st->refill_slot = st->held_slot;
    st->held = BH_NONE;
    if (bag_total(st)) { st->phase = BH_P_REFILL; return; }
    end_build_turn(st);
    return;
  case BH_P_DECIDE: {
    const bh_card *cd = &bh_cards[st->card];
    switch (st->ask) {
    case BH_ASK_THRUST: {
      bh_stats h;
      bh_hull_stats(p, &h);
      if (kind != BH_MV_CHARGE || a > h.engines2 || a > h.charges) CW_FATAL("bolthaulers: thrust %d", a);
      for (int i = 0; i < a; i++) spend_charge(p);
      int thrust = h.thrust1 + 2 * a;
      if (thrust == 0) drop_out(p, BH_OUT_THRUST);
      else p->pos = (int16_t)(p->pos + thrust);
      st->fl_i++;
      break;
    }
    case BH_ASK_FIRE: {
      bh_stats h;
      bh_hull_stats(p, &h);
      if (kind != BH_MV_CHARGE || a > h.cannons2 || a > h.charges) CW_FATAL("bolthaulers: fire %d", a);
      for (int i = 0; i < a; i++) spend_charge(p);
      int f = fire_half(p, a);
      if (f > 2 * cd->strength) { ask(st, st->seat, BH_ASK_TAKE); return; }
      if (f < 2 * cd->strength) {
        p->loser = 1;
        if (cd->type == BH_C_PRESS) { remove_crew(p, cd->penalty); check_crew(p); }
      }
      st->fl_i++;
      break;
    }
    case BH_ASK_TAKE:
      if (kind != BH_MV_YES && kind != BH_MV_NO) CW_FATAL("bolthaulers: take %d", kind);
      if (cd->type == BH_C_RAIDERS || cd->type == BH_C_PRESS) {
        if (kind == BH_MV_YES) p->credits = (int16_t)(p->credits + cd->reward), p->pos = (int16_t)(p->pos - cd->days);
        st->fl_sub = 1, st->fl_i = 0, st->fl_shot = 0, st->fl_line = 0; /* the fight is over */
        if (cd->type == BH_C_PRESS) { st->fl_i = st->players; }
        else {
          bool any = false;
          for (int s = 0; s < st->players; s++) any |= st->s[s].loser && st->s[s].flying;
          if (!any) st->fl_shot = cd->nshots;
        }
      } else if (kind == BH_MV_YES) {
        if (cd->type == BH_C_DEPOT) load_goods(p, cd->goods[0]);
        else { remove_crew(p, cd->strength); p->credits = (int16_t)(p->credits + cd->reward); check_crew(p); }
        p->pos = (int16_t)(p->pos - cd->days);
        st->fl_i = st->players; /* taken: the card is done */
      } else st->fl_i++;
      break;
    case BH_ASK_DEFEND:
      if (kind == BH_MV_YES) {
        spend_charge(p);
        note_hit(st, st->seat, st->fl_cell, (bh_cards[st->card].shot[st->fl_shot] & BH_SHOT_BIG) ? BH_HIT_SHOT_DOWN : BH_HIT_DEFLECT);
      } else if (kind == BH_MV_NO) {
        note_hit(st, st->seat, st->fl_cell, BH_HIT_KNOCK);
        knock_off(st, st->seat, st->fl_cell);
      } else CW_FATAL("bolthaulers: defend %d", kind);
      st->fl_i++;
      break;
    case BH_ASK_MOON:
      if (kind == BH_MV_MOON) {
        if (a >= cd->nmoons || (st->fl_moons >> a & 1)) CW_FATAL("bolthaulers: moon %d", a);
        st->fl_moons |= (uint8_t)(1 << a);
        load_goods(p, cd->goods[a]);
        p->loser = 1; /* landed: loses days when the card ends */
      } else if (kind != BH_MV_NO) CW_FATAL("bolthaulers: moon move %d", kind);
      st->fl_i++;
      break;
    default: CW_FATAL("bolthaulers: a decision with nothing asked");
    }
    st->ask = 0;
    resolve(st);
    return;
  }
  default: CW_FATAL("bolthaulers: a move in phase %d", st->phase);
  }
}

int bh_winners(const bh_state *st) {
  if (st->phase != BH_P_OVER) return 0;
  int best = -32768, mask = 0;
  for (int s = 0; s < st->players; s++)
    if (st->s[s].credits > best) best = st->s[s].credits, mask = 1 << s;
    else if (st->s[s].credits == best) mask |= 1 << s;
  return mask;
}

/* ── judging a position ──────────────────────────────────────────────────────────────────────────── */

typedef struct bh_weights { float thrust, fire, crew, holds, charge, shield, exposed, tiles, held, lead, growth; } bh_weights;
static const bh_weights W_LEVEL[3] = {
  { 1.0f, 0.25f, 0.2f, 0.4f, 0.0f, 0.0f, 0.0f, 0.35f, 0.3f, 0.3f, 0.2f }, /* Easy: counts tiles, ignores open clamps */
  { 1.2f, 0.45f, 0.35f, 0.6f, 0.25f, 0.5f, 0.3f, 0.15f, 0.5f, 0.5f, 0.3f },
  { 1.3f, 0.55f, 0.45f, 0.75f, 0.35f, 0.7f, 0.45f, 0.12f, 0.6f, 0.6f, 0.35f },
};

/* the empty frame cells a hull can still grow into: reached from an open clamp through empty frame cells */
int bh_open_cells(const bh_state *st, int seat) {
  const bh_seat *p = &st->s[seat];
  uint8_t seen[BH_CELLS] = { 0 };
  int stack[BH_CELLS], n = 0, count = 0;
  for (int c = 0; c < BH_CELLS; c++) {
    if (p->cell[c].design == BH_NONE) continue;
    for (int d = 0; d < 4; d++) {
      int nb = neighbour(c, d);
      if (nb < 0 || seen[nb] || p->cell[nb].design != BH_NONE || !bh_in_frame(st->round, nb)) continue;
      if (bh_side_of(&p->cell[c], d) == BH_SMOOTH || bh_barrel_dir(&p->cell[c]) == d) continue;
      seen[nb] = 1, stack[n++] = nb;
    }
  }
  while (n) {
    int a = stack[--n];
    count++;
    for (int d = 0; d < 4; d++) {
      int b = neighbour(a, d);
      if (b >= 0 && !seen[b] && p->cell[b].design == BH_NONE && bh_in_frame(st->round, b)) seen[b] = 1, stack[n++] = b;
    }
  }
  return count;
}

static int popcount4(int m) { return (m & 1) + (m >> 1 & 1) + (m >> 2 & 1) + (m >> 3 & 1); }

static float hull_value(const bh_seat *p, const bh_weights *w) {
  bh_stats h;
  bh_hull_stats(p, &h);
  int boost = h.engines2 < h.charges ? h.engines2 : h.charges;
  float thrust = (float)(h.thrust1 + 2 * boost);
  float fire = (float)(h.fire_half + 3 * (h.cannons2 < h.charges ? h.cannons2 : h.charges)) * 0.5f;
  int crew = h.crew ? h.crew : h.bunks; /* a hull in the yard: its bunks will fill */
  float v = w->thrust * (thrust < 8 ? thrust : 8) + (thrust == 0 ? -12.0f : 0) + w->fire * (fire < 8 ? fire : 8) +
            w->crew * (float)(crew < 10 ? crew : 10) + w->holds * (float)(h.holds < 8 ? h.holds : 8) +
            w->charge * (float)h.charges + w->shield * (float)popcount4(h.shield_mask) - w->exposed * (float)h.exposed +
            w->tiles * (float)h.tiles;
  return v;
}

void bh_evaluate(const void *state, float *score, void *user) {
  const bh_state *st = state;
  const bh_weights *w = user ? (const bh_weights *)user : &W_LEVEL[2];
  if (st->phase == BH_P_OVER) {
    int win = bh_winners(st);
    for (int s = 0; s < st->players; s++)
      score[s] = (win >> s & 1) ? (popcount4(win) > 1 ? BK_WIN * 0.5f : BK_WIN) - (float)st->moves : BK_LOSS + (float)st->s[s].credits;
    return;
  }
  float f = (float)(st->round + 1);
  bool building = st->phase == BH_P_PICK || st->phase == BH_P_PLACE || st->phase == BH_P_REFILL;
  int nflying = 0, best_exposed = 999;
  for (int s = 0; s < st->players; s++)
    if (st->s[s].flying) { nflying++; int e = bh_exposed(&st->s[s]); if (e < best_exposed) best_exposed = e; }
  int last = -1, u = unlocked(st, &last);
  int rank_of[BK_MAX_SEATS] = { 0 };
  for (int i = 0, k = 0; i < st->players; i++)
    if (st->s[st->order[i]].flying) rank_of[st->order[i]] = k++;
  for (int s = 0; s < st->players; s++) {
    const bh_seat *p = &st->s[s];
    float v = (float)p->credits;
    if (building) {
      v += hull_value(p, w) * f * 0.5f;
      float rank = p->locked ? (float)p->lock_rank : (float)st->nlocked + (float)(u - 1) * 0.5f;
      int r0 = (int)rank;
      float lead = (float)bh_place_reward(st->round, r0) * (1 - (rank - (float)r0)) + (float)bh_place_reward(st->round, r0 + 1) * (rank - (float)r0);
      v += w->lead * lead;
      if (!p->locked) { /* a hull still building will grow into its open frame */
        int open = bh_open_cells(st, s);
        int left = bh_max_turns(st->round) - p->turns;
        if (p->catchup != BH_NONE && p->catchup < left) left = p->catchup;
        v += w->growth * f * (float)(open < left ? open : left);
      }
      if (st->phase == BH_P_PLACE && s == st->seat) v += w->held * f;
    } else {
      bh_stats h;
      bh_hull_stats(p, &h);
      float left = (float)st->cards_left / (float)bh_route_cards(st->round);
      v -= (float)p->lost;
      if (p->flying) {
        v += (float)h.cargo_value + (float)bh_place_reward(st->round, rank_of[s]) * 0.8f + (float)p->pos * 0.15f;
        if (h.exposed == best_exposed) v += (float)bh_tidy_reward(st->round) * 0.5f;
        v += hull_value(p, w) * f * 0.25f * left;
      } else v += (float)(h.cargo_value / 2);
    }
    score[s] = v;
  }
}

/* The CPUs search each chance event as one stand-in outcome instead of all of them: a refill as the commonest tile
 * left in the bag (public), a route card or a dice total picked from what is possible by the state hash (a fixed
 * sample, so a search is repeatable). Every outcome expanded would multiply through a flight of cards and rolls
 * with no decision in between and spend the whole budget one decision deep. The match itself draws from
 * bh_outcomes in full. */
static int outcomes_search(const void *state, bk_move *out, uint32_t *w, int cap, void *user) {
  const bh_state *st = state;
  if (cap < 1) return 0;
  if (st->phase == BH_P_REFILL) {
    int best = -1;
    for (int d = 0; d < BH_DESIGNS; d++)
      if (st->bag[d] && (best < 0 || st->bag[d] > st->bag[best])) best = d;
    if (best < 0) return 0;
    out[0] = bh_mv(BH_MV_TILE, best, 0), w[0] = 1;
    return 1;
  }
  bk_move all[16];
  uint32_t wt[16];
  int n = bh_outcomes(state, all, wt, 16, user);
  if (n <= 0) return 0;
  uint32_t total = 0;
  for (int i = 0; i < n; i++) total += wt[i];
  uint64_t h = cw_hash_bytes(st, sizeof *st, 0x5eed);
  uint32_t pick = (uint32_t)(h % total);
  int i = 0;
  while (pick >= wt[i]) pick -= wt[i++];
  out[0] = all[i], w[0] = 1;
  return 1;
}

static const bk_game RULES_LEVEL[3] = {
  { .players = 4, .state_size = sizeof(bh_state), .moves = bh_moves, .apply = bh_apply, .turn = bh_turn, .terminal = bh_terminal,
    .evaluate = bh_evaluate, .outcomes = outcomes_search, .user = (void *)&W_LEVEL[0] },
  { .players = 4, .state_size = sizeof(bh_state), .moves = bh_moves, .apply = bh_apply, .turn = bh_turn, .terminal = bh_terminal,
    .evaluate = bh_evaluate, .outcomes = outcomes_search, .user = (void *)&W_LEVEL[1] },
  { .players = 4, .state_size = sizeof(bh_state), .moves = bh_moves, .apply = bh_apply, .turn = bh_turn, .terminal = bh_terminal,
    .evaluate = bh_evaluate, .outcomes = outcomes_search, .user = (void *)&W_LEVEL[2] },
};
const bk_game BH_RULES = { .players = 4, .state_size = sizeof(bh_state), .moves = bh_moves, .apply = bh_apply, .turn = bh_turn,
                           .terminal = bh_terminal, .evaluate = bh_evaluate, .outcomes = bh_outcomes };
const bk_game *bh_rules_for_level(int level) { return &RULES_LEVEL[level < 0 ? 0 : level > 2 ? 2 : level]; }

/* ── labels ──────────────────────────────────────────────────────────────────────────────────────── */

#include <stdio.h>
void bh_label(const void *state, bk_move m, char *buf, size_t cap, void *user) {
  (void)user;
  const bh_state *st = state;
  int k = bh_mv_kind(m), a = bk_move_field(m, 1), b = bk_move_field(m, 2);
  switch (k) {
  case BH_MV_PICK: snprintf(buf, cap, "take yard tile %d", a + 1); break;
  case BH_MV_PASS: snprintf(buf, cap, "lock the hull"); break;
  case BH_MV_PLACE: snprintf(buf, cap, "bolt on at row %d column %d, %d quarter turns", a / BH_W + 1, a % BH_W + 1, b); break;
  case BH_MV_SCRAP: snprintf(buf, cap, "scrap the tile"); break;
  case BH_MV_CHARGE: snprintf(buf, cap, "charge %d twin %s", a, st->ask == BH_ASK_THRUST ? "thrusters" : "cannons"); break;
  case BH_MV_YES: snprintf(buf, cap, "yes"); break;
  case BH_MV_NO: snprintf(buf, cap, "no"); break;
  case BH_MV_MOON: snprintf(buf, cap, "land on moon %d", a + 1); break;
  case BH_MV_TILE: snprintf(buf, cap, "tile %d to the yard", a); break;
  case BH_MV_CARD: snprintf(buf, cap, "card %s", a < BH_NCARDS ? bh_cards[a].name : "?"); break;
  case BH_MV_LINE: snprintf(buf, cap, "dice %d", a); break;
  default: snprintf(buf, cap, "move %d", k); break;
  }
}
