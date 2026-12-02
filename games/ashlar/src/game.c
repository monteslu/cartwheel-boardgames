/* Ashlar match (game.h). */
#include "game.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/debug.h"
#include "cartwheel/shell.h"

const char *const AS_KIND_KEYS[AS_KINDS_N] = { "", "pick", "build", "stage", "sell", "chain", "trade", "npick", "nplay" };

const as_state *as_game_state(const as_game *g) { return bk_match_state(g->match); }
bool as_game_is_cpu(const as_game *g, int seat) { return seat >= 0 && seat < g->players && g->seat[seat].kind == BK_SEAT_CPU; }
bool as_game_any_person(const as_game *g) {
  for (int i = 0; i < g->players; i++)
    if (g->seat[i].kind != BK_SEAT_CPU) return true;
  return false;
}
int as_game_near_seat(const as_game *g) {
  for (int i = 0; i < g->players; i++)
    if (g->seat[i].kind != BK_SEAT_CPU) return i;
  return 0;
}
int as_game_target_of(const as_game *g, bk_move m) {
  for (int t = 0; t < LY_TARGETS; t++)
    if (g->tmove[t] == m) return t;
  return -1;
}

/* the kind of move: for a pick, the best kind its card offers (so the newcomer's cursor finds new kinds) */
static int move_kind(const as_state *s, bk_move m) {
  int k = as_mv_kind(m), p = s->cur;
  if (as_neutral_turn(s)) return k == AS_MV_PICK ? AS_KIND_NPICK : AS_KIND_NPLAY;
  if (k == AS_MV_PICK) return AS_KIND_PICK;
  if (k == AS_MV_STAGE) return AS_KIND_STAGE;
  if (k == AS_MV_SELL) return AS_KIND_SELL;
  if (k == AS_MV_BUILD) {
    as_pay pay;
    bool fr;
    as_can_build(s, p, as_type(s->p[as_decider(s)].hand[s->slot]), &pay, &fr);
    return fr ? AS_KIND_CHAIN : pay.bought ? AS_KIND_TRADE : AS_KIND_BUILD;
  }
  return 0;
}
int as_target_kind(const as_game *g, int t) {
  if (t < 0 || t >= LY_TARGETS || g->tmove[t] == BK_MOVE_NONE) return 0;
  return move_kind(as_game_state(g), g->tmove[t]);
}

t3_vec3 as_target_pos(const as_game *g, int t) {
  const as_state *s = as_game_state(g);
  if (t < LY_T_BUILD) {
    int n = s->phase == AS_PH_PICK || s->phase == AS_PH_ACT ? s->p[as_decider(s)].hand_n : 0;
    t3_vec3 p = ly_lifted(t, n);
    return p;
  }
  return ly_plaque(t - LY_T_BUILD);
}

/* the kinds of act a card in the hand offers now (bits of AS_KIND_*) */
unsigned as_card_kinds(const as_state *s, int slot) {
  if (as_neutral_turn(s)) return 1u << AS_KIND_NPLAY;
  as_state t = *s;
  t.phase = AS_PH_ACT, t.slot = (int8_t)slot;
  int p = s->cur;
  unsigned a = as_acts(&t, slot), k = 0;
  if (a >> AS_MV_SELL & 1) k |= 1u << AS_KIND_SELL;
  if (a >> AS_MV_STAGE & 1) k |= 1u << AS_KIND_STAGE;
  if (a >> AS_MV_BUILD & 1) {
    as_pay pay;
    bool fr;
    as_can_build(&t, p, as_type(s->p[p].hand[slot]), &pay, &fr);
    k |= 1u << (fr ? AS_KIND_CHAIN : pay.bought ? AS_KIND_TRADE : AS_KIND_BUILD);
  }
  return k;
}

static bool hidden(const as_game *g, int kind, int turn) {
  return g->hide && turn >= 0 && !g->cpu[turn] && strcmp(g->hide, AS_KIND_KEYS[kind]) == 0;
}

static int target_for(bk_move m) {
  switch (as_mv_kind(m)) {
  case AS_MV_PICK: return LY_T_HAND0 + as_mv_a(m);
  case AS_MV_BUILD: return LY_T_BUILD;
  case AS_MV_STAGE: return LY_T_STAGE;
  case AS_MV_SELL: return LY_T_SELL;
  default: CW_FATAL("ashlar: move kind %d has no target", as_mv_kind(m));
  }
  return -1;
}

