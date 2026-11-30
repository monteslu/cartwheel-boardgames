/* Worsted match (game.h). */
#include "game.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/debug.h"
#include "cartwheel/shell.h"

const wo_state *wo_game_state(const wo_game *g) { return bk_match_state(g->match); }
bool wo_game_is_cpu(const wo_game *g, int seat) { return seat >= 0 && seat < g->players && g->seat[seat].kind == BK_SEAT_CPU; }
bool wo_game_any_person(const wo_game *g) {
  for (int i = 0; i < g->players; i++)
    if (g->seat[i].kind != BK_SEAT_CPU) return true;
  return false;
}
int wo_game_target_of(const wo_game *g, bk_move m) {
  for (int t = 0; t < LY_TARGETS; t++)
    if (g->tmove[t] == m) return t;
  return -1;
}
int wo_target_kind(const wo_game *g, int t) { return t >= 0 && t < LY_TARGETS && g->tmove[t] != BK_MOVE_NONE ? wo_mv_kind(g->tmove[t]) : 0; }

const char *const WO_KIND_KEYS[WO_KINDS] = { "", "build", "link", "sell", "develop", "loan", "scout", "pass", "card", "stop", "freedev", "market" };

/* the hand row: the seat's kinds of card, in card order, one place each (copies stack on it) */
static void lay_hand(wo_game *g, const wo_state *s, int seat) {
  int j = 0;
  for (int c = 0; c < WO_NCARD; c++) g->hand_slot[c] = seat >= 0 && s->p[seat].hand[c] > 0 && j < LY_HAND_SLOTS ? j++ : -1;
  g->hand_seat = seat;
}

/* the target a move stands on, and where */
static int target_for(const wo_game *g, const wo_state *s, bk_move m, t3_vec3 *at) {
  int k = wo_mv_kind(m), a = wo_mv_a(m), b = wo_mv_b(m);
  switch (k) {
  case WO_MV_BUILD: *at = ly_build(a, b, s->slot_owner[a] >= 0); return LY_T_BUILD0 + a * 2 + ly_half(a, b);
  case WO_MV_SELL: *at = ly_slot(a), at->y += 0.25f; return LY_T_SELL0 + a;
  case WO_MV_LINK: *at = ly_line(a); return LY_T_LINK0 + a;
  case WO_MV_MARKET: *at = ly_mslot(a), at->y += 0.1f; return LY_T_MKT0 + a;
  case WO_MV_DEVELOP:
  case WO_MV_FREEDEV: *at = ly_mat(a); return LY_T_MAT0 + a;
  case WO_MV_CARD:
    if (g->hand_slot[a] < 0) CW_FATAL("worsted: a card move for a card not in the hand row");
    *at = ly_hand(g->hand_slot[a]);
    return LY_T_CARD0 + a;
  case WO_MV_LOAN: *at = ly_button(LY_BTN_LOAN); return LY_T_BTN0 + LY_BTN_LOAN;
  case WO_MV_SCOUT: *at = ly_button(LY_BTN_SCOUT); return LY_T_BTN0 + LY_BTN_SCOUT;
  case WO_MV_PASS: *at = ly_button(LY_BTN_PASS); return LY_T_BTN0 + LY_BTN_PASS;
  case WO_MV_STOP: *at = ly_button(LY_BTN_DONE); return LY_T_BTN0 + LY_BTN_DONE;
  default: CW_FATAL("worsted: move kind %d has no target", k);
  }
  return -1;
}

/* (only for a person: a CPU still plays every move, through targets of its own) */
static bool hidden(const wo_game *g, bk_move m, int turn) {
  return g->hide && turn >= 0 && !g->cpu[turn] && strcmp(g->hide, WO_KIND_KEYS[wo_mv_kind(m)]) == 0;
}

