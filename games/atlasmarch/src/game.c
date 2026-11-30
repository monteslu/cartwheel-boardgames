/* Atlas March match (game.h). */
#include "game.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/debug.h"
#include "cartwheel/shell.h"

const char *const AM_KIND_KEYS[AM_KINDS] = { "", "mode", "setup", "capital", "trade", "keep", "place", "attack", "blitz", "stop", "occupy", "fortify", "end" };

const am_state *am_game_state(const am_game *g) { return bk_match_state(g->match); }
bool am_game_is_cpu(const am_game *g, int seat) { return seat >= 0 && seat < g->players && g->seat[seat].kind == BK_SEAT_CPU; }
bool am_game_any_person(const am_game *g) {
  for (int i = 0; i < g->players; i++)
    if (g->seat[i].kind != BK_SEAT_CPU) return true;
  return false;
}
int am_target_kind(const am_game *g, int t) {
  if (t < 0 || t >= LY_TARGETS) return 0;
  const am_act *a = &g->act[t];
  if (a->type == A_PLAY) return am_mv_kind(a->move);
  return a->type == A_NONE ? 0 : 20 + a->type;
}

const char *am_button_label(const am_game *g, int role, char *buf, size_t cap) {
  const am_state *s = am_game_state(g);
  const char *verb = s->phase == AM_PH_PLACE ? "Place" : "Move";
  switch (role) {
  case BR_WORLD: return "Conquer all";
  case BR_CAPITALS: return "Capitals";
  case BR_TRADE: return "Trade set";
  case BR_KEEP: return "Keep cards";
  case BR_STOP: return "Stop";
  case BR_END: return "End turn";
  case BR_BACK: return "Back";
  case BR_MINUS: return "-1";
  case BR_PLUS: return "+1";
  case BR_COUNT: snprintf(buf, cap, "%s %d", verb, g->count); return buf;
  case BR_HALF: snprintf(buf, cap, "Half: %d", g->chalf); return buf;
  case BR_ALL: snprintf(buf, cap, "All: %d", g->cmax); return buf;
  case BR_ROLL1: return "Roll 1";
  case BR_ROLL2: return "Roll 2";
  case BR_ROLL3: return "Roll 3";
  case BR_BLITZ: return "Till it falls";
  default: return "";
  }
}

/* (only for a person: a CPU still plays every move) */
static bool hidden(const am_game *g, bk_move m, int turn) {
  return g->hide && turn >= 0 && !g->cpu[turn] && strcmp(g->hide, AM_KIND_KEYS[am_mv_kind(m)]) == 0;
}
static bool legal(const am_game *g, bk_move m) {
  int turn = bk_match_turn(g->match);
  return am_legal(am_game_state(g), m) && !hidden(g, m, turn);
}

