/* Sunpeak Trail: the match on the table. See game.h. */
#include "game.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/render3d.h"
#include "cartwheel/shell.h"
#include "layout.h"

static const char *const LEVEL_NAMES[3] = { "Easy", "Normal", "Hard" };
const char *tg_level_name(int l) { return l >= 0 && l < 3 ? LEVEL_NAMES[l] : "?"; }

static void setup_done(tg_game *g);
static bool test_kit, test_hide_keep;
void tg_test_switches(bool kit, bool hide_keep) { test_kit = kit, test_hide_keep = hide_keep; }
static bool test_no_help;
void tg_test_no_help(bool no_help) { test_no_help = no_help; }
static int beat_ticks(const tg_game *g, int t) { return g->fast ? (t + 2) / 3 : t; }

void tg_actions_init(tg_game *g) {
  static const char *const NAMES[A_COUNT] = { "left", "right", "up", "down", "choose", "back", "how_to_play" };
  static const char *const BINDS[A_COUNT] = {
    "pad:left, axis:lx-@0.5", "pad:right, axis:lx+@0.5",
    "pad:up, axis:ly-@0.5", "pad:down, axis:ly+@0.5",
    "pad:south", "pad:east", "pad:north",
  };
  for (int a = 0; a < A_COUNT; a++) {
    g->act[a] = cw_action_add(NAMES[a], 0.5f);
    if (!cw_action_bind_text(g->act[a], BINDS[a])) CW_FATAL("sunpeaktrail: bad bindings for %s", NAMES[a]);
  }
}

const sp_state *tg_state(const tg_game *g) { return bk_match_state(g->match); }
bool tg_busy(const tg_game *g) { return g->match && (g->wait > 0 || bk_match_log_next(g->match) > g->log_seen); }
bool tg_cpu(const tg_game *g, int p) { return p >= 0 && p < g->players && g->level[p] >= 0; }
int tg_input_seat(const tg_game *g) {
  if (g->mode == UI_SETUP) {
    for (int i = 0; i < g->seats; i++)
      if (g->seat_level[i] < 0) return i;
    return 0;
  }
  return g->turn >= 0 && g->turn < g->players ? g->ctl[g->turn] : 0;
}

cw_vec2 tg_project(const tg_game *g, t3_vec3 p) {
  if (!cw_node_valid(g->camera)) return cw_v2(-1, -1);
  return cw_camera3d_world_to_screen(g->camera, (cw_rect){ 0, 0, g->cw > 0 ? g->cw : LY_CANVAS_W, g->ch > 0 ? g->ch : LY_CANVAS_H }, p, NULL);
}
cw_vec2 tg_stage(const tg_game *g, float x, float y) {
  float u = g->st_u > 0 ? g->st_u : 1;
  return cw_v2(g->st_x + x * u, g->st_y + y * u);
}
cw_vec2 tg_unstage(const tg_game *g, cw_vec2 p) {
  float u = g->st_u > 0 ? g->st_u : 1;
  return cw_v2((p.x - g->st_x) / u, (p.y - g->st_y) / u);
}
void tg_set_canvas(tg_game *g, cw_vec2 c) {
  if (c.x <= 0 || c.y <= 0) return;
  float u = fminf(c.x / LY_CANVAS_W, c.y / LY_CANVAS_H);
  bool changed = c.x != g->cw || c.y != g->ch;
  g->cw = c.x, g->ch = c.y, g->st_u = u, g->st_x = (c.x - LY_CANVAS_W * u) * 0.5f, g->st_y = (c.y - LY_CANVAS_H * u) * 0.5f;
  if (changed) g->dirty = true;
}

t3_vec3 ly_barrier(const sp_map *m, int b) {
  float x = 0, z = 0, y = 0;
  int n = 0;
  for (int i = 0; i < m->nhex; i++)
    for (int k = 0; k < 6; k++) {
      int j = m->hex[i].nb[k];
      if (j == SP_NO || j < i || !sp_step_crosses(m, i, j, b)) continue;
      int ki = m->hex[i].kind, kj = m->hex[j].kind;
      if (ki == SP_MOUNTAIN || ki == SP_CAVE || kj == SP_MOUNTAIN || kj == SP_CAVE) continue;
      x += (m->hex[i].x + m->hex[j].x) * 0.5f, z += (m->hex[i].z + m->hex[j].z) * 0.5f;
      y += (ly_top(ki) + ly_top(kj)) * 0.5f;
      n++;
    }
  if (!n) return (t3_vec3){ 0, 0, 0 };
  return (t3_vec3){ x / (float)n, y / (float)n + 0.25f, z / (float)n };
}

