/* Hoardwake: the match on the table. See game.h. */
#include "game.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/debug.h"
#include "cartwheel/render3d.h"
#include "cartwheel/shell.h"
#include "layout.h"

static const char *const LEVEL_NAMES[3] = { "Easy", "Normal", "Hard" };
const char *hg_level_name(int l) { return l >= 0 && l < 3 ? LEVEL_NAMES[l] : "?"; }

static void setup_done(hg_game *g);
static bool test_kit, test_hide_shop;
void hg_test_switches(bool kit, bool hide_shop) { test_kit = kit, test_hide_shop = hide_shop; }
static int beat_ticks(const hg_game *g, int t) { return g->fast ? (t + 2) / 3 : t; }

void hg_actions_init(hg_game *g) {
  static const char *const NAMES[A_COUNT] = { "left", "right", "up", "down", "choose", "back", "how_to_play" };
  static const char *const BINDS[A_COUNT] = {
    "key:left, key:a, pad:left, axis:lx-@0.5", "key:right, key:d, pad:right, axis:lx+@0.5",
    "key:up, key:w, pad:up, axis:ly-@0.5", "key:down, key:s, pad:down, axis:ly+@0.5",
    "key:space, key:return, pad:south", "key:backspace, key:escape, pad:east", "key:h, pad:north",
  };
  for (int a = 0; a < A_COUNT; a++) {
    g->act[a] = cw_action_add(NAMES[a], 0.5f);
    if (!cw_action_bind_text(g->act[a], BINDS[a])) CW_FATAL("hoardwake: bad bindings for %s", NAMES[a]);
  }
}

bool hg_busy(const hg_game *g) { return g->match && (g->wait > 0 || bk_match_log_next(g->match) > g->log_seen); }
bool hg_cpu(const hg_game *g, int p) { return p >= 0 && p < g->players && g->level[p] >= 0; }
int hg_input_seat(const hg_game *g) {
  if (g->mode == UI_SETUP) {
    for (int i = 0; i < g->seats; i++)
      if (g->seat_level[i] < 0) return i;
    return 0;
  }
  return g->turn >= 0 && g->turn < g->players ? g->ctl[g->turn] : 0;
}

void hg_camera_pose(t3_vec3 *at, t3_vec3 *look) {
  *look = (t3_vec3){ 0, 0, 0.6f };
  *at = (t3_vec3){ 0, 44.9f, 25.0f };
}

cw_vec2 hg_project(const hg_game *g, t3_vec3 p) {
  if (!cw_node_valid(g->camera)) return cw_v2(-1, -1);
  return cw_camera3d_world_to_screen(g->camera, (cw_rect){ 0, 0, g->cw > 0 ? g->cw : LY_CANVAS_W, g->ch > 0 ? g->ch : LY_CANVAS_H }, p, NULL);
}
cw_vec2 hg_stage(const hg_game *g, float x, float y) {
  float u = g->st_u > 0 ? g->st_u : 1;
  return cw_v2(g->st_x + x * u, g->st_y + y * u);
}
cw_vec2 hg_unstage(const hg_game *g, cw_vec2 p) {
  float u = g->st_u > 0 ? g->st_u : 1;
  return cw_v2((p.x - g->st_x) / u, (p.y - g->st_y) / u);
}
void hg_set_canvas(hg_game *g, cw_vec2 c) {
  if (c.x <= 0 || c.y <= 0) return;
  float u = fminf(c.x / LY_CANVAS_W, c.y / LY_CANVAS_H);
  bool changed = c.x != g->cw || c.y != g->ch;
  g->cw = c.x, g->ch = c.y, g->st_u = u, g->st_x = (c.x - LY_CANVAS_W * u) * 0.5f, g->st_y = (c.y - LY_CANVAS_H * u) * 0.5f;
  if (changed) g->dirty = true;
}

/* ── targets ─────────────────────────────────────────────────────────── */

