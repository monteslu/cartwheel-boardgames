/* Wealdmark tooltips (boardkit/bk_tip.h): every thing on the table and in the HUD in words, whatever the pad cursor is
 * on or the pointer rests on.
 *
 * The inventory (kinds):
 *   spot      a lit square where the drawn tile fits: how many ways round, what laying it there would finish
 *   turn      a turn mark round the chosen square: which way round the tile would lie, what that would finish
 *   place     a ring on the tile just laid (a lane, a town, a chapel or a meadow): what a warden there would stand
 *             on, what it is worth, the wardens left at home
 *   nowarden  the "no warden" chip: keep every warden at home this turn
 *   back      the "take back" chip (or, choosing a way round, another square): what stepping back does
 *   tile      a tile on the table: its kind, and each lane, town, chapel and meadow on it with its size, worth and who
 *             holds it (its painted top, close up)
 *   warden    a warden standing on the land: whose, on what, what that is worth, when it comes home
 *   seat      a seat's plate across the top: who plays it, the points (and from what), wardens at home
 *   next      the drawn tile, top right: its kind and edges, how to lay it (its painted top, close up)
 *   bag       the tiles left under it: how many, how many were set aside
 * Table things are projected through the shown camera each frame; HUD rects come from view.c's own layout. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "boardkit/bk_shell.h"
#include "boardkit/bk_tip.h"
#include "cartwheel/debug.h"
#include "cartwheel/platform.h"
#include "cartwheel/render2d.h"
#include "cartwheel/shell.h"
#include "cartwheel/ui.h"
#include "view.h"

static const char *const KINDS[] = { "spot", "turn", "place", "nowarden", "back", "tile", "warden", "seat", "next", "bag", NULL };
static const char *const FACES[] = { "tile", "next", NULL };

enum {
  R_TILE0 = 0,
  R_WARDEN0 = R_TILE0 + WM_TILE_TOTAL,
  R_SEAT0 = R_WARDEN0 + WM_MAX_ON_TABLE,
  R_NEXT = R_SEAT0 + BK_MAX_SEATS,
  R_BAG,
  R_COUNT
};
_Static_assert(R_COUNT <= BK_TIP_REGIONS_MAX, "wealdmark: too many tooltip regions");

static struct {
  bk_tip *tip;
  const mg_game *g;
  int face_kind, face_rot; /* the tile a thing's close-up shows (describe sets it) */
} T;

static const char *const EDGE_WORD[3] = { "meadow", "lane", "town" };
static const char *const ROT_WORD[4] = { "as drawn", "turned a quarter clockwise", "turned half way round", "turned a quarter anticlockwise" };

static int turn_seat(void) { return T.g->match && !T.g->over ? T.g->turn : -1; }
static bool person_turn(void) { int t = turn_seat(); return t >= 0 && !mg_seat_is_cpu(T.g, t); }
static int first_turn(unsigned m, int pref) {
  if (m >> pref & 1) return pref;
  for (int r = 0; r < 4; r++)
    if (m >> r & 1) return r;
  return -1;
}
static int popc(unsigned v) { int n = 0; while (v) n += v & 1, v >>= 1; return n; }
static cw_rect cell_box(int x, int y, float inset, float h) {
  cw_vec2 p[4] = { view_project(mg_table((float)x + inset, (float)y + inset, h)), view_project(mg_table((float)x + 1 - inset, (float)y + inset, h)),
                   view_project(mg_table((float)x + 1 - inset, (float)y + 1 - inset, h)), view_project(mg_table((float)x + inset, (float)y + 1 - inset, h)) };
  float x0 = p[0].x, x1 = p[0].x, y0 = p[0].y, y1 = p[0].y;
  for (int i = 1; i < 4; i++) x0 = fminf(x0, p[i].x), x1 = fmaxf(x1, p[i].x), y0 = fminf(y0, p[i].y), y1 = fmaxf(y1, p[i].y);
  return (cw_rect){ x0, y0, x1 - x0, y1 - y0 };
}
static bool in_rect(cw_rect r, cw_vec2 p) { return p.x >= r.x && p.y >= r.y && p.x < r.x + r.w && p.y < r.y + r.h; }

