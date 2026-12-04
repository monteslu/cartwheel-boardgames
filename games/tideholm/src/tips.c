/* Tideholm tooltips (boardkit/bk_tip.h): everything on the island and in the HUD in words, whatever the pad cursor is
 * on or the pointer rests on.
 *
 * The inventory (kinds):
 *   land     a land hex: what it yields, on which number and how often, the corsair if it is there
 *   token    a land's number token: the number, how often it is rolled, the land it calls (its face, close up)
 *   harbour  a harbour: its trade, who may use it (the corners it serves) (its face, close up)
 *   corner   an empty corner offered for a hamlet: the lands around it, what a hamlet there costs and yields
 *   side     an empty side offered for a path: what a path costs and does
 *   path     a built path: whose, the owner's longest run
 *   hamlet   a built hamlet: whose, the lands it collects from, what a town there costs
 *   town     a built town: whose, the lands it collects from (two cards each)
 *   corsair  the corsair's ship: the land it blocks and how it moves
 *   option   a plaque on the dock (roll, end the turn, trade, the trade table's cards, answers, picks, the island's
 *            map): what choosing it does and costs (its face, close up)
 *   seat     a seat's panel: who plays it, points, cards, buildings
 *   card     a kind of card in a seat's open hand: how many, what it builds, the seat's trade rate (its face, close up)
 *   chart    a kind of chart a seat holds: what playing it does (its face, close up)
 *   points   a seat's points: where they come from
 *   run      a seat's longest run of paths (Longest Path)
 *   fleet    a seat's Privateers played (Largest Fleet)
 * and on a sea map (the inventory then adds these, bk_tip_set_kinds):
 *   sea      a sea cell: what may lie on its sides, the pirate if it is there, the ships round it
 *   ship     a built ship: whose, its line, whether it may sail now and why not
 *   berth    an empty side offered for a ship: what a ship costs and joins
 *   pirate   the pirate's ship: the sea it blocks and how it moves and robs
 * A land on a sea map also tells its island: whose home it is and the island bonus in words. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "boardkit/bk_card.h"
#include "boardkit/bk_tip.h"
#include "cartwheel/debug.h"
#include "cartwheel/ui.h"
#include "view_internal.h"

static const char *const KINDS[] = { "land", "token", "harbour", "corner", "side", "path", "hamlet", "town", "corsair",
                                     "option", "seat", "card", "chart", "points", "run", "fleet", NULL };
static const char *const SEA_KINDS[] = { "land", "token", "harbour", "corner", "side", "path", "hamlet", "town", "corsair",
                                         "option", "seat", "card", "chart", "points", "run", "fleet", "sea", "ship", "berth", "pirate", NULL };
static const char *const FACES[] = { "token", "harbour", "option", "card", "chart", NULL };

/* HUD regions: fixed blocks, then the island's buildings and paths in the order they are found each frame */
enum {
  R_LAND0 = 0, /* every cell on the board: a land, or a sea on a sea map */
  R_TOKEN0 = R_LAND0 + TH_CELLS,
  R_HARB0 = R_TOKEN0 + TH_CELLS,
  R_CORSAIR = R_HARB0 + TH_HARBOURS,
  R_PIRATE,
  R_SEAT0,
  R_SEAT_FIELDS = 14, /* the panel, five cards, five charts, the points, the run, the fleet */
  R_PIECE0 = R_SEAT0 + TH_MAX_PLAYERS * R_SEAT_FIELDS,
  R_COUNT = BK_TIP_REGIONS_MAX,
};
_Static_assert(R_PIECE0 + 4 * (TH_PATHS + TH_SHIPS + TH_HAMLETS + TH_TOWNS) <= R_COUNT, "tideholm: too many tooltip regions"); /* every piece at most */

static bk_tip *TIP;
static int PIECE[R_COUNT - R_PIECE0]; /* a piece region: a corner, 1000 + a path's side or 2000 + a ship's side */
static int NPIECE;

static const char *const LEVELS[3] = { "Computer, Easy", "Computer, Normal", "Computer, Hard" };
static const char *const RES_USE[TH_RES] = {
  "paths and hamlets", "paths and hamlets", "hamlets and charts", "hamlets, towns and charts", "towns and charts",
};
static int32_t RULES_CHECKED, RULES_MISSING;

