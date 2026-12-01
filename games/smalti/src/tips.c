/* Smalti: the tooltips (boardkit bk_tip.h). Whatever the pad cursor is on, or the pointer rests on, says in words what
 * it is: a group of glass to take, a staging row, the breakage strip, a mosaic cell, a tray, the centre, the gilded
 * roundel, a seat's plate (with its whole board drawn big) and the round.
 *
 * The inventory (TIP_KINDS):
 *   group    a colour's tiles in one tray or in the centre: the cursor's pick targets, the held group (choose it again
 *            to put it back) and every loose tile on the table as a pointer region, all with the same words
 *   row      a staging row of any seat (the place targets and a region on every board)
 *   strip    a seat's breakage strip, with what its tiles cost
 *   cell     a mosaic cell: its colour, set or not, what setting it now would score
 *   tray     a tray (its contents, or empty until the next refill)
 *   centre   the centre pool and the rule for taking from it
 *   roundel  the gilded first-player roundel
 *   seat     a seat's plate: who plays it, the score, what the round end will add; its close-up is the whole board
 *   round    the round counter at the top
 * Face kinds: seat (the board: staging rows, mosaic and strip drawn big from the table as shown). */
#include "tips.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "boardkit/bk_shell.h"
#include "cartwheel/render2d.h"
#include "cartwheel/shell.h"
#include "view.h"

static const char *const TIP_KINDS[] = { "group", "row", "strip", "cell", "tray", "centre", "roundel", "seat", "round", NULL };
static const char *const TIP_FACES[] = { "seat", NULL };

/* HUD region ids: per seat (32 each) a plate, 5 rows, the strip and 25 cells; then trays, the centre, loose tiles,
 * the roundel and the round */
enum {
  R_SEAT = 0, R_SEAT_N = 32,                       /* + seat * 32: 0 plate, 1..5 rows, 6 strip, 7..31 cells */
  R_TRAY = BK_MAX_SEATS * R_SEAT_N,                /* 128 + tray */
  R_CENTRE = R_TRAY + MS_MAX_TRAYS,                /* 137 */
  R_ROUNDEL = R_CENTRE + 1,                        /* 138 */
  R_ROUND = R_ROUNDEL + 1,                         /* 139 */
  R_LOOSE = R_ROUND + 1,                           /* 140 + i */
  R_LOOSE_N = BK_TIP_REGIONS_MAX - R_LOOSE,
};

static struct {
  const mg_game *g;
  bk_tip *tip;
  view_loose loose[R_LOOSE_N];
  int nloose;
  cw_rect round_r;
} T;

static const char *colour(int c) { return ms_colour_name[c]; }
static const char *plural(int n) { return n == 1 ? "" : "s"; }

static void source_name(int src, char *buf, int cap) {
  if (src == MS_CENTRE) snprintf(buf, (size_t)cap, "the centre");
  else snprintf(buf, (size_t)cap, "tray %d", src + 1);
}

/* a group: the colour's tiles in a source */
static void say_group(bk_tip_text *t, int src, int c) {
  const mg_game *g = T.g;
  const ms_state *s = &g->shown;
  int n = ms_source_count(s, src, c);
  char from[24];
  source_name(src, from, sizeof from);
  t->kind = "group";
  t->accent = view_glass(c);
  bool held = g->mode == UI_PLACE && !g->over && g->pick_src == src && g->pick_colour == c;
  bk_tip_title(t, "%d %s tile%s, %s", n, colour(c), plural(n), from);
  if (held) {
    bk_tip_line(t, "In hand: choose a staging row for them");
    bk_tip_line(t, "Choose this group again to put it back");
    return;
  }
  if (n == 1) bk_tip_line(t, "Take it onto one staging row of yours");
  else bk_tip_line(t, "Take all %d onto one staging row of yours", n);
  if (src == MS_CENTRE) {
    if (s->centre_marker) bk_tip_line(t, "First from the centre this round: also the roundel, -1 point");
  } else {
    int rest = 0;
    for (int k = 0; k < MS_COLOURS; k++) rest += k == c ? 0 : s->tray[src][k];
    if (rest) bk_tip_line(t, "The other %d tile%s here slide to the centre", rest, plural(rest));
  }
}

static int wall_col_of(const ms_player *pl, int row, int c) { (void)pl; return ms_wall_col(row, c); }

