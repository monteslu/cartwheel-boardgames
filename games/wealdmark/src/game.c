/* Wealdmark: the match. See game.h. */
#include "game.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/input.h"
#include "cartwheel/shell.h"

static const cw_cursor_desc CURSOR = { 0 };

static const char *const SEAT_NAMES[BK_MAX_SEATS] = { "Alder", "Briar", "Corrie", "Delph" };
const char *mg_seat_name(int seat) { return seat >= 0 && seat < BK_MAX_SEATS ? SEAT_NAMES[seat] : "?"; }

/* waits in ticks (60 a second); a self-playing cart uses a third */
enum { W_DRAW = 30, W_PLACE = 24, W_WARDEN = 16, W_SCORE = 70, W_START = 50 };
static int wait_of(const mg_game *g, int w) { return g->fast ? (w + 2) / 3 : w; }

void mg_actions_init(mg_game *g) {
  static const char *const NAMES[A_COUNT] = { "left", "right", "up", "down", "choose", "back", "how_to_play", "turn_left", "turn_right" };
  static const char *const BINDS[A_COUNT] = {
    "key:left, key:a, pad:left, axis:lx-@0.5", "key:right, key:d, pad:right, axis:lx+@0.5",
    "key:up, key:w, pad:up, axis:ly-@0.5", "key:down, key:s, pad:down, axis:ly+@0.5",
    "key:space, key:return, pad:south", "key:backspace, pad:east", "key:h, pad:north",
    "key:q, pad:lshoulder", "key:e, pad:rshoulder, pad:west",
  };
  for (int a = 0; a < A_COUNT; a++) {
    g->act[a] = cw_action_add(NAMES[a], 0.5f);
    if (!cw_action_bind_text(g->act[a], BINDS[a])) CW_FATAL("wealdmark: bad bindings for %s", NAMES[a]);
  }
}

const wm_state *mg_state(const mg_game *g) { return bk_match_state(g->match); }
bool mg_busy(const mg_game *g) { return g->wait > 0; }
bool mg_seat_is_cpu(const mg_game *g, int seat) { return seat >= 0 && seat < g->players && g->cpu_level[seat] >= 0; }

unsigned mg_turns_at(const mg_game *g, int x, int y) {
  const wm_state *s = mg_state(g);
  if (s->phase != WM_PHASE_PLACE) return 0;
  unsigned m = 0;
  for (int r = 0; r < 4; r++)
    if ((wm_kinds[s->cur].rot_unique >> r & 1) && wm_fits(s, s->cur, r, x, y)) m |= 1u << r;
  return m;
}

static int popc(unsigned v) { int n = 0; while (v) n += v & 1, v >>= 1; return n; }

static int move_steps(const mg_game *g, bk_move m, int out[MG_STEPS]) {
  switch (wm_mv_kind(m)) {
  case WM_MV_PLACE: {
    int x = wm_mv_a(m), y = wm_mv_b(m);
    out[0] = tg_id(TG_CELL, y * WM_GW + x);
    if (popc(mg_turns_at(g, x, y)) == 1) return 1;
    out[1] = tg_id(TG_TURN, wm_mv_c(m));
    return 2;
  }
  case WM_MV_WARDEN:
    out[0] = wm_mv_a(m) == WM_NO_WARDEN ? tg_id(TG_HOME, 0) : tg_id(TG_SEG, wm_mv_a(m));
    return 1;
  }
  CW_FATAL("wealdmark: no steps for move kind %d", wm_mv_kind(m));
  return 0;
}

static const float DIRX[4] = { 0, 1, 0, -1 }, DIRY[4] = { -1, 0, 1, 0 };

