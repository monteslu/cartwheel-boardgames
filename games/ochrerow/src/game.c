/* Ochre Row: the match and the table's selection model (game.h). */
#include "game.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/debug.h"
#include "cartwheel/platform.h"

/* ── layout ───────────────────────────────────────────────────────────────────────────────────── */

#define COL0 (-6.9f)
#define COLW 1.72f
t3_vec3 or_comm_pos(int slot) { return (t3_vec3){COL0 + COLW * (float)slot, 0, -3.5f}; }
t3_vec3 or_row_pos(int slot) { return (t3_vec3){COL0 + COLW * (float)slot, 0, -0.85f}; }
t3_vec3 or_coin_pos(int slot) { return (t3_vec3){COL0 + COLW * (float)slot, 0, -5.02f}; }
t3_vec3 or_bowl_pos(int g) { return (t3_vec3){COL0 + 0.05f + 1.3f * (float)g, 0, 1.5f}; }
t3_vec3 or_plaque_pos(int i) { return (t3_vec3){-1.35f + 2.05f * (float)i, 0, 1.5f}; }
t3_vec3 or_hand_pos(int n, int i) {
  float sp = n > 1 ? 7.7f / (float)(n - 1) : 0;
  if (sp > 1.6f) sp = 1.6f;
  return (t3_vec3){COL0 + sp * (float)i, 0, 3.8f};
}
t3_vec3 or_played_pos(int n, int i) {
  float sp = n > 1 ? 1.05f / (float)(n - 1) : 0;
  if (sp > 0.32f) sp = 0.32f;
  return (t3_vec3){2.45f + sp * (float)i, 0.004f * (float)i, 3.8f};
}
float or_mat_h(int players) { return (10.7f - 0.25f * (float)(players - 1)) / (float)players; }
t3_vec3 or_mat_pos(int players, int seat) {
  float h = or_mat_h(players);
  return (t3_vec3){7.05f, 0, -5.35f + h * 0.5f + (h + 0.25f) * (float)seat};
}
#define MAT_TOP (0.5f * or_mat_k(players)) /* the name strip at a mat's top edge (the HUD writes there), as tall as its words */
t3_vec3 or_good_pos(int players, int seat, int g) {
  t3_vec3 m = or_mat_pos(players, seat);
  float h = or_mat_h(players), ch = h - MAT_TOP - 0.1f, top = m.z - h * 0.5f + MAT_TOP;
  return (t3_vec3){m.x - 2.05f + 0.9f * (float)(g % 2), 0, top + ch * (g / 2 ? 0.75f : 0.25f)};
}
t3_vec3 or_mat_card_pos(int players, int seat, bool played, int n, int i) {
  t3_vec3 m = or_mat_pos(players, seat);
  float h = or_mat_h(players), ch = h - MAT_TOP - 0.1f, top = m.z - h * 0.5f + MAT_TOP;
  float half = OR_CARD_W * 0.5f * or_mini(players), x0 = m.x - 0.62f + half, x1 = m.x + 1.5f - half;
  float sp = n > 1 ? (x1 - x0) / (float)(n - 1) : 0;
  if (sp > half * 2.1f) sp = half * 2.1f;
  return (t3_vec3){x0 + sp * (float)i, 0.003f * (float)i, top + ch * (played ? 0.76f : 0.26f)};
}

/* ── rules helpers ────────────────────────────────────────────────────────────────────────────── */

const or_state *or_game_state(const or_game *g) { return bk_match_state(g->match); }
bool or_game_over(const or_game *g) { return bk_match_over(g->match); }
int or_game_turn(const or_game *g) { return bk_match_turn(g->match); }

static int legal(const or_game *g, bk_move *out) { return bk_match_moves(g->match, out, BK_MAX_MOVES); }

static int hand_of(const or_game *g, uint8_t *cards) {
  const or_state *st = or_game_state(g);
  int n = or_cards_at(st, st->seat, OR_AT_HAND, cards);
  return n > OR_HAND_MAX ? OR_HAND_MAX : n;
}
int or_hand_card(const or_game *g, int t) {
  if (t < TG_HAND || t >= TG_HAND + OR_HAND_MAX) return -1;
  uint8_t cards[OR_CARDS];
  int n = hand_of(g, cards);
  return t - TG_HAND < n ? cards[t - TG_HAND] : -1;
}
static int hand_index(const or_game *g, int card) {
  uint8_t cards[OR_CARDS];
  int n = hand_of(g, cards);
  for (int i = 0; i < n; i++)
    if (cards[i] == card) return i;
  return -1;
}