static void add(hg_game *g, hg_target t) {
  if (g->ntargets >= HG_MAX_TARGETS) CW_FATAL("hoardwake: more than %d targets", HG_MAX_TARGETS);
  g->target[g->ntargets++] = t;
}
static bool listed(const bk_move *mv, int n, bk_move m) {
  for (int i = 0; i < n; i++)
    if (mv[i] == m) return true;
  return false;
}

/* a person's hint: what the Normal planner would play (the cursor starts there) */
static bk_move hint(hg_game *g) {
  const hw_state *s = &g->shown;
  int who = hw_turn(s, NULL);
  if (who < 0 || hg_cpu(g, who) || hw_terminal(s, NULL)) return BK_MOVE_NONE;
  cw_search_options o;
  hw_cpu_options(1, bk_seed_mix(g->seed, (uint64_t)g->decisions), &o);
  o.mistake = 0;
  cw_search *sr = cw_search_new(&g->plan[1], &o);
  bk_move m = BK_MOVE_NONE;
  if (!sr || !cw_search_run(sr, s, &m)) m = BK_MOVE_NONE;
  cw_search_free(sr);
  return m;
}

static void plate(hg_game *g, int pl, int slot, bk_move m, bool on) {
  add(g, (hg_target){ TG_PLATE, pl, slot, m, on, false, { 0 }, hg_stage(g, ly_plate_x(slot) + LY_PLATE_W * 0.5f, ly_plate_y(slot) + LY_PLATE_H * 0.5f) });
}

/* the row slot that shows card type t first (the rules list each type once) */
static int first_slot(const hw_state *s, int slot) {
  for (int j = 0; j < slot; j++)
    if (s->row[j] == s->row[slot]) return j;
  return slot;
}

