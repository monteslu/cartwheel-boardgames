/* Tideholm match (game.h). */
#include "game.h"
#include "shore.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/shell.h"

const th_state *th_game_state(const th_game *g) { return bk_match_state(g->match); }
bool th_game_is_cpu(const th_game *g, int seat) { return seat >= 0 && seat < g->players && g->seat[seat].kind == BK_SEAT_CPU; }
bool th_game_any_person(const th_game *g) {
  for (int i = 0; i < g->players; i++)
    if (g->seat[i].kind != BK_SEAT_CPU) return true;
  return false;
}
int th_game_target_of(const th_game *g, bk_move m) {
  for (int t = 0; t < TH_TARGETS; t++)
    if (g->tmove[t] == m) return t;
  return -1;
}

/* plaques on the right of the island: one column, or two (the composer: what you give | what you want) */
t3_vec3 th_opt_at(int i, int n, int cols) {
  int rows = (n + cols - 1) / cols, row = i / cols, col = i % cols;
  float gap = rows > 7 ? 0.92f : 1.0f;
  float x = 8.3f + (cols == 2 ? ((float)col - 0.5f) * 1.58f : 0.0f); /* on the dock (shore.h) */
  float z = -((float)rows - 1) * 0.5f * gap + (float)row * gap + 0.35f;
  /* high enough that the tilted plaque's near edge stays above the dock (TH_DOCK_TOP): at 0.21 it sank into the planks and cut
   * off the foot of its words */
  return (t3_vec3){ x, TH_DOCK_TOP + 0.14f, z };
}

static bool is_plaque(bk_move m) {
  int k = th_mv_kind(m);
  return k >= 100 || k == TH_MV_ROLL || k == TH_MV_END || k == TH_MV_BUY || k == TH_MV_PLAY || k == TH_MV_ACCEPT || k == TH_MV_DECLINE ||
         k == TH_MV_DISCARD || k == TH_MV_PICK || k == TH_MV_STEAL || k == TH_MV_OFFER || k == TH_MV_BANK;
}

/* what the composer must hold for a trade move */
static void trade_parts(const th_state *s, bk_move m, int8_t give[TH_RES], int8_t get[TH_RES]) {
  memset(give, 0, TH_RES), memset(get, 0, TH_RES);
  if (th_mv_kind(m) == TH_MV_OFFER) th_offer_parts(m, give, get);
  else if (th_mv_kind(m) == TH_MV_BANK) give[th_mv_a(m)] = (int8_t)th_ratio(s, s->turn, th_mv_a(m)), get[th_mv_b(m)] = 1;
}
/* the plaque code the composer's next step toward trade m is (a chip, clear, or the trade itself) */
static bk_move next_step(const th_game *g, const th_state *s, bk_move m) {
  int8_t give[TH_RES], get[TH_RES];
  trade_parts(s, m, give, get);
  for (int r = 0; r < TH_RES; r++)
    if (g->give[r] > give[r] || g->get[r] > get[r]) return th_mv(TH_UI_CLEAR, 0, 0);
  for (int r = 0; r < TH_RES; r++)
    if (g->give[r] < give[r]) return th_mv(TH_UI_GIVE, r, 0);
  for (int r = 0; r < TH_RES; r++)
    if (g->get[r] < get[r]) return th_mv(TH_UI_GET, r, 0);
  return m;
}
static bool is_prefix(const th_game *g, const th_state *s, bk_move m) {
  int8_t give[TH_RES], get[TH_RES];
  trade_parts(s, m, give, get);
  for (int r = 0; r < TH_RES; r++)
    if (g->give[r] > give[r] || g->get[r] > get[r]) return false;
  return true;
}