void as_game_move_targets(as_game *g) {
  for (int t = 0; t < LY_TARGETS; t++)
    if (g->tmove[t] != BK_MOVE_NONE) cw_node3d_set_position(g->target[t], as_target_pos(g, t));
}

static void layout_targets(as_game *g) {
  const as_state *s = as_game_state(g);
  int turn = bk_match_turn(g->match);
  for (int t = 0; t < LY_TARGETS; t++) g->tmove[t] = BK_MOVE_NONE;
  bk_move mv[BK_MAX_MOVES];
  int n = bk_match_over(g->match) ? 0 : bk_match_moves(g->match, mv, BK_MAX_MOVES);
  for (int i = 0; i < n; i++) {
    if (turn >= 0 && hidden(g, move_kind(s, mv[i]), turn)) continue;
    int t = target_for(mv[i]);
    if (g->tmove[t] != BK_MOVE_NONE) CW_FATAL("ashlar: two moves on target %d", t);
    g->tmove[t] = mv[i];
  }
  for (int t = 0; t < LY_TARGETS; t++) {
    bool on = g->tmove[t] != BK_MOVE_NONE;
    cw_node3d_set_position(g->target[t], on ? as_target_pos(g, t) : (t3_vec3){ 0, -50, 0 });
    bk_select_set_enabled(g->sel, t, on);
  }
  if (turn >= 0) {
    /* a fresh decision starts on the move the rules' heuristic likes; the newcomer switch prefers a kind not made yet */
    int best = -1, fresh = -1;
    float bv = -1e30f;
    for (int t = 0; t < LY_TARGETS; t++) {
      if (g->tmove[t] == BK_MOVE_NONE) continue;
      float v = as_move_value(s, g->tmove[t]);
      if (v > bv) bv = v, best = t;
    }
    if (g->newcomer && !g->cpu[turn] && !as_neutral_turn(s)) { /* the rarest kind not made yet first: a chain, a trade, a stage, a build, a sale */
      static const int ORDER[5] = { AS_KIND_CHAIN, AS_KIND_TRADE, AS_KIND_STAGE, AS_KIND_BUILD, AS_KIND_SELL };
      for (int o = 0; o < 5 && fresh < 0; o++) {
        int k = ORDER[o];
        if (g->pad_kinds[k] + g->pointer_kinds[k] > 0 || hidden(g, k, turn)) continue;
        for (int t = 0; t < LY_TARGETS && fresh < 0; t++) {
          if (g->tmove[t] == BK_MOVE_NONE) continue;
          unsigned kinds = s->phase == AS_PH_PICK ? as_card_kinds(s, t) : 1u << move_kind(s, g->tmove[t]);
          if (kinds >> k & 1) fresh = t;
        }
      }
    }
    if (fresh >= 0) best = fresh;
    if (best >= 0) bk_select_place(g->sel, turn, best);
  }
  g->targets_for = bk_match_log_next(g->match);
}

static bool allow(int player, int target, void *user) { (void)player; return bk_select_enabled(user, target); }
static bool enter_move(const void *state, bk_move move, int seat, bk_press *out, void *user) {
  (void)state;
  as_game *g = user;
  int target = as_game_target_of(g, move);
  if (target < 0) CW_FATAL("ashlar: the CPU's move 0x%llx has no target", (unsigned long long)move);
  if (!bk_cpu_press_toward_allow(bk_select_cursors(g->sel), NULL, allow, g->sel, seat, target, g->left, g->right, g->up, g->down,
                                 g->ok, out))
    CW_FATAL("ashlar: the CPU's cursor cannot walk from target %d to %d", cw_cursors_target(bk_select_cursors(g->sel), seat), target);
  return true;
}

void as_game_init(as_game *g, cw_node parent) {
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
                                            .confirm = g->ok, .back = g->back, .pick_radius = 60 });
  for (int t = 0; t < LY_TARGETS; t++) {
    g->target[t] = cw_node_new("Node3D", "Target");
    cw_node_add_child(parent, g->target[t]);
    cw_node3d_set_position(g->target[t], (t3_vec3){ 0, -50, 0 });
    g->tmove[t] = BK_MOVE_NONE;
  }
  cw_cursors_set_nodes(bk_select_cursors(g->sel), g->target, LY_TARGETS);
}

