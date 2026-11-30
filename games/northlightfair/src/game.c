/* Northlight Fair: the match (game.h). */
#include "game.h"

#include <math.h>
#include <string.h>

#include "boardkit/bk_view.h"
#include "cartwheel/shell.h"
#include "cpu.h"

/* ── layout ── */

t3_vec3 nf_slot_pos(int i) { return (t3_vec3){ -4.9f + 1.4f * (float)i, 0.0f, -0.55f }; }
t3_vec3 nf_light_pos(int i) { return (t3_vec3){ NF_SKY_X + 1.4f * ((float)i - 1.5f), 0.0f, -2.35f }; }
/* the mats' row: its back edge under the bid spots, the four-seat row's width (the screen's edges at its front), and
 * down over the cloth's border to the screen's foot for fewer seats */
#define MAT_ROOM_X0 (-7.805f)
#define MAT_ROOM_Z0 1.85f
#define MAT_ROOM_D 3.6f
#define MAT_GAP 0.07f
typedef struct mat_area { float x, z, s; } mat_area;
static mat_area mat_at(int players, int seat) {
  static mat_area cache[NF_MAX_SEATS + 1][NF_MAX_SEATS];
  static bool done[NF_MAX_SEATS + 1];
  if (players < 2 || players > NF_MAX_SEATS || seat < 0 || seat >= players) return (mat_area){ 0, 3.25f, 1 };
  if (!done[players]) {
    bk_seat_layout L = { .space = { MAT_ROOM_X0, MAT_ROOM_Z0, -2 * MAT_ROOM_X0, MAT_ROOM_D }, .w = NF_MAT_W, .h = NF_MAT_D, .gap = MAT_GAP,
                         .arrange = BK_SEATS_ROW, .align_x = 0.5f, .align_y = 0 };
    bk_seat_area a[NF_MAX_SEATS];
    bk_seat_areas(&L, players, a);
    for (int i = 0; i < players; i++) cache[players][i] = (mat_area){ a[i].r.x + a[i].r.w * 0.5f, a[i].r.y + a[i].r.h * 0.5f, a[i].scale };
    done[players] = true;
  }
  return cache[players][seat];
}
t3_vec3 nf_mat_pos(int players, int seat) {
  mat_area m = mat_at(players, seat);
  return (t3_vec3){ m.x, 0.0f, m.z };
}
float nf_mat_scale(int players, int seat) { return mat_at(players, seat).s; }
float nf_scale_at(int players, t3_vec3 p) {
  for (int i = 0; i < players; i++) {
    mat_area m = mat_at(players, i);
    if (fabsf(p.x - m.x) > NF_MAT_W * 0.5f * m.s + MAT_GAP * 0.5f) continue;
    float t = (p.z - (MAT_ROOM_Z0 - 0.6f)) / 0.6f;
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    return 1 + (m.s - 1) * t;
  }
  return 1;
}
/* a mat: the stones in a row from the left, the Pass plaque (while that seat bids) on the right, the ledger below */
t3_vec3 nf_stone_home(int players, int seat, int slot) {
  mat_area m = mat_at(players, seat);
  return (t3_vec3){ m.x + (-NF_MAT_W * 0.5f + 0.44f + 0.66f * (float)slot) * m.s, 0.0f, m.z - 0.6f * m.s };
}
t3_vec3 nf_pass_pos(int players, int seat) {
  mat_area m = mat_at(players, seat);
  return (t3_vec3){ m.x + (NF_MAT_W * 0.5f - 0.62f) * m.s, 0.0f, m.z - 0.6f * m.s };
}
t3_vec3 nf_bid_pos(int players, int seat) {
  mat_area m = mat_at(players, seat);
  return (t3_vec3){ m.x - 0.55f, 0.0f, 0.66f };
}
t3_vec3 nf_target_pos(const nf_state *s, int t) {
  if (t == TG_BAG) return NF_BAG_POS;
  if (t == TG_BELL) return NF_BELL_POS;
  if (t == TG_PASS) return nf_pass_pos(s->players, s->phase == NF_BID ? s->bidder : s->turn);
  int k = t - TG_STONE0;
  return nf_stone_home(s->players, k / NF_TOKENS, k % NF_TOKENS);
}