t3_vec3 mg_target_point(const mg_game *g, int id) {
  const wm_state *s = mg_state(g);
  int k = tg_kind(id), i = tg_index(id);
  switch (k) {
  case TG_CELL: return mg_table((float)(i % WM_GW) + 0.5f, (float)(i / WM_GW) + 0.5f, MG_TILE_H);
  case TG_TURN: {
    int c = g->plen ? tg_index(g->path[0]) : 0;
    return mg_table((float)(c % WM_GW) + 0.5f + 0.36f * DIRX[i], (float)(c / WM_GW) + 0.5f + 0.36f * DIRY[i], MG_TILE_H + 0.3f);
  }
  case TG_SEG: {
    float x, y;
    wm_seg_point(s, s->last, i, &x, &y);
    return mg_table(x, y, MG_TILE_H);
  }
  case TG_HOME: return mg_table((float)s->tx[s->last] + 1.3f, (float)s->ty[s->last] + 0.5f, MG_TILE_H);
  case TG_BACK:
    if (g->plen) {
      int c = tg_index(g->path[0]);
      return mg_table((float)(c % WM_GW) + 0.5f, (float)(c / WM_GW) + 0.5f, MG_TILE_H + 0.3f);
    }
    return mg_table((float)s->tx[s->last] - 0.3f, (float)s->ty[s->last] + 0.5f, MG_TILE_H);
  }
  CW_FATAL("wealdmark: no point for target %x", id);
  return (t3_vec3){ 0 };
}

static bool path_matches(const mg_game *g, const int *steps, int n) {
  if (n < g->plen) return false;
  for (int i = 0; i < g->plen; i++)
    if (steps[i] != g->path[i]) return false;
  return true;
}

/* the camera: it looks down at the tiles laid and the spots around them, framed with room for the HUD. Only
 * arithmetic and square roots (no trig), so every host frames alike (the cursor hops by this camera) */
void mg_frame_pose(const wm_state *s, float wx0, float wy0, float ww, float wh, t3_vec3 *eye, t3_vec3 *at) {
  float x0 = (float)s->minx - 0.6f, x1 = (float)s->maxx + 1.6f, y0 = (float)s->miny - 0.6f, y1 = (float)s->maxy + 1.6f;
  if (ww > 0) x0 = wx0, x1 = wx0 + ww;
  if (wh > 0) y0 = wy0, y1 = wy0 + wh;
  float w = x1 - x0, h = y1 - y0;
  if (w < 4.5f) x0 -= (4.5f - w) * 0.5f, w = 4.5f;
  if (h < 3.2f) y0 -= (3.2f - h) * 0.5f, h = 3.2f;
  const float tan_half = 0.30573f, aspect = 16.0f / 9.0f; /* a 34 degree field of view */
  const float sin_el = 0.7660f, cos_el = 0.6428f;         /* 50 degrees above the table */
  /* the board's depth seen at the slant shrinks by sin_el; the HUD takes about a fifth of the height */
  float need_h = (h * sin_el + 0.4f) / 0.8f, need_w = w / 0.86f;
  float dist = need_h * 0.5f / tan_half;
  float dw = need_w * 0.5f / (tan_half * aspect);
  if (dw > dist) dist = dw;
  dist += 0.6f;
  t3_vec3 c = mg_table(x0 + w * 0.5f, y0 + h * 0.5f - 0.35f, 0); /* a little north of the middle: the land sits below the player plates */
  *at = c;
  *eye = (t3_vec3){ c.x, c.y + dist * sin_el, c.z + dist * cos_el };
}

