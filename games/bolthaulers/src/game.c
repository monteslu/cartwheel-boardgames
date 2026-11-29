/* Bolt Haulers: the match and the table's selection (game.h). */
#include "game.h"

#include <stdio.h>
#include <string.h>

#include "cartwheel/shell.h"

const bh_state *bh_game_state(const bh_game *g) { return bk_match_state(g->match); }
bool bh_game_over(const bh_game *g) { return bk_match_over(g->match); }
int bh_game_turn(const bh_game *g) { return bk_match_over(g->match) ? -1 : bk_match_turn(g->match); }
bool bh_game_is_cpu(const bh_game *g, int seat) { return seat >= 0 && seat < g->players && g->cpu[seat] != NULL; }
int bh_game_cursor(const bh_game *g) {
  int s = bh_game_turn(g);
  return s >= 0 ? bk_select_target(g->sel, s) : -1;
}

/* the canonical turns that fit at a cell (PLACE) */
static int turns_at(const bh_state *st, int cell, int *out) {
  bk_move mv[BK_MAX_MOVES];
  int n = bh_place_options(st, st->seat, st->held, mv, BK_MAX_MOVES), k = 0;
  for (int i = 0; i < n; i++)
    if (bk_move_field(mv[i], 1) == cell) out[k++] = bk_move_field(mv[i], 2);
  return k;
}

static int legal_moves(const bh_game *g, bk_move *out) { return bk_match_moves(g->match, out, BK_MAX_MOVES); }

/* the ghost's turn at its cell: the current turn if it fits there, else the next turn that does */
static void snap_turn(bh_game *g, int step) {
  const bh_state *st = bh_game_state(g);
  if (g->ui_cell < 0) return;
  int t[4], n = turns_at(st, g->ui_cell, t);
  if (!n) { g->ui_cell = -1; return; }
  for (int k = 0; k < 4; k++) {
    int want = (g->ui_turn + step + k) & 3;
    for (int i = 0; i < n; i++)
      if (t[i] == want) { g->ui_turn = want; return; }
  }
}

static void refresh(bh_game *g) {
  const bh_state *st = bh_game_state(g);
  bool over = bh_game_over(g);
  bk_move mv[BK_MAX_MOVES];
  int n = over ? 0 : legal_moves(g, mv);
  bool want[TG_COUNT] = { false };
  g->nopts = 0;
  if (over) {
  } else if (st->phase == BH_P_PICK) {
    for (int i = 0; i < n; i++) {
      int k = bh_mv_kind(mv[i]);
      if (k == BH_MV_PICK) want[TG_YARD + bk_move_field(mv[i], 1)] = true;
      if (k == BH_MV_PASS) want[TG_LOCK] = true;
    }
  } else if (st->phase == BH_P_PLACE) {
    for (int i = 0; i < n; i++) {
      int k = bh_mv_kind(mv[i]);
      if (k == BH_MV_PLACE) want[TG_CELL + st->seat * BH_CELLS + bk_move_field(mv[i], 1)] = true;
      if (k == BH_MV_SCRAP) want[TG_SCRAP] = !(g->hide_scrap && !g->cpu[st->seat]); /* the control: a table that never offers scrap */
    }
    int t[4];
    if (g->ui_cell >= 0 && turns_at(st, g->ui_cell, t) > 1) want[TG_TURN] = true;
  } else if (st->phase == BH_P_DECIDE) {
    g->nopts = n < BH_MAX_OPTS ? n : BH_MAX_OPTS;
    if (n > BH_MAX_OPTS) CW_FATAL("bolthaulers: %d choices (the table shows %d)", n, BH_MAX_OPTS);
    for (int i = 0; i < g->nopts; i++) g->opts[i] = mv[i], want[TG_OPT + i] = true;
  }
  /* switch on before switching off, and touch only what changes: a cursor on a target switched off moves away */
  for (int t = 0; t < TG_COUNT; t++)
    if (want[t] && !bk_select_enabled(g->sel, t)) bk_select_set_enabled(g->sel, t, true);
  for (int t = 0; t < TG_COUNT; t++)
    if (!want[t] && bk_select_enabled(g->sel, t)) bk_select_set_enabled(g->sel, t, false);
}