/* ── the parts of a move on the table ───────────────────────────────── */
static void reset_ui(am_game *g) {
  g->stage = ST_BASE, g->from = g->to = -1, g->picked = 0;
}
static void set_target(am_game *g, int t, int type, int arg, bk_move move, t3_vec3 at) {
  g->act[t] = (am_act){ type, arg, move };
  g->tpos[t] = at;
}
static void add_button(am_game *g, int role, int type, int arg, bk_move move) {
  if (g->btn_n >= LY_BTNS) CW_FATAL("atlasmarch: more than %d plaques", LY_BTNS);
  int i = g->btn_n++;
  g->btn_role[i] = role;
  g->act[LY_T_BTN0 + i] = (am_act){ type, arg, move };
}
static bool can_from_attack(const am_game *g, int f) {
  const am_state *s = am_game_state(g);
  if (s->owner[f] != s->cur || s->troops[f] < 2) return false;
  for (int t = 0; t < AM_NTERR; t++)
    if (am_adjacent(f, t) && s->owner[t] != s->cur && (legal(g, am_mv(AM_MV_ATTACK, f, t, 1, 0)) || legal(g, am_mv(AM_MV_BLITZ, f, t, 0, 0)))) return true;
  return false;
}
/* the count plaques for a move of n troops (place, move in, fortify) */
static void count_buttons(am_game *g, bk_move (*mk)(const am_game *, int), bool back) {
  if (g->count < g->cmin) g->count = g->cmin;
  if (g->count > g->cmax) g->count = g->cmax;
  if (g->cmax > g->cmin) add_button(g, BR_MINUS, g->count > g->cmin ? A_MINUS : A_NONE, 0, 0);
  add_button(g, BR_COUNT, legal(g, mk(g, g->count)) ? A_PLAY : A_NONE, g->count, mk(g, g->count));
  if (g->cmax > g->cmin) add_button(g, BR_PLUS, g->count < g->cmax ? A_PLUS : A_NONE, 0, 0);
  if (g->chalf > g->cmin && g->chalf < g->cmax && legal(g, mk(g, g->chalf))) add_button(g, BR_HALF, A_PLAY, g->chalf, mk(g, g->chalf));
  if (g->cmax > g->cmin && legal(g, mk(g, g->cmax))) add_button(g, BR_ALL, A_PLAY, g->cmax, mk(g, g->cmax));
  if (back) add_button(g, BR_BACK, A_BACK, 0, 0);
}
static bk_move mk_place(const am_game *g, int n) { return am_mv_place(g->from, n); }
static bk_move mk_occupy(const am_game *g, int n) { (void)g; return am_mv_occupy(n); }
static bk_move mk_fortify(const am_game *g, int n) { return am_mv_cnt(AM_MV_FORTIFY, g->from, g->to, n); }

/* can card c join the cards picked so far in a set from this hand? */
static bool card_fits(uint64_t picked, uint64_t hand, int c) {
  uint64_t want = picked | (1ull << c);
  if (am_hand_count(want) > 3) return false;
  int h[AM_NCARDS], n = 0;
  for (int k = 0; k < AM_NCARDS; k++)
    if ((hand >> k) & 1u) h[n++] = k;
  for (int i = 0; i < n; i++)
    for (int j = i + 1; j < n; j++)
      for (int k = j + 1; k < n; k++) {
        uint64_t tri = (1ull << h[i]) | (1ull << h[j]) | (1ull << h[k]);
        if ((tri & want) == want && am_is_set(h[i], h[j], h[k])) return true;
      }
  return false;
}
/* the trade move for the picked set: the bonus region given (-1: the only one, or none) */
static bk_move trade_move(const am_state *s, uint64_t picked, int bonus) {
  int p[3], n = 0;
  for (int k = 0; k < AM_NCARDS && n < 3; k++)
    if ((picked >> k) & 1u) p[n++] = k;
  if (n != 3) return BK_MOVE_NONE;
  if (bonus < 0) {
    int held = 0;
    for (int i = 0; i < 3; i++)
      if (p[i] < AM_NTERR && s->owner[p[i]] == s->cur) held++, bonus = p[i];
    if (held > 1) return BK_MOVE_NONE;
  }
  return am_mv(AM_MV_TRADE, p[0], p[1], p[2], bonus >= 0 ? bonus + 1 : 0);
}
static int held_on_picked(const am_state *s, uint64_t picked) {
  int held = 0;
  for (int k = 0; k < AM_NTERR; k++)
    if (((picked >> k) & 1u) && s->owner[k] == s->cur) held++;
  return held;
}