/* who holds a feature, in words */
static void holders(const wm_feature *f, char *buf, size_t cap) {
  if (!f->leaders) { snprintf(buf, cap, "nobody stands on it"); return; }
  size_t n = 0;
  int k = 0;
  for (int s = 0; s < BK_MAX_SEATS; s++)
    if (f->leaders >> s & 1) n += (size_t)snprintf(buf + n, n < cap ? cap - n : 0, "%s%s", k++ ? " and " : "held by ", mg_seat_name(s));
  if (k > 1 && n < cap) snprintf(buf + n, cap - n, " (shared)");
}
/* what laying the drawn tile at (x, y) turned rot would finish */
static void say_finishes(int x, int y, int rot, bk_tip_text *t) {
  static wm_state after;
  after = *mg_state(T.g);
  if (rot < 0 || !wm_fits(&after, after.cur, rot, x, y)) return;
  wm_apply(&after, wm_move(WM_MV_PLACE, x, y, rot));
  wm_feature f[8];
  int n = wm_finished_by(&after, after.last, f, 8);
  for (int i = 0; i < n && t->nlines < BK_TIP_LINES - 1; i++) {
    char a[96], b[120], h[64];
    view_feature_words(&f[i], a, sizeof a, b, sizeof b);
    holders(&f[i], h, sizeof h);
    bk_tip_line(t, "Finishes: %s, %d point%s, %s", a, f[i].value, f[i].value == 1 ? "" : "s", h);
  }
}

/* a tile kind's rules in words, turned rot quarters, from the kind table the rules read (wm_kinds: edges, joined
 * towns, chapel, banner): returns the lines (at most 3). The tooltip, the close look and the rules check use these. */
static int kind_rule(int k, int rot, char out[3][112]) {
  const wm_kind *K = &wm_kinds[k];
  int n = 0, towns = 0;
  for (int e = 0; e < 4; e++) towns += K->edge[e] == WM_EDGE_TOWN;
  snprintf(out[n++], 112, "Edges round from the top: %s, %s, %s, %s%s", EDGE_WORD[wm_edge(k, rot, 0)], EDGE_WORD[wm_edge(k, rot, 1)], EDGE_WORD[wm_edge(k, rot, 2)],
           EDGE_WORD[wm_edge(k, rot, 3)], towns > 1 ? (K->joined ? " (its town edges are one town)" : " (each town edge is its own town)") : "");
  if (K->chapel) snprintf(out[n++], 112, "A chapel: 9 points once all eight tiles round it are down; at the end 1, plus 1 a tile round it");
  if (K->banner) snprintf(out[n++], 112, "A banner in its town: 2 more points when the town closes, 1 if it is still open at the end");
  return n;
}
/* the rules check's control: WEALDMARK_TIP_DROP_RULE=<kind> leaves that kind's rules out of its tooltips */
static int drop_rule(void) {
  const char *v = cw_test_env("WEALDMARK_TIP_DROP_RULE");
  return v && *v ? atoi(v) : -1;
}
static void say_kind_rule(int k, int rot, bk_tip_text *t) {
  if (k == drop_rule()) return;
  char lines[3][112];
  int n = kind_rule(k, rot, lines);
  for (int i = 0; i < n; i++) bk_tip_line(t, "%s", lines[i]);
}