static void say_row(bk_tip_text *t, int seat, int row) {
  const mg_game *g = T.g;
  const ms_player *pl = &g->shown.p[seat];
  int n = pl->line_count[row], cap = row + 1;
  t->kind = "row";
  t->accent = bk_seat_color(seat);
  bk_tip_title(t, "%s's staging row %d", mg_seat_name(seat), row + 1);
  if (!n) bk_tip_line(t, "Empty: holds %d tile%s of one colour", cap, plural(cap));
  else bk_tip_line(t, "%d of %d, %s", n, cap, colour(pl->line_colour[row]));
  if (n == cap) {
    int c = pl->line_colour[row], col = wall_col_of(pl, row, c);
    bk_tip_line(t, "Full: at the round's end one %s goes into the mosaic for %d point%s", colour(c),
                ms_place_points(pl->wall, row, col), plural(ms_place_points(pl->wall, row, col)));
  } else if (n) bk_tip_line(t, "%d more %s to fill it", cap - n, colour(pl->line_colour[row]));
  char done[96] = "";
  int nd = 0;
  for (int c = 0; c < MS_COLOURS; c++)
    if (ms_wall_has(pl, row, ms_wall_col(row, c))) {
      size_t l = strlen(done);
      snprintf(done + l, sizeof done - l, "%s%s", nd++ ? ", " : "", colour(c));
    }
  if (nd) bk_tip_line(t, "Not %s: already in this mosaic row", done);
  /* the person placing: what this row would take */
  if (g->mode == UI_PLACE && !g->over && seat == g->turn) {
    int have = ms_source_count(&g->shown, g->pick_src, g->pick_colour), room = n ? cap - n : cap;
    int fit = have < room ? have : room;
    if (have - fit > 0) bk_tip_line(t, "Your %d %s: %d fit, %d break", have, colour(g->pick_colour), fit, have - fit);
    else bk_tip_line(t, "Your %d %s all fit", have, colour(g->pick_colour));
  }
}

static void say_strip(bk_tip_text *t, int seat) {
  const mg_game *g = T.g;
  const ms_player *pl = &g->shown.p[seat];
  int used = pl->floor_tiles + pl->floor_marker;
  t->kind = "strip";
  t->accent = bk_seat_color(seat);
  bk_tip_title(t, "%s's breakage strip", mg_seat_name(seat));
  bk_tip_line(t, "Tiles that do not fit land here and cost points");
  bk_tip_line(t, "Costs, slot by slot: 1, 1, 2, 2, 2, 3, 3");
  if (used) bk_tip_line(t, "%d here now%s: %d point%s at the round's end", used, pl->floor_marker ? " with the roundel" : "",
                        ms_floor_points(used), plural(-ms_floor_points(used)));
  else bk_tip_line(t, "Empty");
  if (g->mode == UI_PLACE && !g->over && seat == g->turn) {
    int have = ms_source_count(&g->shown, g->pick_src, g->pick_colour);
    bk_tip_line(t, "Drop your %d %s here: %d point%s", have, colour(g->pick_colour), ms_floor_points(used + have) - ms_floor_points(used),
                plural(ms_floor_points(used) - ms_floor_points(used + have)));
  }
}

static void say_cell(bk_tip_text *t, int seat, int row, int col) {
  const ms_player *pl = &T.g->shown.p[seat];
  int c = ms_wall_colour(row, col);
  t->kind = "cell";
  t->accent = view_glass(c);
  bool set = ms_wall_has(pl, row, col);
  bk_tip_title(t, "%s's mosaic: %s, row %d", mg_seat_name(seat), colour(c), row + 1);
  if (set) bk_tip_line(t, "Set");
  else {
    int p = ms_place_points(pl->wall, row, col);
    bk_tip_line(t, "Empty: a full row %d of %s sets it", row + 1, colour(c));
    bk_tip_line(t, "Set now it would score %d point%s", p, plural(p));
  }
  bk_tip_line(t, "A full row: +%d, a full column: +%d, all five %s: +%d", MS_BONUS_ROW, MS_BONUS_COL, colour(c), MS_BONUS_COLOUR);
}