/* the targets for what can be chosen now */
static void layout_targets(am_game *g) {
  const am_state *s = am_game_state(g);
  int turn = bk_match_turn(g->match);
  for (int t = 0; t < LY_TARGETS; t++) g->act[t] = (am_act){ A_NONE, 0, BK_MOVE_NONE };
  g->btn_n = 0;
  for (int i = 0; i < LY_HAND; i++) g->hand_card[i] = -1;
  for (int t = 0; t < AM_NTERR; t++) g->tpos[t] = ly_region(t);
  /* the hand of the player to move */
  int nh = 0;
  if (turn >= 0) {
    nh = am_hand_count(s->hand[turn]) < LY_HAND ? am_hand_count(s->hand[turn]) : LY_HAND;
    int i = 0;
    for (int c = 0; c < AM_NCARDS && i < LY_HAND; c++)
      if ((s->hand[turn] >> c) & 1u) g->hand_card[i] = c, g->tpos[LY_T_CARD0 + i] = ly_card(i, nh), i++;
  }
  g->hand_n = nh;
  if (turn >= 0 && !bk_match_over(g->match)) switch (s->phase) {
  case AM_PH_MODE:
    if (legal(g, am_mv(AM_MV_MODE, AM_GOAL_WORLD, 0, 0, 0))) add_button(g, BR_WORLD, A_PLAY, 0, am_mv(AM_MV_MODE, AM_GOAL_WORLD, 0, 0, 0));
    if (legal(g, am_mv(AM_MV_MODE, AM_GOAL_CAPITALS, 0, 0, 0))) add_button(g, BR_CAPITALS, A_PLAY, 0, am_mv(AM_MV_MODE, AM_GOAL_CAPITALS, 0, 0, 0));
    break;
  case AM_PH_SETUP:
  case AM_PH_CAPITAL:
    for (int t = 0; t < AM_NTERR; t++) {
      bk_move m = am_mv(s->phase == AM_PH_SETUP ? AM_MV_SETUP : AM_MV_CAPITAL, t, 0, 0, 0);
      if (legal(g, m)) set_target(g, t, A_PLAY, t, m, ly_region(t));
    }
    break;
  case AM_PH_TRADE:
    if (g->stage == ST_BONUS) {
      for (int t = 0; t < AM_NTERR; t++) {
        bk_move m = trade_move(s, g->picked, t);
        if (((g->picked >> t) & 1u) && s->owner[t] == s->cur && legal(g, m)) set_target(g, t, A_PLAY, t, m, ly_region(t));
      }
      add_button(g, BR_BACK, A_BACK, 0, 0);
      break;
    }
    for (int i = 0; i < LY_HAND; i++) {
      int c = g->hand_card[i];
      if (c < 0) continue;
      bool on = ((g->picked >> c) & 1u) || card_fits(g->picked, s->hand[s->cur], c);
      if (on && !hidden(g, am_mv(AM_MV_TRADE, 0, 0, 0, 0), turn)) set_target(g, LY_T_CARD0 + i, A_CARD, c, BK_MOVE_NONE, ly_card(i, nh));
    }
    if (am_hand_count(g->picked) == 3) {
      bk_move m = trade_move(s, g->picked, -1);
      if (m != BK_MOVE_NONE && legal(g, m)) add_button(g, BR_TRADE, A_PLAY, 0, m);
      else if (m == BK_MOVE_NONE && held_on_picked(s, g->picked) > 1) add_button(g, BR_TRADE, A_BONUS, 0, 0);
    }
    if (legal(g, am_mv(AM_MV_KEEP, 0, 0, 0, 0))) add_button(g, BR_KEEP, A_PLAY, 0, am_mv(AM_MV_KEEP, 0, 0, 0, 0));
    break;
  case AM_PH_PLACE:
    if (g->stage == ST_COUNT) {
      g->cmin = 1, g->cmax = s->pending, g->chalf = (s->pending + 1) / 2;
      count_buttons(g, mk_place, true);
      g->tpos[g->from] = ly_region(g->from);
      break;
    }
    for (int t = 0; t < AM_NTERR; t++)
      if (legal(g, am_mv_place(t, 1))) set_target(g, t, A_FROM, t, BK_MOVE_NONE, ly_region(t));
    break;
  case AM_PH_ATTACK:
    if (g->stage == ST_AIM) {
      for (int t = 0; t < AM_NTERR; t++)
        if (am_adjacent(g->from, t) && s->owner[t] != s->cur && (legal(g, am_mv(AM_MV_ATTACK, g->from, t, 1, 0)) || legal(g, am_mv(AM_MV_BLITZ, g->from, t, 0, 0))))
          set_target(g, t, A_TO, t, BK_MOVE_NONE, ly_region(t));
      add_button(g, BR_BACK, A_BACK, 0, 0);
      break;
    }
    if (g->stage == ST_ROLL) {
      for (int d = 3; d >= 1; d--) {
        bk_move m = am_mv(AM_MV_ATTACK, g->from, g->to, d, 0);
        if (legal(g, m)) add_button(g, BR_ROLL1 + d - 1, A_PLAY, d, m);
      }
      bk_move b = am_mv(AM_MV_BLITZ, g->from, g->to, 0, 0);
      if (legal(g, b)) add_button(g, BR_BLITZ, A_PLAY, 0, b);
      add_button(g, BR_BACK, A_BACK, 0, 0);
      break;
    }
    for (int t = 0; t < AM_NTERR; t++)
      if (can_from_attack(g, t)) set_target(g, t, A_FROM, t, BK_MOVE_NONE, ly_region(t));
    if (legal(g, am_mv(AM_MV_STOP, 0, 0, 0, 0))) add_button(g, BR_STOP, A_PLAY, 0, am_mv(AM_MV_STOP, 0, 0, 0, 0));
    break;
  case AM_PH_OCCUPY:
    g->from = s->occ_from, g->to = s->occ_to;
    g->cmin = s->occ_min, g->cmax = s->troops[s->occ_from] - 1, g->chalf = (g->cmin + g->cmax) / 2;
    if (g->stage != ST_COUNT) g->stage = ST_COUNT, g->count = g->cmin;
    count_buttons(g, mk_occupy, false);
    break;
  case AM_PH_FORTIFY:
    if (g->stage == ST_COUNT) {
      g->cmin = 1, g->cmax = s->troops[g->from] - 1, g->chalf = (s->troops[g->from] - 1) / 2;
      count_buttons(g, mk_fortify, true);
      break;
    }
    if (g->stage == ST_AIM) {
      uint64_t r = am_reach(s, g->from);
      for (int t = 0; t < AM_NTERR; t++)
        if (((r >> t) & 1u) && legal(g, am_mv_cnt(AM_MV_FORTIFY, g->from, t, 1))) set_target(g, t, A_TO, t, BK_MOVE_NONE, ly_region(t));
      add_button(g, BR_BACK, A_BACK, 0, 0);
      break;
    }
    for (int t = 0; t < AM_NTERR; t++) {
      if (s->owner[t] != s->cur || s->troops[t] < 2) continue;
      uint64_t r = am_reach(s, t);
      bool any = false;
      for (int u = 0; u < AM_NTERR && !any; u++) any = ((r >> u) & 1u) && legal(g, am_mv_cnt(AM_MV_FORTIFY, t, u, 1));
      if (any) set_target(g, t, A_FROM, t, BK_MOVE_NONE, ly_region(t));
    }
    if (legal(g, am_mv(AM_MV_END, 0, 0, 0, 0))) add_button(g, BR_END, A_PLAY, 0, am_mv(AM_MV_END, 0, 0, 0, 0));
    break;
  default: break;
  }
  for (int i = 0; i < g->btn_n; i++) g->tpos[LY_T_BTN0 + i] = ly_button(i, g->btn_n);
  for (int t = 0; t < LY_TARGETS; t++) {
    bool on = g->act[t].type != A_NONE;
    cw_node3d_set_position(g->target[t], on ? g->tpos[t] : (t3_vec3){ 0, -50, 0 });
    bk_select_set_enabled(g->sel, t, on);
  }
  g->targets_for = bk_match_log_next(g->match);
  g->relayout = false;
}