/* ── the match ── */

const nf_state *nf_game_state(const nf_game *g) { return bk_match_state(g->match); }
int nf_game_turn(const nf_game *g) { return bk_match_turn(g->match); }
bool nf_game_is_cpu(const nf_game *g, int seat) { return seat >= 0 && seat < g->players && g->cpu[seat] != NULL; }
bk_move nf_game_cpu_intent(const nf_game *g) {
  int t = nf_game_turn(g);
  return nf_game_is_cpu(g, t) ? bk_cpu_intent(g->cpu[t]) : BK_MOVE_NONE;
}

int nf_move_kind(bk_move m) {
  if (m == NF_MV_DRAW) return NF_KIND_DRAW;
  if (m == NF_MV_CALL) return NF_KIND_CALL;
  if (m == NF_MV_PASS) return NF_KIND_PASS;
  if (nf_mv_is_bid(m)) return NF_KIND_BID;
  return -1;
}

static int target_of(const nf_state *s, bk_move m) {
  if (m == NF_MV_DRAW) return TG_BAG;
  if (m == NF_MV_CALL) return TG_BELL;
  if (m == NF_MV_PASS) return TG_PASS;
  if (nf_mv_is_bid(m)) return tg_stone(s->bidder, (int)(m - NF_MV_BID(0)));
  return -1;
}

bk_move nf_target_move(const nf_game *g, int t) {
  if (!g->match || bk_match_over(g->match) || t < 0) return BK_MOVE_NONE;
  const nf_state *s = nf_game_state(g);
  bk_move m = BK_MOVE_NONE;
  if (t == TG_BAG) m = NF_MV_DRAW;
  else if (t == TG_BELL) m = NF_MV_CALL;
  else if (t == TG_PASS) m = NF_MV_PASS;
  else if (t >= TG_STONE0 && t < TG_COUNT && s->phase == NF_BID && (t - TG_STONE0) / NF_TOKENS == s->bidder)
    m = NF_MV_BID((t - TG_STONE0) % NF_TOKENS);
  return m != BK_MOVE_NONE && bk_is_legal(nf_rules(s->players), s, m) ? m : BK_MOVE_NONE;
}

static bool allow(int player, int target, void *user) {
  (void)player;
  return bk_select_enabled(((nf_game *)user)->sel, target);
}

static bool enter_move(const void *state, bk_move move, int seat, bk_press *out, void *user) {
  nf_game *g = user;
  int t = target_of(state, move);
  if (t < 0) return false;
  return bk_cpu_press_toward_allow(bk_select_cursors(g->sel), NULL, allow, g, seat, t, g->left, g->right, g->up, g->down, g->ok, out);
}

void nf_game_init(nf_game *g) {
  memset(g, 0, sizeof *g);
  g->fast = false;
  g->hide_kind = -1;
  g->left = cw_action_find("ui_left"), g->right = cw_action_find("ui_right");
  g->up = cw_action_find("ui_up"), g->down = cw_action_find("ui_down");
  g->ok = cw_action_find("ui_accept"), g->back = cw_action_find("ui_back");
  if (g->left < 0 || g->ok < 0 || g->back < 0) CW_FATAL("northlightfair: the shell's ui actions are missing");
  g->sel = bk_select_new(&(bk_select_desc){ .left = g->left, .right = g->right, .up = g->up, .down = g->down, .confirm = g->ok,
                                            .back = g->back, .pick_radius = 64 });
}

void nf_game_end(nf_game *g) {
  for (int s = 0; s < NF_MAX_SEATS; s++) bk_cpu_free(g->cpu[s]), g->cpu[s] = NULL;
  bk_match_free(g->match);
  g->match = NULL;
}

/* which targets the seat to move may choose now */
static void enable_targets(nf_game *g) {
  for (int t = 0; t < TG_COUNT; t++) {
    bk_move m = nf_target_move(g, t);
    bk_select_set_enabled(g->sel, t, m != BK_MOVE_NONE && nf_move_kind(m) != g->hide_kind);
  }
}