static void build_targets(hg_game *g) {
  g->ntargets = 0;
  int keep = -1;
  if (g->mode == UI_SETUP) {
    for (int k = 1; k <= 3; k++) add(g, (hg_target){ TG_SETUP, PL_RIVALS, k, BK_MOVE_NONE, true, false, { 0 }, hg_stage(g, 640 - 250 + 250 * (float)(k - 1), 330) });
    for (int l = 0; l < 3; l++) add(g, (hg_target){ TG_SETUP, PL_LEVEL, l, BK_MOVE_NONE, true, false, { 0 }, hg_stage(g, 640 - 250 + 250 * (float)l, 440) });
    add(g, (hg_target){ TG_SETUP, PL_BEGIN, 0, BK_MOVE_NONE, true, false, { 0 }, hg_stage(g, 640, 540) });
    keep = g->ntargets - 1;
  } else {
    const hw_state *s = &g->shown;
    bk_move mv[BK_MAX_MOVES];
    int n = hw_moves(s, mv, BK_MAX_MOVES, NULL);
    bk_move h = g->hint = hint(g);
    g->mode = s->phase == PH_TRASH ? UI_TRASH : UI_ACT;
    if (g->mode == UI_ACT) {
      for (int i = 0; i < HW_ROW; i++) {
        int t = s->row[i];
        if (t < 0) continue;
        int k = HW_CARD[t].kind, f = first_slot(s, i);
        bk_move m = bk_move_pack(k == K_MONSTER ? M_FIGHT : k == K_DEVICE ? M_DEVICE : M_BUY, f, 0, 0, 0, 0, 0, 0);
        bool on = f == i && listed(mv, n, m);
        add(g, (hg_target){ TG_ROW, i, 0, on ? m : BK_MOVE_NONE, on, false, { 0 }, hg_stage(g, ly_row_x(i) + LY_ROW_W * 0.5f, ly_row_y(i) + LY_ROW_H * 0.5f) });
      }
      for (int c = C_SELLSWORD; c <= C_RAT; c++) {
        int r = c - C_SELLSWORD;
        bk_move m = c == C_RAT ? bk_move_pack(M_RAT, 0, 0, 0, 0, 0, 0, 0) : bk_move_pack(M_RESERVE, c, 0, 0, 0, 0, 0, 0);
        bool on = listed(mv, n, m);
        add(g, (hg_target){ TG_RES, c, 0, on ? m : BK_MOVE_NONE, on, false, { 0 }, hg_stage(g, ly_res_x(r) + LY_ROW_W * 0.5f, ly_res_y(r) + LY_RES_H * 0.5f) });
      }
      for (int i = 0; i < n; i++) {
        int k = bk_move_field(mv[i], 0);
        if (k == M_GO || k == M_RUNE) {
          int to = bk_move_field(mv[i], 2);
          t3_vec3 w = ly_room(to);
          add(g, (hg_target){ TG_ROOM, to, 0, mv[i], true, true, w, { 0 } });
        }
      }
      int here = s->room[s->cur];
      bool shop = here < HW_ROOMS && HW_ROOM[here].kind == RM_SHOP && !(test_hide_shop && !hg_cpu(g, s->cur));
      if (here < HW_ROOMS && s->treasure[here]) {
        bk_move m = bk_move_pack(M_TAKE, here, 0, 0, 0, 0, 0, 0);
        plate(g, PL_TAKE, 0, m, listed(mv, n, m));
      }
      if (shop)
        for (int k = 0; k < HW_NGOODS; k++) {
          bk_move m = bk_move_pack(M_SHOP, k, 0, 0, 0, 0, 0, 0);
          plate(g, PL_KEY + k, k, m, listed(mv, n, m));
        }
      plate(g, PL_END, 3, bk_move_pack(M_END, 0, 0, 0, 0, 0, 0, 0), true);
    } else {
      int r = 0;
      for (int t = 0; t < HW_NCARDS; t++) {
        bk_move m = bk_move_pack(M_TRASH, t, 0, 0, 0, 0, 0, 0);
        if (!listed(mv, n, m)) continue;
        /* the removable cards, in a fan above the pools */
        float x = 360 + (float)(r % 8) * 72, y = 470 + (float)(r / 8) * 50;
        add(g, (hg_target){ TG_TRASH, t, 0, m, true, false, { 0 }, hg_stage(g, x + 32, y + 22) });
        r++;
      }
      plate(g, PL_DONE, 3, bk_move_pack(M_TRASH_DONE, 0, 0, 0, 0, 0, 0, 0), true);
    }
    for (int i = 0; i < g->ntargets && keep < 0; i++)
      if (g->target[i].on && g->target[i].move == h) keep = i;
  }
  for (int i = 0; i < g->ntargets; i++)
    if (g->target[i].map) g->target[i].at = hg_project(g, g->target[i].world);
  t3_vec3 pts[HG_MAX_TARGETS];
  for (int i = 0; i < g->ntargets; i++) pts[i] = (t3_vec3){ g->target[i].at.x, g->target[i].at.y, 0 };
  cw_cursors_set_points(bk_select_cursors(g->sel), pts, g->ntargets);
  for (int i = 0; i < g->ntargets; i++) bk_select_set_enabled(g->sel, i, g->target[i].on);
  if (keep < 0)
    for (int i = 0; i < g->ntargets && keep < 0; i++)
      if (g->target[i].on) keep = i;
  bk_select_place(g->sel, hg_input_seat(g), keep);
  g->dirty = false;
}

bool hg_ready(const hg_game *g) {
  if (g->mode == UI_SETUP) return !g->help;
  return g->match && !g->over && !g->help && !hg_busy(g) && !g->dirty && g->turn >= 0 && !hg_cpu(g, g->turn) && bk_match_turn(g->match) == g->turn;
}

int hg_cursor(const hg_game *g) { return g->sel ? bk_select_target(g->sel, hg_input_seat(g)) : -1; }
const hg_target *hg_cursor_target(const hg_game *g) {
  int t = hg_cursor(g);
  return t >= 0 && t < g->ntargets ? &g->target[t] : NULL;
}