/* ── the way to a move: the target to press next for it, or -1 for back (a different part was chosen) ── */
static int target_where(const am_game *g, int type, int arg) {
  for (int t = 0; t < LY_TARGETS; t++)
    if (g->act[t].type == type && g->act[t].arg == arg) return t;
  return -2;
}
static int button(const am_game *g, int role) {
  for (int i = 0; i < g->btn_n; i++)
    if (g->btn_role[i] == role && g->act[LY_T_BTN0 + i].type != A_NONE) return LY_T_BTN0 + i;
  return -2;
}
static int count_step(const am_game *g, int n) {
  if (n == g->cmax && button(g, BR_ALL) >= 0) return button(g, BR_ALL);
  if (n == g->chalf && button(g, BR_HALF) >= 0) return button(g, BR_HALF);
  if (g->count < n) return button(g, BR_PLUS);
  if (g->count > n) return button(g, BR_MINUS);
  return button(g, BR_COUNT);
}
/* the target for the next part of move m (-1: back out of the part chosen; -2: no way, a bug) */
static int plan(const am_game *g, bk_move m) {
  const am_state *s = am_game_state(g);
  int k = am_mv_kind(m), a = am_mv_a(m), b = am_mv_b(m);
  switch (k) {
  case AM_MV_MODE: return button(g, a == AM_GOAL_WORLD ? BR_WORLD : BR_CAPITALS);
  case AM_MV_SETUP:
  case AM_MV_CAPITAL: return a;
  case AM_MV_KEEP:
    if (g->stage != ST_BASE) return -1;
    return button(g, BR_KEEP);
  case AM_MV_TRADE: {
    uint64_t want = (1ull << a) | (1ull << b) | (1ull << am_mv_c(m));
    if (g->stage == ST_BONUS) return g->picked == want ? am_mv_d(m) - 1 : -1;
    uint64_t extra = g->picked & ~want, need = want & ~g->picked;
    for (int c = 0; c < AM_NCARDS; c++)
      if ((extra >> c) & 1u) return target_where(g, A_CARD, c);
    for (int c = 0; c < AM_NCARDS; c++)
      if ((need >> c) & 1u) return target_where(g, A_CARD, c);
    return button(g, BR_TRADE);
  }
  case AM_MV_PLACE:
    if (g->stage == ST_COUNT) return g->from == a ? count_step(g, am_mv_place_n(m)) : -1;
    return a;
  case AM_MV_ATTACK:
  case AM_MV_BLITZ:
    if (g->stage == ST_BASE) return a;
    if (g->from != a) return -1;
    if (g->stage == ST_AIM) return b;
    if (g->to != b) return -1;
    return button(g, k == AM_MV_BLITZ ? BR_BLITZ : BR_ROLL1 + am_mv_c(m) - 1);
  case AM_MV_STOP: return g->stage == ST_BASE ? button(g, BR_STOP) : -1;
  case AM_MV_OCCUPY: return count_step(g, am_mv_occupy_n(m));
  case AM_MV_FORTIFY:
    if (g->stage == ST_BASE) return a;
    if (g->from != a) return -1;
    if (g->stage == ST_AIM) return b;
    if (g->to != b) return -1;
    return count_step(g, am_mv_count(m));
  case AM_MV_END: return g->stage == ST_BASE ? button(g, BR_END) : -1;
  default: break;
  }
  (void)s;
  return -2;
}