/* ── targets ─────────────────────────────────────────────────────────── */

static void add(tg_game *g, tg_target t) {
  if (g->ntargets >= TG_MAX_TARGETS) CW_FATAL("sunpeaktrail: more than %d targets", TG_MAX_TARGETS);
  g->target[g->ntargets++] = t;
}
static bool listed(const bk_move *mv, int n, bk_move m) {
  for (int i = 0; i < n; i++)
    if (mv[i] == m) return true;
  return false;
}
/* does any legal move play card t (from the hand or the finds) */
static bool card_live(const bk_move *mv, int n, int t) {
  for (int i = 0; i < n; i++) {
    int k = bk_move_field(mv[i], 0);
    if ((k == M_MOVE || k == M_ACTION || k == M_GUIDE) && bk_move_field(mv[i], 1) == t) return true;
    if (k == M_CLEAR && bk_move_field(mv[i], 2) == t) return true;
  }
  return false;
}

/* a person's hint: what the Normal planner would play (the cursor starts there, so a newcomer who only confirms
 * plays sensibly) */
static bk_move hint(tg_game *g) {
  const sp_state *s = &g->shown;
  int who = sp_turn(s, NULL);
  if (who < 0 || tg_cpu(g, who) || sp_terminal(s, NULL)) return BK_MOVE_NONE;
  cw_search_options o;
  sp_cpu_options(1, bk_seed_mix(g->seed, (uint64_t)g->decisions), &o);
  o.mistake = 0;
  cw_search *sr = cw_search_new(&g->plan[1], &o);
  bk_move m = BK_MOVE_NONE;
  if (!sr || !cw_search_run(sr, s, &m)) m = BK_MOVE_NONE;
  cw_search_free(sr);
  return m;
}

/* the card a move plays (SP_NO for none) */
static int move_card(bk_move m) {
  int k = bk_move_field(m, 0);
  if (k == M_MOVE || k == M_ACTION || k == M_GUIDE) return bk_move_field(m, 1);
  if (k == M_CLEAR && bk_move_field(m, 2) != SP_NO) return bk_move_field(m, 2);
  return SP_NO;
}

static void hand_targets(tg_game *g, const bk_move *mv, int n, int mode, int want_kind) {
  const sp_state *s = &g->shown;
  int p = s->cur, count = sp_count(s, p, Z_HAND) + sp_count(s, p, Z_TRAY), i = 0;
  for (int z = 0; z < 2; z++)
    for (int t = 0; t < SP_NCARDS; t++) {
      int c = s->zone[p][z ? Z_TRAY : Z_HAND][t];
      for (int k = 0; k < c; k++, i++) {
        tg_target tt = { TG_CARD, t, z, BK_MOVE_NONE, false, false, { 0 }, { 0 } };
        tt.at = tg_stage(g, ly_hand_x(i, count) + ly_hand_w(count) * 0.5f, LY_HAND_Y + LY_CARD_H * 0.45f);
        if (mode == UI_HAND) {
          tt.on = card_live(mv, n, t);
          if (tt.on && SP_CARDS[t].kind == SP_K_ACTION && !SP_CARDS[t].guide) tt.move = bk_move_pack(M_ACTION, t, 0, 0, 0, 0, 0, 0);
        } else if (!z) { /* paying or removing: hand cards only */
          tt.move = bk_move_pack(want_kind, t, 0, 0, 0, 0, 0, 0);
          tt.on = listed(mv, n, tt.move);
        }
        add(g, tt);
      }
    }
}

static void plate(tg_game *g, int pl, bk_move m, bool on, float x, float y) {
  add(g, (tg_target){ TG_PLATE, pl, 0, m, on, false, { 0 }, tg_stage(g, x, y) });
}