bk_move hg_preview(const hg_game *g) {
  if (g->mode == UI_SETUP || g->over || hg_busy(g) || g->dirty) return BK_MOVE_NONE;
  const hg_target *t = hg_cursor_target(g);
  return t ? t->move : BK_MOVE_NONE;
}

/* ── the CPU presses toward its move ─────────────────────────────────── */

static int find_target(const hg_game *g, bk_move move) {
  for (int i = 0; i < g->ntargets; i++)
    if (g->target[i].on && g->target[i].move == move) return i;
  return -1;
}

static bool sel_allow(int player, int target, void *user) {
  (void)player;
  return bk_select_enabled(((hg_game *)user)->sel, target);
}

static bool cpu_next_press(const void *state, bk_move move, int seat, bk_press *out, void *user) {
  (void)state, (void)seat;
  hg_game *g = user;
  if (hg_busy(g) || g->over || g->mode == UI_SETUP) return false;
  if (g->dirty) build_targets(g);
  memset(out, 0, sizeof *out);
  out->hold = 1;
  int target = find_target(g, move);
  if (target < 0) {
    char lab[96];
    hw_label(&g->shown, move, lab, sizeof lab, NULL);
    CW_FATAL("hoardwake: the CPU wants a move the table does not offer (%s, mode %d)", lab, g->mode);
  }
  return bk_cpu_press_toward_allow(bk_select_cursors(g->sel), NULL, sel_allow, g, g->ctl[g->turn], target, g->act[A_LEFT], g->act[A_RIGHT],
                                   g->act[A_UP], g->act[A_DOWN], g->act[A_OK], out);
}

/* ── the match ───────────────────────────────────────────────────────── */

void hg_free(hg_game *g) {
  for (int i = 0; i < HW_MAX_P; i++) {
    bk_cpu_free(g->cpu[i]);
    g->cpu[i] = NULL;
  }
  bk_match_free(g->match);
  g->match = NULL;
  bk_select_free(g->sel);
  g->sel = NULL;
}

static void start_match(hg_game *g) {
  hw_game(&g->rules, g->players);
  for (int l = 0; l < 3; l++) hw_search_game(&g->plan[l], g->players, l);
  hw_state init;
  hw_init(&init, g->players);
  if (test_kit) hw_test_kit(&init);
  g->match = bk_match_new(&g->rules, &init, bk_seed_mix(g->seed, 0x40a2d));
  for (int p = 0; p < g->players; p++)
    if (g->level[p] >= 0) {
      cw_search_options o;
      hw_cpu_options(g->level[p], 0, &o);
      g->cpu[p] = bk_cpu_new(&g->plan[g->level[p]], &(bk_cpu_desc){ .level = g->level[p], .kind = CW_SEARCH_MCTS, .options = &o,
                                                                  .units_per_tick = 2500, .think_ticks = g->fast ? 2 : 20,
                                                                  .press_gap = g->fast ? 2 : 6, .seed = g->seed + (uint64_t)p * 977,
                                                                  .next_press = cpu_next_press, .user = g });
    }
  g->shown = *(const hw_state *)bk_match_state(g->match);
  g->log_seen = bk_match_log_next(g->match); /* the opening row and the deal are on the table already */
  g->turn = -1;
  g->mode = UI_ACT;
  g->dirty = true;
  g->started = true;
  g->wait = beat_ticks(g, 40);
  const char *hl = cw_test_env("HOARDWAKE_HELP"); /* 0: no how-to card at the start (pictures) */
  for (int i = 0; i < g->seats; i++)
    if (g->seat_level[i] < 0 && !(hl && hl[0] == '0')) g->help = true;
  for (int i = 0; i < HW_MAX_P; i++) bk_select_place(g->sel, i, -1);
}