/* the most any seat but the mover could give of r (what a want chip may ask), or the bank's one */
static int obtainable(const th_state *s, int r) {
  int best = s->bank[r] > 0 ? 1 : 0;
  for (int q = 0; q < s->players; q++)
    if (q != s->turn && s->p[q].res[r] > best) best = s->p[q].res[r];
  return best;
}
/* the bank trade the composer holds now, or BK_MOVE_NONE */
static bk_move composed_bank(const th_game *g, const th_state *s) {
  int a = -1, b = -1;
  for (int r = 0; r < TH_RES; r++) {
    if (g->give[r]) { if (a >= 0) return BK_MOVE_NONE; a = r; }
    if (g->get[r]) { if (b >= 0) return BK_MOVE_NONE; b = r; }
  }
  if (a < 0 || b < 0 || g->get[b] != 1 || g->give[a] != th_ratio(s, s->turn, a)) return BK_MOVE_NONE;
  return th_mv(TH_MV_BANK, a, b);
}

/* the trade a person's cursor is walked toward when the composer opens: a newcomer tries a kind not made yet */
static bk_move pick_suggestion(const th_game *g, const th_state *s, int seat) {
  bk_move mv[BK_MAX_MOVES], offer = BK_MOVE_NONE, bank = BK_MOVE_NONE;
  int n = bk_match_moves(g->match, mv, BK_MAX_MOVES);
  float bv = -1e30f;
  for (int i = 0; i < n; i++) {
    int k = th_mv_kind(mv[i]);
    if (k == TH_MV_OFFER && offer == BK_MOVE_NONE) offer = mv[i];
    if (k == TH_MV_BANK) {
      float v = th_move_value(s, mv[i]);
      if (v > bv) bv = v, bank = mv[i];
    }
  }
  if (g->newcomer && seat >= 0) { /* the trade the newcomer nudge likes best */
    bk_move best = BK_MOVE_NONE;
    float b2 = -1e30f;
    for (int i = 0; i < n; i++) {
      int k = th_mv_kind(mv[i]);
      if (k != TH_MV_OFFER && k != TH_MV_BANK) continue;
      float v = th_move_value(s, mv[i]) + th_newcomer_bonus(s, seat, mv[i], g->kinds_done[seat]);
      if (v > b2) b2 = v, best = mv[i];
    }
    return best;
  }
  return offer != BK_MOVE_NONE ? offer : bank;
}

/* the best sail from ship e now (its value, and the newcomer's nudge) */
static float best_sail(const th_game *g, const th_state *s, int seat, int e, bk_move *out) {
  bk_move mv[BK_MAX_MOVES];
  int n = bk_match_moves(g->match, mv, BK_MAX_MOVES);
  float bv = -1e30f;
  for (int i = 0; i < n; i++) {
    if (th_mv_kind(mv[i]) != TH_MV_SAIL || th_mv_a(mv[i]) != e) continue;
    float v = th_move_value(s, mv[i]) + (g->newcomer && seat >= 0 ? th_newcomer_bonus(s, seat, mv[i], g->kinds_done[seat]) : 0);
    if (v > bv) bv = v, *out = mv[i];
  }
  return bv;
}

static float start_value(const th_game *g, const th_state *s, int seat, bk_move m) {
  int k = th_mv_kind(m);
  if (k == TH_UI_SAIL) {
    bk_move b = BK_MOVE_NONE;
    float v = best_sail(g, s, seat, th_mv_a(m), &b);
    return g->newcomer ? v : (v > 0.5f ? v - 0.5f : -0.6f); /* a person sails on purpose: below ending the turn unless clearly good */
  }
  if (k == TH_UI_TRADE) {
    if (g->newcomer && seat >= 0) {
      bk_move sg = pick_suggestion(g, s, seat);
      if (sg != BK_MOVE_NONE) return th_move_value(s, sg) + th_newcomer_bonus(s, seat, sg, g->kinds_done[seat]);
    }
    return -0.5f; /* below ending the turn: a person opens trading on purpose */
  }
  if (k >= 100) return -50;
  float v = th_move_value(s, m);
  if (g->newcomer && seat >= 0) v += th_newcomer_bonus(s, seat, m, g->kinds_done[seat]);
  return v;
}