static void build_targets(tg_game *g) {
  g->ntargets = 0;
  const sp_map *m = sp_map_get(g->mode == UI_SETUP ? g->setup_route : g->shown.map);
  int keep = -1;
  if (g->mode == UI_SETUP) {
    for (int r = 0; r < SP_NMAPS; r++) add(g, (tg_target){ TG_SETUP, PL_ROUTE, r, BK_MOVE_NONE, true, false, { 0 }, tg_stage(g, 640 - 375 + 250 * (float)(r % 4), 300) });
    if (g->seats == 1) {
      for (int k = 1; k <= 3; k++) add(g, (tg_target){ TG_SETUP, PL_RIVALS, k, BK_MOVE_NONE, true, false, { 0 }, tg_stage(g, 640 - 250 + 250 * (float)(k - 1), 382) });
      for (int l = 0; l < 3; l++) add(g, (tg_target){ TG_SETUP, PL_LEVEL, l, BK_MOVE_NONE, true, false, { 0 }, tg_stage(g, 640 - 250 + 250 * (float)l, 470) });
    }
    add(g, (tg_target){ TG_SETUP, PL_BEGIN, 0, BK_MOVE_NONE, true, false, { 0 }, tg_stage(g, 640, 560) });
    keep = g->ntargets - 1;
  } else {
    const sp_state *s = &g->shown;
    bk_move mv[BK_MAX_MOVES];
    int n = sp_moves(s, mv, BK_MAX_MOVES, NULL);
    bk_move h = g->hint = hint(g);
    if (s->phase == PH_PAY) g->mode = UI_PAY;
    else if (s->phase == PH_TRASH) g->mode = UI_TRASH;
    else if (g->mode == UI_PAY || g->mode == UI_TRASH) g->mode = UI_HAND;
    if (g->mode == UI_HAND) {
      hand_targets(g, mv, n, UI_HAND, 0);
      for (int i = 0; i < SP_MARKET; i++) {
        int t = s->market[i];
        if (t < 0) continue;
        bk_move b = bk_move_pack(M_BUY, t, 0, 0, 0, 0, 0, 0);
        add(g, (tg_target){ TG_MARKET, t, i, b, listed(mv, n, b), false, { 0 }, tg_stage(g, ly_mkt_x(i) + LY_MKT_W * 0.5f, ly_mkt_y(i) + LY_MKT_H * 0.5f) });
      }
      if (sp_reserve_open(s)) {
        int r = 0;
        for (int t = SP_FIRST_MARKET; t <= SP_LAST_MARKET; t++) {
          bool in = false;
          for (int i = 0; i < SP_MARKET; i++) in |= s->market[i] == t;
          if (in || !s->stock[t]) continue;
          bk_move b = bk_move_pack(M_BUY, t, 0, 0, 0, 0, 0, 0);
          add(g, (tg_target){ TG_RESERVE, t, r, b, listed(mv, n, b), false, { 0 }, tg_stage(g, ly_res_x(r) + LY_MKT_W * 0.5f, ly_res_y(r) + LY_RES_H * 0.5f) });
          r++;
        }
      }
      for (int i = 0; i < n; i++) {
        int k = bk_move_field(mv[i], 0);
        if (k == M_ENTER) add(g, (tg_target){ TG_HEX, bk_move_field(mv[i], 1), 0, mv[i], true, true, ly_hex(m, bk_move_field(mv[i], 1)), { 0 } });
        if (k == M_CLEAR && bk_move_field(mv[i], 2) == SP_NO) add(g, (tg_target){ TG_BARRIER, bk_move_field(mv[i], 1), 0, mv[i], true, true, ly_barrier(m, bk_move_field(mv[i], 1)), { 0 } });
      }
      plate(g, PL_END, bk_move_pack(M_END, 0, 0, 0, 0, 0, 0, 0), true, LY_PLATE_X + LY_PLATE_W * 0.5f, LY_PLATE_Y0 + LY_PLATE_H * 0.5f);
      bk_move kp = bk_move_pack(M_END, 1, 0, 0, 0, 0, 0, 0);
      plate(g, PL_KEEP, kp, listed(mv, n, kp) && !test_hide_keep, LY_PLATE_X + LY_PLATE_W * 0.5f, LY_PLATE_Y1 + LY_PLATE_H * 0.5f);
      /* the cursor starts on the hint: its card, or the target that plays it */
      int hc = move_card(h);
      for (int i = 0; i < g->ntargets && keep < 0; i++) {
        const tg_target *t = &g->target[i];
        if (!t->on) continue;
        if (hc != SP_NO && t->kind == TG_CARD && t->value == hc) keep = i;
        else if (hc == SP_NO && t->move == h) keep = i;
      }
    } else if (g->mode == UI_DEST) {
      for (int i = 0; i < n; i++) {
        int k = bk_move_field(mv[i], 0);
        if (move_card(mv[i]) != g->chosen) continue;
        if (k == M_MOVE || k == M_GUIDE) add(g, (tg_target){ TG_HEX, bk_move_field(mv[i], 2), 0, mv[i], true, true, ly_hex(m, bk_move_field(mv[i], 2)), { 0 } });
        if (k == M_CLEAR) add(g, (tg_target){ TG_BARRIER, bk_move_field(mv[i], 1), 0, mv[i], true, true, ly_barrier(m, bk_move_field(mv[i], 1)), { 0 } });
        if (mv[i] == h) keep = g->ntargets - 1;
      }
      if (keep < 0 && g->ntargets) { /* no hint here: the hex that gets closest to the goal */
        int best = -1;
        for (int i = 0; i < g->ntargets; i++)
          if (g->target[i].kind == TG_HEX && (best < 0 || m->steps[g->target[i].value] < m->steps[g->target[best].value])) best = i;
        keep = best >= 0 ? best : 0;
      }
      plate(g, PL_BACK, BK_MOVE_NONE, true, LY_PLATE_X + LY_PLATE_W * 0.5f, LY_PLATE_Y1 + LY_PLATE_H * 0.5f);
    } else {
      hand_targets(g, mv, n, g->mode, g->mode == UI_PAY ? M_PAY : M_TRASH);
      if (g->mode == UI_TRASH) plate(g, PL_DONE, bk_move_pack(M_TRASH_DONE, 0, 0, 0, 0, 0, 0, 0), true, LY_PLATE_X + LY_PLATE_W * 0.5f, LY_PLATE_Y0 + LY_PLATE_H * 0.5f);
      for (int i = 0; i < g->ntargets && keep < 0; i++)
        if (g->target[i].on && g->target[i].move == h) keep = i;
    }
  }
  for (int i = 0; i < g->ntargets; i++)
    if (g->target[i].map) g->target[i].at = tg_project(g, g->target[i].world);
  t3_vec3 pts[TG_MAX_TARGETS];
  for (int i = 0; i < g->ntargets; i++) pts[i] = (t3_vec3){ g->target[i].at.x, g->target[i].at.y, 0 };
  cw_cursors_set_points(bk_select_cursors(g->sel), pts, g->ntargets);
  for (int i = 0; i < g->ntargets; i++) bk_select_set_enabled(g->sel, i, g->target[i].on);
  if (keep < 0)
    for (int i = 0; i < g->ntargets && keep < 0; i++)
      if (g->target[i].on) keep = i;
  bk_select_place(g->sel, tg_input_seat(g), keep);
  g->dirty = false;
}