/* the choices offered now: every next step of a legal move that starts with the path, in a stable order */
static void build_targets(mg_game *g) {
  const wm_state *s = mg_state(g);
  int keep_id = -1, old = bk_select_target(g->sel, g->turn);
  if (old >= 0 && old < g->ntargets) keep_id = g->target[old];
  g->ntargets = 0;
  if (!bk_match_over(g->match) && wm_turn(s) >= 0) {
    static bk_move mv[BK_MAX_MOVES];
    int n = bk_match_moves(g->match, mv, BK_MAX_MOVES);
    for (int i = 0; i < n; i++) {
      int st[MG_STEPS];
      int k = move_steps(g, mv[i], st);
      if (!path_matches(g, st, k) || k == g->plen) continue;
      int id = st[g->plen];
      bool dup = false;
      for (int j = 0; j < g->ntargets && !dup; j++) dup = g->target[j] == id;
      if (!dup && g->ntargets < MG_MAX_TARGETS - 1) g->target[g->ntargets++] = id;
    }
    if (g->plen || (s->phase == WM_PHASE_WARDEN && bk_match_can_undo(g->match))) g->target[g->ntargets++] = tg_id(TG_BACK, 0);
  }
  for (int i = 1; i < g->ntargets; i++)
    for (int j = i; j > 0 && g->target[j] < g->target[j - 1]; j--) {
      int t = g->target[j]; g->target[j] = g->target[j - 1]; g->target[j - 1] = t;
    }
  int keep = -1;
  for (int i = 0; i < g->ntargets; i++) {
    g->target_at[i] = mg_target_point(g, g->target[i]);
    if (g->target[i] == keep_id) keep = i;
  }
  if (keep < 0) {
    /* a fresh step: a turn starts on the preferred turn, a spot on the one nearest the middle of the tiles, the
     * warden step on "no warden" */
    float best = 1e9f;
    t3_vec3 mid = mg_table(((float)s->minx + (float)s->maxx + 1) * 0.5f, ((float)s->miny + (float)s->maxy + 1) * 0.5f, MG_TILE_H);
    for (int i = 0; i < g->ntargets; i++) {
      int k = tg_kind(g->target[i]);
      if (k == TG_TURN && tg_index(g->target[i]) == g->pref_rot) { keep = i; break; }
      if (k == TG_HOME) { keep = i; break; }
      if (k == TG_CELL) {
        float dx = g->target_at[i].x - mid.x, dz = g->target_at[i].z - mid.z, d = dx * dx + dz * dz;
        if (d < best) best = d, keep = i;
      }
    }
    for (int i = 0; i < g->ntargets; i++)
      if (g->target[i] == g->resume_id) keep = i;
    for (int i = 0; i < g->ntargets && keep < 0; i++)
      if (tg_kind(g->target[i]) != TG_BACK) keep = i;
  }
  cw_cursors_set_points(bk_select_cursors(g->sel), g->target_at, g->ntargets);
  bk_select_enable_all(g->sel, true);
  bk_select_place(g->sel, g->turn, g->ntargets ? (keep >= 0 ? keep : 0) : -1);
  g->targets_dirty = false;
  g->resume_id = 0;
}

int mg_cursor_id(const mg_game *g) {
  int t = bk_select_target(g->sel, g->turn);
  return t >= 0 && t < g->ntargets ? g->target[t] : -1;
}

static int first_turn(unsigned m, int pref) {
  if (m >> pref & 1) return pref;
  for (int r = 0; r < 4; r++)
    if (m >> r & 1) return r;
  return -1;
}

bool mg_ghost_tile(const mg_game *g, int *x, int *y, int *rot) {
  const wm_state *s = mg_state(g);
  if (g->over || mg_busy(g) || s->phase != WM_PHASE_PLACE || g->help) return false;
  int id = mg_cursor_id(g), c;
  if (g->plen == 0) {
    if (id < 0 || tg_kind(id) != TG_CELL) return false;
    c = tg_index(id);
  } else {
    c = tg_index(g->path[0]);
  }
  *x = c % WM_GW, *y = c / WM_GW;
  unsigned m = mg_turns_at(g, *x, *y);
  *rot = g->plen && id >= 0 && tg_kind(id) == TG_TURN ? tg_index(id) : first_turn(m, g->pref_rot);
  return *rot >= 0;
}

int mg_ghost_seg(const mg_game *g) {
  const wm_state *s = mg_state(g);
  if (g->over || mg_busy(g) || s->phase != WM_PHASE_WARDEN || g->help) return -1;
  int id = mg_cursor_id(g);
  return id >= 0 && tg_kind(id) == TG_SEG ? tg_index(id) : -1;
}

/* ── entering a move by presses (the CPU) ─────────────────────────── */

