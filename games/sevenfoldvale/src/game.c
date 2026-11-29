/* Sevenfold Vale match (game.h). */
#include "game.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/shell.h"

const sv_state *sv_game_state(const sv_game *g) { return bk_match_state(g->match); }
bool sv_game_is_cpu(const sv_game *g, int seat) { return seat >= 0 && seat < g->players && g->seat[seat].kind == BK_SEAT_CPU; }
bool sv_game_any_person(const sv_game *g) {
  for (int i = 0; i < g->players; i++)
    if (g->seat[i].kind != BK_SEAT_CPU) return true;
  return false;
}
int sv_game_target_of(const sv_game *g, bk_move m) {
  for (int t = 0; t < SV_TARGETS; t++)
    if (g->tmove[t] == m) return t;
  return -1;
}

/* is this move an option plaque (not a place on the table)? */
static bool is_option(bk_move m) {
  switch (sv_mv_kind(m)) {
  case SV_MV_FOLK:
  case SV_MV_SHIP:
  case SV_MV_DIG:
  case SV_MV_SPECIAL:
  case SV_MV_PASS:
  case SV_MV_BUILD:
  case SV_MV_LEAVE:
  case SV_MV_SHRINE:
  case SV_MV_KEEP:
  case SV_MV_TOWN:
  case SV_MV_TAKE:
  case SV_MV_DECLINE: return true;
  default: return false;
  }
}

/* the cursor's first stand for a fresh decision: the rules' own favourite; a newcomer test seat tries a kind of
 * move it has not made yet first (passing last) */
static float start_value(const sv_game *g, const sv_state *s, int seat, bk_move m) {
  float v = sv_move_value(s, m);
  if (g->newcomer && seat >= 0) {
    int k = sv_mv_kind(m);
    if (!g->kinds_done[seat][k] && k != SV_MV_PASS) v += 100;
    /* the boon with a free step brings a kind of move of its own */
    if (k == SV_MV_BOON && sv_mv_a(m) == 0 && !g->kinds_done[seat][SV_MV_SPECIAL]) v += 50;
    /* it builds in a cluster beside rivals: towns and power offers come sooner */
    if (k == SV_MV_SETTLE) v += sv_newcomer_bias(s, seat, sv_mv_a(m));
    if (k == SV_MV_KEEP) v += 5; /* the dearer of the two first, while it is affordable */
    /* a market upgrade leads to the shrine and the keep */
    if (k == SV_MV_UPGRADE && sv_mv_b(m) == 0 && (!g->kinds_done[seat][SV_MV_SHRINE] || !g->kinds_done[seat][SV_MV_KEEP])) v += 60;
  }
  return v;
}

static void layout_targets(sv_game *g) {
  const sv_state *s = sv_game_state(g);
  int turn = bk_match_turn(g->match);
  for (int t = 0; t < SV_TARGETS; t++) g->tmove[t] = BK_MOVE_NONE;
  bk_move mv[BK_MAX_MOVES];
  int n = bk_match_over(g->match) ? 0 : bk_match_moves(g->match, mv, BK_MAX_MOVES), opts = 0;
  for (int i = 0; i < n; i++) opts += is_option(mv[i]);
  if (opts > SV_OPTS) CW_FATAL("sevenfoldvale: %d option plaques (at most %d)", opts, SV_OPTS);
  g->nopts = opts;
  int o = 0;
  for (int i = 0; i < n; i++) {
    int k = sv_mv_kind(mv[i]), a = sv_mv_a(mv[i]), t;
    t3_vec3 at;
    if (is_option(mv[i])) t = SV_T_OPT0 + o, at = sv_opt_at(o, opts), o++;
    else if (k == SV_MV_PATH) t = SV_T_PATH0 + a, at = sv_path_at(a);
    else if (k == SV_MV_POWER) t = SV_T_POWER0 + a, at = sv_power_at(a);
    else if (k == SV_MV_BOON) t = SV_T_BOON0 + a, at = sv_boon_at(s, a);
    else t = SV_T_HEX0 + a, at = sv_hex_at(a, sv_ground(s->terrain[a]) + 0.02f);
    if (g->tmove[t] != BK_MOVE_NONE) CW_FATAL("sevenfoldvale: two moves on target %d", t);
    g->tmove[t] = mv[i];
    g->tpos[t] = at;
  }
  int best = -1;
  float bv = -1e30f;
  for (int t = 0; t < SV_TARGETS; t++) {
    bool on = g->tmove[t] != BK_MOVE_NONE;
    cw_node3d_set_position(g->target[t], on ? g->tpos[t] : (t3_vec3){ 0, -50, 0 });
    bk_select_set_enabled(g->sel, t, on);
    if (on) {
      float v = start_value(g, s, turn, g->tmove[t]);
      if (v > bv) bv = v, best = t;
    }
  }
  if (turn >= 0 && best >= 0) bk_select_place(g->sel, turn, best);
  g->targets_for = bk_match_log_next(g->match);
}