/* the cursor's start for the seat about to move: the bag (or the bell), or in a sale Pass (or its lowest stone that bids) */
static void place_cursor(nf_game *g) {
  const nf_state *s = nf_game_state(g);
  int seat = nf_game_turn(g);
  if (seat < 0) return;
  int t = -1;
  if (s->phase == NF_ACT) t = nf_target_move(g, TG_BAG) != BK_MOVE_NONE ? TG_BAG : TG_BELL;
  else if (s->phase == NF_BID) {
    if (nf_target_move(g, TG_PASS) != BK_MOVE_NONE) t = TG_PASS;
    else {
      int best = 99;
      for (int i = 0; i < s->ntok; i++)
        if (nf_target_move(g, tg_stone(seat, i)) != BK_MOVE_NONE && s->tok[seat][i] < best) best = s->tok[seat][i], t = tg_stone(seat, i);
    }
  }
  if (t >= 0) bk_select_place(g->sel, seat, t);
}

void nf_game_start(nf_game *g, int players, const bk_seat *seats, uint64_t seed) {
  nf_game_end(g);
  if (players < 2 || players > NF_MAX_SEATS) CW_FATAL("northlightfair: %d players (2 to 4)", players);
  g->players = players;
  g->seed = seed;
  memcpy(g->seat, seats, sizeof(bk_seat) * (size_t)players);
  nf_state s0;
  nf_setup(&s0, players);
  g->match = bk_match_new(nf_rules(players), &s0, seed);
  for (int s = 0; s < players; s++) {
    if (seats[s].kind == BK_SEAT_CPU) {
      nf_cpu_options(seats[s].level, &g->cpu_opt[s]);
      g->cpu[s] = bk_cpu_new(nf_rules(players), &(bk_cpu_desc){ .level = seats[s].level, .kind = CW_SEARCH_MCTS, .options = &g->cpu_opt[s],
                                                                  .next_press = enter_move, .user = g, .seed = bk_seed_mix(seed, (uint64_t)s),
                                                                  .think_ticks = g->fast ? 1 : 0, .press_gap = g->fast ? 1 : 0 });
    }
  }
  memset(g->moves_by, 0, sizeof g->moves_by);
  g->presses_ignored = 0;
  g->last_move = BK_MOVE_NONE;
  g->last_mover = g->last_by = -1;
  for (int s = 0; s < NF_MAX_SEATS; s++) bk_select_place(g->sel, s, -1);
  enable_targets(g);
  place_cursor(g);
}

bool nf_game_tick(nf_game *g) {
  if (!g->match || bk_match_over(g->match)) return false;
  int turn = nf_game_turn(g);
  enable_targets(g);
  /* CPUs press first (every CPU seat every tick), then the rules read the seat to move */
  for (int p = 0; p < g->players; p++)
    if (g->cpu[p]) {
      cw_action_value v[4];
      int n = bk_cpu_tick(g->cpu[p], g->match, p, v, 4);
      cw_input_set_actions(p, v, n);
    }
  for (int p = 0; p < g->players; p++)
    if (p != turn && !g->cpu[p] && cw_action_just_pressed(p, g->ok)) g->presses_ignored++;
  if (!g->cpu[turn]) bk_select_feed(g->sel, turn); /* this tick's click or tap (recorded by the pointer channel) */
  bk_sel_event e = bk_select_tick(g->sel, turn);
  if (e.kind != BK_SEL_CONFIRM || e.target < 0) return false;
  bk_move m = nf_target_move(g, e.target);
  if (m == BK_MOVE_NONE || !bk_match_play(g->match, m)) return false;
  int by = g->cpu[turn] ? NF_BY_CPU : e.pointer ? NF_BY_POINTER : NF_BY_PAD;
  g->moves_by[by][nf_move_kind(m)]++;
  g->last_move = m, g->last_mover = turn, g->last_by = by;
  if (!bk_match_over(g->match)) {
    enable_targets(g);
    place_cursor(g);
  }
  return true;
}
