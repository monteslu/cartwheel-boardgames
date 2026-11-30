/* Kitamae match (game.h). */
#include "game.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/debug.h"
#include "cartwheel/shell.h"

const char *const KI_KIND_KEYS[KI_KINDS] = { "", "play", "lift", "drop", "buildnow", "build", "done", "prod", "coins",
                                             "buy", "sell", "copy", "card", "hire", "good", "draw" };

const ki_state *ki_game_state(const ki_game *g) { return bk_match_state(g->match); }
bool ki_game_is_cpu(const ki_game *g, int seat) { return seat >= 0 && seat < g->players && g->seat[seat].kind == BK_SEAT_CPU; }
bool ki_game_any_person(const ki_game *g) {
  for (int i = 0; i < g->players; i++)
    if (g->seat[i].kind != BK_SEAT_CPU) return true;
  return false;
}
int ki_game_target_of(const ki_game *g, bk_move m) {
  for (int t = 0; t < LY_TARGETS; t++)
    if (g->tmove[t] == m) return t;
  return -1;
}
int ki_target_kind(const ki_game *g, int t) { return t >= 0 && t < LY_TARGETS && g->tmove[t] != BK_MOVE_NONE ? ki_mv_kind(g->tmove[t]) : 0; }

t3_vec3 ki_traveller_pos(const ki_state *s, int seat, int i) {
  int l = s->p[seat].loc[i];
  if (l >= 0 && l < KI_NLINK) return ly_spot(l);
  if (l >= KI_LOC_TOWN) {
    t3_vec3 p = ly_in_town(l - KI_LOC_TOWN, seat, i >= 3);
    float a = 0.35f + 1.5707963f * (float)seat + (i >= 3 ? 0.6f : 0.0f) + 1.5707963f;
    float k = 0.16f * (float)(i % 3);
    p.x += cosf(a) * k, p.z += sinf(a) * k;
    return p;
  }
  return (t3_vec3){ 0, -50, 0 };
}

/* the target a move stands on, and where */
static int target_for(const ki_game *g, const ki_state *s, bk_move m, t3_vec3 *at) {
  int k = ki_mv_kind(m), a = ki_mv_a(m), b = ki_mv_b(m);
  switch (k) {
  case KI_MV_PLAY:
    for (int i = 0; i < g->hand_n; i++)
      if (g->hand_card[i] == a) { *at = ly_hand(i, g->hand_n); return LY_T_HAND0 + i; }
    CW_FATAL("kitamae: card %d is not in the hand shown", a);
    break;
  case KI_MV_LIFT: *at = ki_traveller_pos(s, s->cur, a); return LY_T_TRAV0 + a;
  case KI_MV_DROP: *at = ly_spot(a); return LY_T_LINK0 + a;
  case KI_MV_BUILDNOW: *at = ly_button(LY_BTN_BUILD); return LY_T_BTN0 + LY_BTN_BUILD;
  case KI_MV_DONE: *at = ly_button(LY_BTN_DONE); return LY_T_BTN0 + LY_BTN_DONE;
  case KI_MV_COINS: *at = ly_button(LY_BTN_COINS); return LY_T_BTN0 + LY_BTN_COINS;
  case KI_MV_BUILD: *at = ly_town(a); return LY_T_TOWN0 + a;
  case KI_MV_PROD: *at = ly_prov(a); return LY_T_PROV0 + a;
  case KI_MV_BUY: *at = ly_trade(a, 0); return LY_T_TRADE0 + 2 * a;
  case KI_MV_SELL: *at = ly_trade(a, 1); return LY_T_TRADE0 + 2 * a + 1;
  case KI_MV_COPY: *at = ly_pile(a); return LY_T_PILE0 + a;
  case KI_MV_CARD: *at = ly_market(a); return LY_T_MARKET0 + a;
  case KI_MV_HIRE: *at = ly_hire(a, b); return LY_T_HIRE0 + 2 * a + b;
  default: CW_FATAL("kitamae: move kind %d has no target", k);
  }
  return -1;
}

/* (only for a person: a CPU still plays every move, through targets of its own) */
static bool hidden(const ki_game *g, bk_move m, int turn) {
  return g->hide && turn >= 0 && !g->cpu[turn] && strcmp(g->hide, KI_KIND_KEYS[ki_mv_kind(m)]) == 0;
}

