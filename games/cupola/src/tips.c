/* Cupola tooltips (boardkit/bk_tip.h): whatever the pad cursor is on or the pointer rests on, in words.
 *
 * The inventory (kinds):
 *   space    a space of the terrace (the 25 cursor targets): its tower's level or its cupola, who stands there, what
 *            building or stepping there does, a climb that would win next turn, and what a confirm does there now
 *   builder  a builder (the pointer over its figure): whose, the level it stands on, how it may step, a win it threatens
 *   plate    a choice plate in front of the terrace (Skip, Level, Cupola, Build first) and its name over it
 *   seat     a seat's panel at the top: the side, who plays it, its builders' levels, whether it is out
 *   gift     a seat's gift (on its panel, and the panel of the seat to move at the bottom right): what it lets its
 *            holder do; its emblem is the close-up
 * Face kinds: gift (its emblem drawn big). The towers and builders are models on the table, not faces. */
#include "tips.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "art.h"
#include "boardkit/bk_tip.h"
#include "cartwheel/debug.h"
#include "cartwheel/pick3d.h"
#include "cartwheel/shell.h"
#include "cartwheel/ui.h"

static const char *const KINDS[] = { "space", "builder", "plate", "seat", "gift", NULL };
static const char *const FACES[] = { "gift", NULL };

/* HUD regions (ids) */
enum {
  R_BUILDER0 = 0,                                  /* side * 2 + builder */
  R_SEAT0 = R_BUILDER0 + 2 * CU_MAX_SIDES,
  R_SEATGIFT0 = R_SEAT0 + CU_MAX_SEATS,
  R_GIFTPANEL = R_SEATGIFT0 + CU_MAX_SEATS,
  R_LABEL0 = R_GIFTPANEL + 1,                      /* T_SKIP.. */
  R_COUNT = R_LABEL0 + (T_TARGETS - T_SKIP),
};
_Static_assert(R_COUNT <= BK_TIP_REGIONS_MAX, "cupola: too many tooltip regions");

static bk_tip *TIP;
static const cg_game *G;
static void face(int thing, cw_rect r, void *user);

/* The rule words check: a gift's tooltip (and so its close look) carries the gift's rule in words from the rules' own
 * data (cu_gift_text). Every describe checks it: cu.tip_rule_missing counts the gifts whose words lack it,
 * cu.tip_rule_kinds is 1 once a gift was checked. Control: CUPOLA_TIP_DROP_RULE=<gift name> empties that gift's rule
 * words, which must be counted. */
static int32_t RULE_MISSING, RULE_KINDS;
static void rule_check(const bk_tip_text *t, const char *text) {
  bool ok = false;
  for (int i = 0; i < t->nlines; i++) ok |= text[0] && strstr(t->lines[i], text) != NULL;
  RULE_KINDS |= 1;
  if (!ok) RULE_MISSING++;
}

/* a seat's name: its side, numbered in teams */
static void seat_name(const cu_state *s, int seat, char *buf, size_t cap) {
  int side = cu_side_of(s, seat);
  if (s->players == 4) snprintf(buf, cap, "%s %d", cg_side_name(side), seat / 2 + 1);
  else snprintf(buf, cap, "%s", cg_side_name(side));
}
static const char *level_words(int h) {
  static const char *const W[] = { "the ground", "level 1", "level 2", "level 3" };
  return h >= 0 && h <= 3 ? W[h] : "a cupola";
}
/* a builder of another side than `side`, on level 2, next to cell c (it could step up onto a level 3 there) */
static int climber_next_to(const cu_state *s, int c, int side) {
  for (int sd = 0; sd < s->nsides; sd++) {
    if (sd == side || !(s->alive >> sd & 1)) continue;
    for (int b = 0; b < 2; b++) {
      int at = s->at[sd][b];
      if (at >= 0 && s->h[at] == 2 && cu_adjacent(at, c)) return sd;
    }
  }
  return -1;
}