/* map targets follow the camera: their canvas points again, every tick */
static void refresh_points(tg_game *g) {
  bool any = false;
  for (int i = 0; i < g->ntargets; i++)
    if (g->target[i].map) g->target[i].at = tg_project(g, g->target[i].world), any = true;
  if (!any) return;
  t3_vec3 pts[TG_MAX_TARGETS];
  for (int i = 0; i < g->ntargets; i++) pts[i] = (t3_vec3){ g->target[i].at.x, g->target[i].at.y, 0 };
  cw_cursors_set_points(bk_select_cursors(g->sel), pts, g->ntargets);
}

bool tg_ready(const tg_game *g) {
  if (g->mode == UI_SETUP) return !g->help;
  return g->match && !g->over && !g->help && !tg_busy(g) && !g->dirty && g->turn >= 0 && !tg_cpu(g, g->turn) && bk_match_turn(g->match) == g->turn;
}

int tg_cursor(const tg_game *g) { return g->sel ? bk_select_target(g->sel, tg_input_seat(g)) : -1; }
const tg_target *tg_cursor_target(const tg_game *g) {
  int t = tg_cursor(g);
  return t >= 0 && t < g->ntargets ? &g->target[t] : NULL;
}

bk_move tg_preview(const tg_game *g) {
  if (g->mode == UI_SETUP || g->over || tg_busy(g) || g->dirty) return BK_MOVE_NONE;
  const tg_target *t = tg_cursor_target(g);
  return t ? t->move : BK_MOVE_NONE;
}