static void say_spot(int cell, bk_tip_text *t) {
  const wm_state *s = mg_state(T.g);
  int x = cell % WM_GW, y = cell / WM_GW;
  unsigned m = mg_turns_at(T.g, x, y);
  int rot = first_turn(m, T.g->pref_rot), n = popc(m);
  t->kind = "spot";
  bk_tip_title(t, "A square the tile fits");
  say_kind_rule(s->cur, rot >= 0 ? rot : 0, t);
  bk_tip_line(t, "The tile (%s) fits here %d way%s round", wm_kinds[s->cur].name, n, n == 1 ? "" : "s");
  if (person_turn()) bk_tip_line(t, n > 1 ? "Choose it, then a way round (or turn the tile first)" : "Choose it to lay the tile");
  say_finishes(x, y, rot, t);
  T.face_kind = s->cur, T.face_rot = rot >= 0 ? rot : 0;
  t->bounds = cell_box(x, y, 0, MG_TILE_H); /* the whole square: the box never covers it */
}
static void say_turn(int rot, bk_tip_text *t) {
  const wm_state *s = mg_state(T.g);
  int c = T.g->plen ? tg_index(T.g->path[0]) : 0;
  t->kind = "turn";
  bk_tip_title(t, "Lay it %s", ROT_WORD[rot & 3]);
  say_kind_rule(s->cur, rot, t);
  say_finishes(c % WM_GW, c / WM_GW, rot, t);
  T.face_kind = s->cur, T.face_rot = rot;
}
static void say_place(int seg, bk_tip_text *t) {
  const wm_state *s = mg_state(T.g);
  wm_feature f;
  wm_feature_of(s, s->last, seg, &f);
  char a[96], b[120];
  view_feature_words(&f, a, sizeof a, b, sizeof b);
  t->kind = "place";
  bk_tip_title(t, "%s", a);
  bk_tip_line(t, "%s", b);
  int me = turn_seat();
  if (me >= 0) {
    t->accent = wm_seat_color(me);
    bk_tip_line(t, "Stand one of %s's wardens here (%d at home)", mg_seat_name(me), s->hand[me]);
  }
  bk_tip_line(t, "Its warden comes home when the %s is finished", wm_seg_word(f.type));
}
static void say_home(bk_tip_text *t) {
  const wm_state *s = mg_state(T.g);
  int me = turn_seat();
  t->kind = "nowarden";
  bk_tip_title(t, "No warden");
  if (me >= 0) bk_tip_line(t, "%s keeps every warden at home this turn (%d at home)", mg_seat_name(me), s->hand[me]);
  bk_tip_line(t, "Whatever the tile finished still scores for the wardens already on it");
}
static void say_back(bk_tip_text *t) {
  t->kind = "back";
  if (T.g->plen) {
    bk_tip_title(t, "Another square");
    bk_tip_line(t, "Back to choosing where the tile goes");
  } else {
    bk_tip_title(t, "Take back");
    bk_tip_line(t, "Take the tile back up and lay it somewhere else");
  }
}
static void say_tile(int tile, bk_tip_text *t) {
  const wm_state *s = mg_state(T.g);
  if (tile >= s->nplaced) { t->absent = true; return; }
  int k = s->tk[tile];
  const wm_kind *K = &wm_kinds[k];
  t->kind = "tile";
  bk_tip_title(t, "%c%s%s", K->name[0] - 32, K->name + 1, tile == 0 ? " (the opening tile)" : "");
  say_kind_rule(k, s->tr[tile], t);
  int roots[WM_SEGMAX], nr = 0;
  for (int q = 0; q < K->nseg && t->nlines < BK_TIP_LINES; q++) {
    int root = wm_find(s, tile * WM_SEGMAX + q);
    bool seen = false;
    for (int i = 0; i < nr; i++) seen |= roots[i] == root;
    if (seen) continue;
    roots[nr++] = root;
    wm_feature f;
    wm_feature_of(s, tile, q, &f);
    char a[96], b[120], h[64];
    view_feature_words(&f, a, sizeof a, b, sizeof b);
    holders(&f, h, sizeof h);
    int pts = f.type == WM_SEG_MEADOW || !f.done ? f.value : f.done_value;
    if (f.type == WM_SEG_MEADOW) bk_tip_line(t, "%s: %d at the end, %s", a, pts, h);
    else bk_tip_line(t, "%s%s: %d point%s, %s", a, f.done ? " (finished)" : "", pts, pts == 1 ? "" : "s", h);
  }
  T.face_kind = k, T.face_rot = s->tr[tile];
}
static void say_warden(int i, bk_tip_text *t) {
  const wm_state *s = mg_state(T.g);
  if (i >= s->nwarden) { t->absent = true; return; }
  int o = s->wo[i];
  wm_feature f;
  wm_feature_of(s, s->wk[i], s->ws[i], &f);
  char a[96], b[120], h[64];
  view_feature_words(&f, a, sizeof a, b, sizeof b);
  holders(&f, h, sizeof h);
  t->kind = "warden";
  t->accent = wm_seat_color(o);
  bk_tip_title(t, "%s's warden", mg_seat_name(o));
  bk_tip_line(t, "On a %s: %s", wm_seg_word(f.type), a);
  bk_tip_line(t, "%s", b);
  bk_tip_line(t, "The %s is %s", wm_seg_word(f.type), h);
  bk_tip_line(t, f.type == WM_SEG_MEADOW ? "It stays to the end of the game" : "It comes home when the %s is finished", wm_seg_word(f.type));
}
static void say_seat(int p, bk_tip_text *t) {
  const wm_state *s = mg_state(T.g);
  if (p >= s->players) { t->absent = true; return; }
  t->kind = "seat";
  t->accent = wm_seat_color(p);
  bk_tip_title(t, "%s: %d point%s%s", mg_seat_name(p), s->score[p], s->score[p] == 1 ? "" : "s", turn_seat() == p ? ", to play" : "");
  bk_tip_line(t, "%s", mg_seat_is_cpu(T.g, p) ? cw_shell_cpu_level_label((cw_shell_cpu_level)T.g->cpu_level[p]) : "A person");
  bk_tip_line(t, "%d of %d wardens at home", s->hand[p], WM_WARDENS);
  bk_tip_line(t, "From lanes %d, towns %d, chapels %d, meadows %d", s->got[p][WM_PTS_LANE], s->got[p][WM_PTS_TOWN], s->got[p][WM_PTS_CHAPEL], s->got[p][WM_PTS_MEADOW]);
}
static void say_next(bk_tip_text *t) {
  const wm_state *s = mg_state(T.g);
  if (s->phase != WM_PHASE_PLACE || s->cur >= WM_KINDS) { t->absent = true; return; }
  int x, y, rot = T.g->pref_rot;
  if (!mg_ghost_tile(T.g, &x, &y, &rot)) rot = T.g->pref_rot;
  const wm_kind *K = &wm_kinds[s->cur];
  t->kind = "next";
  bk_tip_title(t, "The tile to lay: %s", K->name);
  say_kind_rule(s->cur, rot, t);
  bk_tip_line(t, "Every edge it touches must match; the lit squares show where it fits");
  T.face_kind = s->cur, T.face_rot = rot;
}
static void say_bag(bk_tip_text *t) {
  const wm_state *s = mg_state(T.g);
  t->kind = "bag";
  bk_tip_title(t, "%d tile%s left", wm_bag_left(s), wm_bag_left(s) == 1 ? "" : "s");
  bk_tip_line(t, "Each turn draws one; when they run out, what is unfinished scores and the game ends");
  if (s->discards) bk_tip_line(t, "%d set aside so far: they fitted nowhere", s->discards);
}