/* what a confirm on target t does now, for the seat to move */
static bool op_words(const cu_state *s, int t, char *buf, size_t cap) {
  if (!s || cu_terminal(s) || G->op[t] == OP_NONE) return false;
  bk_move m = G->opmove[t];
  switch (G->op[t]) {
  case OP_PICK: snprintf(buf, cap, "choose this builder to step it"); return true;
  case OP_FIRST: snprintf(buf, cap, "build first, then step (the step may not go up)"); return true;
  case OP_CAP: snprintf(buf, cap, "build here: a level or a cupola"); return true;
  default: break;
  }
  int to = cu_mto(m), from = cu_mfrom(m);
  switch (cu_mk(m)) {
  case CU_MK_PLACE: snprintf(buf, cap, "set a builder here"); return true;
  case CU_MK_MOVE: {
    int d = s->h[to] - s->h[from];
    if (s->h[from] == 2 && s->h[to] == 3) snprintf(buf, cap, "step up onto level 3 and win");
    else if (cu_builder_at(s, to, NULL) >= 0) snprintf(buf, cap, cu_turn_gift(s) == CU_TIDE ? "step here and swap places with the rival" : "step here and push the rival on");
    else if (d < -1 && cu_turn_gift(s) == CU_DIVER) snprintf(buf, cap, "dive down here and win");
    else if (d > 0) snprintf(buf, cap, "step up here, to level %d", s->h[to]);
    else if (d < 0) snprintf(buf, cap, "step down here, to %s", level_words(s->h[to]));
    else snprintf(buf, cap, "step across here, on %s", level_words(s->h[to]));
    return true;
  }
  case CU_MK_BUILD:
  case CU_MK_PREBUILD:
    if (s->h[to] == 3) snprintf(buf, cap, "build here: a cupola caps the tower");
    else snprintf(buf, cap, "build here: the tower rises to level %d", s->h[to] + 1);
    return true;
  case CU_MK_DOME: snprintf(buf, cap, "cap this space with a cupola"); return true;
  case CU_MK_SKIP: snprintf(buf, cap, "skip the extra step or build"); return true;
  }
  return false;
}

static void now_line(const cu_state *s, int t, bk_tip_text *x) {
  char w[96], who[24];
  if (!op_words(s, t, w, sizeof w)) return;
  seat_name(s, s->seat, who, sizeof who);
  bk_tip_line(x, "Now %s may %s", who, w);
}

static void say_space(const cu_state *s, int c, bk_tip_text *x, bool builder_title) {
  int h = s->h[c], side = -1, b = cu_builder_at(s, c, &side);
  x->kind = builder_title ? "builder" : "space";
  if (builder_title) {
    char who[24];
    x->accent = cupola_side_color(side);
    bk_tip_title(x, s->players == 4 ? "Team %s's builder" : "%s's builder", cg_side_name(side));
    bk_tip_line(x, "Stands on %s", level_words(h));
    bk_tip_line(x, "Steps one space any way: up one level at most, down any number");
    for (int p = 0; p < s->players; p++)
      if (cu_side_of(s, p) == side) seat_name(s, p, who, sizeof who), bk_tip_line(x, "Moved by %s (%s)", who, G->level[p] >= 0 ? "the computer" : "a person");
    if (h == 2) {
      bool threat = false;
      for (int d = 0; d < CU_CELLS; d++) threat |= cu_adjacent(c, d) && s->h[d] == 3 && cu_builder_at(s, d, NULL) < 0;
      if (threat) bk_tip_line(x, "A level 3 tower is next to it: it could step up and win");
    }
    now_line(s, c, x);
    (void)b;
    return;
  }
  if (h == CU_DOME) {
    bk_tip_title(x, "Capped tower");
    bk_tip_line(x, "A cupola on level %d: nobody may stand or build here again", s->under[c]);
  } else if (h == 0) {
    bk_tip_title(x, "Open ground");
    bk_tip_line(x, "Build here to start a tower at level 1");
  } else {
    bk_tip_title(x, "Tower, level %d", h);
    if (h == 3) bk_tip_line(x, "Step up onto it from level 2 and win; building here caps it with a cupola");
    else bk_tip_line(x, "Build here and it rises to level %d", h + 1);
  }
  if (b >= 0) {
    x->accent = cupola_side_color(side);
    bk_tip_line(x, "%s's builder stands here", cg_side_name(side));
  } else if (h == 3) {
    int sd = climber_next_to(s, c, -1);
    if (sd >= 0) bk_tip_line(x, "%s has a builder on level 2 next to it: a step up here wins", cg_side_name(sd));
  }
  now_line(s, c, x);
}

static void say_plate(const cu_state *s, int t, bk_tip_text *x) {
  x->kind = "plate";
  switch (t) {
  case T_SKIP:
    bk_tip_title(x, "Skip");
    bk_tip_line(x, "Leave out the second step or the second build the gift allows");
    break;
  case T_BLOCK:
    bk_tip_title(x, "Level");
    bk_tip_line(x, "Build a level on the chosen space, as usual");
    break;
  case T_DOME:
    bk_tip_title(x, "Cupola");
    bk_tip_line(x, "Cap the chosen space with a cupola now, whatever its level (Reef)");
    bk_tip_line(x, "Nobody may stand there afterwards");
    break;
  default:
    bk_tip_title(x, "Build first");
    bk_tip_line(x, "Build next to the chosen builder before it steps (Rigger)");
    bk_tip_line(x, "Its step after that may not go up");
    break;
  }
  now_line(s, t, x);
}