/* ── the camera ──────────────────────────────────────────────────────── */

static void camera_tick(tg_game *g) {
  if (!cw_node_valid(g->camera)) return;
  const sp_map *m = sp_map_get(g->match ? g->shown.map : g->setup_route);
  t3_vec3 focus;
  float dist = 15.5f;
  if (!g->match || g->help) { /* the whole route */
    float x0 = 1e9f, x1 = -1e9f, z0 = 1e9f, z1 = -1e9f;
    for (int i = 0; i < m->nhex; i++) {
      x0 = fminf(x0, m->hex[i].x), x1 = fmaxf(x1, m->hex[i].x), z0 = fminf(z0, m->hex[i].z), z1 = fmaxf(z1, m->hex[i].z);
    }
    focus = (t3_vec3){ (x0 + x1) * 0.5f, 0, (z0 + z1) * 0.5f };
    float span = fmaxf((x1 - x0) * 0.62f, (z1 - z0));
    dist = 6.0f + span * 1.05f;
  } else {
    const sp_state *s = &g->shown;
    int p = s->cur >= 0 && s->cur < s->players ? s->cur : 0;
    t3_vec3 a = ly_hex(m, s->pos[p]);
    /* look a little ahead along the route: toward the next piece's centre */
    int tile = m->hex[s->pos[p]].tile, next = tile + 1 < m->ntiles ? tile + 1 : tile;
    float dx = m->tile_x[next] - a.x, dz = m->tile_z[next] - a.z, d = sqrtf(dx * dx + dz * dz);
    float ahead = d > 0.01f ? fminf(3.0f, d * 0.6f) / d : 0; /* a look ahead that keeps the explorer in view */
    dist = 23.0f; /* far enough to see the piece ahead and the explorers around */
    focus = (t3_vec3){ a.x + dx * ahead, 0, a.z + dz * ahead };
    /* frame the reach for a person choosing only: a computer picks in a few frames, and swinging the camera out to its
     * reach and back that fast swept the bright map and the dark table through the middle of the screen like a flash */
    if (g->mode == UI_DEST && !(p < SP_MAX_P && g->cpu[p])) { /* frame the reach */
      float sx = a.x, sz = a.z;
      int k = 1;
      for (int i = 0; i < g->ntargets; i++)
        if (g->target[i].map) sx += g->target[i].world.x, sz += g->target[i].world.z, k++;
      focus = (t3_vec3){ sx / (float)k, 0, sz / (float)k };
      dist = 21.0f;
    }
  }
  /* the free part of the screen is left of the market and above the hand: aim so the focus sits there */
  t3_vec3 look = { focus.x + dist * 0.02f, 0, focus.z + dist * 0.14f };
  t3_vec3 at = { look.x, dist * 0.82f, look.z + dist * 0.62f };
  if (!g->cam_placed) g->cam_at = at, g->cam_look = look, g->cam_placed = true;
  float k = g->fast ? 0.1f : 0.08f; /* a gentle glide even sped up: a quick swing reads as a flash (sunpeaktrail-flash) */
  g->cam_at.x += (at.x - g->cam_at.x) * k, g->cam_at.y += (at.y - g->cam_at.y) * k, g->cam_at.z += (at.z - g->cam_at.z) * k;
  g->cam_look.x += (look.x - g->cam_look.x) * k, g->cam_look.y += (look.y - g->cam_look.y) * k, g->cam_look.z += (look.z - g->cam_look.z) * k;
  cw_node3d_set_position(g->camera, g->cam_at);
  cw_node3d_look_at(g->camera, g->cam_look, (t3_vec3){ 0, 1, 0 });
}