/* lay the targets out for the moves legal now */
static void layout_targets(ki_game *g) {
  const ki_state *s = ki_game_state(g);
  int turn = bk_match_turn(g->match);
  int was = turn >= 0 ? bk_select_target(g->sel, turn) : -1;
  t3_vec3 near = was >= 0 && g->tmove[was] != BK_MOVE_NONE ? g->tpos[was] : (t3_vec3){ NAN, 0, 0 };
  for (int t = 0; t < LY_TARGETS; t++) g->tmove[t] = BK_MOVE_NONE;
  /* the hand of the seat to move (or of the last to move once it is over) */
  int hs = turn >= 0 ? turn : s->cur;
  int8_t ids[KI_NCARD];
  int n = ki_hand(s, hs, ids);
  if (n > LY_HAND_MAX) CW_FATAL("kitamae: a hand of %d cards", n);
  g->hand_n = n, g->hand_seat = hs;
  for (int i = 0; i < LY_HAND_MAX; i++) g->hand_card[i] = (int8_t)(i < n ? ids[i] : -1);
  bk_move mv[BK_MAX_MOVES];
  int nm = bk_match_over(g->match) ? 0 : bk_match_moves(g->match, mv, BK_MAX_MOVES);
  for (int i = 0; i < nm; i++) {
    if (hidden(g, mv[i], turn)) continue;
    t3_vec3 at;
    int t = target_for(g, s, mv[i], &at);
    if (g->tmove[t] != BK_MOVE_NONE) CW_FATAL("kitamae: two moves on target %d", t);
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
        float v = ki_move_value(s, g->tmove[t]);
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
  ki_game *g = user;
  int target = ki_game_target_of(g, move);
  if (target < 0) CW_FATAL("kitamae: the CPU's move 0x%llx has no target", (unsigned long long)move);
  if (!bk_cpu_press_toward_allow(bk_select_cursors(g->sel), NULL, allow, g->sel, seat, target, g->left, g->right, g->up, g->down,
                                 g->ok, out))
    CW_FATAL("kitamae: the CPU's cursor cannot walk from target %d to %d", cw_cursors_target(bk_select_cursors(g->sel), seat), target);
  return true;
}

void ki_game_init(ki_game *g, cw_node parent) {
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
                                            .confirm = g->ok, .back = g->back, .pick_radius = 24 });
  for (int t = 0; t < LY_TARGETS; t++) {
    g->target[t] = cw_node_new("Node3D", "Target");
    cw_node_add_child(parent, g->target[t]);
    cw_node3d_set_position(g->target[t], (t3_vec3){ 0, -50, 0 });
    g->tmove[t] = BK_MOVE_NONE;
  }
  cw_cursors_set_nodes(bk_select_cursors(g->sel), g->target, LY_TARGETS);
}

void ki_game_start(ki_game *g, uint64_t seed, bool fast) {
  bk_match_free(g->match);
  for (int s = 0; s < KI_MAX_P; s++) bk_cpu_free(g->cpu[s]), g->cpu[s] = NULL;
  int n = bk_lobby_seats(g->seat, KI_MAX_P);
  if (n == 1) g->seat[1] = (bk_seat){ BK_SEAT_CPU, 1 }, n = 2; /* alone at the table: a Normal CPU sits opposite */
  if (n < 2 || n > KI_MAX_P) CW_FATAL("kitamae: %d players (2 to 4)", n);
  g->players = n;
  g->seed = seed;
  g->fast = fast;
  g->hide = cw_test_env("KITAMAE_TEST_HIDE");
  ki_state s0;
  ki_setup(&s0, n);
  g->match = bk_match_new(&KI_RULES[n], &s0, seed);
  for (int s = 0; s < n; s++)
    if (g->seat[s].kind == BK_SEAT_CPU) {
      cw_search_options o;
      ki_cpu_options(g->seat[s].level, &o);
      g->cpu[s] = bk_cpu_new(&KI_CPU_RULES[n], &(bk_cpu_desc){ .level = g->seat[s].level, .kind = CW_SEARCH_MCTS, .options = &o,
                                                          .next_press = enter_move, .user = g, .seed = bk_seed_mix(seed, (uint64_t)s),
                                                          .think_ticks = fast ? 1 : 0, .press_gap = fast ? 1 : 0,
                                                          .units_per_tick = fast ? 400000 : 3500 });
    }
  for (int t = 0; t < LY_TARGETS; t++) g->tmove[t] = BK_MOVE_NONE;
  for (int p = 0; p < KI_MAX_P; p++) bk_select_place(g->sel, p, -1);
  g->over_ticks = 0;
  g->targets_for = -1;
  const char *hp = cw_test_env("KITAMAE_HELP"); /* 0: the how-to-play card stays shut (the launcher art) */
  g->help_open = !fast && ki_game_any_person(g) && !(hp && hp[0] == '0');
}

void ki_game_tick(ki_game *g) {
  if (bk_match_over(g->match)) {
    if (g->over_ticks++ == 0) {
      g->wins[ki_winner(ki_game_state(g))]++, g->matches++, g->games_done++;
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
      int k = ki_mv_kind(m);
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