static bool sea_now(void) { return TV.g && TV.g->match && th_sea_map(th_game_state(TV.g)); }
void th_shown_chart_rule(int k, char *buf, size_t cap) {
  const char *drop = cw_test_env("TIDEHOLM_TIP_RULES_DROP");
  if (drop && !strcmp(drop, TH_CHART_NAMES[k])) { buf[0] = 0; return; }
  th_chart_rule(k, sea_now(), buf, cap);
}
/* the island bonus as shown (TIDEHOLM_TIP_RULES_DROP=bonus empties it: a control) */
static void shown_bonus_rule(int map, char *buf, size_t cap) {
  const char *drop = cw_test_env("TIDEHOLM_TIP_RULES_DROP");
  if (drop && !strcmp(drop, "bonus")) { buf[0] = 0; return; }
  th_bonus_rule(map, buf, cap);
}
/* an island's name: the home island (a map that starts there), else where it lies on the board and how big */
static void isle_name(const th_state *s, int isle, char *buf, size_t cap) {
  if (TH_MAP_DEFS[s->map].home_only && isle == 0) { snprintf(buf, cap, "the home island"); return; }
  float sx = 0, sz = 0;
  int n = 0;
  for (int c = 0; c < TH_CELLS; c++) {
    if (s->isle[c] != isle) continue;
    float x, z;
    th_cell_xz(c, &x, &z);
    sx += x, sz += z, n++;
  }
  static const char *const DIR[8] = { "east", "south-east", "south", "south-west", "west", "north-west", "north", "north-east" };
  float a = atan2f(sz / (float)(n ? n : 1), sx / (float)(n ? n : 1));
  int d = (int)lroundf(a / ((float)M_PI / 4));
  d = ((d % 8) + 8) % 8;
  snprintf(buf, cap, "the %s %s (%d land%s)", DIR[d], n >= 5 ? "island" : "isle", n, n == 1 ? "" : "s");
}
/* the island lines of a land on a sea map: which island, whose home, the bonus rule */
static void island_lines(const th_state *s, int c, bk_tip_text *t) {
  if (!th_sea_map(s)) return;
  int isle = s->isle[c];
  if (isle < 0) { bk_tip_line(t, "A waste of dunes between two coasts: on no island"); return; }
  char name[64], who[96];
  isle_name(s, isle, name, sizeof name);
  size_t n = 0;
  who[0] = 0;
  for (int p = 0; p < s->players; p++)
    if ((s->p[p].home >> isle) & 1) n += (size_t)snprintf(who + n, sizeof who - n, "%s%s", n ? ", " : "", TH_SEAT_NAMES[p]);
  if (n) bk_tip_line(t, "On %s: home to %s", name, who);
  else bk_tip_line(t, "On %s: nobody's home island", name);
  char rule[160];
  shown_bonus_rule(s->map, rule, sizeof rule);
  if (rule[0]) bk_tip_line(t, "%s", rule);
}

void th_choice_words(const th_state *s, int seat, bk_move m, char *l1, char *l2, size_t cap);
void th_lands_words(const th_state *s, int v, char *buf, size_t cap);
void th_icon_chart(int k, float cx, float cy, float r);
cw_rect th_hud_panel_rect(int seat);
cw_rect th_hud_setup_title_rect(void);

static int turn_seat(void) { return TV.g->match && !bk_match_over(TV.g->match) ? bk_match_turn(TV.g->match) : -1; }
static cw_color seat_rgb(int p) { return cw_hex((TH_SEAT_RGB[p] << 8) | 0xff); }
static cw_vec2 screen(t3_vec3 p) {
  cw_vec2 sz = cw_r2d_canvas_size();
  return cw_camera3d_world_to_screen(TV.cam, (cw_rect){ 0, 0, sz.x, sz.y }, p, NULL);
}
/* a flat square of the table (half extent h) on the canvas: its bounding box */
static cw_rect box_of(t3_vec3 c, float h) {
  cw_vec2 a = screen((t3_vec3){ c.x - h, c.y, c.z - h }), b = screen((t3_vec3){ c.x + h, c.y, c.z + h });
  cw_vec2 d = screen((t3_vec3){ c.x - h, c.y, c.z + h }), e = screen((t3_vec3){ c.x + h, c.y, c.z - h });
  float x0 = fminf(fminf(a.x, b.x), fminf(d.x, e.x)), x1 = fmaxf(fmaxf(a.x, b.x), fmaxf(d.x, e.x));
  float y0 = fminf(fminf(a.y, b.y), fminf(d.y, e.y)), y1 = fmaxf(fmaxf(a.y, b.y), fmaxf(d.y, e.y));
  return cw_rect_make(x0, y0, x1 - x0, y1 - y0);
}
static void harbour_at(const th_state *s, int h, float *x, float *z) {
  const th_geo *G = th_geometry();
  int e = s->harbour_edge[h], c0 = G->e_cell[e][0], land = th_land(s, c0) ? c0 : G->e_cell[e][1];
  float cx, cz, mx, mz, yaw;
  th_cell_xz(land, &cx, &cz);
  th_edge_xz(e, &mx, &mz, &yaw);
  float dx = mx - cx, dz = mz - cz, l = sqrtf(dx * dx + dz * dz);
  *x = mx + dx / l * 0.72f, *z = mz + dz / l * 0.72f;
}
/* the chart kinds a seat holds, in the panel's order (as hud.c draws them) */
static cw_vec2 chart_point(const th_state *s, int p, int kind, bool *held) {
  cw_rect r = th_hud_panel_rect(p);
  float u = r.h, v = fminf(u, r.w * 0.488f), cx = r.x + v * 0.25f;
  *held = false;
  for (int k = 0; k < TH_CHARTS; k++) {
    if (!s->p[p].charts[k]) continue;
    if (k == kind) { *held = true; return cw_v2(cx, r.y + u * 0.83f); }
    cx += v * 0.42f;
  }
  return cw_v2(0, 0);
}