static void say_tray(bk_tip_text *t, int tray) {
  const ms_state *s = &T.g->shown;
  t->kind = "tray";
  bk_tip_title(t, "Tray %d", tray + 1);
  char what[96] = "";
  int n = 0;
  for (int c = 0; c < MS_COLOURS; c++)
    if (s->tray[tray][c]) {
      size_t l = strlen(what);
      snprintf(what + l, sizeof what - l, "%s%d %s", n++ ? ", " : "", s->tray[tray][c], colour(c));
    }
  if (n) {
    bk_tip_line(t, "Holds %s", what);
    bk_tip_line(t, "Take one colour; the rest slides to the centre");
  } else bk_tip_line(t, "Empty: refilled with %d tiles from the bag next round", MS_TRAY_TILES);
}

static void say_centre(bk_tip_text *t) {
  const ms_state *s = &T.g->shown;
  t->kind = "centre";
  bk_tip_title(t, "The centre");
  char what[96] = "";
  int n = 0;
  for (int c = 0; c < MS_COLOURS; c++)
    if (s->centre[c]) {
      size_t l = strlen(what);
      snprintf(what + l, sizeof what - l, "%s%d %s", n++ ? ", " : "", s->centre[c], colour(c));
    }
  if (n) bk_tip_line(t, "Holds %s", what);
  else bk_tip_line(t, "Empty");
  bk_tip_line(t, "What trays leave behind; take one colour, all of it");
  if (s->centre_marker) bk_tip_line(t, "The first to take here also takes the roundel");
}

static void say_roundel(bk_tip_text *t) {
  const ms_state *s = &T.g->shown;
  t->kind = "roundel";
  bk_tip_title(t, "Gilded roundel");
  int who = -1;
  for (int p = 0; p < s->players; p++)
    if (s->p[p].floor_marker) who = p;
  if (who >= 0) bk_tip_line(t, "%s holds it: on their strip, starts the next round", mg_seat_name(who));
  else bk_tip_line(t, "In the centre: the first to take from the centre takes it");
  bk_tip_line(t, "It costs its holder a point and starts the next round");
}

static void say_seat(bk_tip_text *t, int seat) {
  const mg_game *g = T.g;
  const ms_state *s = &g->shown;
  const ms_player *pl = &s->p[seat];
  t->kind = "seat";
  t->accent = bk_seat_color(seat);
  bool turn = seat == g->turn && !g->over;
  bk_tip_title(t, "%s%s", mg_seat_name(seat), turn ? ", to play" : "");
  if (mg_seat_is_cpu(g, seat)) bk_tip_line(t, "Computer, %s", cw_shell_cpu_level_label((cw_shell_cpu_level)g->cpu_level[seat]));
  else bk_tip_line(t, "A person");
  bk_tip_line(t, "%d point%s", pl->score, plural(pl->score));
  if (!g->over) {
    int pv = ms_round_preview(s, seat);
    bk_tip_line(t, "Round end as it stands: %s%d", pv >= 0 ? "+" : "", pv);
  }
  int rows, cols, sets;
  ms_end_bonus(pl->wall, &rows, &cols, &sets);
  bk_tip_line(t, "Mosaic: %d row%s, %d column%s, %d full colour%s", rows, plural(rows), cols, plural(cols), sets, plural(sets));
  t->face = tips_board_face;
  t->face_aspect = LY_BOARD_W / LY_BOARD_H;
}

static bool describe(int thing, bk_tip_text *t, void *user) {
  (void)user;
  const mg_game *g = T.g;
  if (!g || !g->match) return false;
  if (thing < BK_TIP_REGION) {
    if (thing >= g->ntargets) { t->absent = true; return false; }
    const mg_target *tg = &g->target[thing];
    if (g->mode == UI_PICK || tg->line < 0) say_group(t, tg->src, tg->colour);
    else if (tg->line == MS_FLOOR) say_strip(t, g->turn);
    else say_row(t, g->turn, tg->line);
    return true;
  }
  int id = thing - BK_TIP_REGION;
  if (id < R_TRAY) {
    int seat = id / R_SEAT_N, k = id % R_SEAT_N;
    if (seat >= g->players) { t->absent = true; return false; }
    if (k == 0) say_seat(t, seat);
    else if (k <= MS_SIZE) say_row(t, seat, k - 1);
    else if (k == 6) say_strip(t, seat);
    else say_cell(t, seat, (k - 7) / MS_SIZE, (k - 7) % MS_SIZE);
    return true;
  }
  if (id < R_CENTRE) { say_tray(t, id - R_TRAY); return true; }
  if (id == R_CENTRE) { say_centre(t); return true; }
  if (id == R_ROUNDEL) { say_roundel(t); return true; }
  if (id == R_ROUND) {
    t->kind = "round";
    bk_tip_title(t, "Round %d", g->shown.round > 0 ? g->shown.round : 1);
    bk_tip_line(t, "A round ends when the trays and the centre are empty");
    bk_tip_line(t, "The game ends after a round in which a mosaic row is finished");
    return true;
  }
  int i = id - R_LOOSE;
  if (i < T.nloose) { say_group(t, T.loose[i].src, T.loose[i].colour); return true; }
  t->absent = true;
  return false;
}