t3_vec3 or_target_pos(const or_game *g, int t) {
  const or_state *st = or_game_state(g);
  if (t < TG_ROW) return or_comm_pos(t - TG_COMM);
  if (t < TG_HAND) return or_row_pos(t - TG_ROW);
  if (t < TG_GOOD) {
    uint8_t cards[OR_CARDS];
    return or_hand_pos(hand_of(g, cards), t - TG_HAND);
  }
  if (t < TG_REST) return or_good_pos(st->players, st->seat, t - TG_GOOD);
  if (t == TG_REST) {
    uint8_t cards[OR_CARDS];
    int n = or_cards_at(st, st->seat, OR_AT_PLAYED, cards);
    t3_vec3 a = or_played_pos(n, 0), b = or_played_pos(n, n > 0 ? n - 1 : 0);
    return (t3_vec3){(a.x + b.x) * 0.5f, 0, a.z};
  }
  return or_plaque_pos(t - TG_OK);
}

/* does any legal move play this card / take this slot / claim this slot / have this kind? */
static bool any_legal(const or_game *g, int kind, int a) {
  bk_move mv[BK_MAX_MOVES];
  int n = legal(g, mv);
  for (int i = 0; i < n; i++)
    if (or_kind_of(mv[i]) == kind && (a < 0 || bk_move_field(mv[i], 1) == a)) return true;
  return false;
}

void or_game_staged_goods(const or_game *g, uint8_t out[OR_GOODS]) {
  const or_state *st = or_game_state(g);
  memcpy(out, st->s[st->seat].goods, OR_GOODS);
  const or_ui *u = &g->ui;
  if (u->mode == UI_REFINE) {
    uint8_t uu[3] = {(uint8_t)u->u[0], (uint8_t)u->u[1], (uint8_t)u->u[2]}, res[OR_GOODS];
    if (or_refine_result(out, uu, res)) memcpy(out, res, OR_GOODS);
  } else if (u->mode == UI_PAY)
    for (int i = 0; i < u->npay; i++) out[u->pay[i]]--;
}

static bool only_pass(const or_game *g) {
  bk_move mv[BK_MAX_MOVES];
  int n = legal(g, mv);
  return n == 1 && or_kind_of(mv[0]) == OR_MV_PASS;
}

/* ── the selection ────────────────────────────────────────────────────────────────────────────── */

static void ui_reset(or_game *g) {
  memset(&g->ui, 0, sizeof g->ui);
  g->ui.card = -1;
}

/* OCHREROW_TEST_HIDE=<kind> (a control): the table never offers that kind of move, though the rules allow it */
static int hidden_kind(void) {
  static int k = -2;
  if (k == -2 || cw_frame_index() < 10) { /* a switch arrives from frame 2 on */
    const char *h = cw_test_env("OCHREROW_TEST_HIDE");
    static const char *const N[] = {"", "gather", "refine", "swap", "take", "claim", "rest", "drop"};
    k = -1;
    for (int i = 1; h && i < 8; i++)
      if (!strcmp(h, N[i])) k = i;
  }
  return k;
}
static bool target_active(const or_game *g, int t);
bool or_target_active(const or_game *g, int t) {
  if (!target_active(g, t)) return false;
  int hk = hidden_kind();
  if (hk < 0 || g->ui.mode != UI_BROWSE) return true;
  const or_state *st = or_game_state(g);
  if (st->phase == OR_PH_DROP) return hk != OR_MV_DROP;
  if (t < TG_ROW) return hk != OR_MV_CLAIM;
  if (t < TG_HAND) return hk != OR_MV_TAKE;
  if (t < TG_GOOD) {
    int k = or_trade_of(or_hand_card(g, t))->kind;
    return hk != (k == OR_GATHER ? OR_MV_GATHER : k == OR_REFINE ? OR_MV_REFINE : OR_MV_SWAP);
  }
  if (t == TG_REST) return hk != OR_MV_REST;
  return true;
}