/* ── faces drawn big: a hand's card, a chart ── */
static void card_face(int thing, cw_rect r) {
  int f = thing - BK_TIP_REGION - R_SEAT0, field = f % R_SEAT_FIELDS;
  cw_r2d_round_rect(r, r.w * 0.08f, 8, cw_hex(0xf3ead6ff));
  cw_r2d_round_rect_lines(r, r.w * 0.08f, r.w * 0.025f, 8, cw_hex(0x8a6a44ff));
  float cx = r.x + r.w * 0.5f, cy = r.y + r.h * 0.42f, rad = fminf(r.w, r.h) * 0.3f;
  const char *name;
  if (field >= 1 && field <= TH_RES) th_icon_res(field - 1, cx, cy, rad), name = TH_RES_NAMES[field - 1];
  else th_icon_chart(field - 1 - TH_RES, cx, cy, rad), name = TH_CHART_NAMES[field - 1 - TH_RES];
  cw_font f2 = cw_ui_font_sans();
  cw_text_style st = { .size = r.h * 0.13f, .color = cw_hex(0x2a2018ff), .fixed_size = true };
  float w = cw_font_measure(f2, name, &st).width;
  if (w > r.w * 0.9f) st.size *= r.w * 0.9f / w, w = cw_font_measure(f2, name, &st).width;
  cw_r2d_text(f2, name, cw_v2(cx - w * 0.5f, r.y + r.h * 0.76f), &st);
}
static void face_tip(int thing, cw_rect r, void *user) { (void)user, card_face(thing, r); }