void hg_begin(hg_game *g, int seats, const int *seat_level, int rivals, int rival_level, uint64_t seed, bool fast, bool skip_setup) {
  hg_free(g);
  cw_action act[A_COUNT];
  memcpy(act, g->act, sizeof act);
  cw_node cam = g->camera;
  float st[5] = { g->st_u, g->st_x, g->st_y, g->cw, g->ch };
  memset(g, 0, sizeof *g);
  memcpy(g->act, act, sizeof act);
  g->camera = cam;
  g->st_u = st[0], g->st_x = st[1], g->st_y = st[2], g->cw = st[3], g->ch = st[4];
  if (seats < 1 || seats > HW_MAX_P) CW_FATAL("hoardwake: %d seats (1..4)", seats);
  g->seats = seats, g->seed = seed, g->fast = fast;
  g->sel = bk_select_new(&(bk_select_desc){ .left = act[A_LEFT], .right = act[A_RIGHT], .up = act[A_UP], .down = act[A_DOWN],
                                            .confirm = act[A_OK], .back = act[A_BACK], .pick_radius = 60 });
  bool person = false;
  for (int i = 0; i < seats; i++) g->seat_level[i] = seat_level[i], person |= seat_level[i] < 0;
  g->setup_rivals = rivals < 1 ? 1 : rivals > 3 ? 3 : rivals;
  g->setup_level = rival_level < 0 ? 0 : rival_level > 2 ? 2 : rival_level;
  for (int i = 0; i < HW_MAX_P; i++) g->level[i] = -1;
  if (person && seats == 1 && !skip_setup) {
    g->mode = UI_SETUP;
    g->dirty = true;
    return;
  }
  setup_done(g);
}

static void setup_done(hg_game *g) {
  if (g->seats >= 2) {
    g->players = g->seats;
    for (int p = 0; p < g->players; p++) g->level[p] = g->seat_level[p], g->ctl[p] = p;
  } else {
    /* one seat: it plays the first burglar, the rivals are CPUs on the other seats */
    g->players = 1 + g->setup_rivals;
    g->level[0] = g->seat_level[0], g->ctl[0] = 0;
    for (int p = 1; p < g->players; p++) g->level[p] = g->seat_level[0] >= 0 ? g->seat_level[0] : g->setup_level, g->ctl[p] = p;
  }
  start_match(g);
}

static int beat_length(const hg_game *g, const hg_beat *b) {
  int kind = bk_move_field(b->move, 0);
  if (b->after.phase == PH_OVER) return beat_ticks(g, 120);
  if (b->chance) {
    switch (kind) {
    case M_DRAW: return beat_ticks(g, b->before.after_draw == AFTER_PLAY ? 24 : 6);
    case M_REVEAL: return beat_ticks(g, HW_CARD[bk_move_field(b->move, 2)].mark && b->before.first_turn_done ? 60 : 16);
    case M_CUBE: return beat_ticks(g, 34);
    case M_SECRET: return beat_ticks(g, 50);
    default: return beat_ticks(g, 8);
    }
  }
  switch (kind) {
  case M_GO: case M_RUNE: return beat_ticks(g, 34);
  case M_BUY: case M_RESERVE: case M_DEVICE: return beat_ticks(g, 36);
  case M_FIGHT: case M_RAT: return beat_ticks(g, 40);
  case M_TAKE: return beat_ticks(g, 70);
  case M_SHOP: return beat_ticks(g, 40);
  case M_TRASH: return beat_ticks(g, 24);
  case M_END: return beat_ticks(g, b->after.phase == PH_WAKE ? 70 : 30);
  default: return beat_ticks(g, 12);
  }
}

static bool follow_log(hg_game *g) {
  bk_log_entry e;
  if (bk_match_log(g->match, g->log_seen, &e, 1) != 1) return false;
  g->log_seen = e.index + 1;
  if (e.kind == BK_LOG_UNDO) CW_FATAL("hoardwake: an undo in the log (the game offers none)");
  g->beat.before = g->shown;
  hw_apply(&g->shown, e.move, NULL);
  if (bk_hash(&g->rules, &g->shown) != e.hash) CW_FATAL("hoardwake: the table's state after step %d is not the match's", e.index);
  g->beat.after = g->shown;
  g->beat.move = e.move;
  g->beat.seat = e.seat;
  g->beat.chance = e.kind == BK_LOG_CHANCE;
  g->beat.serial++;
  g->wait = beat_length(g, &g->beat);
  g->dirty = true;
  return true;
}