/* lay the targets out for the moves legal now */
static void layout_targets(wo_game *g) {
  const wo_state *s = wo_game_state(g);
  int turn = bk_match_over(g->match) ? -1 : bk_match_turn(g->match);
  int was = turn >= 0 ? bk_select_target(g->sel, turn) : -1;
  t3_vec3 near = was >= 0 && g->tmove[was] != BK_MOVE_NONE ? g->tpos[was] : (t3_vec3){ NAN, 0, 0 };
  for (int t = 0; t < LY_TARGETS; t++) g->tmove[t] = BK_MOVE_NONE;
  lay_hand(g, s, turn >= 0 ? turn : s->cur);
  bk_move mv[BK_MAX_MOVES];
  int n = bk_match_over(g->match) ? 0 : bk_match_moves(g->match, mv, BK_MAX_MOVES);
  for (int i = 0; i < n; i++) {
    if (hidden(g, mv[i], turn)) continue;
    t3_vec3 at;
    int t = target_for(g, s, mv[i], &at);
    if (g->tmove[t] != BK_MOVE_NONE) CW_FATAL("worsted: two moves on target %d", t);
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
    /* a fresh decision starts on the move the table's own judgement likes (the suggestion) */
    float bv = -1e30f;
    int sug = -1;
    for (int t = 0; t < LY_TARGETS; t++)
      if (g->tmove[t] != BK_MOVE_NONE) {
        float v = wo_move_value(s, g->tmove[t]);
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
  wo_game *g = user;
  int target = wo_game_target_of(g, move);
  if (target < 0) CW_FATAL("worsted: the CPU's move 0x%llx has no target", (unsigned long long)move);
  if (!bk_cpu_press_toward_allow(bk_select_cursors(g->sel), NULL, allow, g->sel, seat, target, g->left, g->right, g->up, g->down,
                                 g->ok, out))
    CW_FATAL("worsted: the CPU's cursor cannot walk from target %d to %d", cw_cursors_target(bk_select_cursors(g->sel), seat), target);
  return true;
}

void wo_game_init(wo_game *g, cw_node parent) {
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
                                            .confirm = g->ok, .back = g->back, .pick_radius = 22 });
  for (int t = 0; t < LY_TARGETS; t++) {
    g->target[t] = cw_node_new("Node3D", "Target");
    cw_node_add_child(parent, g->target[t]);
    cw_node3d_set_position(g->target[t], (t3_vec3){ 0, -50, 0 });
    g->tmove[t] = BK_MOVE_NONE;
  }
  for (int c = 0; c < WO_NCARD; c++) g->hand_slot[c] = -1;
  cw_cursors_set_nodes(bk_select_cursors(g->sel), g->target, LY_TARGETS);
}

void wo_game_start(wo_game *g, uint64_t seed, bool fast) {
  bk_match_free(g->match);
  for (int s = 0; s < WO_MAX_P; s++) bk_cpu_free(g->cpu[s]), g->cpu[s] = NULL;
  int n = bk_lobby_seats(g->seat, WO_MAX_P);
  if (n == 1) g->seat[1] = (bk_seat){ BK_SEAT_CPU, 1 }, n = 2; /* alone at the table: a Normal CPU sits opposite */
  if (n < 2 || n > WO_MAX_P) CW_FATAL("worsted: %d players (2 to 4)", n);
  g->players = n;
  g->seed = seed;
  g->fast = fast;
  g->hide = cw_test_env("WORSTED_TEST_HIDE");
  wo_state s0;
  wo_setup(&s0, n);
  g->match = bk_match_new(&WO_RULES[n], &s0, seed);
  for (int s = 0; s < n; s++)
    if (g->seat[s].kind == BK_SEAT_CPU) {
      cw_search_options o;
      wo_cpu_options(g->seat[s].level, n, &o);
      g->cpu[s] = bk_cpu_new(wo_cpu_rules(g->seat[s].level, n), &(bk_cpu_desc){ .level = g->seat[s].level, .kind = o.kind, .options = &o,
                                                                              .next_press = enter_move, .user = g, .seed = bk_seed_mix(seed, (uint64_t)s),
                                                                              .think_ticks = fast ? 1 : 0, .press_gap = fast ? 1 : 0,
                                                                              .units_per_tick = fast ? 400000 : 3000 });
    }
  for (int t = 0; t < LY_TARGETS; t++) g->tmove[t] = BK_MOVE_NONE;
  for (int p = 0; p < WO_MAX_P; p++) bk_select_place(g->sel, p, -1);
  g->over_ticks = 0;
  g->targets_for = -1;
  const char *hp = cw_test_env("WORSTED_HELP"); /* 0: the how-to-play card stays shut (the launcher art) */
  g->help_open = !fast && wo_game_any_person(g) && !(hp && hp[0] == '0');
}

void wo_game_tick(wo_game *g) {
  if (bk_match_over(g->match)) {
    if (g->over_ticks++ == 0) {
      g->wins[wo_winner(wo_game_state(g))]++, g->matches++, g->games_done++;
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
      int k = wo_mv_kind(m);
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