/* the move the table suggests (the cursor starts on its next part): the best rated of the listed moves */
static bk_move suggestion(const am_game *g) {
  const am_state *s = am_game_state(g);
  bk_move mv[BK_MAX_MOVES], best = BK_MOVE_NONE;
  int n = bk_match_over(g->match) ? 0 : bk_match_moves(g->match, mv, BK_MAX_MOVES);
  float bv = -1e30f;
  int turn = bk_match_turn(g->match);
  for (int i = 0; i < n; i++) {
    if (hidden(g, mv[i], turn)) continue;
    float v = am_move_value(s, mv[i]);
    if (am_mv_kind(mv[i]) == AM_MV_TRADE && g->picked) { /* a set that keeps the cards already picked first */
      uint64_t set = (1ull << am_mv_a(mv[i])) | (1ull << am_mv_b(mv[i])) | (1ull << am_mv_c(mv[i]));
      if ((set & g->picked) == g->picked) v += 5;
    }
    if (v > bv) bv = v, best = mv[i];
  }
  return best;
}
static void place_cursor(am_game *g) {
  int turn = bk_match_turn(g->match);
  if (turn < 0) return;
  bk_move best = suggestion(g);
  int t = best != BK_MOVE_NONE ? plan(g, best) : -2;
  if (t == -1) t = button(g, BR_BACK);
  if (t < 0 || g->act[t].type == A_NONE) {
    t = -1;
    for (int k = 0; k < LY_TARGETS && t < 0; k++)
      if (g->act[k].type != A_NONE) t = k;
  }
  if (t >= 0) bk_select_place(g->sel, turn, t);
}