static void put(th_game *g, int t, bk_move m, bool on, t3_vec3 at) {
  if (g->tmove[t] != BK_MOVE_NONE) CW_FATAL("tideholm: two choices on target %d", t);
  g->tmove[t] = m, g->ton[t] = on, g->tpos[t] = at;
}

static void layout_targets(th_game *g) {
  const th_state *s = th_game_state(g);
  int turn = bk_match_turn(g->match);
  bool over = bk_match_over(g->match);
  for (int t = 0; t < TH_TARGETS; t++) g->tmove[t] = BK_MOVE_NONE, g->ton[t] = false;
  bk_move opt[TH_OPTS];
  bool opt_on[TH_OPTS];
  int no = 0;
  g->opt_cols = 1;
#define OPT(m, on) do { if (no >= TH_OPTS) CW_FATAL("tideholm: more than %d plaques", TH_OPTS); opt[no] = (m), opt_on[no++] = (on); } while (0)
  if (!over && g->trade_open) {
    g->opt_cols = 2;
    const th_player *p = &s->p[turn];
    for (int r = 0; r < TH_RES; r++) {
      OPT(th_mv(TH_UI_GIVE, r, 0), p->res[r] > g->give[r] && !g->get[r] && g->give[r] < 15);
      OPT(th_mv(TH_UI_GET, r, 0), !g->give[r] && g->get[r] < obtainable(s, r) && g->get[r] < 15);
    }
    for (int q = 0; q < s->players; q++) {
      if (q == turn) continue;
      bk_move m = th_mv_offer(q, g->give, g->get);
      OPT(m, th_offer_ok(s, m));
    }
    bk_move bank = composed_bank(g, s);
    OPT(bank != BK_MOVE_NONE ? bank : th_mv(TH_MV_BANK, 9, 9), bank != BK_MOVE_NONE && th_legal(s, bank, NULL));
    bool any = false;
    for (int r = 0; r < TH_RES; r++) any |= g->give[r] || g->get[r];
    OPT(th_mv(TH_UI_CLEAR, 0, 0), any);
    OPT(th_mv(TH_UI_CLOSE, 0, 0), true);
  } else if (!over && g->sail_from >= 0) { /* a ship picked: where it may sail, and leaving it be */
    bk_move mv[BK_MAX_MOVES];
    int n = bk_match_moves(g->match, mv, BK_MAX_MOVES);
    for (int i = 0; i < n; i++) {
      if (th_mv_kind(mv[i]) != TH_MV_SAIL || th_mv_a(mv[i]) != g->sail_from) continue;
      float x, z, yaw;
      th_ship_xz(s, th_mv_b(mv[i]), &x, &z, &yaw);
      put(g, TH_T_SHIP0 + th_mv_b(mv[i]), mv[i], true, (t3_vec3){ x, 0.06f, z });
    }
    OPT(th_mv(TH_UI_UNSAIL, 0, 0), true);
  } else if (!over) {
    bk_move mv[BK_MAX_MOVES];
    int n = bk_match_moves(g->match, mv, BK_MAX_MOVES);
    bool trade = false, cards = th_cards(s, s->turn) > 0;
    for (int i = 0; i < n; i++) {
      int k = th_mv_kind(mv[i]), a = th_mv_a(mv[i]);
      if (k == TH_MV_OFFER || k == TH_MV_BANK) { trade = true; continue; }
      if (k == TH_MV_END) continue;
      if (is_plaque(mv[i])) { OPT(mv[i], true); continue; }
      float x, z, yaw;
      if (k == TH_MV_SAIL) { /* the ship itself is the choice: pick it, then where it goes */
        if (g->tmove[TH_T_SHIP0 + a] != BK_MOVE_NONE) continue;
        th_ship_xz(s, a, &x, &z, &yaw);
        put(g, TH_T_SHIP0 + a, th_mv(TH_UI_SAIL, a, 0), true, (t3_vec3){ x, 0.06f, z });
        continue;
      }
      if (k == TH_MV_SHIP) { th_ship_xz(s, a, &x, &z, &yaw); put(g, TH_T_SHIP0 + a, mv[i], true, (t3_vec3){ x, 0.06f, z }); continue; }
      if (k == TH_MV_PIRATE) { th_cell_xz(a, &x, &z); put(g, TH_T_CELL0 + a, mv[i], true, (t3_vec3){ x, 0.08f, z }); continue; }
      if (k == TH_MV_CORSAIR) { th_cell_xz(a, &x, &z); put(g, TH_T_CELL0 + a, mv[i], true, (t3_vec3){ x, 0.2f, z }); }
      else if (k == TH_MV_HAMLET || k == TH_MV_TOWN) { th_vert_xz(a, &x, &z); put(g, TH_T_VERT0 + a, mv[i], true, (t3_vec3){ x, 0.16f, z }); }
      else if (k == TH_MV_PATH) { th_edge_xz(a, &x, &z, &yaw); put(g, TH_T_EDGE0 + a, mv[i], true, (t3_vec3){ x, 0.14f, z }); }
      else CW_FATAL("tideholm: no target for move kind %d", k);
    }
    if (s->phase == TH_PH_MAIN) {
      /* the composer's door: open while any trade could be made (an offer left this turn, or cards to give) */
      if (trade || (cards && s->offers_made < TH_MAX_OFFERS)) OPT(th_mv(TH_UI_TRADE, 0, 0), true);
      OPT(th_mv(TH_MV_END, 0, 0), true);
    }
  }
#undef OPT
  g->nopts = no;
  for (int i = 0; i < no; i++) put(g, TH_T_OPT0 + i, opt[i], opt_on[i], th_opt_at(i, no, g->opt_cols));
  int best = -1;
  float bv = -1e30f;
  for (int t = 0; t < TH_TARGETS; t++) {
    bool shown = g->tmove[t] != BK_MOVE_NONE;
    cw_node3d_set_position(g->target[t], shown ? g->tpos[t] : (t3_vec3){ 0, -50, 0 });
    bk_select_set_enabled(g->sel, t, shown && g->ton[t]);
    if (shown && g->ton[t] && turn >= 0) {
      float v = start_value(g, s, turn, g->tmove[t]);
      if (v > bv) bv = v, best = t;
    }
  }
  /* the cursor: a fresh decision starts on the rules' favourite; in the composer it walks a person toward the
   * suggested trade while what is composed is still on the way there */
  bool fresh = g->targets_for != bk_match_log_next(g->match) || g->ui_for < 0;
  if (turn >= 0 && g->trade_open) {
    int t = -1;
    if (g->suggest != BK_MOVE_NONE && is_prefix(g, s, g->suggest)) t = th_game_target_of(g, next_step(g, s, g->suggest));
    if (t >= 0 && g->ton[t]) bk_select_place(g->sel, turn, t);
    else if (fresh || bk_select_target(g->sel, turn) < 0 || !g->ton[bk_select_target(g->sel, turn)]) {
      for (int i = 0; i < no; i++)
        if (g->ton[TH_T_OPT0 + i]) { bk_select_place(g->sel, turn, TH_T_OPT0 + i); break; }
    }
  } else if (turn >= 0 && best >= 0) bk_select_place(g->sel, turn, best);
  g->targets_for = bk_match_log_next(g->match);
  g->ui_for = g->ui_ver;
}