static bool target_active(const or_game *g, int t) {
  if (!g->match || or_game_over(g)) return false;
  const or_state *st = or_game_state(g);
  const or_ui *u = &g->ui;
  uint8_t staged[OR_GOODS];
  if (st->phase == OR_PH_DROP) return t >= TG_GOOD && t < TG_REST && st->s[st->seat].goods[t - TG_GOOD] > 0;
  switch (u->mode) {
  case UI_BROWSE:
    if (t < TG_ROW) return any_legal(g, OR_MV_CLAIM, t - TG_COMM);
    if (t < TG_HAND) return any_legal(g, OR_MV_TAKE, t - TG_ROW);
    if (t < TG_GOOD) {
      int c = or_hand_card(g, t);
      if (c < 0) return false;
      int k = or_trade_of(c)->kind;
      return any_legal(g, k == OR_GATHER ? OR_MV_GATHER : k == OR_REFINE ? OR_MV_REFINE : OR_MV_SWAP, c);
    }
    if (t == TG_REST) return any_legal(g, OR_MV_REST, -1);
    if (t == TG_OK) return only_pass(g);
    return false;
  case UI_REFINE:
    if (t >= TG_GOOD && t < TG_GOOD + 3) {
      or_game_staged_goods(g, staged);
      return u->nsteps < or_trade_of(u->card)->steps && staged[t - TG_GOOD] > 0;
    }
    return t == TG_OK && u->nsteps > 0;
  case UI_SWAP: {
    const or_trade *tr = or_trade_of(u->card);
    if (t == TG_OK) return true;
    if (t == TG_ALT) return or_can_pay(&st->s[st->seat], tr->in, u->times + 1);
    if (t == TG_ALT2) return u->times > 1;
    return false;
  }
  case UI_PAY:
    if (t >= TG_GOOD && t < TG_REST) {
      or_game_staged_goods(g, staged);
      return u->npay < u->slot && staged[t - TG_GOOD] > 0;
    }
    return t == TG_OK && u->npay == u->slot;
  }
  return false;
}

static bk_move refine_move(const or_ui *u) { return or_mv(OR_MV_REFINE, u->card, u->u[0], u->u[1], u->u[2]); }

bk_move or_game_preview(const or_game *g) {
  if (!g->match || or_game_over(g)) return BK_MOVE_NONE;
  const or_state *st = or_game_state(g);
  const or_ui *u = &g->ui;
  int t = g->cursor_target;
  if (st->phase == OR_PH_DROP) return t >= TG_GOOD && t < TG_REST && or_target_active(g, t) ? or_mv(OR_MV_DROP, t - TG_GOOD, 0, 0, 0) : BK_MOVE_NONE;
  switch (u->mode) {
  case UI_BROWSE:
    if (t < 0 || !or_target_active(g, t)) return BK_MOVE_NONE;
    if (t < TG_ROW) return or_mv(OR_MV_CLAIM, t - TG_COMM, 0, 0, 0);
    if (t == TG_ROW) return or_mv_take(0, NULL);
    if (t < TG_HAND) return BK_MOVE_NONE; /* the cubes to leave are chosen next */
    if (t < TG_GOOD) {
      int c = or_hand_card(g, t);
      const or_trade *tr = or_trade_of(c);
      if (tr->kind == OR_GATHER) return or_mv(OR_MV_GATHER, c, 0, 0, 0);
      if (tr->kind == OR_SWAP) return or_mv(OR_MV_SWAP, c, 1, 0, 0);
      return BK_MOVE_NONE;
    }
    if (t == TG_REST) return or_mv(OR_MV_REST, 0, 0, 0, 0);
    if (t == TG_OK) return or_mv(OR_MV_PASS, 0, 0, 0, 0);
    return BK_MOVE_NONE;
  case UI_REFINE: return u->nsteps > 0 ? refine_move(u) : BK_MOVE_NONE;
  case UI_SWAP: return or_mv(OR_MV_SWAP, u->card, u->times, 0, 0);
  case UI_PAY: return u->npay == u->slot ? or_mv_take(u->slot, u->pay) : BK_MOVE_NONE;
  }
  return BK_MOVE_NONE;
}