/* ── words ── */
static void owner_line(const th_state *s, int p, bk_tip_text *t) {
  const th_player *pl = &s->p[p];
  bk_tip_line(t, "%s: %d points, %d cards, %d hamlets, %d towns", TH_SEAT_NAMES[p], th_points(s, p), th_cards(s, p), TH_HAMLETS - pl->hamlets_left,
              TH_TOWNS - pl->towns_left);
}
static void choice_lines(const th_state *s, bk_move m, bk_tip_text *t) {
  int me = turn_seat();
  if (me < 0 || m == BK_MOVE_NONE) return;
  char l1[256], l2[256];
  th_choice_words(s, me, m, l1, l2, sizeof l1);
  const char *ls[2] = { l1, l2 };
  for (int j = 0; j < 2; j++) { /* the choice's words, less any line the box already says */
    bool dup = !ls[j][0];
    for (int i = 0; i < t->nlines && !dup; i++) dup = !strncmp(t->lines[i], ls[j], sizeof t->lines[i] - 1);
    if (!dup) bk_tip_line(t, "%s", ls[j]);
  }
}
static void say_land(const th_state *s, int c, bk_tip_text *t, bk_move m) {
  int k = s->terrain[c];
  t->kind = "land";
  if (k == TH_T_DUNES) {
    bk_tip_title(t, "Dunes");
    bk_tip_line(t, "Yields nothing; the corsair starts here");
  } else {
    bk_tip_title(t, "%s", TH_TERRAIN_NAMES[k]);
    bk_tip_line(t, "Yields %s on a roll of %d (%d chances in 36)", TH_RES_NAMES[k - 1], s->number[c], th_pips(s->number[c]));
    if (!th_sea_map(s)) bk_tip_line(t, "A card to each hamlet on its corners, two to each town");
  }
  island_lines(s, c, t);
  if (s->corsair == c) bk_tip_line(t, "The corsair is here: it yields nothing until the corsair sails on");
  choice_lines(s, m, t);
}
static void say_token(const th_state *s, int c, bk_tip_text *t) {
  int n = s->number[c];
  t->kind = "token";
  bk_tip_title(t, "Number %d", n);
  bk_tip_line(t, "Rolled %d times in 36 on two dice%s", th_pips(n), n == 6 || n == 8 ? ": among the likeliest" : "");
  bk_tip_line(t, "When it is rolled, this %s yields %s", TH_TERRAIN_NAMES[s->terrain[c]], TH_RES_NAMES[s->terrain[c] - 1]);
  if (s->corsair == c) bk_tip_line(t, "Blocked by the corsair for now");
  bk_tip_card(t, TH_FACE_NUM0 + n);
  t->face_aspect = 1;
}
static void say_harbour(const th_state *s, int h, bk_tip_text *t) {
  const th_geo *G = th_geometry();
  int k = s->harbour_kind[h], e = s->harbour_edge[h];
  t->kind = "harbour";
  if (k == 1) {
    bk_tip_title(t, "Harbour, %d for 1", TH_HARBOUR_ANY);
  } else {
    bk_tip_title(t, "%s harbour, %d for 1", TH_RES_NAMES[k - 2], TH_HARBOUR_ONE);
  }
  char rule[112];
  th_harbour_rule(k, rule, sizeof rule);
  bk_tip_line(t, "%s", rule);
  bk_tip_line(t, "For whoever has a hamlet or town on one of the two corners its piers reach (the mooring posts)");
  char who[96];
  size_t n = 0;
  who[0] = 0;
  for (int i = 0; i < 2; i++) {
    int v = G->e_v[e][i];
    if (s->vbuild[v]) n += (size_t)snprintf(who + n, sizeof who - n, "%s%s", n ? " and " : "", TH_SEAT_NAMES[s->vowner[v]]);
  }
  bk_tip_line(t, n ? "Used by %s" : "Nobody has built there yet", who);
  bk_tip_line(t, "Without a harbour, the bank takes %d of a kind for one", TH_BANK_RATIO);
  bk_tip_card(t, TH_FACE_HARBOUR0 + k);
  t->face_aspect = 1;
}
static void say_corner(const th_state *s, int v, bk_tip_text *t, bk_move m) {
  char lands[160];
  th_lands_words(s, v, lands, sizeof lands);
  int b = s->vbuild[v];
  if (b) {
    int o = s->vowner[v];
    t->kind = b == TH_B_TOWN ? "town" : "hamlet";
    t->accent = seat_rgb(o);
    bk_tip_title(t, "%s's %s", TH_SEAT_NAMES[o], b == TH_B_TOWN ? "town" : "hamlet");
    bk_tip_line(t, b == TH_B_TOWN ? "2 points; two cards from each land around it when its number is rolled"
                                  : "1 point; a card from each land around it when its number is rolled");
    bk_tip_line(t, "Lands: %s", lands[0] ? lands : "none that yield");
    if (b == TH_B_HAMLET) bk_tip_line(t, "Its owner may raise it to a town: 2 salt and 3 basalt");
  } else {
    t->kind = "corner";
    bk_tip_title(t, "A corner for a hamlet");
    bk_tip_line(t, "Lands: %s", lands[0] ? lands : "none that yield");
    bk_tip_line(t, "A hamlet costs timber, clay, kelp and salt; never next to another building");
  }
  choice_lines(s, m, t);
}
static void say_side(const th_state *s, int e, bk_tip_text *t, bk_move m) {
  int o = s->eowner[e];
  if (o >= 0) {
    t->kind = "path";
    t->accent = seat_rgb(o);
    bk_tip_title(t, "%s's path", TH_SEAT_NAMES[o]);
    bk_tip_line(t, "Hamlets are built at the ends of a player's own paths");
    bk_tip_line(t, "%s's longest run%s: %d%s", TH_SEAT_NAMES[o], th_sea_map(s) ? " of paths and ships" : "", s->p[o].path_len, s->longest == o ? " (Longest Path, 2 points)" : "");
  } else {
    t->kind = "side";
    bk_tip_title(t, "A side for a path");
    bk_tip_line(t, "A path costs timber and clay; it must join your own path, hamlet or town");
  }
  choice_lines(s, m, t);
}
static void say_corsair(const th_state *s, bk_tip_text *t) {
  int c = s->corsair, k = s->terrain[c];
  t->kind = "corsair";
  bk_tip_title(t, "The corsair");
  if (k == TH_T_DUNES) bk_tip_line(t, "Anchored off the dunes, which yield nothing anyway");
  else bk_tip_line(t, "Blocks this %s: its %d yields nothing while the corsair is here", TH_TERRAIN_NAMES[k], s->number[c]);
  bk_tip_line(t, "A roll of 7 or a Privateer sails it to another land, and its sailor takes a card from a player there");
}
static void ships_round(const th_state *s, int c, char *buf, size_t cap) {
  const th_geo *G = th_geometry();
  int n[TH_MAX_PLAYERS] = { 0 };
  for (int i = 0; i < 6; i++) {
    int e = G->cell_e[c][i];
    if (s->eowner[e] >= 0 && s->ship[e]) n[s->eowner[e]]++;
  }
  size_t o = 0;
  buf[0] = 0;
  for (int p = 0; p < s->players; p++)
    if (n[p]) o += (size_t)snprintf(buf + o, cap - o, "%s%s %d", o ? ", " : "", TH_SEAT_NAMES[p], n[p]);
}
static void say_sea(const th_state *s, int c, bk_tip_text *t, bk_move m) {
  t->kind = "sea";
  bk_tip_title(t, s->pirate == c ? "Open sea, the pirate's" : "Open sea");
  char cost[64], round[96];
  snprintf(cost, sizeof cost, "%d %s and %d %s", TH_COST_SHIP[TH_R_TIMBER], TH_RES_NAMES[TH_R_TIMBER], TH_COST_SHIP[TH_R_KELP], TH_RES_NAMES[TH_R_KELP]);
  bk_tip_line(t, "Ships lie on its sides (%s each), joined to their owner's hamlet, town or ship", cost);
  if (s->pirate == c) bk_tip_line(t, "The pirate is here: no ship is built on its sides, or sails to or from them");
  ships_round(s, c, round, sizeof round);
  bk_tip_line(t, round[0] ? "Ships on its sides: %s" : "No ships on its sides yet%s", round);
  choice_lines(s, m, t);
}
static void say_ship(const th_state *s, int e, bk_tip_text *t, bk_move m) {
  int o = s->eowner[e];
  t->kind = "ship";
  t->accent = seat_rgb(o);
  bk_tip_title(t, "%s's ship", TH_SEAT_NAMES[o]);
  bk_tip_line(t, "A link in %s's shipping line; a run of paths and ships of %d%s", TH_SEAT_NAMES[o], s->p[o].path_len,
              s->longest == o ? " (Longest Path, 2 points)" : "");
  const th_geo *G = th_geometry();
  bool pirate = s->pirate >= 0 && (G->e_cell[e][0] == s->pirate || G->e_cell[e][1] == s->pirate);
  if (th_ship_movable(s, o, e)) bk_tip_line(t, "At the open end of its line: once a turn it may sail to any place a new ship could go");
  else if (s->ship[e] == 2) bk_tip_line(t, "Built this turn: it may sail from the next turn");
  else if (pirate) bk_tip_line(t, "Beside the pirate: it cannot sail away while the pirate stays");
  else bk_tip_line(t, "Not at an open end of its line (a building or another ship at each end): it stays");
  choice_lines(s, m, t);
}
static void say_berth(const th_state *s, int e, bk_tip_text *t, bk_move m) {
  (void)e;
  t->kind = "berth";
  bk_tip_title(t, "A place for a ship");
  char cost[64];
  snprintf(cost, sizeof cost, "%d %s and %d %s", TH_COST_SHIP[TH_R_TIMBER], TH_RES_NAMES[TH_R_TIMBER], TH_COST_SHIP[TH_R_KELP], TH_RES_NAMES[TH_R_KELP]);
  bk_tip_line(t, "A ship costs %s; it joins your hamlet, town or ship (a path only at your own building)", cost);
  choice_lines(s, m, t);
}
static void say_pirate(const th_state *s, bk_tip_text *t) {
  t->kind = "pirate";
  bk_tip_title(t, "The pirate");
  char round[96];
  ships_round(s, s->pirate, round, sizeof round);
  bk_tip_line(t, "Blocks this sea: no ship is built on its sides, or sails to or from them, while it stays");
  bk_tip_line(t, "A 7 or a Privateer may sail it to another sea; its sailor then robs a player with a ship there");
  bk_tip_line(t, round[0] ? "Ships beside it now: %s" : "No ships beside it now%s", round);
}
static void say_option(const th_state *s, int target, bk_move m, bk_tip_text *t) {
  t->kind = "option";
  bk_tip_title(t, "Choice");
  if (th_mv_kind(m) == TH_UI_MAP || TV.g->setup_open) {
    int a = th_mv_a(m);
    if (TH_MAP_DEFS[a].sea) {
      bk_tip_title(t, "%s, a sea map", TH_MAP_DEFS[a].name);
      bk_tip_line(t, "Play on %s", TH_MAP_DEFS[a].blurb);
      bk_tip_line(t, "Ships, sailing and the pirate; %d points to win", TH_MAP_DEFS[a].win);
      char rule[160];
      th_bonus_rule(a, rule, sizeof rule);
      bk_tip_line(t, "%s", rule);
    } else {
      bk_tip_title(t, "%s island", TH_MAP_DEFS[a].name);
      bk_tip_line(t, "Play on %s", TH_MAP_DEFS[a].blurb);
      bk_tip_line(t, "Lands, numbers and harbours are dealt anew each game; 6 and 8 never touch");
    }
  } else {
    choice_lines(s, m, t);
    if (t->nlines) { /* "Name: what it does": the name heads the box */
      char first[112];
      snprintf(first, sizeof first, "%s", t->lines[0]);
      char *colon = strchr(first, ':');
      if (colon && colon - first < 48 && colon[1] == ' ' && colon[2]) {
        *colon = 0;
        bk_tip_title(t, "%s", first);
        char rest[112];
        snprintf(rest, sizeof rest, "%c%s", (colon[2] >= 'a' && colon[2] <= 'z') ? colon[2] - 32 : colon[2], colon + 3);
        snprintf(t->lines[0], sizeof t->lines[0], "%s", rest);
      } else if (strlen(first) < 48) bk_tip_title(t, "%s", first);
    }
    if (!TV.g->ton[target]) bk_tip_line(t, "Not open now");
  }
  bk_tip_card(t, th_option_face(s, m));
  t->face_aspect = 1.62f / 0.7f;
}
static void say_seat(const th_state *s, int p, int field, bk_tip_text *t) {
  const th_player *pl = &s->p[p];
  const char *name = TH_SEAT_NAMES[p];
  t->accent = seat_rgb(p);
  if (field == 0) {
    const bk_seat *st = &TV.g->seat[p];
    t->kind = "seat";
    bk_tip_title(t, "%s%s, %d points", name, turn_seat() == p ? " (to play)" : "", th_points(s, p));
    bk_tip_line(t, "%s", st->kind == BK_SEAT_CPU ? LEVELS[st->level] : "A person");
    owner_line(s, p, t);
    bk_tip_line(t, "Every card and chart a player holds is shown face up");
  } else if (field <= TH_RES) {
    int k = field - 1;
    t->kind = "card";
    bk_tip_title(t, "%s's %s: %d", name, TH_RES_NAMES[k], pl->res[k]);
    bk_tip_line(t, "%s builds %s", TH_RES_NAMES[k], RES_USE[k]);
    bk_tip_line(t, "%s trades %d %s for any one card at the bank", name, th_ratio(s, p, k), TH_RES_NAMES[k]);
    t->face = face_tip;
  } else if (field <= TH_RES + TH_CHARTS) {
    int k = field - 1 - TH_RES;
    t->kind = "chart";
    bk_tip_title(t, "%s's %s chart%s: %d", name, TH_CHART_NAMES[k], pl->charts[k] == 1 ? "" : "s", pl->charts[k]);
    char rule[160];
    th_shown_chart_rule(k, rule, sizeof rule);
    bk_tip_line(t, "%s", rule);
    if (k != TH_C_LANDMARK) {
      bk_tip_line(t, "One chart a turn, never one drawn this turn");
      if (pl->fresh[k]) bk_tip_line(t, "%d drawn this turn: playable next turn", pl->fresh[k]);
    }
    t->face = face_tip;
  } else if (field == TH_RES + TH_CHARTS + 1) {
    t->kind = "points";
    bk_tip_title(t, "%s's points: %d of %d", name, th_points(s, p), th_win(s));
    bk_tip_line(t, th_sea_map(s) ? "Hamlets 1 each, towns 2, Landmarks 1, Longest Path 2, Largest Fleet 2, island bonus"
                                 : "Hamlets 1 each, towns 2, Landmarks 1, Longest Path 2, Largest Fleet 2");
    if (th_sea_map(s)) bk_tip_line(t, "Island bonus: %d (new islands settled: %d)", pl->bonus, __builtin_popcount(pl->isles));
    bk_tip_line(t, "%d hamlets, %d towns, %d Landmarks%s%s", TH_HAMLETS - pl->hamlets_left, TH_TOWNS - pl->towns_left, pl->charts[TH_C_LANDMARK],
                s->longest == p ? ", Longest Path" : "", s->fleet == p ? ", Largest Fleet" : "");
  } else if (field == TH_RES + TH_CHARTS + 2) {
    t->kind = "run";
    bk_tip_title(t, th_sea_map(s) ? "%s's longest run of paths and ships: %d" : "%s's longest run of paths: %d", name, pl->path_len);
    bk_tip_line(t, "The longest unbroken run of 5 or more takes Longest Path (2 points)");
    if (th_sea_map(s)) bk_tip_line(t, "Paths and ships count together; a path and a ship join only at the owner's hamlet or town");
    bk_tip_line(t, s->longest == p ? "%s holds Longest Path" : s->longest >= 0 ? "%s holds Longest Path" : "Nobody holds it yet",
                TH_SEAT_NAMES[s->longest >= 0 ? s->longest : p]);
  } else {
    t->kind = "fleet";
    bk_tip_title(t, "%s's fleet: %d Privateers played", name, pl->played_privateers);
    bk_tip_line(t, "The most Privateers played, 3 or more, takes Largest Fleet (2 points)");
    bk_tip_line(t, s->fleet >= 0 ? "%s holds Largest Fleet" : "Nobody holds it yet", TH_SEAT_NAMES[s->fleet >= 0 ? s->fleet : p]);
  }
}