static void close_trade(th_game *g) {
  if (!g->trade_open && !g->give[0] && !g->give[1] && !g->give[2] && !g->give[3] && !g->give[4]) return;
  g->trade_open = false;
  memset(g->give, 0, sizeof g->give);
  memset(g->get, 0, sizeof g->get);
  g->suggest = BK_MOVE_NONE;
  g->ui_ver++;
}

static void close_sail(th_game *g) {
  if (g->sail_from < 0) return;
  g->sail_from = -1;
  g->ui_ver++;
}

/* the CPU's next press: the plaque or place its move stands on; a trade goes through the composer step by step */
static bool allow(int player, int target, void *user) { (void)player; return bk_select_enabled(user, target); }
static bool enter_move(const void *state, bk_move move, int seat, bk_press *out, void *user) {
  const th_state *s = state;
  th_game *g = user;
  int k = th_mv_kind(move);
  bk_move want;
  /* a replay plays the recording's presses, the CPUs' among them: a CPU presses nothing of its own then (a control run
   * that left the CPUs' presses out of its recording goes its own way, and the CPU's plan would never land) */
  if (cw_input_replay_active()) return false;
  if (g->sail_from >= 0) /* a ship picked: sail it, or leave it be first */
    want = k == TH_MV_SAIL && th_mv_a(move) == g->sail_from ? move : th_mv(TH_UI_UNSAIL, 0, 0);
  else if (k == TH_MV_SAIL) want = g->trade_open ? th_mv(TH_UI_CLOSE, 0, 0) : th_mv(TH_UI_SAIL, th_mv_a(move), 0);
  else if (k == TH_MV_OFFER || k == TH_MV_BANK) want = g->trade_open ? next_step(g, s, move) : th_mv(TH_UI_TRADE, 0, 0);
  else want = g->trade_open ? th_mv(TH_UI_CLOSE, 0, 0) : move;
  int target = th_game_target_of(g, want);
  if (target < 0 || !g->ton[target]) {
    char b[64];
    th_move_label(s, want, b, sizeof b);
    CW_FATAL("tideholm: the CPU's step (%s, kind %d) has no lit target", b, th_mv_kind(want));
  }
  if (!bk_cpu_press_toward_allow(bk_select_cursors(g->sel), NULL, allow, g->sel, seat, target, g->left, g->right, g->up, g->down,
                                 g->ok, out)) {
    CW_FATAL("tideholm: the CPU's cursor cannot walk from target %d to %d", cw_cursors_target(bk_select_cursors(g->sel), seat), target);
  }
  return true;
}