static int target_of_move(const bh_game *g, bk_move m) {
  const bh_state *st = bh_game_state(g);
  switch (bh_mv_kind(m)) {
  case BH_MV_PICK: return TG_YARD + bk_move_field(m, 1);
  case BH_MV_PASS: return TG_LOCK;
  case BH_MV_PLACE: return TG_CELL + st->seat * BH_CELLS + bk_move_field(m, 1);
  case BH_MV_SCRAP: return TG_SCRAP;
  default:
    for (int i = 0; i < g->nopts; i++)
      if (g->opts[i] == m) return TG_OPT + i;
  }
  return -1;
}

/* a new decision for a seat: start its cursor on a suggestion (a person) or the first choice (a CPU) */
static void place_cursor(bh_game *g) {
  int s = bh_game_turn(g);
  if (s < 0) return;
  int at = bk_match_log_next(g->match);
  if (s == g->placed_seat && at == g->placed_log) return;
  g->placed_seat = s, g->placed_log = at;
  const bh_state *st = bh_game_state(g);
  refresh(g);
  g->suggest = BK_MOVE_NONE;
  int target = -1;
  if (!g->cpu[s]) {
    g->suggest = bh_cpu_move(st, 1, bk_seed_mix(g->seed, bk_match_hash(g->match)), NULL);
    target = target_of_move(g, g->suggest);
  }
  if (target < 0 || !bk_select_enabled(g->sel, target))
    for (int t = 0; t < TG_COUNT && target < 0; t++)
      if (bk_select_enabled(g->sel, t) && t != TG_TURN) target = t;
  if (st->phase == BH_P_PLACE) {
    g->ui_cell = target >= TG_CELL && target < TG_LOCK ? (target - TG_CELL) % BH_CELLS : -1;
    g->ui_turn = bh_mv_kind(g->suggest) == BH_MV_PLACE ? bk_move_field(g->suggest, 2) : 0;
    snap_turn(g, 0);
    refresh(g);
  } else g->ui_cell = -1;
  bk_select_place(g->sel, s, target);
}

/* ── CPU seats: the presses that enter their move ───────────────────────────────────────────────── */

static bool allow(int player, int target, void *user) { (void)player; return bk_select_enabled(user, target); }

static bool press(bh_game *g, cw_action a, bk_press *out) {
  memset(out, 0, sizeof *out);
  out->v[0] = (cw_action_value){ a, 1 };
  out->count = 1;
  out->hold = 1;
  return true;
}

static bool next_press(const void *state, bk_move m, int seat, bk_press *out, void *user) {
  (void)state;
  bh_game *g = user;
  refresh(g);
  int target = target_of_move(g, m);
  if (target < 0) CW_FATAL("bolthaulers cpu: no target for move kind %d", bh_mv_kind(m));
  if (bh_mv_kind(m) == BH_MV_PLACE && bk_select_target(g->sel, seat) == target && g->ui_turn != bk_move_field(m, 2))
    return press(g, g->act.turn, out);
  if (!bk_cpu_press_toward_allow(bk_select_cursors(g->sel), NULL, allow, g->sel, seat, target, g->act.left, g->act.right,
                                 g->act.up, g->act.down, g->act.ok, out))
    CW_FATAL("bolthaulers cpu: target %d cannot be reached", target);
  return true;
}

bk_move bh_game_cpu_intent(const bh_game *g) {
  int s = bh_game_turn(g);
  return s >= 0 && g->cpu[s] ? bk_cpu_intent(g->cpu[s]) : BK_MOVE_NONE;
}

/* ── lifetime and tick ──────────────────────────────────────────────────────────────────────────── */

void bh_game_init(bh_game *g, const bh_actions *act) {
  memset(g, 0, sizeof *g);
  g->act = *act;
  g->sel = bk_select_new(&(bk_select_desc){ .left = act->left, .right = act->right, .up = act->up, .down = act->down,
                                            .confirm = act->ok, .back = act->back });
  g->placed_seat = -1;
  g->ui_cell = -1;
}