/* the CPU's next press: walk the cursor to the next part of its move and confirm, or step back */
static bool allow(int player, int target, void *user) { (void)player; return bk_select_enabled(user, target); }
static bool enter_move(const void *state, bk_move move, int seat, bk_press *out, void *user) {
  (void)state;
  am_game *g = user;
  if (g->relayout || g->targets_for != bk_match_log_next(g->match)) return false; /* (the table is laid out next tick) */
  int target = plan(g, move);
  if (target == -1) {
    *out = (bk_press){ .v = { { g->back, 1 } }, .count = 1, .hold = 1 };
    return true;
  }
  if (target < 0 || g->act[target].type == A_NONE) {
    char lab[96];
    am_move_label(state, move, lab, sizeof lab, NULL);
    CW_FATAL("atlasmarch: the CPU's move (%s) has no target at stage %d", lab, g->stage);
  }
  if (!bk_cpu_press_toward_allow(bk_select_cursors(g->sel), NULL, allow, g->sel, seat, target, g->left, g->right, g->up, g->down, g->ok, out))
    CW_FATAL("atlasmarch: the CPU's cursor cannot walk from target %d to %d", cw_cursors_target(bk_select_cursors(g->sel), seat), target);
  return true;
}

void am_game_init(am_game *g, cw_node parent) {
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
                                            .confirm = g->ok, .back = g->back, .pick_radius = 30 });
  for (int t = 0; t < LY_TARGETS; t++) {
    g->target[t] = cw_node_new("Node3D", "Target");
    cw_node_add_child(parent, g->target[t]);
    cw_node3d_set_position(g->target[t], (t3_vec3){ 0, -50, 0 });
  }
  cw_cursors_set_nodes(bk_select_cursors(g->sel), g->target, LY_TARGETS);
}

/* every troop count is legal (the move list holds a sample of them) */
static bool match_legal(const void *state, bk_move m, void *user) {
  (void)user;
  return am_legal(state, m);
}