void th_game_init(th_game *g, cw_node parent) {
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
                                            .confirm = g->ok, .back = g->back, .pick_radius = 26 });
  for (int t = 0; t < TH_TARGETS; t++) {
    g->target[t] = cw_node_new("Node3D", "Target");
    cw_node_add_child(parent, g->target[t]);
    cw_node3d_set_position(g->target[t], (t3_vec3){ 0, -50, 0 });
    g->tmove[t] = BK_MOVE_NONE;
  }
  cw_cursors_set_nodes(bk_select_cursors(g->sel), g->target, TH_TARGETS);
  const th_geo *geo = th_geometry();
  if (geo->nv != TH_MAXV || geo->ne != TH_MAXE) CW_FATAL("tideholm: the target table expects %d corners and %d sides (%d, %d)", TH_MAXV, TH_MAXE, geo->nv, geo->ne);
  g->sail_from = -1;
}

/* the match on g->map, with its CPUs */
static void deal(th_game *g) {
  bk_match_free(g->match);
  for (int s = 0; s < TH_MAX_PLAYERS; s++) bk_cpu_free(g->cpu[s]), g->cpu[s] = NULL;
  int n = g->players;
  uint64_t seed = g->seed;
  bool fast = g->fast;
  th_state s0;
  th_setup(&s0, n, seed, g->map);
  g->match = bk_match_new(&TH_RULES[n], &s0, seed);
  bk_match_set_legal(g->match, th_legal, NULL);
  for (int s = 0; s < n; s++)
    if (g->seat[s].kind == BK_SEAT_CPU) {
      cw_search_options o;
      th_cpu_options(g->seat[s].level, &o);
      g->cpu[s] = bk_cpu_new(&TH_RULES[n], &(bk_cpu_desc){ .level = g->seat[s].level, .kind = CW_SEARCH_MINIMAX, .options = &o,
                                                       .next_press = enter_move, .user = g, .seed = bk_seed_mix(seed, (uint64_t)s),
                                                       .think_ticks = fast ? 1 : 0, .press_gap = fast ? 1 : 0,
                                                       .units_per_tick = fast ? 400000 : 20000 });
    }
  g->island_ver++;
}