/* the whole board, drawn big: the staging stairs, the mosaic and the strip, as on the table */
void tips_board_face(int thing, cw_rect r, void *user) {
  (void)user;
  const mg_game *g = T.g;
  int seat = (thing - BK_TIP_REGION) / R_SEAT_N;
  if (seat < 0 || seat >= g->players) seat = 0;
  const ms_player *pl = &g->shown.p[seat];
  float u = r.w / LY_BOARD_W;
  cw_r2d_round_rect(r, u * 0.25f, 6, cw_hex(0xe9dcc2ff));
  cw_r2d_round_rect_lines(r, u * 0.25f, u * 0.08f, 6, bk_seat_color(seat));
  float tile = LY_TILE * u, in = (1 - LY_TILE) * 0.5f * u;
#define CELL(px, pz) ((cw_rect){ r.x + (px) * u + in, r.y + (pz) * u + in, tile, tile })
  for (int row = 0; row < MS_SIZE; row++) {
    /* the staging row: k from the right */
    for (int k = 0; k <= row; k++) {
      cw_rect c = CELL(LY_MARGIN + 4 - k, LY_MARGIN + row);
      cw_r2d_round_rect(c, u * 0.08f, 4, cw_hex(0xcdbb9aff));
      if (k < pl->line_count[row]) cw_r2d_round_rect(c, u * 0.08f, 4, view_glass(pl->line_colour[row]));
    }
    for (int col = 0; col < MS_SIZE; col++) {
      cw_rect c = CELL(LY_MARGIN + 5 + LY_GAP + col, LY_MARGIN + row);
      cw_color gc = view_glass(ms_wall_colour(row, col));
      if (ms_wall_has(pl, row, col)) cw_r2d_round_rect(c, u * 0.08f, 4, gc);
      else {
        cw_r2d_round_rect(c, u * 0.08f, 4, cw_rgba(gc.r * 0.22f + 0.7f, gc.g * 0.22f + 0.66f, gc.b * 0.22f + 0.58f, 1));
        cw_r2d_round_rect_lines(c, u * 0.08f, u * 0.04f, 4, cw_rgba(gc.r * 0.7f, gc.g * 0.7f, gc.b * 0.7f, 1));
      }
    }
  }
  int used = pl->floor_tiles + pl->floor_marker;
  for (int i = 0; i < MS_FLOOR_SLOTS; i++) {
    cw_rect c = CELL(LY_MARGIN + i * LY_STRIP_STEP, LY_STRIP_Y);
    cw_r2d_round_rect(c, u * 0.08f, 4, cw_hex(0xb9a07eff));
    if (i < used) cw_r2d_round_rect(c, u * 0.08f, 4, i == 0 && pl->floor_marker ? cw_hex(0xd8b04aff) : cw_hex(0x6d5c49ff));
  }
#undef CELL
}

/* the projected bounding rectangle of a few table points, each grown by half a cell */
static cw_rect project_box(const ly_point *p, int n, float half, float y) {
  float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
  for (int i = 0; i < n; i++)
    for (int cx = -1; cx <= 1; cx += 2)
      for (int cz = -1; cz <= 1; cz += 2) {
        cw_vec2 q = view_project((t3_vec3){ p[i].x + cx * half, y, p[i].z + cz * half });
        x0 = fminf(x0, q.x), y0 = fminf(y0, q.y), x1 = fmaxf(x1, q.x), y1 = fmaxf(y1, q.y);
      }
  return (cw_rect){ x0, y0, x1 - x0, y1 - y0 };
}

void tips_init(const mg_game *g) {
  T.g = g;
  T.tip = bk_tip_new(&(bk_tip_desc){ .describe = describe, .kinds = TIP_KINDS, .face_kinds = TIP_FACES });
}