static void play(hg_game *g, bk_move m) {
  if (!bk_match_play(g->match, m)) {
    char lab[96];
    hw_label(&g->shown, m, lab, sizeof lab, NULL);
    CW_FATAL("hoardwake: the table offered an illegal move (%s)", lab);
  }
  g->decisions++;
  if (hg_cpu(g, g->turn)) g->cpu_moves++;
  else g->kinds_played |= 1u << bk_move_field(m, 0);
  g->dirty = true;
}

static void setup_tick(hg_game *g, bk_sel_event ev) {
  if (ev.kind != BK_SEL_CONFIRM || ev.target < 0 || ev.target >= g->ntargets) return;
  const hg_target *t = &g->target[ev.target];
  if (t->value == PL_RIVALS) g->setup_rivals = t->extra;
  else if (t->value == PL_LEVEL) g->setup_level = t->extra;
  else setup_done(g);
}

void hg_tick(hg_game *g) {
  g->ticks++;
  int seat_in = hg_input_seat(g);
  bool person_turn = g->mode == UI_SETUP || (g->turn >= 0 && !hg_cpu(g, g->turn));
  if (person_turn) bk_select_feed(g->sel, seat_in);
  bool closed = false;
  for (int i = 0; i < g->seats; i++) {
    if (g->seat_level[i] >= 0) continue;
    if (cw_action_just_pressed(i, g->act[A_HELP])) g->help = !g->help, closed = !g->help;
    else if (g->help && (cw_action_just_pressed(i, g->act[A_OK]) || cw_action_just_pressed(i, g->act[A_BACK]))) g->help = false, closed = true;
  }
  if (g->mode == UI_SETUP) {
    if (g->dirty) build_targets(g);
    cw_shell_set_turn(seat_in);
    if (g->help || closed) return;
    setup_tick(g, bk_select_tick(g->sel, seat_in));
    return;
  }
  {
    cw_action_value v[HW_MAX_P][4];
    int nv[HW_MAX_P] = { 0 };
    bool cpu_seat[HW_MAX_P] = { false };
    for (int p = 0; p < g->players; p++)
      if (g->cpu[p]) {
        cw_action_value tmp[4];
        int n = bk_cpu_tick(g->cpu[p], g->match, p, tmp, 4);
        int s = g->ctl[p];
        cpu_seat[s] = true;
        if (n > 0) memcpy(v[s], tmp, sizeof tmp), nv[s] = n;
      }
    for (int s = 0; s < HW_MAX_P; s++)
      if (cpu_seat[s]) cw_input_set_actions(s, v[s], nv[s]);
  }
  if (g->wait > 0) { g->wait--; return; }
  if (follow_log(g)) return;
  if (g->shown.phase == PH_OVER) {
    if (!g->over) g->final_hash = bk_match_hash(g->match);
    g->over = true;
    g->over_ticks++;
    return;
  }
  int who = bk_match_turn(g->match);
  if (who != g->turn) {
    g->turn = who;
    g->dirty = true;
  }
  cw_shell_set_turn(g->ctl[who]);
  if (g->dirty) build_targets(g);
  if (!hg_cpu(g, who) && (g->help || closed)) return;
  bk_sel_event ev = bk_select_tick(g->sel, g->ctl[who]);
  if (ev.kind != BK_SEL_CONFIRM || ev.target < 0 || ev.target >= g->ntargets) return;
  const hg_target *t = &g->target[ev.target];
  if (!t->on || t->move == BK_MOVE_NONE) return;
  play(g, t->move);
}