void th_game_start(th_game *g, uint64_t seed, bool fast, int map, bool setup) {
  int n = bk_lobby_seats(g->seat, TH_MAX_PLAYERS);
  while (n < 3) g->seat[n++] = (bk_seat){ BK_SEAT_CPU, 1 }; /* three at the least: Normal CPUs fill the island */
  if (n > TH_MAX_PLAYERS) CW_FATAL("tideholm: %d players (3 or 4)", n);
  if (map < 0 || map >= TH_MAPS) CW_FATAL("tideholm: map %d", map);
  g->players = n;
  g->seed = seed;
  g->fast = fast;
  g->map = map;
  deal(g);
  /* a match starts from nothing on the cursors: a replay or the next match lays out as the first did */
  for (int t = 0; t < TH_TARGETS; t++) g->tmove[t] = BK_MOVE_NONE, g->ton[t] = false;
  for (int p = 0; p < TH_MAX_PLAYERS; p++) bk_select_place(g->sel, p, -1);
  g->trade_open = false;
  g->sail_from = -1;
  memset(g->give, 0, sizeof g->give);
  memset(g->get, 0, sizeof g->get);
  g->suggest = BK_MOVE_NONE;
  memset(g->kinds_done, 0, sizeof g->kinds_done);
  memset(g->pad_kinds, 0, sizeof g->pad_kinds);
  memset(g->pointer_kinds, 0, sizeof g->pointer_kinds);
  g->offers_cpu = g->offers_cpu_to_people = 0;
  g->over_ticks = 0;
  g->targets_for = -1;
  g->ui_for = -1;
  g->setup_open = setup && th_game_any_person(g);
  g->help_open = !g->setup_open && !fast && th_game_any_person(g);
}

/* the setup card: a plaque per map (Classic first), the cursor on the one chosen now; a person confirms one */
static int first_person(const th_game *g) {
  for (int p = 0; p < g->players; p++)
    if (!g->cpu[p]) return p;
  return 0;
}
static void layout_setup(th_game *g) {
  for (int t = 0; t < TH_TARGETS; t++) g->tmove[t] = BK_MOVE_NONE, g->ton[t] = false;
  static const int ORDER[TH_MAPS] = { TH_MAP_CLASSIC, TH_MAP_WILD, TH_MAP_OUTER, TH_MAP_CROSS, TH_MAP_SALTWASTE, TH_MAP_SCATTERED };
  g->opt_cols = 1;
  g->nopts = TH_MAPS;
  for (int i = 0; i < TH_MAPS; i++) put(g, TH_T_OPT0 + i, th_mv(TH_UI_MAP, ORDER[i], 0), true, th_opt_at(i, TH_MAPS, 1));
  for (int t = 0; t < TH_TARGETS; t++) {
    bool shown = g->tmove[t] != BK_MOVE_NONE;
    cw_node3d_set_position(g->target[t], shown ? g->tpos[t] : (t3_vec3){ 0, -50, 0 });
    bk_select_set_enabled(g->sel, t, shown);
  }
  int p = first_person(g), cur = bk_select_target(g->sel, p);
  if (cur < TH_T_OPT0 || cur >= TH_T_OPT0 + TH_MAPS)
    for (int i = 0; i < TH_MAPS; i++)
      if (ORDER[i] == g->map) bk_select_place(g->sel, p, TH_T_OPT0 + i);
  g->ui_for = g->ui_ver;
}
static void setup_tick(th_game *g) {
  int p = first_person(g);
  cw_shell_set_turn(p);
  if (g->ui_for != g->ui_ver || g->tmove[TH_T_OPT0] == BK_MOVE_NONE) layout_setup(g);
  bk_select_feed(g->sel, p);
  bk_sel_event e = bk_select_tick(g->sel, p);
  if (e.kind != BK_SEL_CONFIRM || e.target < 0 || g->tmove[e.target] == BK_MOVE_NONE) return;
  int map = th_mv_a(g->tmove[e.target]);
  if (map != g->map) g->map = map, deal(g);
  g->setup_open = false;
  g->help_open = true; /* then the how-to-play card */
  g->map_picks++;
  g->targets_for = -1;
  g->ui_ver++;
  for (int q = 0; q < TH_MAX_PLAYERS; q++) bk_select_place(g->sel, q, -1);
}