static bool describe(int thing, bk_tip_text *t, void *user) {
  (void)user;
  if (!TV.g->match) { t->absent = true; return false; }
  const th_state *s = th_game_state(TV.g);
  if (thing < BK_TIP_REGION) {
    if (thing >= TH_TARGETS || TV.g->tmove[thing] == BK_MOVE_NONE) { t->absent = true; return false; }
    bk_move m = TV.g->tmove[thing];
    if (thing < TH_T_VERT0) {
      if (th_sea(s, thing - TH_T_CELL0)) say_sea(s, thing - TH_T_CELL0, t, m);
      else say_land(s, thing - TH_T_CELL0, t, m);
    } else if (thing < TH_T_EDGE0) say_corner(s, thing - TH_T_VERT0, t, m);
    else if (thing < TH_T_SHIP0) say_side(s, thing - TH_T_EDGE0, t, m);
    else if (thing < TH_T_OPT0) {
      int e = thing - TH_T_SHIP0;
      if (th_mv_kind(m) == TH_UI_SAIL) say_ship(s, e, t, m);
      else say_berth(s, e, t, m);
    } else say_option(s, thing, m, t);
    return true;
  }
  int r = thing - BK_TIP_REGION;
  if (r < R_TOKEN0) {
    if (th_sea(s, r - R_LAND0)) say_sea(s, r - R_LAND0, t, BK_MOVE_NONE);
    else say_land(s, r - R_LAND0, t, BK_MOVE_NONE);
  }
  else if (r < R_HARB0) say_token(s, r - R_TOKEN0, t);
  else if (r < R_CORSAIR) say_harbour(s, r - R_HARB0, t);
  else if (r == R_CORSAIR) say_corsair(s, t);
  else if (r == R_PIRATE) say_pirate(s, t);
  else if (r < R_PIECE0) say_seat(s, (r - R_SEAT0) / R_SEAT_FIELDS, (r - R_SEAT0) % R_SEAT_FIELDS, t);
  else {
    if (r - R_PIECE0 >= NPIECE) { t->absent = true; return false; }
    int pc = PIECE[r - R_PIECE0];
    if (pc >= 2000) say_ship(s, pc - 2000, t, BK_MOVE_NONE);
    else if (pc >= 1000) say_side(s, pc - 1000, t, BK_MOVE_NONE);
    else say_corner(s, pc, t, BK_MOVE_NONE);
  }
  return true;
}