static bool cpu_next_press(const void *state, bk_move move, int seat, bk_press *out, void *user) {
  mg_game *g = user;
  (void)state;
  if (mg_busy(g) || g->help || seat != g->turn) return false;
  if (g->targets_dirty) build_targets(g);
  memset(out, 0, sizeof *out);
  out->hold = 1;
  int st[MG_STEPS];
  int k = move_steps(g, move, st);
  if (!path_matches(g, st, k) || k <= g->plen) {
    out->v[0] = (cw_action_value){ g->act[A_BACK], 1 };
    out->count = 1;
    return true;
  }
  int want = -1;
  for (int i = 0; i < g->ntargets; i++)
    if (g->target[i] == st[g->plen]) want = i;
  if (want < 0) CW_FATAL("wealdmark: the CPU's next choice %x is not on the table", st[g->plen]);
  return bk_cpu_press_toward(bk_select_cursors(g->sel), &CURSOR, seat, want, g->act[A_LEFT], g->act[A_RIGHT], g->act[A_UP], g->act[A_DOWN],
                             g->act[A_OK], out);
}

void mg_pointer(mg_game *g, cw_tree *t) {
  bool person = !g->over && !g->help && !mg_busy(g) && !mg_seat_is_cpu(g, g->turn);
  bk_select_pointer(g->sel, person ? g->turn : -1, t);
}

void mg_free(mg_game *g) {
  for (int i = 0; i < BK_MAX_SEATS; i++) {
    bk_cpu_free(g->cpu[i]);
    g->cpu[i] = NULL;
  }
  bk_match_free(g->match);
  g->match = NULL;
  bk_select_free(g->sel);
  g->sel = NULL;
}

/* one axis of the window: the whole span when it fits, else a window that moves only when the focus nears its edge,
 * kept on the land */
static void window_axis(float lo, float hi, float view, float focus, float *mid, float *o0, float *ow) {
  if (hi - lo <= view) { *o0 = 0, *ow = 0, *mid = (lo + hi) * 0.5f; return; }
  float m = *mid, half = view * 0.5f, keep = half - 2.0f;
  if (focus < m - keep) m = focus + keep;
  if (focus > m + keep) m = focus - keep;
  if (m < lo + half) m = lo + half;
  if (m > hi - half) m = hi - half;
  *mid = m, *o0 = m - half, *ow = view;
}

static void set_camera(mg_game *g) {
  const wm_state *s = mg_state(g);
  /* the focus: the cursor's choice, else the tile laid last */
  float fx = (float)s->tx[s->nplaced - 1] + 0.5f, fy = (float)s->ty[s->nplaced - 1] + 0.5f;
  int id = g->sel ? mg_cursor_id(g) : -1;
  if (id >= 0 && !g->targets_dirty) {
    t3_vec3 p = mg_target_point(g, id), o = mg_table(0, 0, 0);
    fx = p.x - o.x, fy = p.z - o.z;
  }
  float x0, w, y0, h;
  window_axis((float)s->minx - 0.6f, (float)s->maxx + 1.6f, MG_VIEW_W, fx, &g->win_cx, &x0, &w);
  window_axis((float)s->miny - 0.6f, (float)s->maxy + 1.6f, MG_VIEW_H, fy, &g->win_cy, &y0, &h);
  if (g->over || bk_match_over(g->match)) w = h = 0; /* the end: the whole land */
  mg_frame_pose(s, x0, y0, w, h, &g->cam_eye, &g->cam_at);
  cw_node3d_set_position(g->logic_cam, g->cam_eye);
  cw_node3d_look_at(g->logic_cam, g->cam_at, (t3_vec3){ 0, 1, 0 });
}

void mg_camera_pose(const mg_game *g, t3_vec3 *eye, t3_vec3 *at) { *eye = g->cam_eye, *at = g->cam_at; }