/* a plaque of the composer confirmed */
static void ui_press(th_game *g, const th_state *s, int turn, bk_move code) {
  int k = th_mv_kind(code), a = th_mv_a(code);
  switch (k) {
  case TH_UI_TRADE:
    g->trade_open = true;
    memset(g->give, 0, sizeof g->give);
    memset(g->get, 0, sizeof g->get);
    g->suggest = th_game_is_cpu(g, turn) ? BK_MOVE_NONE : pick_suggestion(g, s, turn);
    break;
  case TH_UI_GIVE: g->give[a]++; break;
  case TH_UI_GET: g->get[a]++; break;
  case TH_UI_CLEAR:
    memset(g->give, 0, sizeof g->give);
    memset(g->get, 0, sizeof g->get);
    break;
  case TH_UI_CLOSE: close_trade(g); break;
  case TH_UI_SAIL: g->sail_from = a; break;
  case TH_UI_UNSAIL: g->sail_from = -1; break;
  default: CW_FATAL("tideholm: plaque code %d", k);
  }
  g->ui_presses++;
  g->ui_ver++;
}

void th_game_tick(th_game *g) {
  if (g->setup_open) { setup_tick(g); return; }
  if (bk_match_over(g->match)) {
    if (g->over_ticks++ == 0) {
      g->wins[th_game_state(g)->winner]++, g->matches++, g->games_done++;
      close_trade(g);
      layout_targets(g);
    }
    return;
  }
  const th_state *s = th_game_state(g);
  int turn = bk_match_turn(g->match);
  cw_shell_set_turn(turn); /* hot seats: the free pads drive the seat whose turn it is */
  if (g->trade_open && (s->phase != TH_PH_MAIN || turn != s->turn)) close_trade(g);
  if (g->sail_from >= 0 && (s->phase != TH_PH_MAIN || turn != s->turn || s->sailed || !th_ship_movable(s, s->turn, g->sail_from))) close_sail(g);
  if (g->targets_for != bk_match_log_next(g->match) || g->ui_for != g->ui_ver) layout_targets(g);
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
  if (e.kind == BK_SEL_CONFIRM && e.target >= 0 && g->tmove[e.target] != BK_MOVE_NONE && g->ton[e.target]) {
    bk_move m = g->tmove[e.target];
    int k = th_mv_kind(m);
    if (k >= 100) ui_press(g, s, turn, m);
    else if (bk_match_play(g->match, m)) {
      g->decisions++;
      g->kinds_done[turn][k] = true;
      if (k == TH_MV_OFFER || k == TH_MV_BANK) close_trade(g);
      close_sail(g);
      if (g->cpu[turn]) {
        g->cpu_moves++;
        if (k == TH_MV_OFFER) g->offers_cpu++, g->offers_cpu_to_people += !g->cpu[th_mv_a(m)];
      } else if (e.pointer) g->pointer_picks++, g->pointer_kinds[k]++, g->kinds_ever[k]++;
      else g->pad_moves++, g->pad_kinds[k]++, g->kinds_ever[k]++;
    }
  } else if (e.kind == BK_SEL_BACK && !g->cpu[turn]) {
    if (g->trade_open) close_trade(g);
    else if (g->sail_from >= 0) close_sail(g);
    else if (bk_match_can_undo(g->match) && bk_match_undo(g->match)) g->undos++;
  }
  if (g->targets_for != bk_match_log_next(g->match) || g->ui_for != g->ui_ver) layout_targets(g);
}