void tips_frame(const mg_game *g, float dt) {
  T.g = g;
  if (g->help || g->over) { bk_tip_hide(T.tip, dt); return; }
  const ly_table *ly = view_layout();
  const float top = VIEW_BOARD_TOP;
  for (int s = 0; s < g->players; s++) {
    int base = R_SEAT + s * R_SEAT_N;
    for (int row = 0; row < MS_SIZE; row++)
      for (int col = 0; col < MS_SIZE; col++) {
        ly_point c = ly_wall_cell(ly, s, row, col);
        bk_tip_region(T.tip, base + 7 + row * MS_SIZE + col, project_box(&c, 1, 0.5f, top));
      }
    for (int row = 0; row < MS_SIZE; row++) {
      ly_point c[MS_SIZE];
      for (int k = 0; k <= row; k++) c[k] = ly_line_cell(ly, s, row, k);
      bk_tip_region(T.tip, base + 1 + row, project_box(c, row + 1, 0.5f, top));
    }
    ly_point f[MS_FLOOR_SLOTS];
    for (int i = 0; i < MS_FLOOR_SLOTS; i++) f[i] = ly_floor_cell(ly, s, i);
    bk_tip_region(T.tip, base + 6, project_box(f, MS_FLOOR_SLOTS, 0.5f, top));
    bk_tip_region(T.tip, base, view_plate(s));
  }
  for (int k = 0; k < ly->trays; k++) bk_tip_region(T.tip, R_TRAY + k, project_box(&ly->tray[k], 1, LY_TRAY_R, VIEW_TRAY_TOP));
  {
    ly_point a = { ly->pool.x - ly->pool_w * 0.5f, ly->pool.z - ly->pool_h * 0.5f }, b = { ly->pool.x + ly->pool_w * 0.5f, ly->pool.z + ly->pool_h * 0.5f };
    ly_point c[2] = { a, b };
    bk_tip_region(T.tip, R_CENTRE, project_box(c, 2, 0, VIEW_POOL_TOP));
  }
  T.nloose = view_loose_tiles(T.loose, R_LOOSE_N);
  for (int i = 0; i < T.nloose; i++) {
    ly_point p = { T.loose[i].pos.x, T.loose[i].pos.z };
    bk_tip_region(T.tip, R_LOOSE + i, project_box(&p, 1, LY_TILE * 0.5f, T.loose[i].pos.y + LY_TILE_H));
  }
  t3_vec3 m = view_marker();
  ly_point mp = { m.x, m.z };
  bk_tip_region(T.tip, R_ROUNDEL, project_box(&mp, 1, 0.45f, m.y + 0.1f));
  cw_vec2 sz = cw_r2d_canvas_size();
  float u = sz.y / 720.0f;
  bk_tip_region(T.tip, R_ROUND, (cw_rect){ sz.x * 0.5f - 60 * u, 4 * u, 120 * u, 30 * u });
  /* keep the box off the prompt line, and off the trays and the centre while a colour is being picked (the other choices) */
  bk_tip_keepout(T.tip, (cw_rect){ 0, sz.y - 60 * u, sz.x, 60 * u });
  if (g->mode == UI_PICK && bk_tip_focus(T.tip) >= 0 && bk_tip_focus(T.tip) < BK_TIP_REGION) { /* the pad on a group */
    ly_point c[MS_MAX_TRAYS + 2];
    int n = 0;
    for (int k = 0; k < ly->trays; k++) c[n++] = ly->tray[k];
    c[n++] = (ly_point){ ly->pool.x - ly->pool_w * 0.5f + LY_TRAY_R, ly->pool.z + ly->pool_h * 0.5f - LY_TRAY_R };
    c[n++] = (ly_point){ ly->pool.x + ly->pool_w * 0.5f - LY_TRAY_R, ly->pool.z - ly->pool_h * 0.5f + LY_TRAY_R };
    bk_tip_keepout(T.tip, project_box(c, n, LY_TRAY_R, VIEW_TRAY_TOP));
  }
  bool person = !mg_seat_is_cpu(g, g->turn) && !mg_busy(g);
  if (person) bk_tip_keepout(T.tip, view_plate(g->turn));
  bk_tip_draw(T.tip, g->sel, person ? g->turn : -1, dt);
}