/* ── the CPU presses toward its move ─────────────────────────────────── */

static int find_target(const tg_game *g, bk_move move) {
  int card = move_card(move);
  for (int i = 0; i < g->ntargets; i++) {
    const tg_target *t = &g->target[i];
    if (!t->on) continue;
    if (g->mode == UI_HAND && card != SP_NO && t->kind == TG_CARD && t->value == card) return i;
    if (t->move == move) return i;
  }
  return -1;
}

static bool sel_allow(int player, int target, void *user) {
  (void)player;
  return bk_select_enabled(((tg_game *)user)->sel, target);
}

static bool cpu_next_press(const void *state, bk_move move, int seat, bk_press *out, void *user) {
  (void)state, (void)seat;
  tg_game *g = user;
  if (tg_busy(g) || g->over || g->mode == UI_SETUP) return false;
  if (g->dirty) build_targets(g);
  memset(out, 0, sizeof *out);
  out->hold = 1;
  int target = -1;
  if (g->mode == UI_DEST && move_card(move) != g->chosen) { /* another card: back to the hand */
    for (int i = 0; i < g->ntargets; i++)
      if (g->target[i].kind == TG_PLATE && g->target[i].value == PL_BACK) target = i;
  } else target = find_target(g, move);
  if (target < 0) {
    char lab[96];
    sp_label(&g->shown, move, lab, sizeof lab, NULL);
    CW_FATAL("sunpeaktrail: the CPU wants a move the table does not offer (%s, mode %d)", lab, g->mode);
  }
  return bk_cpu_press_toward_allow(bk_select_cursors(g->sel), NULL, sel_allow, g, g->ctl[g->turn], target, g->act[A_LEFT], g->act[A_RIGHT],
                                   g->act[A_UP], g->act[A_DOWN], g->act[A_OK], out);
}

/* ── the match ───────────────────────────────────────────────────────── */

void tg_free(tg_game *g) {
  for (int i = 0; i < SP_MAX_P; i++) {
    bk_cpu_free(g->cpu[i]);
    g->cpu[i] = NULL;
  }
  bk_match_free(g->match);
  g->match = NULL;
  bk_select_free(g->sel);
  g->sel = NULL;
}

static void start_match(tg_game *g) {
  sp_game(&g->rules, g->players);
  for (int l = 0; l < 3; l++) sp_search_game(&g->plan[l], g->players, l);
  sp_state init;
  sp_init(&init, g->players, g->route, g->seed);
  if (test_kit) sp_test_kit(&init);
  g->match = bk_match_new(&g->rules, &init, bk_seed_mix(g->seed, 0x5e7a));
  for (int p = 0; p < g->players; p++)
    if (g->level[p] >= 0) {
      cw_search_options o;
      sp_cpu_options(g->level[p], 0, &o);
      g->cpu[p] = bk_cpu_new(&g->plan[g->level[p]], &(bk_cpu_desc){ .level = g->level[p], .kind = CW_SEARCH_MCTS, .options = &o,
                                                                  .units_per_tick = 2500, .think_ticks = g->fast ? 2 : 0,
                                                                  .press_gap = g->fast ? 2 : 0, .seed = g->seed + (uint64_t)p * 977,
                                                                  .next_press = cpu_next_press, .user = g });
    }
  g->shown = *(const sp_state *)bk_match_state(g->match);
  g->log_seen = bk_match_log_next(g->match); /* the opening deal is on the table already */
  g->turn = -1;
  g->mode = UI_HAND;
  g->dirty = true;
  g->started = true;
  g->wait = beat_ticks(g, 40);
  for (int i = 0; i < g->seats; i++)
    if (g->seat_level[i] < 0) g->help = !test_no_help;
  for (int i = 0; i < SP_MAX_P; i++) bk_select_place(g->sel, i, -1);
}