void bh_game_start(bh_game *g, uint64_t seed) {
  bk_match_free(g->match);
  for (int s = 0; s < BK_MAX_SEATS; s++) bk_cpu_free(g->cpu[s]), g->cpu[s] = NULL;
  g->players = bk_lobby_seats(g->seat, BK_MAX_SEATS);
  if (g->players == 1) { /* one person: a Normal crew joins so there is a race */
    g->seat[1] = (bk_seat){ BK_SEAT_CPU, 1 };
    g->players = 2;
  }
  if (g->players < 2 || g->players > 4) CW_FATAL("bolthaulers: %d players (2 to 4)", g->players);
  g->seed = seed;
  bh_state s0;
  bh_new(&s0, g->players);
  g->match = bk_match_new(&BH_RULES, &s0, bk_seed_mix(seed, 0xb017ull));
  for (int s = 0; s < g->players; s++) {
    if (g->seat[s].kind == BK_SEAT_CPU) {
      cw_search_options o;
      bh_cpu_options(g->seat[s].level, g->players, &o);
      static const int UNITS[3] = { 4000, 8000, 25000 };
      int lv = g->seat[s].level < 0 ? 0 : g->seat[s].level > 2 ? 2 : g->seat[s].level;
      g->cpu[s] = bk_cpu_new(bh_rules_for_level(lv), &(bk_cpu_desc){ .level = lv, .options = &o, .units_per_tick = UNITS[lv], .think_ticks = g->fast ? 2 : 0, .press_gap = g->fast ? 1 : 0,
                                                                    .seed = bk_seed_mix(seed, (uint64_t)s + 11),
                                                                    .next_press = next_press, .user = g });
    }
    bk_select_place(g->sel, s, -1);
  }
  g->placed_seat = -1;
  g->placed_log = -1;
  g->ui_cell = -1;
  g->ui_turn = 0;
  g->over_ticks = 0;
  g->pad_moves = g->pointer_moves = g->cpu_moves = g->undos = g->turns_pressed = 0;
  g->kinds_pad = g->kinds_pointer = g->kinds_cpu = 0;
  place_cursor(g);
}

static bool play(bh_game *g, int seat, bk_move m, bool pointer) {
  if (!bk_match_play(g->match, m)) CW_FATAL("bolthaulers: the table chose an illegal move (kind %d)", bh_mv_kind(m));
  int bit = 1 << bh_mv_kind(m);
  if (g->cpu[seat]) g->cpu_moves++, g->kinds_cpu |= bit;
  else if (pointer) g->pointer_moves++, g->kinds_pointer |= bit;
  else g->pad_moves++, g->kinds_pad |= bit;
  return true;
}