void as_game_start(as_game *g, uint64_t seed, bool fast) {
  bk_match_free(g->match);
  for (int s = 0; s < AS_MAX_P; s++) bk_cpu_free(g->cpu[s]), g->cpu[s] = NULL;
  int n = bk_lobby_seats(g->seat, AS_MAX_P);
  /* a lone person plays two Normal CPUs (two seats play the neutral-city game) */
  if (n < AS_MIN_P)
    while (n < 3) g->seat[n++] = (bk_seat){ BK_SEAT_CPU, 1 };
  if (n > AS_MAX_P) CW_FATAL("ashlar: %d players (2 to 4)", n);
  g->players = n;
  g->seed = seed;
  g->fast = fast;
  g->hide = cw_test_env("ASHLAR_TEST_HIDE");
  const char *nc = cw_test_env("ASHLAR_NEWCOMER");
  g->newcomer = nc && nc[0] == '1';
  as_state s0;
  as_setup(&s0, n);
  g->match = bk_match_new(&AS_RULES[n], &s0, seed);
  for (int s = 0; s < n; s++)
    if (g->seat[s].kind == BK_SEAT_CPU) {
      cw_search_options o;
      as_cpu_options(g->seat[s].level, &o);
      g->cpu[s] = bk_cpu_new(&AS_RULES[n], &(bk_cpu_desc){ .level = g->seat[s].level, .kind = CW_SEARCH_MCTS, .options = &o,
                                                           .next_press = enter_move, .user = g, .seed = bk_seed_mix(seed, (uint64_t)s),
                                                           .think_ticks = fast ? 1 : 0, .press_gap = fast ? 1 : 0,
                                                           .units_per_tick = fast ? 400000 : 6000 });
    }
  for (int t = 0; t < LY_TARGETS; t++) g->tmove[t] = BK_MOVE_NONE;
  for (int p = 0; p < AS_MAX_P; p++) bk_select_place(g->sel, p, -1);
  /* (the kinds of move people made count across matches: the newcomer check reads them after the first game) */
  g->over_ticks = 0;
  g->targets_for = -1;
  const char *hp = cw_test_env("ASHLAR_HELP"); /* 0: the how-to-play card stays shut (the launcher art) */
  g->help_open = as_game_any_person(g) && !(hp && hp[0] == '0');
}

void as_game_tick(as_game *g) {
  if (bk_match_over(g->match)) {
    if (g->over_ticks++ == 0) {
      g->wins[as_winner(as_game_state(g))]++, g->matches++, g->games_done++;
      layout_targets(g);
    }
    return;
  }
  int turn = bk_match_turn(g->match);
  { /* test switch ASHLAR_PAUSE_AT=<age>:<pick>: play stops there (the launcher art's moments) */
    const char *pa = cw_test_env("ASHLAR_PAUSE_AT");
    const as_state *s = as_game_state(g);
    if (pa && pa[0] && pa[1] == 0x3a && (s->age > pa[0] - 0x30 || (s->age == pa[0] - 0x30 && s->pick >= atoi(pa + 2)))) return;
  }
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
    int k = move_kind(as_game_state(g), m);
    if (bk_match_play(g->match, m)) {
      g->decisions++;
      g->last_kind = k;
      if (g->cpu[turn]) g->cpu_moves++;
      else if (e.pointer) g->pointer_picks++, g->pointer_kinds[k]++;
      else g->pad_moves++, g->pad_kinds[k]++;
    }
  } else if (e.kind == BK_SEL_BACK && !g->cpu[turn] && bk_match_can_undo(g->match)) {
    int slot = as_game_state(g)->slot;
    if (bk_match_undo(g->match)) {
      g->undos++;
      layout_targets(g);
      if (slot >= 0) bk_select_place(g->sel, turn, LY_T_HAND0 + slot); /* back to the card put back */
    }
  }
  if (g->targets_for != bk_match_log_next(g->match)) layout_targets(g);
}