const char *or_plaque_label(const or_game *g, int i) {
  static char b[3][32];
  if (!or_target_active(g, TG_OK + i)) return "";
  switch (g->ui.mode) {
  case UI_BROWSE: return i == 0 ? "Pass" : "";
  case UI_REFINE: return i == 0 ? "Refine" : "";
  case UI_SWAP:
    if (i == 0) {
      if (g->ui.times == 1) return "Swap once";
      snprintf(b[0], sizeof b[0], "Swap %d times", g->ui.times);
      return b[0];
    }
    return i == 1 ? "Once more" : "Once fewer";
  case UI_PAY: return i == 0 ? "Take card" : "";
  }
  return "";
}

static void play(or_game *g, bk_move m) {
  int seat = or_game_turn(g);
  if (!bk_match_play(g->match, m)) CW_FATAL("ochrerow: the match refused move 0x%llx", (unsigned long long)m);
  int k = or_kind_of(m);
  g->last_kind = k;
  g->last_via = g->cpu[seat] ? 2 : g->last_pointer ? 1 : 0;
  if (k < 16) (g->cpu[seat] ? g->cpu_kinds : g->last_pointer ? g->pointer_kinds : g->pad_kinds)[k]++;
  /* the move is made: no taking it back (put-backs past ten may still be taken back, one by one) */
  if (k != OR_MV_DROP && !bk_match_over(g->match)) bk_match_seal(g->match);
  ui_reset(g);
}

static int want_target; /* where the cursor goes after this press (-1: stays) */
static bool undid;      /* this press took a put-back back */

static void press_pick(or_game *g, int t) {
  or_ui *u = &g->ui;
  if (t < 0 || !or_target_active(g, t)) return;
  const or_state *st = or_game_state(g);
  want_target = -1;
  if (st->phase == OR_PH_DROP) {
    play(g, or_mv(OR_MV_DROP, t - TG_GOOD, 0, 0, 0));
    if (!or_game_over(g) && or_game_state(g)->phase == OR_PH_DROP) want_target = or_target_active(g, t) ? t : -1;
    return;
  }
  switch (u->mode) {
  case UI_BROWSE:
    if (t < TG_ROW) play(g, or_mv(OR_MV_CLAIM, t - TG_COMM, 0, 0, 0));
    else if (t == TG_ROW) play(g, or_mv_take(0, NULL));
    else if (t < TG_HAND) {
      u->mode = UI_PAY;
      u->slot = t - TG_ROW;
      u->npay = 0;
      want_target = TG_GOOD;
      for (int c = 0; c < OR_GOODS; c++) /* the cursor to the cheapest cube held */
        if (st->s[st->seat].goods[c]) { want_target = TG_GOOD + c; break; }
    } else if (t < TG_GOOD) {
      int c = or_hand_card(g, t);
      const or_trade *tr = or_trade_of(c);
      if (tr->kind == OR_GATHER) play(g, or_mv(OR_MV_GATHER, c, 0, 0, 0));
      else if (tr->kind == OR_REFINE) {
        u->mode = UI_REFINE;
        u->card = c;
        want_target = -1;
        for (int k = 0; k < 3; k++)
          if (st->s[st->seat].goods[k]) { want_target = TG_GOOD + k; break; }
      } else {
        u->mode = UI_SWAP;
        u->card = c;
        u->times = 1;
        want_target = TG_OK;
      }
    } else if (t == TG_REST) play(g, or_mv(OR_MV_REST, 0, 0, 0, 0));
    else if (t == TG_OK) play(g, or_mv(OR_MV_PASS, 0, 0, 0, 0));
    break;
  case UI_REFINE:
    if (t == TG_OK) play(g, refine_move(u));
    else {
      u->u[t - TG_GOOD]++;
      u->nsteps++;
      if (u->nsteps >= or_trade_of(u->card)->steps) want_target = TG_OK;
      else if (!or_target_active(g, t)) /* that compartment is empty now: the next grade up, if it can still rise */
        want_target = t + 1 < TG_GOOD + 3 && or_target_active(g, t + 1) ? t + 1 : TG_OK;
    }
    break;
  case UI_SWAP:
    if (t == TG_OK) play(g, or_mv(OR_MV_SWAP, u->card, u->times, 0, 0));
    else if (t == TG_ALT) {
      u->times++;
      want_target = or_target_active(g, TG_ALT) ? TG_ALT : TG_OK;
    } else if (t == TG_ALT2) {
      u->times--;
      want_target = or_target_active(g, TG_ALT2) ? TG_ALT2 : TG_OK;
    }
    break;
  case UI_PAY:
    if (t == TG_OK) play(g, or_mv_take(u->slot, u->pay));
    else {
      u->pay[u->npay++] = (uint8_t)(t - TG_GOOD);
      if (u->npay == u->slot) want_target = TG_OK;
      else if (!or_target_active(g, t))
        for (int c = 0; c < OR_GOODS; c++)
          if (or_target_active(g, TG_GOOD + c)) { want_target = TG_GOOD + c; break; }
    }
    break;
  }
}

