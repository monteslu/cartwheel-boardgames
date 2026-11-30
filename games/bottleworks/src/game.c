/* Bottleworks match (game.h). */
#include "game.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/debug.h"
#include "cartwheel/shell.h"

const bw_state *bw_game_state(const bw_game *g) { return bk_match_state(g->match); }
bool bw_game_is_cpu(const bw_game *g, int seat) { return seat >= 0 && seat < g->players && g->seat[seat].kind == BK_SEAT_CPU; }
bool bw_game_any_person(const bw_game *g) {
  for (int i = 0; i < g->players; i++)
    if (g->seat[i].kind != BK_SEAT_CPU) return true;
  return false;
}
int bw_game_target_of(const bw_game *g, bk_move m) {
  for (int t = 0; t < LY_TARGETS; t++)
    if (g->tmove[t] == m) return t;
  return -1;
}
int bw_target_kind(const bw_game *g, int t) { return t >= 0 && t < LY_TARGETS && g->tmove[t] != BK_MOVE_NONE ? bw_mv_kind(g->tmove[t]) : 0; }

const char *const BW_KIND_KEYS[BW_MV_KINDS] = { "", "pick", "bid", "pass", "pledge", "column", "enough", "buy", "place", "keep", "setkept", "tear", "done", "hire", "run" };

static bool option_kind(int k) {
  return k == BW_MV_BID || k == BW_MV_PASS || k == BW_MV_PLEDGE || k == BW_MV_ENOUGH || k == BW_MV_KEEP || k == BW_MV_DONE || k == BW_MV_HIRE || k == BW_MV_RUN;
}

/* the target a (non-option) move stands on, and where */
static int target_for(const bw_state *s, bk_move m, t3_vec3 *at) {
  int k = bw_mv_kind(m), a = bw_mv_a(m), c = s->cur, n = s->players;
  switch (k) {
  case BW_MV_PICK: *at = ly_order(a); return LY_T_ORDER0 + a;
  case BW_MV_COLUMN: *at = ly_column(a); return LY_T_COL0 + a;
  case BW_MV_BUY: *at = ly_market(a); return LY_T_MKT0 + a;
  case BW_MV_PLACE:
  case BW_MV_TEAR: *at = ly_bay(n, c, a); return LY_T_BAY0 + a;
  case BW_MV_SETKEPT: *at = ly_kept(n, c, a); return LY_T_KEPT0 + a;
  default: CW_FATAL("bottleworks: move kind %d has no target", k);
  }
  return -1;
}

/* (only for a person: a CPU still plays every move, through targets of its own) */
static bool hidden(const bw_game *g, bk_move m, int turn) {
  return g->hide && turn >= 0 && !g->cpu[turn] && strcmp(g->hide, BW_KIND_KEYS[bw_mv_kind(m)]) == 0;
}