void am_game_start(am_game *g, uint64_t seed, bool fast) {
  bk_match_free(g->match);
  for (int s = 0; s < AM_MAX_P; s++) bk_cpu_free(g->cpu[s]), g->cpu[s] = NULL;
  int n = bk_lobby_seats(g->seat, AM_MAX_P);
  if (n == 1) g->seat[1] = (bk_seat){ BK_SEAT_CPU, 1 }, n = 2; /* alone at the table: a Normal CPU sits opposite */
  if (n < 2 || n > AM_MAX_P) CW_FATAL("atlasmarch: %d players (2 to 4)", n);
  g->players = n;
  g->seed = seed;
  g->fast = fast;
  g->hide = cw_test_env("ATLASMARCH_TEST_HIDE");
  /* the goal: the first person at the table picks it; a table of CPUs plays the test switch's (world by default) */
  int chooser = -1;
  for (int s = 0; s < n && chooser < 0; s++)
    if (g->seat[s].kind != BK_SEAT_CPU) chooser = s;
  const char *gl = cw_test_env("ATLASMARCH_GOAL");
  g->goal = gl && gl[0] == '1' ? AM_GOAL_CAPITALS : AM_GOAL_WORLD;
  am_state s0;
  am_setup(&s0, n, chooser >= 0 ? -1 : g->goal, chooser >= 0 ? chooser : 0);
  g->match = bk_match_new(&AM_RULES[n], &s0, seed);
  bk_match_set_legal(g->match, match_legal, NULL);
  for (int s = 0; s < n; s++)
    if (g->seat[s].kind == BK_SEAT_CPU) {
      cw_search_options o;
      am_cpu_options(g->seat[s].level, &o);
      am_rules_for(n, g->seat[s].level, &g->cpu_rules[s]);
      g->cpu[s] = bk_cpu_new(&g->cpu_rules[s], &(bk_cpu_desc){ .level = g->seat[s].level, .kind = CW_SEARCH_MINIMAX, .options = &o,
                                                              .next_press = enter_move, .user = g, .seed = bk_seed_mix(seed, (uint64_t)s),
                                                              .think_ticks = fast ? 1 : 0, .press_gap = fast ? 1 : 0,
                                                              .units_per_tick = fast ? 400000 : 6000 });
    }
  reset_ui(g);
  g->sticky_from = g->sticky_to = -1;
  for (int p = 0; p < AM_MAX_P; p++) bk_select_place(g->sel, p, -1);
  g->over_ticks = 0;
  g->targets_for = -1;
  const char *hp = cw_test_env("ATLASMARCH_HELP"); /* 0: the how-to-play card stays shut (the launcher art) */
  g->help_open = !fast && am_game_any_person(g) && !(hp && hp[0] == '0');
}

/* after the log moved: the parts chosen fit the new state, or start over */
static void after_change(am_game *g) {
  const am_state *s = am_game_state(g);
  int keep_stage = ST_BASE;
  if (s->phase == AM_PH_ATTACK && g->sticky_from >= 0 && s->owner[g->sticky_from] == s->cur && s->troops[g->sticky_from] >= 2 &&
      s->owner[g->sticky_to] != s->cur && am_adjacent(g->sticky_from, g->sticky_to))
    keep_stage = ST_ROLL;
  reset_ui(g);
  if (keep_stage == ST_ROLL) g->stage = ST_ROLL, g->from = g->sticky_from, g->to = g->sticky_to;
  else g->sticky_from = g->sticky_to = -1;
  if (s->phase == AM_PH_PLACE && g->stage == ST_BASE) g->count = 1;
}

/* a part of a move chosen: the targets again, the cursor kept where it stands when it is still a choice */
static void relayout(am_game *g, int turn) {
  int was = bk_select_target(g->sel, turn);
  layout_targets(g);
  if (was >= 0 && g->act[was].type != A_NONE && !g->recursor) bk_select_place(g->sel, turn, was);
  else place_cursor(g);
  g->recursor = false;
}

/* the log moved: lay the table out again; after a roll that leaves the battle on, the cursor stays on the roll it
 * was on (rolling again is one press) */
static void changed(am_game *g, int turn) {
  int was = turn >= 0 ? bk_select_target(g->sel, turn) : -1;
  after_change(g);
  layout_targets(g);
  if (g->stage == ST_ROLL && was >= LY_T_BTN0 && g->act[was].type == A_PLAY) bk_select_place(g->sel, turn, was);
  else place_cursor(g);
}