static void press_back(or_game *g) {
  or_ui *u = &g->ui;
  const or_state *st = or_game_state(g);
  want_target = -1;
  if (st->phase == OR_PH_DROP) {
    if (bk_match_can_undo(g->match) && bk_match_undo(g->match)) undid = true, g->undos++;
    return;
  }
  switch (u->mode) {
  case UI_BROWSE: break;
  case UI_REFINE:
    if (u->nsteps > 0) { /* the last raise back: the highest grade raised */
      for (int k = 2; k >= 0; k--)
        if (u->u[k]) { u->u[k]--; u->nsteps--; want_target = TG_GOOD + k; break; }
    } else {
      want_target = TG_HAND + hand_index(g, u->card);
      ui_reset(g);
    }
    break;
  case UI_SWAP:
    want_target = TG_HAND + hand_index(g, u->card);
    ui_reset(g);
    break;
  case UI_PAY:
    if (u->npay > 0) want_target = TG_GOOD + u->pay[--u->npay];
    else {
      want_target = TG_ROW + u->slot;
      ui_reset(g);
    }
    break;
  }
}

/* ── the cursor ───────────────────────────────────────────────────────────────────────────────── */

static void refresh_targets(or_game *g) {
  int act[TG_COUNT], n = 0;
  const or_state *st = or_game_state(g);
  uint8_t cards[OR_CARDS];
  uint64_t key = 1469598103934665603ull ^ ((uint64_t)st->seat << 8) ^ (uint64_t)hand_of(g, cards) << 16;
  for (int t = 0; t < TG_COUNT; t++)
    if (or_target_active(g, t)) {
      act[n++] = t;
      key = (key ^ (uint64_t)(t + 1)) * 1099511628211ull;
    }
  int seat = or_game_over(g) ? -1 : or_game_turn(g);
  if (key == g->active_key && seat == g->seat_shown) return;
  int stood = g->cursor_target;
  memcpy(g->active, act, sizeof(int) * (size_t)n);
  g->nactive = n;
  g->active_key = key;
  t3_vec3 pts[TG_COUNT];
  for (int i = 0; i < n; i++) pts[i] = or_target_pos(g, act[i]);
  cw_cursors_set_points(bk_select_cursors(g->sel), pts, n);
  bk_select_enable_all(g->sel, true);
  if (g->have_view) cw_cursors_set_view(bk_select_cursors(g->sel), seat < 0 ? 0 : seat, &g->view);
  int place = -1;
  for (int i = 0; i < n; i++)
    if (act[i] == stood) place = i;
  if (place < 0 && n > 0) {
    /* a new turn or a target gone: the first hand card that plays, else the first target */
    place = 0;
    for (int i = 0; i < n; i++)
      if (act[i] >= TG_HAND && act[i] < TG_GOOD) { place = i; break; }
    if (st->phase == OR_PH_DROP) place = 0;
  }
  if (seat >= 0) bk_select_place(g->sel, seat, place);
  g->seat_shown = seat;
}

static int index_of(const or_game *g, int target) {
  for (int i = 0; i < g->nactive; i++)
    if (g->active[i] == target) return i;
  return -1;
}

static void go_to(or_game *g, int seat, int target) {
  refresh_targets(g);
  int i = index_of(g, target);
  if (i >= 0) bk_select_place(g->sel, seat, i);
}

static void update_cursor_target(or_game *g, int seat) {
  int i = seat >= 0 ? bk_select_target(g->sel, seat) : -1;
  g->cursor_target = i >= 0 && i < g->nactive ? g->active[i] : -1;
}

/* ── CPU seats: the presses that enter their move ─────────────────────────────────────────────── */