static bool describe(int thing, bk_tip_text *t, void *user);
static void face(int thing, cw_rect r, void *user) {
  bk_tip_text x;
  memset(&x, 0, sizeof x);
  describe(thing, &x, user); /* the sweep describes every thing each frame: ask again which tile this one shows */
  if (T.face_kind >= 0) view_tile_face(T.face_kind, T.face_rot, r);
}

static bool describe(int thing, bk_tip_text *t, void *user) {
  (void)user;
  const mg_game *g = T.g;
  T.face_kind = -1;
  if (!g || !g->match) { t->absent = true; return false; }
  if (thing < BK_TIP_REGION) {
    if (thing >= g->ntargets) { t->absent = true; return false; }
    int id = g->target[thing];
    switch (tg_kind(id)) {
    case TG_CELL: say_spot(tg_index(id), t); break;
    case TG_TURN: say_turn(tg_index(id), t); break;
    case TG_SEG: say_place(tg_index(id), t); break;
    case TG_HOME: say_home(t); break;
    default: say_back(t); break;
    }
  } else {
    int r = thing - BK_TIP_REGION;
    if (r < R_WARDEN0) say_tile(r - R_TILE0, t);
    else if (r < R_SEAT0) say_warden(r - R_WARDEN0, t);
    else if (r < R_NEXT) say_seat(r - R_SEAT0, t);
    else if (r == R_NEXT) say_next(t);
    else say_bag(t);
  }
  if (t->absent) return false;
  if (T.face_kind >= 0) t->face = face, t->face_aspect = 1.0f;
  return true;
}

/* the rules check (with BK_TIP_SWEEP): every kind's rules in words (kind_rule) sit in its tooltip, every way round, and
 * in every tooltip with a tile face on the table now. wealdmark.tip_rules_missing counts those without them. */