/* the rules in words: every chart's tooltip (in a hand) and its play plaque, and every harbour's tooltip, carry the
 * rule the rules play it by (th_chart_rule, th_harbour_rule), not just a name and a face */
static bool has_words(const bk_tip_text *t, const char *want) {
  if (!want[0]) return false;
  if (strstr(t->title, want)) return true;
  for (int i = 0; i < t->nlines; i++)
    if (strstr(t->lines[i], want)) return true;
  return false;
}
static void rules_check(const th_state *s) {
  RULES_CHECKED = RULES_MISSING = 0;
  char want[160];
  for (int k = 0; k < TH_CHARTS; k++) {
    th_chart_rule(k, th_sea_map(s), want, sizeof want);
    bk_tip_text t;
    memset(&t, 0, sizeof t);
    describe(BK_TIP_REGION + R_SEAT0 + 1 + TH_RES + k, &t, NULL); /* the first seat's chart of this kind */
    RULES_CHECKED++, RULES_MISSING += !has_words(&t, want);
    char l1[256], l2[256];
    th_choice_words(s, s->turn, th_mv(TH_MV_PLAY, k, 0), l1, l2, sizeof l1);
    RULES_CHECKED++, RULES_MISSING += !(strstr(l1, want) && want[0]);
  }
  for (int h = 0; h < TH_HARBOURS; h++) {
    th_harbour_rule(s->harbour_kind[h], want, sizeof want);
    bk_tip_text t;
    memset(&t, 0, sizeof t);
    describe(BK_TIP_REGION + R_HARB0 + h, &t, NULL);
    RULES_CHECKED++, RULES_MISSING += !has_words(&t, want);
  }
  if (th_sea_map(s)) /* every land on an island says the island bonus in the map's own words */
    for (int c = 0; c < TH_CELLS; c++) {
      if (!th_land(s, c) || s->isle[c] < 0) continue;
      th_bonus_rule(s->map, want, sizeof want);
      bk_tip_text t;
      memset(&t, 0, sizeof t);
      describe(BK_TIP_REGION + R_LAND0 + c, &t, NULL);
      RULES_CHECKED++, RULES_MISSING += !has_words(&t, want);
    }
}