void tg_begin(tg_game *g, int seats, const int *seat_level, int route, int rivals, int rival_level, uint64_t seed, bool fast,
              bool skip_setup) {
  tg_free(g);
  cw_action act[A_COUNT];
  memcpy(act, g->act, sizeof act);
  cw_node cam = g->camera;
  float st[5] = { g->st_u, g->st_x, g->st_y, g->cw, g->ch };
  memset(g, 0, sizeof *g);
  memcpy(g->act, act, sizeof act);
  g->camera = cam;
  g->st_u = st[0], g->st_x = st[1], g->st_y = st[2], g->cw = st[3], g->ch = st[4];
  if (seats < 1 || seats > SP_MAX_P) CW_FATAL("sunpeaktrail: %d seats (1..4)", seats);
  g->seats = seats, g->seed = seed, g->fast = fast;
  g->sel = bk_select_new(&(bk_select_desc){ .left = act[A_LEFT], .right = act[A_RIGHT], .up = act[A_UP], .down = act[A_DOWN],
                                            .confirm = act[A_OK], .back = act[A_BACK], .pick_radius = 60 });
  bool person = false;
  for (int i = 0; i < seats; i++) g->seat_level[i] = seat_level[i], person |= seat_level[i] < 0;
  g->setup_route = g->route = route;
  g->setup_rivals = rivals < 1 ? 1 : rivals > 3 ? 3 : rivals;
  g->setup_level = rival_level < 0 ? 0 : rival_level > 2 ? 2 : rival_level;
  for (int i = 0; i < SP_MAX_P; i++) g->level[i] = -1;
  if (person && !skip_setup) {
    g->mode = UI_SETUP;
    g->dirty = true;
    return;
  }
  setup_done(g);
}

static void setup_done(tg_game *g) {
  g->route = g->setup_route;
  if (g->seats >= 2) {
    g->players = g->seats;
    for (int p = 0; p < g->players; p++) g->level[p] = g->seat_level[p], g->ctl[p] = p;
  } else {
    /* one seat: it plays the first explorer, the rivals are CPUs on the other seats */
    g->players = 1 + g->setup_rivals;
    g->level[0] = g->seat_level[0], g->ctl[0] = 0;
    for (int p = 1; p < g->players; p++) g->level[p] = g->seat_level[0] >= 0 ? g->seat_level[0] : g->setup_level, g->ctl[p] = p;
  }
  start_match(g);
}

static int beat_length(const tg_game *g, const tg_beat *b) {
  int kind = bk_move_field(b->move, 0);
  if (b->after.phase == PH_OVER) return beat_ticks(g, 120);
  switch (kind) {
  case M_MOVE: case M_GUIDE: {
    uint8_t path[32];
    int n = 1;
    (void)path;
    int from = b->before.pos[b->before.cur], to = b->after.pos[b->before.cur];
    const sp_map *m = sp_map_get(b->before.map);
    float dx = m->hex[to].x - m->hex[from].x, dz = m->hex[to].z - m->hex[from].z;
    n = (int)(sqrtf(dx * dx + dz * dz) / 1.7f) + 1;
    return beat_ticks(g, 14 + 12 * n + (b->after.ev[0] == EV_FIND || b->after.ev[0] == EV_GOAL ? 50 : 0));
  }
  case M_CLEAR: return beat_ticks(g, 60);
  case M_ENTER: return beat_ticks(g, 20);
  case M_PAY: case M_TRASH: return beat_ticks(g, 18);
  case M_BUY: return beat_ticks(g, 50);
  case M_ACTION: return beat_ticks(g, 30);
  case M_END: return beat_ticks(g, 24);
  case M_DRAW: return beat_ticks(g, 8);
  default: return beat_ticks(g, 12);
  }
}

static bool follow_log(tg_game *g) {
  bk_log_entry e;
  if (bk_match_log(g->match, g->log_seen, &e, 1) != 1) return false;
  g->log_seen = e.index + 1;
  if (e.kind == BK_LOG_UNDO) CW_FATAL("sunpeaktrail: an undo in the log (the game offers none)");
  g->beat.before = g->shown;
  sp_apply(&g->shown, e.move, NULL);
  if (bk_hash(&g->rules, &g->shown) != e.hash) CW_FATAL("sunpeaktrail: the table's state after step %d is not the match's", e.index);
  g->beat.after = g->shown;
  g->beat.move = e.move;
  g->beat.seat = e.seat;
  g->beat.serial++;
  g->wait = beat_length(g, &g->beat);
  g->dirty = true;
  return true;
}