static int32_t RULES_MISSING, RULES_CHECKED;
static bool has_line(const bk_tip_text *t, const char *want) {
  for (int i = 0; i < t->nlines; i++)
    if (!strcmp(t->lines[i], want)) return true;
  return false;
}
static void rules_check(const bk_tip_text *x, int k, int rot) {
  char lines[3][112];
  int n = kind_rule(k, rot, lines);
  RULES_CHECKED++;
  for (int i = 0; i < n; i++)
    if (!has_line(x, lines[i])) { RULES_MISSING++; return; }
}
static void rules_audit(void) {
  for (int k = 0; k < WM_KINDS; k++)
    for (int rot = 0; rot < 4; rot++) {
      bk_tip_text x;
      memset(&x, 0, sizeof x);
      say_kind_rule(k, rot, &x);
      rules_check(&x, k, rot);
    }
  int n = T.g->ntargets;
  for (int th = 0; th < n + R_COUNT; th++) {
    int thing = th < n ? th : BK_TIP_REGION + (th - n);
    bk_tip_text x;
    memset(&x, 0, sizeof x);
    if (!describe(thing, &x, NULL) || T.face_kind < 0) continue;
    rules_check(&x, T.face_kind, T.face_rot);
  }
}

void tips_init(void) {
  cw_debug_i32("wealdmark.tip_rules_missing", &RULES_MISSING);
  cw_debug_i32("wealdmark.tip_rules_checked", &RULES_CHECKED);
  /* the west button turns the tile in this game: the look closer action takes the pad's Back button */
  T.tip = bk_tip_new(&(bk_tip_desc){ .describe = describe, .kinds = KINDS, .face_kinds = FACES, .look_bind = "pad:back, key:v", .radius = 36 });
}

void tips_draw(const mg_game *g, float dt) {
  if (!T.tip) return;
  T.g = g;
  if (!g->match || g->help || g->over || !cw_shell_hud_shown() || bk_hud_hidden()) { bk_tip_hide(T.tip, dt); return; }
  const wm_state *s = mg_state(g);
  const char *sw = cw_test_env("BK_TIP_SWEEP");
  if (sw && strcmp(sw, "0")) rules_audit();
  cw_vec2 sz = cw_r2d_canvas_size();
  float u = sz.y / 720.0f;
  /* the target points this frame: a tile whose box holds one gives way to it (the pointer takes the choice) */
  cw_vec2 tp[MG_MAX_TARGETS];
  int nt = g->ntargets;
  for (int i = 0; i < nt; i++) tp[i] = cw_cursors_screen(bk_select_cursors(g->sel), g->turn, i);
  for (int i = 0; i < s->nplaced; i++) {
    cw_rect r = cell_box(s->tx[i], s->ty[i], 0.08f, MG_TILE_H);
    bool busy = false;
    for (int k = 0; k < nt && !busy; k++) busy = in_rect(r, tp[k]);
    if (!busy && r.x + r.w > 0 && r.y + r.h > 0 && r.x < sz.x && r.y < sz.y) bk_tip_region(T.tip, R_TILE0 + i, r);
  }
  for (int i = 0; i < s->nwarden; i++) {
    float x, y;
    wm_seg_point(s, s->wk[i], s->ws[i], &x, &y);
    cw_vec2 foot = view_project(mg_table(x, y, MG_TILE_H)), head = view_project(mg_table(x, y, MG_TILE_H + 0.32f));
    float w = 20 * u;
    cw_rect r = { foot.x - w * 0.5f, fminf(head.y, foot.y) - 4 * u, w, fabsf(foot.y - head.y) + 8 * u };
    bool busy = false;
    for (int k = 0; k < nt && !busy; k++) busy = in_rect(r, tp[k]);
    if (!busy) bk_tip_region(T.tip, R_WARDEN0 + i, r);
  }
  /* the HUD: the plates, the next tile and the tiles left */
  for (int p = 0; p < s->players; p++) bk_tip_region(T.tip, R_SEAT0 + p, view_plate_rect(p));
  bool tile = s->phase == WM_PHASE_PLACE && s->cur < WM_KINDS;
  cw_rect nr = view_next_rect(tile);
  if (tile) {
    bk_tip_region(T.tip, R_NEXT, (cw_rect){ nr.x, nr.y, nr.w, nr.h - 46 * u });
    bk_tip_region(T.tip, R_BAG, (cw_rect){ nr.x, nr.y + nr.h - 46 * u, nr.w, 46 * u });
  } else bk_tip_region(T.tip, R_BAG, nr);
  /* the person's own plate and the prompt line stay clear */
  bool person = person_turn() && !mg_busy(g);
  if (person) {
    bk_tip_keepout(T.tip, view_plate_rect(g->turn));
    bk_tip_keepout(T.tip, (cw_rect){ sz.x * 0.5f - 600 * u, sz.y - 52 * u, 1200 * u, 42 * u });
  }
  bk_tip_draw(T.tip, g->sel, person ? g->turn : -1, dt);
}