/* lay the targets out for the moves legal now */
static void layout_targets(bw_game *g) {
  const bw_state *s = bw_game_state(g);
  int turn = bk_match_turn(g->match);
  int was = turn >= 0 ? bk_select_target(g->sel, turn) : -1;
  t3_vec3 near = was >= 0 && g->tmove[was] != BK_MOVE_NONE ? g->tpos[was] : (t3_vec3){ NAN, 0, 0 };
  for (int t = 0; t < LY_TARGETS; t++) g->tmove[t] = BK_MOVE_NONE;
  bk_move mv[BK_MAX_MOVES];
  int n = bk_match_over(g->match) || turn < 0 ? 0 : bk_match_moves(g->match, mv, BK_MAX_MOVES);
  int nopt = 0;
  for (int i = 0; i < n; i++) nopt += option_kind(bw_mv_kind(mv[i])) && !hidden(g, mv[i], turn);
  if (nopt > LY_OPTS) CW_FATAL("bottleworks: %d options, %d plates", nopt, LY_OPTS);
  g->nopts = nopt;
  int oi = 0;
  for (int i = 0; i < n; i++) {
    if (hidden(g, mv[i], turn)) continue;
    t3_vec3 at;
    int t;
    if (option_kind(bw_mv_kind(mv[i]))) {
      t = LY_T_OPT0 + oi;
      at = ly_option(oi++, nopt);
    } else
      t = target_for(s, mv[i], &at);
    if (g->tmove[t] != BK_MOVE_NONE) CW_FATAL("bottleworks: two moves on target %d", t);
    g->tmove[t] = mv[i];
    g->tpos[t] = at;
  }
  int best = -1;
  float bd = 1e30f;
  for (int t = 0; t < LY_TARGETS; t++) {
    bool on = g->tmove[t] != BK_MOVE_NONE;
    cw_node3d_set_position(g->target[t], on ? g->tpos[t] : (t3_vec3){ 0, -50, 0 });
    bk_select_set_enabled(g->sel, t, on);
    if (on && !isnan(near.x)) {
      float dx = g->tpos[t].x - near.x, dz = g->tpos[t].z - near.z, d = dx * dx + dz * dz;
      if (d < bd) bd = d, best = t;
    }
  }
  if (turn >= 0) {
    /* a fresh decision starts on the move the rules' own heuristic likes (the suggestion) */
    float bv = -1e30f;
    int sug = -1;
    for (int t = 0; t < LY_TARGETS; t++)
      if (g->tmove[t] != BK_MOVE_NONE) {
        float v = bw_move_value(s, g->tmove[t]);
        if (v > bv) bv = v, sug = t;
      }
    if (sug >= 0) best = sug;
    if (best >= 0) bk_select_place(g->sel, turn, best);
  }
  g->targets_for = bk_match_log_next(g->match);
}

/* the CPU's next press: walk the cursor toward the move's target over the targets on now, then confirm */
static bool allow(int player, int target, void *user) { (void)player; return bk_select_enabled(user, target); }
static bool enter_move(const void *state, bk_move move, int seat, bk_press *out, void *user) {
  (void)state;
  bw_game *g = user;
  int target = bw_game_target_of(g, move);
  if (target < 0) CW_FATAL("bottleworks: the CPU's move 0x%llx has no target", (unsigned long long)move);
  if (!bk_cpu_press_toward_allow(bk_select_cursors(g->sel), NULL, allow, g->sel, seat, target, g->left, g->right, g->up, g->down, g->ok, out))
    CW_FATAL("bottleworks: the CPU's cursor cannot walk from target %d to %d", cw_cursors_target(bk_select_cursors(g->sel), seat), target);
  return true;
}

void bw_game_init(bw_game *g, cw_node parent) {
  memset(g, 0, sizeof *g);
  static const char *const NAMES[6] = { "left", "right", "up", "down", "ok", "back" };
  static const char *const BINDS[6] = {
    "pad:left, axis:lx-@0.5, key:left, key:a", "pad:right, axis:lx+@0.5, key:right, key:d",
    "pad:up, axis:ly-@0.5, key:up, key:w", "pad:down, axis:ly+@0.5, key:down, key:s",
    "pad:south, key:space, key:return", "pad:east, key:backspace",
  };
  cw_action *acts[6] = { &g->left, &g->right, &g->up, &g->down, &g->ok, &g->back };
  for (int i = 0; i < 6; i++) {
    *acts[i] = cw_action_add(NAMES[i], 0.5f);
    cw_action_bind_text(*acts[i], BINDS[i]);
  }
  g->sel = bk_select_new(&(bk_select_desc){ .left = g->left, .right = g->right, .up = g->up, .down = g->down,
                                            .confirm = g->ok, .back = g->back, .pick_radius = 34 });
  for (int t = 0; t < LY_TARGETS; t++) {
    g->target[t] = cw_node_new("Node3D", "Target");
    cw_node_add_child(parent, g->target[t]);
    cw_node3d_set_position(g->target[t], (t3_vec3){ 0, -50, 0 });
    g->tmove[t] = BK_MOVE_NONE;
  }
  cw_cursors_set_nodes(bk_select_cursors(g->sel), g->target, LY_TARGETS);
}