static void say_gift(const cu_state *s, int seat, bk_tip_text *x) {
  int gg = s->gift[seat];
  char who[24];
  seat_name(s, seat, who, sizeof who);
  x->kind = "gift";
  x->accent = cupola_side_color(cu_side_of(s, seat));
  bk_tip_title(x, "%s: %s's gift", cu_gift_name(gg), who);
  const char *drop = cw_test_env("CUPOLA_TIP_DROP_RULE");
  bk_tip_line(x, "%s", drop && !strcmp(drop, cu_gift_name(gg)) ? "" : cu_gift_text(gg));
  rule_check(x, cu_gift_text(gg));
  bk_tip_line(x, "It bends the rule only on %s's own turn", who);
  if (gg == CU_SIROCCO && s->blocker == seat && s->up_blocked) bk_tip_line(x, "In force now: rivals may not step up until %s's next turn", who);
  x->face = face;
  x->face_aspect = 1;
}

static void say_seat(const cu_state *s, int seat, bk_tip_text *x) {
  int side = cu_side_of(s, seat);
  char who[24];
  seat_name(s, seat, who, sizeof who);
  x->kind = "seat";
  x->accent = cupola_side_color(side);
  bk_tip_title(x, "%s%s", who, !cu_terminal(s) && s->seat == seat ? ", to play" : "");
  if (G->level[seat] >= 0) bk_tip_line(x, "Played by the computer, %s", G->level[seat] == 0 ? "Easy" : G->level[seat] == 1 ? "Normal" : "Hard");
  else bk_tip_line(x, "Played by a person");
  if (s->players == 4) bk_tip_line(x, "Shares the %s builders with %s %d", cg_side_name(side), cg_side_name(side), 2 - seat / 2);
  if (!(s->alive >> side & 1)) bk_tip_line(x, "Out: it could not step and build when its turn came");
  else {
    int a = s->at[side][0], b = s->at[side][1];
    if (a < 0 && b < 0) bk_tip_line(x, "Its builders are not on the terrace yet");
    else if (a >= 0 && b >= 0 && s->h[a] == s->h[b]) bk_tip_line(x, "Both builders on %s", level_words(s->h[a]));
    else if (a >= 0 && b >= 0) bk_tip_line(x, "One builder on %s, the other on %s", level_words(s->h[a]), level_words(s->h[b]));
    else bk_tip_line(x, "One builder on %s, one still to set", level_words(s->h[a >= 0 ? a : b]));
  }
  if (G->gifts && s->gift[seat]) bk_tip_line(x, "Gift: %s, %s", cu_gift_name(s->gift[seat]), cu_gift_text(s->gift[seat]));
  if (s->up_blocked >> side & 1) bk_tip_line(x, "May not step up this turn (a rival's Sirocco)");
}

static bool describe(int thing, bk_tip_text *x, void *user) {
  (void)user;
  const cu_state *s = G ? cg_state(G) : NULL;
  if (!s) { x->absent = true; return false; }
  if (thing < BK_TIP_REGION) {
    if (thing < CU_CELLS) { say_space(s, thing, x, false); return true; }
    if (thing < T_TARGETS && G->op[thing] != OP_NONE) { say_plate(s, thing, x); return true; }
    x->absent = true; /* a plate not offered now is not on the table */
    return false;
  }
  int r = thing - BK_TIP_REGION;
  if (r < R_SEAT0) {
    int sd = (r - R_BUILDER0) / 2, b = (r - R_BUILDER0) % 2, c = sd < s->nsides ? s->at[sd][b] : -1;
    if (c < 0) { x->absent = true; return false; }
    say_space(s, c, x, true);
    return true;
  }
  if (r < R_SEATGIFT0) { if (r - R_SEAT0 >= s->players) { x->absent = true; return false; } say_seat(s, r - R_SEAT0, x); return true; }
  if (r < R_GIFTPANEL) {
    int seat = r - R_SEATGIFT0;
    if (seat >= s->players || !G->gifts || !s->gift[seat]) { x->absent = true; return false; }
    say_gift(s, seat, x);
    return true;
  }
  if (r == R_GIFTPANEL) {
    if (!G->gifts || !s->gift[s->seat]) { x->absent = true; return false; }
    say_gift(s, s->seat, x);
    return true;
  }
  int t = T_SKIP + (r - R_LABEL0);
  if (t < T_TARGETS && G->op[t] != OP_NONE) { say_plate(s, t, x); return true; }
  x->absent = true;
  return false;
}