static bool back_out(or_game *g, bk_press *out) {
  memset(out, 0, sizeof *out);
  out->v[0] = (cw_action_value){g->act.back, 1};
  out->count = 1;
  out->hold = 1;
  return true;
}

static bool press_toward(or_game *g, int seat, int target, bk_press *out) {
  int i = index_of(g, target);
  if (i < 0) return back_out(g, out);
  return bk_cpu_press_toward(bk_select_cursors(g->sel), NULL, seat, i, g->act.left, g->act.right, g->act.up, g->act.down, g->act.pick, out);
}

static bool next_press(const void *state, bk_move m, int seat, bk_press *out, void *user) {
  (void)state;
  or_game *g = user;
  refresh_targets(g);
  or_ui *u = &g->ui;
  int k = or_kind_of(m), a = bk_move_field(m, 1);
  const or_state *st = or_game_state(g);
  if (k == OR_MV_DROP) return press_toward(g, seat, TG_GOOD + a, out);
  switch (k) {
  case OR_MV_CLAIM: return u->mode != UI_BROWSE ? back_out(g, out) : press_toward(g, seat, TG_COMM + a, out);
  case OR_MV_REST: return u->mode != UI_BROWSE ? back_out(g, out) : press_toward(g, seat, TG_REST, out);
  case OR_MV_PASS: return u->mode != UI_BROWSE ? back_out(g, out) : press_toward(g, seat, TG_OK, out);
  case OR_MV_GATHER: return u->mode != UI_BROWSE ? back_out(g, out) : press_toward(g, seat, TG_HAND + hand_index(g, a), out);
  case OR_MV_REFINE: {
    if (u->mode == UI_BROWSE) return press_toward(g, seat, TG_HAND + hand_index(g, a), out);
    if (u->mode != UI_REFINE || u->card != a) return back_out(g, out);
    int want[3] = {bk_move_field(m, 2), bk_move_field(m, 3), bk_move_field(m, 4)};
    for (int i = 0; i < 3; i++)
      if (u->u[i] > want[i]) return back_out(g, out);
    for (int i = 0; i < 3; i++) /* lower grades first: each raise lands on a cube that is there */
      if (u->u[i] < want[i]) return press_toward(g, seat, TG_GOOD + i, out);
    return press_toward(g, seat, TG_OK, out);
  }
  case OR_MV_SWAP: {
    if (u->mode == UI_BROWSE) return press_toward(g, seat, TG_HAND + hand_index(g, a), out);
    if (u->mode != UI_SWAP || u->card != a) return back_out(g, out);
    int times = bk_move_field(m, 2);
    if (u->times < times) return press_toward(g, seat, TG_ALT, out);
    if (u->times > times) return press_toward(g, seat, TG_ALT2, out);
    return press_toward(g, seat, TG_OK, out);
  }
  case OR_MV_TAKE: {
    if (u->mode == UI_BROWSE) return press_toward(g, seat, TG_ROW + a, out);
    if (u->mode != UI_PAY || u->slot != a) return back_out(g, out);
    for (int i = 0; i < u->npay; i++)
      if (u->pay[i] != bk_move_field(m, 2 + i)) return back_out(g, out);
    if (u->npay < a) return press_toward(g, seat, TG_GOOD + bk_move_field(m, 2 + u->npay), out);
    return press_toward(g, seat, TG_OK, out);
  }
  default: CW_FATAL("ochrerow cpu: no way to enter move kind %d (phase %d)", k, st->phase);
  }
  return false;
}

bk_move or_game_cpu_intent(const or_game *g) {
  int s = !g->match || or_game_over(g) ? -1 : or_game_turn(g);
  return s >= 0 && g->cpu[s] ? bk_cpu_intent(g->cpu[s]) : BK_MOVE_NONE;
}
bool or_game_cpu_thinking(const or_game *g) {
  int s = !g->match || or_game_over(g) ? -1 : or_game_turn(g);
  return s >= 0 && g->cpu[s] && bk_cpu_thinking(g->cpu[s]);
}

/* ── lifetime and tick ────────────────────────────────────────────────────────────────────────── */