void mg_start(mg_game *g, int players, const int *cpu_level, uint64_t seed, bool fast, cw_node logic_cam) {
  mg_free(g);
  cw_action act[A_COUNT];
  memcpy(act, g->act, sizeof act);
  memset(g, 0, sizeof *g);
  memcpy(g->act, act, sizeof act);
  if (players < 2 || players > BK_MAX_SEATS) CW_FATAL("wealdmark: a match of %d seats (2..4)", players);
  g->players = players;
  g->seed = seed;
  g->fast = fast;
  g->logic_cam = logic_cam;
  for (int i = 0; i < BK_MAX_SEATS; i++) g->cpu_level[i] = i < players ? cpu_level[i] : -1;
  wm_game(&g->rules, players);
  wm_state init;
  wm_init(&init, players);
  g->match = bk_match_new(&g->rules, &init, bk_seed_mix(seed, 0x7e1d));
  g->sel = bk_select_new(&(bk_select_desc){ .cursor = CURSOR, .left = g->act[A_LEFT], .right = g->act[A_RIGHT], .up = g->act[A_UP],
                                            .down = g->act[A_DOWN], .confirm = g->act[A_OK], .back = g->act[A_BACK], .pick_radius = 46 });
  cw_view3d view = { logic_cam, { 0, 0, 1280, 720 } };
  for (int p = 0; p < BK_MAX_SEATS; p++) cw_cursors_set_view(bk_select_cursors(g->sel), p, &view);
  for (int i = 0; i < players; i++)
    if (g->cpu_level[i] >= 0) {
      cw_search_options o;
      wm_cpu_options(players, g->cpu_level[i], seed ^ (uint64_t)(i + 1) * 0x9e37u, &o);
      g->cpu[i] = bk_cpu_new(&g->rules, &(bk_cpu_desc){ .level = g->cpu_level[i], .options = &o, .units_per_tick = 3000,
                                                         .think_ticks = fast ? 2 : 0, .press_gap = fast ? 2 : 0,
                                                         .seed = seed + (uint64_t)i, .next_press = cpu_next_press, .user = g });
    }
  g->log_seen = bk_match_log_next(g->match);
  g->turn = bk_match_turn(g->match);
  g->targets_dirty = true;
  g->wait = wait_of(g, W_START);
  set_camera(g);
}

static void caption(mg_game *g, const char *fmt, const char *a, const char *b) {
  snprintf(g->caption, sizeof g->caption, fmt, a, b);
  g->caption_age = 0;
}

/* a decision landed: say what happened, and wait while it plays out on the table */
static void landed(mg_game *g, const wm_state *before, bk_move m, int seat, int steps) {
  const wm_state *s = mg_state(g);
  g->moves_by[seat]++;
  if (mg_seat_is_cpu(g, seat)) g->cpu_moves++;
  bool person = !mg_seat_is_cpu(g, seat);
  if (wm_mv_kind(m) == WM_MV_PLACE) {
    g->pref_rot = wm_mv_c(m);
    if (person) g->person_kinds[steps == 1 ? 0 : 1]++;
    caption(g, "%s lays a tile: %s", mg_seat_name(seat), wm_kinds[before->cur].name);
    g->wait = wait_of(g, W_PLACE);
  } else {
    int a = wm_mv_a(m);
    if (person) {
      g->person_kinds[a == WM_NO_WARDEN ? 3 : 2]++;
      if (a != WM_NO_WARDEN) g->person_wardens |= 1 << wm_tile_seg(before, before->last, a)->type;
    }
    if (a == WM_NO_WARDEN) caption(g, "%s keeps the wardens home%s", mg_seat_name(seat), "");
    else caption(g, "%s stands a warden on the %s", mg_seat_name(seat), wm_seg_word(wm_tile_seg(before, before->last, a)->type));
    bool scored = false;
    for (int i = 0; i < g->players; i++) scored |= s->score[i] != before->score[i];
    g->wait = wait_of(g, scored ? W_SCORE : W_WARDEN);
    bk_log_entry log[16];
    int n = bk_match_log(g->match, g->log_seen, log, 16);
    for (int i = 0; i < n; i++) g->log_seen = log[i].index + 1;
    g->wait += wait_of(g, W_DRAW);
  }
}