/* a gift's emblem, big */
static void face(int thing, cw_rect r, void *user) {
  (void)user;
  const cu_state *s = cg_state(G);
  if (!s) return;
  int r0 = thing - BK_TIP_REGION;
  int seat = r0 == R_GIFTPANEL ? s->seat : r0 - R_SEATGIFT0;
  if (seat < 0 || seat >= s->players) return;
  cw_r2d_round_rect(r, r.w * 0.08f, 8, cw_rgba(0.06f, 0.08f, 0.11f, 1));
  float sq = fminf(r.w, r.h);
  cupola_gift_icon(s->gift[seat], cw_v2(r.x + r.w * 0.5f, r.y + r.h * 0.5f), sq * 0.42f);
}

void cu_tips_init(const cg_game *g) {
  G = g;
  /* north is the rules and the shoulders page the choices here; west is free: the kit's default look button */
  cw_debug_i32("cu.tip_rule_missing", &RULE_MISSING);
  cw_debug_i32("cu.tip_rule_kinds", &RULE_KINDS);
  TIP = bk_tip_new(&(bk_tip_desc){ .describe = describe, .kinds = KINDS, .face_kinds = FACES, .radius = 40, .user = NULL });
}

void cu_tips_draw(const cg_game *g, float dt, bool covered) {
  if (!TIP) return;
  G = g;
  const cu_state *s = cg_state(g);
  if (covered || !s || cw_shell_screen_now() != CW_SHELL_PLAY) { bk_tip_hide(TIP, dt); return; } /* (the pause menu covers it too) */
  cw_view3d view;
  if (cw_canvas_views3d(cupola_tree(), &view, 1) == 1) {
    /* the builders: a box about each figure (feet to head) */
    for (int sd = 0; sd < s->nsides; sd++)
      for (int b = 0; b < 2; b++) {
        int c = s->at[sd][b];
        if (c < 0) continue;
        float y = s->h[c] == CU_DOME ? ART_LEVEL_Y[s->under[c]] + 0.36f : ART_LEVEL_Y[s->h[c] > 3 ? 3 : s->h[c]];
        float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
        for (int j = 0; j < 8; j++) {
          t3_vec3 p = { (float)(c % CU_N) - 2.0f + (j & 1 ? 0.2f : -0.2f), y + (j & 2 ? 0.74f : 0.25f), (float)(c / CU_N) - 2.0f + (j & 4 ? 0.2f : -0.2f) };
          cw_vec2 q = cw_camera3d_world_to_screen(view.camera, view.rect, p, NULL);
          x0 = fminf(x0, q.x), y0 = fminf(y0, q.y), x1 = fmaxf(x1, q.x), y1 = fmaxf(y1, q.y);
        }
        bk_tip_region(TIP, R_BUILDER0 + sd * 2 + b, cw_rect_make(x0, y0, x1 - x0, y1 - y0));
      }
  }
  for (int t = T_SKIP; t < T_TARGETS; t++) {
    cw_rect lr = cupola_plate_label_rect(t);
    if (lr.w > 0 && g->op[t] != OP_NONE) bk_tip_region(TIP, R_LABEL0 + (t - T_SKIP), lr);
  }
  /* the seat panels, then the gift on each (it wins under the pointer), then the gift panel of the seat to move */
  for (int p = 0; p < s->players; p++) {
    cw_rect r = cupola_seat_rect(p);
    bk_tip_region(TIP, R_SEAT0 + p, r);
    if (g->gifts && s->gift[p]) bk_tip_region(TIP, R_SEATGIFT0 + p, cw_rect_make(r.x + r.h * 0.7f, r.y + r.h * 0.48f, r.w - r.h * 0.85f, r.h * 0.5f));
  }
  cw_rect gp = cupola_gift_panel_rect();
  if (gp.w > 0) bk_tip_region(TIP, R_GIFTPANEL, gp);
  bool person = !cg_seat_cpu(g, s->seat);
  cw_vec2 sz = cw_r2d_canvas_size();
  float u = sz.y / 720.0f;
  if (person) bk_tip_keepout(TIP, cupola_seat_rect(s->seat));
  bk_tip_keepout(TIP, cw_rect_make(sz.x * 0.5f - 560 * u, sz.y - 52 * u, 1120 * u, 44 * u)); /* the prompt line */
  /* the line saying what happens now, under the panels, and every other seat's panel: covered only when nothing else will */
  cw_rect cap = cupola_caption_rect();
  if (cap.w > 0) bk_tip_avoid(TIP, cap);
  for (int p = 0; p < s->players; p++)
    if (!(person && p == s->seat)) bk_tip_avoid(TIP, cupola_seat_rect(p));
  bk_tip_draw(TIP, g->sel, person ? s->seat : -1, dt);
}