/* the CPU's next press: walk the cursor toward the move's target over the targets on now, then confirm */
static bool allow(int player, int target, void *user) { (void)player; return bk_select_enabled(user, target); }
static bool enter_move(const void *state, bk_move move, int seat, bk_press *out, void *user) {
  (void)state;
  sv_game *g = user;
  int target = sv_game_target_of(g, move);
  if (target < 0) CW_FATAL("sevenfoldvale: the CPU's move 0x%llx has no target", (unsigned long long)move);
  if (!bk_cpu_press_toward_allow(bk_select_cursors(g->sel), NULL, allow, g->sel, seat, target, g->left, g->right, g->up, g->down,
                                 g->ok, out))
    CW_FATAL("sevenfoldvale: the CPU's cursor cannot walk from target %d to %d", cw_cursors_target(bk_select_cursors(g->sel), seat), target);
  return true;
}

void sv_game_init(sv_game *g, cw_node parent) {
  memset(g, 0, sizeof *g);
  static const char *const NAMES[7] = { "left", "right", "up", "down", "ok", "back", "how_to_play" };
  static const char *const BINDS[7] = {
    "pad:left, axis:lx-@0.5, key:left, key:a", "pad:right, axis:lx+@0.5, key:right, key:d",
    "pad:up, axis:ly-@0.5, key:up, key:w", "pad:down, axis:ly+@0.5, key:down, key:s",
    "pad:south, key:space, key:return", "pad:east, key:backspace", "pad:north, key:h",
  };
  cw_action *acts[7] = { &g->left, &g->right, &g->up, &g->down, &g->ok, &g->back, &g->help };
  for (int i = 0; i < 7; i++) {
    *acts[i] = cw_action_add(NAMES[i], 0.5f);
    cw_action_bind_text(*acts[i], BINDS[i]);
  }
  g->sel = bk_select_new(&(bk_select_desc){ .left = g->left, .right = g->right, .up = g->up, .down = g->down,
                                            .confirm = g->ok, .back = g->back, .pick_radius = 34 });
  for (int t = 0; t < SV_TARGETS; t++) {
    g->target[t] = cw_node_new("Node3D", "Target");
    cw_node_add_child(parent, g->target[t]);
    cw_node3d_set_position(g->target[t], (t3_vec3){ 0, -50, 0 });
    g->tmove[t] = BK_MOVE_NONE;
  }
  cw_cursors_set_nodes(bk_select_cursors(g->sel), g->target, SV_TARGETS);
}