void or_game_init(or_game *g, const or_actions *act) {
  memset(g, 0, sizeof *g);
  g->act = *act;
  g->sel = bk_select_new(&(bk_select_desc){.left = act->left, .right = act->right, .up = act->up, .down = act->down,
                                            .confirm = act->pick, .back = act->back});
  g->cursor_target = -1;
  g->seat_shown = -1;
}

void or_game_end(or_game *g) {
  for (int s = 0; s < BK_MAX_SEATS; s++) {
    bk_cpu_free(g->cpu[s]);
    g->cpu[s] = NULL;
  }
  bk_match_free(g->match);
  g->match = NULL;
}

void or_game_start(or_game *g, int players, const int *cpu_level, uint64_t seed) {
  or_game_end(g);
  g->players = players;
  g->seed = seed;
  or_rules(&g->rules, players);
  or_state st;
  or_new(&st, players);
  g->match = bk_match_new(&g->rules, &st, bk_seed_mix(seed, 0x0c4eull));
  bk_match_set_legal(g->match, or_legal, NULL);
  static const int UNITS[3] = {4000, 8000, 25000};
  for (int s = 0; s < BK_MAX_SEATS; s++) {
    g->cpu_level[s] = s < players ? cpu_level[s] : -1;
    if (g->cpu_level[s] < 0) continue;
    int lv = g->cpu_level[s] > 2 ? 2 : g->cpu_level[s];
    cw_search_options o;
    or_cpu_options(lv, players, &o);
    const char *fast = cw_test_env("OCHREROW_FAST"); /* gates: CPUs press without pauses */
    bool quick = fast && *fast && *fast != '0';
    g->cpu[s] = bk_cpu_new(&g->rules, &(bk_cpu_desc){.level = lv, .options = &o, .units_per_tick = UNITS[lv],
                                                     .think_ticks = quick ? 1 : 0, .press_gap = quick ? 1 : 0,
                                                     .seed = bk_seed_mix(seed, (uint64_t)s + 11), .next_press = next_press, .user = g});
  }
  memset(g->pad_kinds, 0, sizeof g->pad_kinds);
  memset(g->pointer_kinds, 0, sizeof g->pointer_kinds);
  memset(g->cpu_kinds, 0, sizeof g->cpu_kinds);
  g->last_kind = 0;
  g->last_via = -1;
  g->undos = 0;
  g->active_key = 0;
  g->cursor_target = -1;
  g->seat_shown = -1;
  g->secondary_was = false;
  for (int s = 0; s < BK_MAX_SEATS; s++) bk_select_place(g->sel, s, -1);
  ui_reset(g);
  refresh_targets(g);
}

bool or_game_tick(or_game *g) {
  if (!g->match) return false;
  for (int s = 0; s < g->players; s++) {
    if (!g->cpu[s]) continue;
    cw_action_value v[4];
    int n = bk_cpu_tick(g->cpu[s], g->match, s, v, 4);
    cw_input_set_actions(s, v, n);
  }
  if (or_game_over(g)) return false;
  int seat = or_game_turn(g);
  int before = bk_match_log_next(g->match);
  refresh_targets(g);
  cw_pointer pt = cw_input_pointer();
  bool sec_press = pt.secondary && !g->secondary_was;
  g->secondary_was = pt.secondary;
  if (!g->cpu[seat] && !pt.secondary) bk_select_feed(g->sel, seat);
  bk_sel_event e = bk_select_tick(g->sel, seat);
  if (!g->cpu[seat] && sec_press) e.kind = BK_SEL_BACK;
  update_cursor_target(g, seat);
  want_target = -1;
  undid = false;
  g->last_pointer = e.pointer;
  if (e.kind == BK_SEL_CONFIRM) press_pick(g, g->cursor_target);
  else if (e.kind == BK_SEL_BACK) press_back(g);
  bool landed = bk_match_log_next(g->match) != before && !undid;
  if (landed || bk_match_log_next(g->match) != before) {
    refresh_targets(g);
    int s2 = or_game_over(g) ? -1 : or_game_turn(g);
    if (s2 >= 0 && want_target >= 0 && s2 == seat) go_to(g, seat, want_target);
    if (s2 >= 0) update_cursor_target(g, s2);
  } else if (want_target >= 0) {
    go_to(g, seat, want_target);
    update_cursor_target(g, seat);
  } else {
    refresh_targets(g);
    update_cursor_target(g, seat);
  }
  return landed;
}