void mg_tick(mg_game *g) {
  g->ticks++;
  g->caption_age++;
  set_camera(g);
  for (int i = 0; i < g->players; i++)
    if (g->cpu[i]) {
      cw_action_value v[4];
      int n = bk_cpu_tick(g->cpu[i], g->match, i, v, 4);
      cw_input_set_actions(i, v, n);
    }
  for (int i = 0; i < g->players; i++) {
    if (mg_seat_is_cpu(g, i)) continue;
    if (cw_action_just_pressed(i, g->act[A_HELP])) g->help = !g->help;
    else if (g->help && (cw_action_just_pressed(i, g->act[A_OK]) || cw_action_just_pressed(i, g->act[A_BACK]))) {
      g->help = false;
      return;
    }
  }
  if (g->help) return;
  if (g->wait > 0) { g->wait--; return; }
  if (bk_match_over(g->match)) { g->over = true; return; }
  int seat = bk_match_turn(g->match);
  if (seat != g->turn) {
    g->turn = seat;
    g->plen = 0;
    g->targets_dirty = true;
  }
  cw_shell_set_turn(seat);
  if (g->targets_dirty) build_targets(g);
  /* the shoulder buttons turn the tile: on a spot the ghost's turn, choosing a turn the cursor */
  if (!mg_seat_is_cpu(g, seat)) {
    int dir = cw_action_just_pressed(seat, g->act[A_TURN_R]) ? 1 : cw_action_just_pressed(seat, g->act[A_TURN_L]) ? 3 : 0;
    const wm_state *s = mg_state(g);
    if (dir && s->phase == WM_PHASE_PLACE) {
      int x, y, rot;
      if (mg_ghost_tile(g, &x, &y, &rot)) {
        unsigned m = mg_turns_at(g, x, y);
        int r = rot;
        for (int k = 0; k < 4; k++) {
          r = (r + dir) & 3;
          if (m >> r & 1) break;
        }
        if (r != rot) {
          g->person_kinds[5]++;
          g->pref_rot = r;
          if (g->plen)
            for (int i = 0; i < g->ntargets; i++)
              if (g->target[i] == tg_id(TG_TURN, r)) bk_select_place(g->sel, seat, i);
        }
      }
    }
    bk_select_feed(g->sel, seat);
  }
  bk_sel_event e = bk_select_tick(g->sel, seat);
  if (e.pointer && e.kind != BK_SEL_NONE) g->pointer_picks++;
  int t = e.target;
  bool back = e.kind == BK_SEL_BACK || (e.kind == BK_SEL_CONFIRM && t >= 0 && t < g->ntargets && tg_kind(g->target[t]) == TG_BACK);
  if (back) {
    if (g->plen > 0) {
      g->plen--;
      g->resume_id = g->path[g->plen];
      g->targets_dirty = true;
    } else if (bk_match_can_undo(g->match)) { /* the tile laid this turn, taken back up */
      bk_match_undo(g->match);
      g->log_seen = bk_match_log_next(g->match);
      g->undos++;
      if (!mg_seat_is_cpu(g, seat)) g->person_kinds[4]++;
      caption(g, "%s takes the tile back up%s", mg_seat_name(seat), "");
      g->targets_dirty = true;
    }
    return;
  }
  if (e.kind != BK_SEL_CONFIRM || t < 0 || t >= g->ntargets) return;
  if (g->plen >= MG_STEPS) CW_FATAL("wealdmark: a path longer than %d", MG_STEPS);
  g->path[g->plen++] = g->target[t];
  /* a whole move? */
  const wm_state *s = mg_state(g);
  static bk_move mv[BK_MAX_MOVES];
  int n = bk_match_moves(g->match, mv, BK_MAX_MOVES);
  for (int i = 0; i < n; i++) {
    int st[MG_STEPS];
    int k = move_steps(g, mv[i], st);
    if (k != g->plen || !path_matches(g, st, k)) continue;
    static wm_state before;
    before = *s;
    int steps = g->plen;
    if (!bk_match_play(g->match, mv[i])) CW_FATAL("wealdmark: the table offered an illegal move");
    g->plen = 0;
    g->targets_dirty = true;
    landed(g, &before, mv[i], seat, steps);
    return;
  }
  /* a spot with more than one turn: the turns step starts on the ghost's turn */
  if (g->plen == 1 && tg_kind(g->path[0]) == TG_CELL) {
    int c = tg_index(g->path[0]);
    g->pref_rot = first_turn(mg_turns_at(g, c % WM_GW, c / WM_GW), g->pref_rot);
  }
  g->targets_dirty = true;
}