void bw_game_start(bw_game *g, uint64_t seed, bool fast) {
  bk_match_free(g->match);
  for (int s = 0; s < BW_MAX_P; s++) bk_cpu_free(g->cpu[s]), g->cpu[s] = NULL;
  int n = bk_lobby_seats(g->seat, BW_MAX_P);
  if (n == 1) g->seat[1] = (bk_seat){ BK_SEAT_CPU, 1 }, n = 2; /* alone at the table: a Normal CPU sits opposite */
  if (n < 2 || n > BW_MAX_P) CW_FATAL("bottleworks: %d players (2 to 4)", n);
  g->players = n;
  g->seed = seed;
  g->fast = fast;
  g->hide = cw_test_env("BOTTLEWORKS_TEST_HIDE");
  bw_state s0;
  bw_setup(&s0, n);
  g->match = bk_match_new(&BW_RULES[n], &s0, seed);
  for (int s = 0; s < n; s++)
    if (g->seat[s].kind == BK_SEAT_CPU) {
      cw_search_options o;
      bw_cpu_options(g->seat[s].level, &o);
      g->cpu[s] = bk_cpu_new(&BW_CPU_RULES[n], &(bk_cpu_desc){ .level = g->seat[s].level, .kind = CW_SEARCH_MCTS, .options = &o,
                                                              .next_press = enter_move, .user = g, .seed = bk_seed_mix(seed, (uint64_t)s),
                                                              .think_ticks = fast ? 1 : 0, .press_gap = fast ? 1 : 0,
                                                              .units_per_tick = fast ? 400000 : 3000 }); /* (a Hard search is about 200000 nodes: a second of thinking, a few ms a frame) */
    }
  for (int t = 0; t < LY_TARGETS; t++) g->tmove[t] = BK_MOVE_NONE;
  for (int p = 0; p < BW_MAX_P; p++) bk_select_place(g->sel, p, -1);
  g->over_ticks = 0;
  g->targets_for = -1;
  const char *hp = cw_test_env("BOTTLEWORKS_HELP"); /* 0: the how-to-play card stays shut (the launcher art) */
  g->help_open = !fast && bw_game_any_person(g) && !(hp && hp[0] == '0');
}

void bw_game_tick(bw_game *g) {
  if (bk_match_over(g->match)) {
    if (g->over_ticks++ == 0) {
      g->wins[bw_winner(bw_game_state(g))]++, g->matches++, g->games_done++;
      layout_targets(g);
    }
    return;
  }
  int turn = bk_match_turn(g->match);
  cw_shell_set_turn(turn); /* hot seats: the free pads drive the seat whose turn it is */
  if (g->targets_for != bk_match_log_next(g->match)) layout_targets(g);
  for (int p = 0; p < g->players; p++)
    if (g->cpu[p]) {
      cw_action_value v[4];
      int n = bk_cpu_tick(g->cpu[p], g->match, p, v, 4);
      cw_input_set_actions(p, v, n);
    }
  if (g->help_open) { /* the card is up: a person's confirm or back closes it; CPUs play on under it */
    for (int p = 0; p < g->players; p++)
      if (!g->cpu[p] && (cw_action_just_pressed(p, g->ok) || cw_action_just_pressed(p, g->back))) g->help_open = false;
    if (!g->cpu[turn]) return;
  }
  if (!g->cpu[turn]) bk_select_feed(g->sel, turn);
  bk_sel_event e = bk_select_tick(g->sel, turn);
  if (e.kind == BK_SEL_CONFIRM && e.target >= 0 && g->tmove[e.target] != BK_MOVE_NONE) {
    bk_move m = g->tmove[e.target];
    if (bk_match_play(g->match, m)) {
      int k = bw_mv_kind(m);
      /* a bid, a drop-out or a run plan hands the choice to another seat for good */
      if (k == BW_MV_BID || k == BW_MV_PASS || k == BW_MV_HIRE || k == BW_MV_RUN) bk_match_seal(g->match);
      g->decisions++;
      g->last_kind = k;
      if (g->cpu[turn]) g->cpu_moves++;
      else if (e.pointer) g->pointer_picks++, g->pointer_kinds[k]++;
      else g->pad_moves++, g->pad_kinds[k]++;
    }
  } else if (e.kind == BK_SEL_BACK && !g->cpu[turn] && bk_match_can_undo(g->match)) {
    if (bk_match_undo(g->match)) g->undos++;
  }
  if (g->targets_for != bk_match_log_next(g->match)) layout_targets(g);
}