void th_tips_init(void) {
  cw_debug_i32("th.tip_rules_checked", &RULES_CHECKED);
  cw_debug_i32("th.tip_rules_missing", &RULES_MISSING);
  TIP = bk_tip_new(&(bk_tip_desc){ .describe = describe, .kinds = KINDS, .face_kinds = FACES, .radius = 30 });
}

void th_tips_map(bool sea) {
  if (TIP) bk_tip_set_kinds(TIP, sea ? SEA_KINDS : KINDS);
}

void th_tips_draw(float dt, bool covered) {
  if (!TIP) return;
  if (!TV.g->match) { bk_tip_hide(TIP, dt); return; }
  const th_state *s = th_game_state(TV.g);
  cw_vec2 sz = cw_r2d_canvas_size();
  int turn = turn_seat();
  bool person = turn >= 0 && !th_game_is_cpu(TV.g, turn);
  if (TV.g->setup_open) { /* the setup card: its two plaques only */
    int p = 0;
    while (p < s->players && th_game_is_cpu(TV.g, p)) p++;
    bk_tip_keepout(TIP, cw_rect_make(0, sz.y * 0.865f, sz.x, sz.y * 0.135f));
    bk_tip_avoid(TIP, th_hud_setup_title_rect()); /* the card's title and the seats' panels stay readable */
    for (int q = 0; q < s->players; q++) bk_tip_avoid(TIP, th_hud_panel_rect(q));
    bk_tip_draw(TIP, TV.g->sel, p, dt);
    return;
  }
  if (cw_test_env("BK_TIP_SWEEP")) rules_check(s);
  if (covered) { bk_tip_hide(TIP, dt); return; }
  const th_geo *G = th_geometry();
  /* the island: lands, then their tokens, the harbours, the paths, the buildings and the corsair (the later wins
   * under the pointer: a piece on a land is told rather than the land) */
  for (int c = 0; c < TH_CELLS; c++) {
    if (!th_land(s, c) && !(th_sea_map(s) && th_sea(s, c))) continue;
    float x, z;
    th_cell_xz(c, &x, &z);
    bk_tip_region(TIP, R_LAND0 + c, box_of((t3_vec3){ x, th_land(s, c) ? 0.1f : 0.03f, z }, 0.84f)); /* half the spacing: no gap between cells */
  }
  for (int c = 0; c < TH_CELLS; c++) {
    if (!th_land(s, c) || !s->number[c]) continue;
    float x, z;
    th_cell_xz(c, &x, &z);
    bk_tip_region(TIP, R_TOKEN0 + c, box_of((t3_vec3){ x, 0.2f, z }, 0.22f));
  }
  for (int h = 0; h < TH_HARBOURS; h++) {
    float x, z;
    harbour_at(s, h, &x, &z);
    bk_tip_region(TIP, R_HARB0 + h, box_of((t3_vec3){ x, 0.15f, z }, 0.32f));
  }
  NPIECE = 0;
  for (int e = 0; e < G->ne; e++) {
    if (s->eowner[e] < 0) continue;
    float x, z, yaw;
    th_edge_xz(e, &x, &z, &yaw);
    if (s->ship[e]) {
      th_ship_xz(s, e, &x, &z, &yaw);
      PIECE[NPIECE] = 2000 + e;
      bk_tip_region(TIP, R_PIECE0 + NPIECE++, box_of((t3_vec3){ x, 0.15f, z }, 0.17f));
      continue;
    }
    PIECE[NPIECE] = 1000 + e;
    bk_tip_region(TIP, R_PIECE0 + NPIECE++, box_of((t3_vec3){ x, 0.15f, z }, 0.11f));
  }
  for (int v = 0; v < G->nv; v++) {
    if (!s->vbuild[v]) continue;
    float x, z;
    th_vert_xz(v, &x, &z);
    PIECE[NPIECE] = v;
    bk_tip_region(TIP, R_PIECE0 + NPIECE++, box_of((t3_vec3){ x, 0.25f, z }, 0.17f));
  }
  if (cw_node_valid(TV.corsair)) bk_tip_region(TIP, R_CORSAIR, box_of(cw_node3d_position(TV.corsair), 0.2f));
  if (s->pirate >= 0 && cw_node_valid(TV.pirate)) bk_tip_region(TIP, R_PIRATE, box_of(cw_node3d_position(TV.pirate), 0.3f));
  /* the HUD: each seat's panel, then its parts */
  for (int p = 0; p < s->players; p++) {
    cw_rect r = th_hud_panel_rect(p);
    float u = r.h, v = fminf(u, r.w * 0.488f);
    int base = R_SEAT0 + p * R_SEAT_FIELDS;
    bk_tip_region(TIP, base, r);
    for (int k = 0; k < TH_RES; k++) {
      cw_vec2 c = th_hud_res_point(p, k);
      bk_tip_region(TIP, base + 1 + k, cw_rect_make(c.x - r.w * 0.0445f, c.y - u * 0.15f, r.w * 0.17f, u * 0.3f));
    }
    for (int k = 0; k < TH_CHARTS; k++) {
      bool held;
      cw_vec2 c = chart_point(s, p, k, &held);
      if (held) bk_tip_region(TIP, base + 1 + TH_RES + k, cw_rect_make(c.x - v * 0.12f, c.y - v * 0.13f, v * 0.38f, v * 0.26f));
    }
    cw_vec2 vp = th_hud_vp_point(p);
    bk_tip_region(TIP, base + 1 + TH_RES + TH_CHARTS, cw_rect_make(vp.x - u * 0.45f, r.y, r.x + r.w - (vp.x - u * 0.45f), u * 0.34f));
    float bx = r.x + r.w - v * 0.98f, cy = r.y + u * 0.83f;
    bk_tip_region(TIP, base + 2 + TH_RES + TH_CHARTS, cw_rect_make(bx - v * 0.14f, cy - v * 0.14f, v * 0.46f, v * 0.28f));
    bk_tip_region(TIP, base + 3 + TH_RES + TH_CHARTS, cw_rect_make(bx + v * 0.34f, cy - v * 0.14f, v * 0.5f, v * 0.28f));
  }
  if (person) bk_tip_keepout(TIP, th_hud_panel_rect(turn));
  bk_tip_keepout(TIP, cw_rect_make(0, sz.y * 0.865f, sz.x, sz.y * 0.135f)); /* the band: the choice in words and the prompt */
  for (int p = 0; p < s->players; p++) /* every other seat's panel: the box covers the island before another seat's words */
    if (!(person && p == turn)) bk_tip_avoid(TIP, th_hud_panel_rect(p));
  bk_tip_draw(TIP, TV.g->sel, person ? turn : -1, dt);
}