static void count_kind(am_game *g, bk_move m, int turn, bool pointer) {
  int k = am_mv_kind(m);
  g->decisions++;
  g->last_kind = k;
  if (g->cpu[turn]) g->cpu_moves++;
  else if (pointer) g->pointer_picks++, g->pointer_kinds[k]++;
  else g->pad_moves++, g->pad_kinds[k]++;
}

void am_game_tick(am_game *g) {
  if (bk_match_over(g->match)) {
    if (g->over_ticks++ == 0) {
      g->wins[am_game_state(g)->winner]++, g->matches++, g->games_done++;
      layout_targets(g);
    }
    return;
  }
  int turn = bk_match_turn(g->match);
  cw_shell_set_turn(turn); /* hot seats: the free pads drive the seat whose turn it is */
  if (g->targets_for != bk_match_log_next(g->match)) changed(g, turn);
  else if (g->relayout) relayout(g, turn);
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
  if (e.kind == BK_SEL_CONFIRM && e.target >= 0) {
    am_act a = g->act[e.target];
    const am_state *s = am_game_state(g);
    switch (a.type) {
    case A_PLAY:
      if (bk_match_play(g->match, a.move)) {
        int k = am_mv_kind(a.move);
        if (k == AM_MV_ATTACK || k == AM_MV_BLITZ) g->sticky_from = am_mv_a(a.move), g->sticky_to = am_mv_b(a.move), bk_match_seal(g->match);
        else g->sticky_from = g->sticky_to = -1;
        if (k == AM_MV_TRADE) bk_match_seal(g->match);
        count_kind(g, a.move, turn, e.pointer);
      }
      break;
    case A_FROM:
      g->from = a.arg, g->steps++;
      g->stage = s->phase == AM_PH_PLACE ? ST_COUNT : ST_AIM;
      g->count = 1;
      g->relayout = true, g->recursor = true; /* (a new part: the cursor goes to its suggestion, not onto whatever now sits where it was) */
      break;
    case A_TO:
      g->to = a.arg, g->steps++;
      g->stage = s->phase == AM_PH_ATTACK ? ST_ROLL : ST_COUNT;
      g->count = 1;
      g->relayout = true, g->recursor = true;
      break;
    case A_CARD:
      g->picked ^= 1ull << a.arg, g->steps++, g->relayout = true;
      g->recursor = (g->picked >> a.arg) & 1u; /* a card picked: on to the next part of the set (a second confirm never puts it back) */
      break;
    case A_BONUS: g->stage = ST_BONUS, g->steps++, g->relayout = true, g->recursor = true; break;
    case A_BACK: goto back;
    case A_MINUS: g->count--, g->steps++, g->relayout = true; break;
    case A_PLUS: g->count++, g->steps++, g->relayout = true; break;
    default: break;
    }
  } else if (e.kind == BK_SEL_BACK) {
  back:
    if (g->stage == ST_ROLL && am_game_state(g)->phase == AM_PH_ATTACK) g->stage = ST_AIM, g->to = -1, g->sticky_from = g->sticky_to = -1, g->relayout = true;
    else if (g->stage == ST_COUNT && am_game_state(g)->phase == AM_PH_FORTIFY) g->stage = ST_AIM, g->to = -1, g->relayout = true;
    else if (g->stage == ST_BONUS) g->stage = ST_BASE, g->relayout = true;
    else if (g->stage != ST_BASE && am_game_state(g)->phase != AM_PH_OCCUPY) reset_ui(g), g->relayout = true;
    else if (g->stage == ST_BASE && g->picked) g->picked = 0, g->relayout = true;
    else if (!g->cpu[turn] && bk_match_can_undo(g->match) && bk_match_undo(g->match)) g->undos++;
    g->recursor = g->relayout;
  }
  if (g->targets_for != bk_match_log_next(g->match)) changed(g, bk_match_turn(g->match));
  else if (g->relayout) relayout(g, bk_match_turn(g->match));
}