static void play(tg_game *g, bk_move m) {
  if (!bk_match_play(g->match, m)) {
    char lab[96];
    sp_label(&g->shown, m, lab, sizeof lab, NULL);
    CW_FATAL("sunpeaktrail: the table offered an illegal move (%s)", lab);
  }
  g->decisions++;
  if (tg_cpu(g, g->turn)) g->cpu_moves++;
  else g->kinds_played |= 1u << bk_move_field(m, 0) | (bk_move_field(m, 0) == M_END && bk_move_field(m, 1) ? 1u << 30 : 0);
  g->mode = UI_HAND;
  g->dirty = true;
}

static void setup_tick(tg_game *g, bk_sel_event ev) {
  if (ev.kind != BK_SEL_CONFIRM || ev.target < 0 || ev.target >= g->ntargets) return;
  const tg_target *t = &g->target[ev.target];
  if (t->value == PL_ROUTE) g->setup_route = t->extra, g->dirty = true;
  else if (t->value == PL_RIVALS) g->setup_rivals = t->extra;
  else if (t->value == PL_LEVEL) g->setup_level = t->extra;
  else setup_done(g);
}

void tg_tick(tg_game *g) {
  g->ticks++;
  int seat_in = tg_input_seat(g);
  bool person_turn = g->mode == UI_SETUP || (g->turn >= 0 && !tg_cpu(g, g->turn));
  if (person_turn) bk_select_feed(g->sel, seat_in);
  bool closed = false;
  for (int i = 0; i < g->seats; i++) {
    if (g->seat_level[i] >= 0) continue;
    if (cw_action_just_pressed(i, g->act[A_HELP])) g->help = !g->help, closed = !g->help;
    else if (g->help && (cw_action_just_pressed(i, g->act[A_OK]) || cw_action_just_pressed(i, g->act[A_BACK]))) g->help = false, closed = true;
  }
  camera_tick(g);
  if (g->mode == UI_SETUP) {
    if (g->dirty) build_targets(g);
    cw_shell_set_turn(seat_in);
    if (g->help || closed) return;
    int before = g->setup_route;
    setup_tick(g, bk_select_tick(g->sel, seat_in));
    if (g->mode == UI_SETUP && g->setup_route != before) { /* keep the cursor where it was */
      int at = tg_cursor(g);
      build_targets(g);
      bk_select_place(g->sel, seat_in, at);
    }
    return;
  }
  {
    cw_action_value v[SP_MAX_P][4];
    int nv[SP_MAX_P] = { 0 };
    bool cpu_seat[SP_MAX_P] = { false };
    for (int p = 0; p < g->players; p++)
      if (g->cpu[p]) {
        cw_action_value tmp[4];
        int n = bk_cpu_tick(g->cpu[p], g->match, p, tmp, 4);
        int s = g->ctl[p];
        cpu_seat[s] = true;
        if (n > 0) memcpy(v[s], tmp, sizeof tmp), nv[s] = n;
      }
    for (int s = 0; s < SP_MAX_P; s++)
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
    g->mode = UI_HAND;
    g->dirty = true;
  }
  cw_shell_set_turn(g->ctl[who]);
  if (g->dirty) build_targets(g);
  else refresh_points(g);
  if (!tg_cpu(g, who) && (g->help || closed)) return;
  bk_sel_event ev = bk_select_tick(g->sel, g->ctl[who]);
  if (ev.kind == BK_SEL_BACK && g->mode == UI_DEST) {
    g->mode = UI_HAND;
    build_targets(g);
    return;
  }
  if (ev.kind != BK_SEL_CONFIRM || ev.target < 0 || ev.target >= g->ntargets) return;
  const tg_target *t = &g->target[ev.target];
  if (!t->on) return;
  if (t->kind == TG_PLATE && t->value == PL_BACK) {
    g->mode = UI_HAND;
    build_targets(g);
    return;
  }
  if (t->kind == TG_CARD && g->mode == UI_HAND && t->move == BK_MOVE_NONE) {
    g->chosen = t->value, g->chosen_tray = t->extra;
    g->mode = UI_DEST;
    build_targets(g);
    return;
  }
  if (t->move != BK_MOVE_NONE) play(g, t->move);
}