void sv_game_start(sv_game *g, uint64_t seed, bool fast) {
  bk_match_free(g->match);
  for (int s = 0; s < SV_MAX_PLAYERS; s++) bk_cpu_free(g->cpu[s]), g->cpu[s] = NULL;
  int n = bk_lobby_seats(g->seat, SV_MAX_PLAYERS);
  if (n == 1) g->seat[1] = (bk_seat){ BK_SEAT_CPU, 1 }, n = 2; /* alone at the table: a Normal CPU sits opposite */
  if (n < 2 || n > SV_MAX_PLAYERS) CW_FATAL("sevenfoldvale: %d players (2 to 4)", n);
  g->players = n;
  g->seed = seed;
  g->fast = fast;
  sv_state s0;
  sv_setup(&s0, n, seed);
  g->match = bk_match_new(&SV_RULES[n], &s0, seed);
  for (int s = 0; s < n; s++)
    if (g->seat[s].kind == BK_SEAT_CPU) {
      cw_search_options o;
      sv_cpu_options(g->seat[s].level, &o);
      g->cpu[s] = bk_cpu_new(&SV_RULES[n], &(bk_cpu_desc){ .level = g->seat[s].level, .kind = CW_SEARCH_MCTS, .options = &o,
                                                       .next_press = enter_move, .user = g, .seed = bk_seed_mix(seed, (uint64_t)s),
                                                       .think_ticks = fast ? 1 : 0, .press_gap = fast ? 1 : 0,
                                                       .units_per_tick = fast ? 400000 : 8000 });
    }
  /* a match starts from nothing on the cursors: a replay or the next match lays out as the first did */
  for (int t = 0; t < SV_TARGETS; t++) g->tmove[t] = BK_MOVE_NONE;
  for (int p = 0; p < SV_MAX_PLAYERS; p++) bk_select_place(g->sel, p, -1);
  memset(g->kinds_done, 0, sizeof g->kinds_done);
  memset(g->pad_kinds, 0, sizeof g->pad_kinds);
  memset(g->pointer_kinds, 0, sizeof g->pointer_kinds);
  g->over_ticks = 0;
  g->targets_for = -1;
  g->help_open = !fast && sv_game_any_person(g);
}

void sv_game_tick(sv_game *g) {
  if (bk_match_over(g->match)) {
    if (g->over_ticks++ == 0) {
      g->wins[sv_winner(sv_game_state(g))]++, g->matches++, g->games_done++;
      layout_targets(g);
    }
    return;
  }
  int turn = bk_match_turn(g->match);
  cw_shell_set_turn(turn); /* hot seats: the free pads drive the seat whose turn it is */
  if (g->targets_for != bk_match_log_next(g->match)) layout_targets(g);
  /* CPUs press first (the whole seat each tick), then the rules read every seat alike */
  for (int p = 0; p < g->players; p++)
    if (g->cpu[p]) {
      cw_action_value v[4];
      int n = bk_cpu_tick(g->cpu[p], g->match, p, v, 4);
      cw_input_set_actions(p, v, n);
    }
  /* the how-to-play card: a person's how-to-play press opens it; confirm, back or the same press closes it. CPUs play
   * on under it */
  for (int p = 0; p < g->players; p++) {
    if (g->cpu[p]) continue;
    if (g->help_open && (cw_action_just_pressed(p, g->ok) || cw_action_just_pressed(p, g->back) || cw_action_just_pressed(p, g->help))) {
      g->help_open = false;
      return; /* the press that closed the card does nothing else */
    }
    if (!g->help_open && p == turn && cw_action_just_pressed(p, g->help)) { g->help_open = true; return; }
  }
  if (g->help_open && !g->cpu[turn]) return;
  if (!g->cpu[turn]) bk_select_feed(g->sel, turn); /* a tap this frame: this tick's recorded pick */
  bk_sel_event e = bk_select_tick(g->sel, turn);
  if (e.kind == BK_SEL_CONFIRM && e.target >= 0 && g->tmove[e.target] != BK_MOVE_NONE) {
    bk_move m = g->tmove[e.target];
    if (bk_match_play(g->match, m)) {
      int k = sv_mv_kind(m);
      g->decisions++;
      g->kinds_done[turn][k] = true;
      if (g->cpu[turn]) g->cpu_moves++;
      else if (e.pointer) g->pointer_picks++, g->pointer_kinds[k]++, g->kinds_ever[k]++;
      else g->pad_moves++, g->pad_kinds[k]++, g->kinds_ever[k]++;
    }
  } else if (e.kind == BK_SEL_BACK && !g->cpu[turn] && bk_match_can_undo(g->match)) {
    if (bk_match_undo(g->match)) g->undos++;
  }
  if (g->targets_for != bk_match_log_next(g->match)) layout_targets(g);
}