bool bh_game_tick(bh_game *g) {
  if (!g->match) return false;
  for (int s = 0; s < g->players; s++) {
    if (!g->cpu[s]) continue;
    cw_action_value v[4];
    int n = bk_cpu_tick(g->cpu[s], g->match, s, v, 4);
    cw_input_set_actions(s, v, n);
  }
  if (bh_game_over(g)) {
    if (g->over_ticks++ == 0) {
      int w = bh_winners(bh_game_state(g));
      for (int s = 0; s < g->players; s++) g->wins[s] += w >> s & 1;
      g->matches++;
    }
    return false;
  }
  place_cursor(g);
  int seat = bh_game_turn(g);
  cw_shell_set_turn(seat); /* hot seats: the free pads drive the seat to move */
  refresh(g);
  const bh_state *st = bh_game_state(g);
  if (!g->cpu[seat]) bk_select_feed(g->sel, seat);
  bk_sel_event e = bk_select_tick(g->sel, seat);
  bool landed = false;
  int t = bk_select_target(g->sel, seat);
  if (st->phase == BH_P_PLACE && t >= TG_CELL && t < TG_LOCK && (t - TG_CELL) % BH_CELLS != g->ui_cell) {
    g->ui_cell = (t - TG_CELL) % BH_CELLS; /* the ghost follows the cursor onto a cell */
    snap_turn(g, 0);
  }
  if (st->phase == BH_P_PLACE && cw_action_just_pressed(seat, g->act.turn) && g->ui_cell >= 0) {
    snap_turn(g, 1);
    g->turns_pressed++;
  }
  if (e.kind == BK_SEL_CONFIRM && e.target >= 0) {
    int tg = e.target;
    if (tg >= TG_YARD && tg < TG_CELL) landed = play(g, seat, bh_mv(BH_MV_PICK, tg - TG_YARD, 0), e.pointer);
    else if (tg == TG_LOCK) landed = play(g, seat, bh_mv(BH_MV_PASS, 0, 0), e.pointer);
    else if (tg >= TG_CELL && tg < TG_LOCK) {
      int cell = (tg - TG_CELL) % BH_CELLS;
      if (cell != g->ui_cell) { g->ui_cell = cell; snap_turn(g, 0); }
      if (g->ui_cell >= 0) landed = play(g, seat, bh_mv(BH_MV_PLACE, g->ui_cell, g->ui_turn), e.pointer);
    } else if (tg == TG_SCRAP) landed = play(g, seat, bh_mv(BH_MV_SCRAP, 0, 0), e.pointer);
    else if (tg == TG_TURN) {
      snap_turn(g, 1);
      g->turns_pressed++;
      if (g->ui_cell >= 0) bk_select_place(g->sel, seat, TG_CELL + seat * BH_CELLS + g->ui_cell); /* back to the tile */
    } else if (tg >= TG_OPT && tg < TG_OPT + g->nopts) landed = play(g, seat, g->opts[tg - TG_OPT], e.pointer);
  } else if (e.kind == BK_SEL_BACK && st->phase == BH_P_PLACE && !g->cpu[seat]) {
    int slot = st->held_slot;
    if (bk_match_undo(g->match)) {
      g->undos++;
      g->placed_seat = -1;
      place_cursor(g);
      bk_select_place(g->sel, seat, TG_YARD + slot); /* the cursor goes back with the tile */
      g->ui_cell = -1;
    }
  }
  if (landed) place_cursor(g);
  refresh(g);
  return landed;
}

void bh_option_label(const bh_game *g, int i, char *buf, int cap) {
  const bh_state *st = bh_game_state(g);
  if (i < 0 || i >= g->nopts) { snprintf(buf, (size_t)cap, "%s", ""); return; }
  bk_move m = g->opts[i];
  int k = bh_mv_kind(m), a = bk_move_field(m, 1);
  const bh_card *cd = st->card != BH_NONE ? &bh_cards[st->card] : NULL;
  switch (k) {
  case BH_MV_CHARGE:
    if (a == 0) snprintf(buf, (size_t)cap, "No charge");
    else snprintf(buf, (size_t)cap, "Charge %d", a);
    break;
  case BH_MV_YES:
    if (st->ask == BH_ASK_DEFEND) snprintf(buf, (size_t)cap, "%s", cd && cd->type != BH_C_RAIDERS && !(cd->shot[st->fl_shot] & BH_SHOT_BIG) ? "Raise deflector" : (cd && (cd->shot[st->fl_shot] & BH_SHOT_BIG)) ? "Fire twin cannon" : "Raise deflector");
    else if (cd && cd->type == BH_C_DEPOT) snprintf(buf, (size_t)cap, "Strip it");
    else if (cd && cd->type == BH_C_HULK) snprintf(buf, (size_t)cap, "Trade crew");
    else snprintf(buf, (size_t)cap, "Take bounty");
    break;
  case BH_MV_NO:
    if (st->ask == BH_ASK_DEFEND) snprintf(buf, (size_t)cap, "Take the hit");
    else if (st->ask == BH_ASK_MOON) snprintf(buf, (size_t)cap, "Fly past");
    else snprintf(buf, (size_t)cap, "Pass it by");
    break;
  case BH_MV_MOON: snprintf(buf, (size_t)cap, "Moon %d", a + 1); break;
  default: snprintf(buf, (size_t)cap, "?"); break;
  }
}
