/* Bottleworks tooltips (bk_tip.h): whatever a person's cursor is on, or the pointer rests on, in words beside it.
 *
 * The inventory (TIP_KINDS):
 *   tile    a factory tile: in the market, on top of a supply column, in a works' bay, kept beside a works (its face
 *           big: bottles, stores, power, crew)
 *   bay     an empty bay of a works: a floor bay, a paid bay, the desk bay, the saver bay
 *   order   an order tile: drawn for bids, or held at a works' corner (its face big: number and discount)
 *   option  an option plate: a bid, drop out, keep, done, temps, a run plan, add no more
 *   column  a supply column's name plate: how many left, the cheapest
 *   crew    a works' crew: the free line and the canteen
 *   power   the power price: the lamps on the table and the line in the band at the foot
 *   round   the round, in the band at the foot
 *   seat    a seat's panel across the top
 * Every table thing is also a HUD region projected each frame, so the pointer reaches it whatever is legal now; a
 * target and the region on the same thing give the same words (thing_words). */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "boardkit/bk_tip.h"
#include "view.h"

static const char *const TIP_KINDS[] = { "tile", "bay", "order", "option", "column", "crew", "power", "round", "seat", NULL };
static const char *const TIP_FACES[] = { "tile", "order", NULL };

/* what a thing is: a table thing or a HUD thing (the same for a target and a region) */
enum { TH_NONE, TH_MARKET, TH_COLUMN_TOP, TH_BAY, TH_KEPT, TH_ORDER_DRAWN, TH_ORDER_HELD, TH_OPTION, TH_PLATE, TH_CREW, TH_CANTEEN, TH_GAUGE, TH_POWER, TH_ROUND, TH_SEAT };
typedef struct thing { int8_t what, seat, a; } thing;

static struct {
  bk_tip *tip;
  thing region[BK_TIP_REGIONS_MAX]; /* this frame's regions */
  int nregions;
} T;

static const char *seat_name(int p) { return p >= 0 && p < BW_MAX_P ? BW_SEAT_NAMES[p] : "?"; }
static cw_color seat_col(int p) { return cw_hex((BW_SEAT_RGB[p] << 8) | 0xff); }
static void cap(char *s) { if (s[0] >= 'a' && s[0] <= 'z') s[0] = (char)(s[0] - 32); }

/* the target a thing is on now (a move is offered there), -1 none */
static int target_of(thing th) {
  const bw_game *g = BV.g;
  const bw_state *s = bw_game_state(g);
  int t = -1;
  switch (th.what) {
  case TH_MARKET: t = LY_T_MKT0 + th.a; break;
  case TH_COLUMN_TOP: t = LY_T_COL0 + th.a; break;
  case TH_BAY: t = th.seat == s->cur ? LY_T_BAY0 + th.a : -1; break;
  case TH_KEPT: t = th.seat == s->cur ? LY_T_KEPT0 + th.a : -1; break;
  case TH_ORDER_DRAWN: t = LY_T_ORDER0 + th.a; break;
  case TH_OPTION: t = LY_T_OPT0 + th.a; break;
  default: return -1;
  }
  return t >= 0 && g->tmove[t] != BK_MOVE_NONE ? t : -1;
}

static void tile_words(int tile, bk_tip_text *t) {
  const bw_tile_def *d = &BW_TILE[tile];
  char title[64], lines[4][96];
  snprintf(title, sizeof title, "%s%s", bw_kind_name(d->kind), d->flags & BW_TF_START ? " (starting)" : "");
  cap(title);
  t->kind = "tile";
  t->accent = cw_hex((BW_KIND_RGB[d->kind] << 8) | 0xff);
  bk_tip_title(t, "%s", title);
  char item[16];
  snprintf(item, sizeof item, "tile%d", tile);
  bool drop = bk_tip_rule_dropped(item); /* the rules check's control */
  bw_tile_lines(d, lines);
  for (int i = 0; i < 4 && lines[i][0] && !drop; i++) bk_tip_line(t, "%s", lines[i]);
  if (d->flags & BW_TF_SPARE && !drop) bk_tip_line(t, "A spare tile (the white dot): in the first round's market");
  bk_tip_card(t, tile);
}

static void order_words(int n, bk_tip_text *t) {
  t->kind = "order";
  bk_tip_title(t, "Order tile %d", n);
  char item[16];
  snprintf(item, sizeof item, "order%d", n);
  int d = bw_discount(n);
  if (!bk_tip_rule_dropped(item)) {
    bk_tip_line(t, "Lower numbers act first in the market, building and the shift");
    if (d) bk_tip_line(t, "%d cash off every tile bought and every temp hired", d);
    else bk_tip_line(t, "No discount");
  }
  bk_tip_card(t, BW_FACE_ORD0 + n);
}

/* the rules check (BK_TIP_RULES=1): every factory tile and order tile says its rule, every number from the rules' data */
static void rules_check(void) {
  bk_tip_rules_reset();
  char item[16], need[48];
  for (int i = 0; i < BW_NTILE; i++) {
    const bw_tile_def *d = &BW_TILE[i];
    bk_tip_text t;
    memset(&t, 0, sizeof t);
    tile_words(i, &t);
    snprintf(item, sizeof item, "tile%d", i);
    if (d->store) snprintf(need, sizeof need, "%d crate", d->store), bk_tip_rule_expect(&t, item, need);
    if (d->bottle) snprintf(need, sizeof need, "%d batch", d->bottle), bk_tip_rule_expect(&t, item, need);
    if (d->kind == BW_SAVER) snprintf(need, sizeof need, "saves %d power", d->power), bk_tip_rule_expect(&t, item, need), bk_tip_rule_expect(&t, item, "saver bay");
    else if (d->kind != BW_RACK) snprintf(need, sizeof need, "draws %d power", d->power), bk_tip_rule_expect(&t, item, need);
    if (d->kind == BW_RACK) bk_tip_rule_expect(&t, item, "no crew no power");
    if (d->kind == BW_BOTTLER) snprintf(need, sizeof need, "needs %d crew", d->crew), bk_tip_rule_expect(&t, item, need);
    if (d->kind == BW_CREWBOT) snprintf(need, sizeof need, "work of %d crew", d->crew), bk_tip_rule_expect(&t, item, need);
    if (d->kind == BW_DESK) snprintf(need, sizeof need, "%d fewer crew", d->crew), bk_tip_rule_expect(&t, item, need), bk_tip_rule_expect(&t, item, "desk bay");
    if (d->kind == BW_ARM || d->kind == BW_CREWBOT) bk_tip_rule_expect(&t, item, "one robot per running bottler");
    if (d->flags & BW_TF_SPARE) bk_tip_rule_expect(&t, item, "spare");
  }
  for (int n = 1; n <= BW_ORDER_TILES; n++) {
    bk_tip_text t;
    memset(&t, 0, sizeof t);
    order_words(n, &t);
    snprintf(item, sizeof item, "order%d", n);
    bk_tip_rule_expect(&t, item, "lower numbers act first");
    if (bw_discount(n)) snprintf(need, sizeof need, "%d cash off every tile every temp", bw_discount(n)), bk_tip_rule_expect(&t, item, need);
    else bk_tip_rule_expect(&t, item, "no discount");
  }
}

/* the words for a thing (a target's or a region's) */
static bool thing_words(thing th, bk_tip_text *t) {
  const bw_game *g = BV.g;
  const bw_state *s = bw_game_state(g);
  int p = th.seat, a = th.a;
  switch (th.what) {
  case TH_MARKET: {
    if (a >= s->nmarket) { t->absent = true; return false; }
    int tile = s->market[a];
    tile_words(tile, t);
    int c = s->cur >= 0 && s->cur < s->players ? s->cur : 0;
    int price = bw_price(s, c, tile);
    if (price != BW_TILE[tile].cost) bk_tip_line(t, "In the market: costs %d cash (%d less for %s)", price, BW_TILE[tile].cost - price, seat_name(c));
    else bk_tip_line(t, "In the market: costs %d cash", price);
    break;
  }
  case TH_COLUMN_TOP: {
    int tile = bw_column_top(s, a);
    if (tile < 0) { t->absent = true; return false; }
    tile_words(tile, t);
    int n = bw_column_count(s, a);
    bk_tip_line(t, "Top of the %s supply, %d left: costs %d cash", bw_kind_name(a), n, BW_TILE[tile].cost);
    break;
  }
  case TH_BAY: {
    int tile = s->p[p].bay[a];
    if (tile >= 0) {
      tile_words(tile, t);
      bool runs = s->p[p].run_mask & (1 << a);
      bk_tip_line(t, "In %s's works%s", seat_name(p), runs ? ", running this shift" : "");
      break;
    }
    t->kind = "bay";
    t->accent = seat_col(p);
    if (a == BW_BAY_DESK) bk_tip_title(t, "Desk bay"), bk_tip_line(t, "Takes a control desk only");
    else if (a == BW_BAY_SAVER) bk_tip_title(t, "Saver bay"), bk_tip_line(t, "Takes a power saver only");
    else if (a >= BW_PAID_BAY && !(s->p[p].opened & (1 << (a - BW_PAID_BAY)))) {
      bk_tip_title(t, "Paid floor bay");
      bk_tip_line(t, "Costs %d cash to open the first time a tile goes in", BW_BAY_COST);
    } else bk_tip_title(t, "Floor bay"), bk_tip_line(t, "Takes any bottler, rack, robot arm or crew bot");
    bk_tip_line(t, "Empty, in %s's works", seat_name(p));
    break;
  }
  case TH_KEPT: {
    int tile = s->p[p].kept[a];
    if (tile < 0) { t->absent = true; return false; }
    tile_words(tile, t);
    bk_tip_line(t, "Kept beside %s's works: goes in a bay for no crew", seat_name(p));
    break;
  }
  case TH_ORDER_DRAWN: {
    int n = a < s->ndrawn ? s->drawn[a] : 0;
    if (!n) { t->absent = true; return false; }
    order_words(n, t);
    if ((s->phase == BW_PH_BID) && s->auc_slot == a) {
      if (s->auc_high >= 0) bk_tip_line(t, "Up for bids: %s leads with %d crew", seat_name(s->auc_leader), s->auc_high);
      else bk_tip_line(t, "Up for bids, no bid yet");
    } else bk_tip_line(t, "Drawn this round, not taken yet");
    break;
  }
  case TH_ORDER_HELD: {
    const bw_player *q = &s->p[p];
    int n = q->tile ? q->tile : q->old_tile;
    if (!n) { t->absent = true; return false; }
    order_words(n, t);
    t->accent = seat_col(p);
    if (q->tile && q->bid) bk_tip_line(t, "%s's, with %d crew left on it until the shift", seat_name(p), q->bid);
    else bk_tip_line(t, q->tile ? "%s's this round" : "%s's last round", seat_name(p));
    break;
  }
  case TH_OPTION: {
    int tg = LY_T_OPT0 + a;
    if (a >= g->nopts || g->tmove[tg] == BK_MOVE_NONE) { t->absent = true; return false; }
    t->kind = "option";
    if (BV.opt_sub[a][0]) bk_tip_title(t, "%s %s", BV.opt_label[a], BV.opt_sub[a]);
    else bk_tip_title(t, "%s", BV.opt_label[a]);
    break; /* the choice words follow */
  }
  case TH_PLATE: {
    t->kind = "column";
    bk_tip_title(t, "%s supply", bw_kind_name(a));
    cap(t->title);
    int n = bw_column_count(s, a), top = bw_column_top(s, a);
    if (top >= 0) bk_tip_line(t, "%d tile%s left, the cheapest on top at %d cash", n, n == 1 ? "" : "s", BW_TILE[top].cost);
    else bk_tip_line(t, "None left");
    bk_tip_line(t, "In the market part, each free crew brings the top one to market");
    break;
  }
  case TH_CREW:
  case TH_CANTEEN: {
    const bw_player *q = &s->p[p];
    t->kind = "crew";
    t->accent = seat_col(p);
    if (th.what == TH_CANTEEN) {
      bk_tip_title(t, "%s's canteen", seat_name(p));
      bk_tip_line(t, "%d crew in, running the machines this shift", q->crew_in);
      bk_tip_line(t, "They come home at the next shift");
    } else {
      bk_tip_title(t, "%s's crew", seat_name(p));
      bk_tip_line(t, "%d free of %d", bw_free_crew(s, p), bw_total_crew(s, p));
      if (q->temps) bk_tip_line(t, "%d temp%s hired for this round", q->temps, q->temps == 1 ? "" : "s");
      if (q->tile && q->bid) bk_tip_line(t, "%d on the order tile", q->bid);
      if (q->used) bk_tip_line(t, "%d busy building", q->used);
      if (q->crew_in) bk_tip_line(t, "%d in the canteen", q->crew_in);
    }
    break;
  }
  case TH_GAUGE:
  case TH_POWER: {
    t->kind = "power";
    bk_tip_title(t, "Power price %d", s->price);
    bk_tip_line(t, "Each power a works draws costs %d at pay time", s->price);
    bk_tip_line(t, "Rises after each shift by a power tile: %d of +0, %d of +1, %d of +2 still face down", s->power_left[0], s->power_left[1], s->power_left[2]);
    break;
  }
  case TH_ROUND: {
    t->kind = "round";
    bk_tip_title(t, "Round %d of %d", s->round, BW_ROUNDS);
    bk_tip_line(t, "Order, market, build, shift, pay");
    bk_tip_line(t, s->round == BW_ROUNDS ? "This last round pays double" : "Round %d pays double", BW_ROUNDS);
    break;
  }
  case TH_SEAT: {
    const bw_player *q = &s->p[p];
    const bk_seat *st = &g->seat[p];
    t->kind = "seat";
    t->accent = seat_col(p);
    bool now = bk_match_turn(g->match) == p && !bk_match_over(g->match);
    bk_tip_title(t, "%s%s", seat_name(p), now ? ", to play" : "");
    bk_tip_line(t, "%d cash", q->cash);
    int b, sv, pw;
    bw_meters(s, p, q->run_mask, &b, &sv, &pw, NULL);
    bk_tip_line(t, "Running now: bottles %d, stores %d, draws %d power", b, sv, pw);
    bk_tip_line(t, "Crew: %d free of %d%s", bw_free_crew(s, p), bw_total_crew(s, p), q->temps ? ", temps included" : "");
    int tile = q->tile ? q->tile : q->old_tile;
    if (tile) bk_tip_line(t, "Order tile %d%s", tile, bw_discount(tile) ? ", a discount" : "");
    bk_tip_line(t, "%s", st->kind == BK_SEAT_CPU ? (st->level == 0 ? "Computer, Easy" : st->level == 1 ? "Computer, Normal" : "Computer, Hard") : "A person");
    break;
  }
  default: return false;
  }
  /* what a confirm here would do, when it is offered now */
  int tg = target_of(th);
  if (tg >= 0) {
    char buf[200];
    bw_choice_words(s, s->cur, g->tmove[tg], buf, sizeof buf);
    if (buf[0]) bk_tip_line(t, "%s", buf);
  }
  return true;
}

/* a select target's thing */
static thing target_thing(int tg) {
  const bw_state *s = bw_game_state(BV.g);
  if (tg >= LY_T_OPT0) return (thing){ TH_OPTION, -1, (int8_t)(tg - LY_T_OPT0) };
  if (tg >= LY_T_KEPT0) return (thing){ TH_KEPT, (int8_t)s->cur, (int8_t)(tg - LY_T_KEPT0) };
  if (tg >= LY_T_BAY0) return (thing){ TH_BAY, (int8_t)s->cur, (int8_t)(tg - LY_T_BAY0) };
  if (tg >= LY_T_MKT0) return (thing){ TH_MARKET, -1, (int8_t)(tg - LY_T_MKT0) };
  if (tg >= LY_T_COL0) return (thing){ TH_COLUMN_TOP, -1, (int8_t)(tg - LY_T_COL0) };
  return (thing){ TH_ORDER_DRAWN, -1, (int8_t)tg };
}

static cw_rect project(t3_vec3 c, float hx, float hz);
/* a target's whole thing on the canvas, so the box never covers it */
static cw_rect target_rect(int tg) {
  const bw_state *s = bw_game_state(BV.g);
  float ht = LY_TILE * 0.5f;
  t3_vec3 at = BV.g->tpos[tg];
  if (tg >= LY_T_OPT0) return project(at, LY_OPT_W * 0.5f, LY_OPT_D * 0.5f);
  if (tg >= LY_T_KEPT0) return project(at, 0.42f, 0.42f);
  if (tg < LY_T_COL0) return project(at, 0.48f, 0.48f);
  if (tg < LY_T_MKT0) at.y += 0.062f * (float)bw_column_count(s, tg - LY_T_COL0);
  return project(at, ht, ht);
}

static bool describe(int th, bk_tip_text *t, void *user) {
  (void)user;
  if (!BV.g->match) return false;
  if (th >= BK_TIP_REGION) {
    int id = th - BK_TIP_REGION;
    return id < T.nregions && thing_words(T.region[id], t);
  }
  if (th < 0 || th >= LY_TARGETS) return false;
  if (BV.g->tmove[th] == BK_MOVE_NONE) { t->absent = true; return false; } /* parked off the table: not legal now */
  t->bounds = target_rect(th);
  return thing_words(target_thing(th), t);
}

/* a table rectangle (centre, half sizes on x and z) on the canvas */
static cw_rect project(t3_vec3 c, float hx, float hz) {
  float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
  for (int i = 0; i < 4; i++) {
    cw_vec2 q = bw_view_screen((t3_vec3){ c.x + (i & 1 ? hx : -hx), c.y, c.z + (i & 2 ? hz : -hz) });
    x0 = fminf(x0, q.x), y0 = fminf(y0, q.y), x1 = fmaxf(x1, q.x), y1 = fmaxf(y1, q.y);
  }
  return cw_rect_make(x0, y0, x1 - x0, y1 - y0);
}
static void region(thing th, cw_rect r) {
  if (T.nregions >= BK_TIP_REGIONS_MAX || r.w <= 0 || r.h <= 0) return;
  cw_vec2 sz = cw_r2d_canvas_size();
  if (r.x + r.w < 0 || r.y + r.h < 0 || r.x > sz.x || r.y > sz.y) return; /* off the canvas */
  T.region[T.nregions] = th;
  bk_tip_region(T.tip, T.nregions++, r);
}

void bw_tips_init(void) {
  T.tip = bk_tip_new(&(bk_tip_desc){ .describe = describe, .kinds = TIP_KINDS, .face_kinds = TIP_FACES });
}

void bw_tips_hide(float dt) {
  T.nregions = 0;
  bk_tip_hide(T.tip, dt);
}

void bw_tips_draw(float dt) {
  if (bk_tip_rules_on()) rules_check();
  bw_game *g = BV.g;
  const bw_state *s = bw_game_state(g);
  cw_vec2 sz = cw_r2d_canvas_size();
  int n = s->players;
  float ht = LY_TILE * 0.5f;
  T.nregions = 0;
  /* the table, back to front: what is nearer the camera is given later and wins */
  for (int k = 0; k < BW_KINDS; k++) {
    t3_vec3 at = ly_column(k);
    region((thing){ TH_PLATE, -1, (int8_t)k }, project((t3_vec3){ at.x, 0.09f, at.z + 1.05f }, 0.72f, 0.25f));
    if (bw_column_top(s, k) >= 0) {
      at.y += 0.062f * (float)bw_column_count(s, k);
      region((thing){ TH_COLUMN_TOP, -1, (int8_t)k }, project(at, ht, ht));
    }
  }
  region((thing){ TH_GAUGE, -1, 0 }, project((t3_vec3){ LY_GAUGE_X0 + 2.75f, LY_TOP, LY_TOPROW_Z + 0.1f }, 3.1f, 0.65f));
  for (int i = 0; i < s->ndrawn; i++)
    if (s->drawn[i]) region((thing){ TH_ORDER_DRAWN, -1, (int8_t)i }, project(ly_order(i), 0.48f, 0.48f));
  for (int i = 0; i < g->nopts; i++) region((thing){ TH_OPTION, -1, (int8_t)i }, project(ly_option(i, g->nopts), LY_OPT_W * 0.5f, LY_OPT_D * 0.5f));
  for (int i = 0; i < s->nmarket; i++) region((thing){ TH_MARKET, -1, (int8_t)i }, project(ly_market(i), ht, ht));
  for (int p = 0; p < n; p++) {
    for (int b = 0; b < BW_BAYS; b++) region((thing){ TH_BAY, (int8_t)p, (int8_t)b }, project(ly_bay(n, p, b), ht, ht));
    region((thing){ TH_CANTEEN, (int8_t)p, 0 }, project(ly_canteen(n, p), ht, ht));
    t3_vec3 c0 = ly_crew_spot(n, p, 0), c8 = ly_crew_spot(n, p, 8);
    region((thing){ TH_CREW, (int8_t)p, 0 }, project((t3_vec3){ (c0.x + c8.x) * 0.5f, LY_TOP, c0.z - 0.05f }, (c8.x - c0.x) * 0.5f + 0.18f, 0.3f));
    for (int k = 0; k < BW_KEEP; k++)
      if (s->p[p].kept[k] >= 0) region((thing){ TH_KEPT, (int8_t)p, (int8_t)k }, project(ly_kept(n, p, k), 0.42f, 0.42f));
    if (s->p[p].tile || s->p[p].old_tile) region((thing){ TH_ORDER_HELD, (int8_t)p, 0 }, project(ly_badge(n, p), 0.48f, 0.48f));
  }
  /* the HUD: the seat panels across the top, the round and the power price in the band at the foot */
  for (int p = 0; p < n; p++) region((thing){ TH_SEAT, (int8_t)p, 0 }, bw_hud_panel_rect(p, n));
  region((thing){ TH_ROUND, -1, 0 }, cw_rect_make(sz.x * 0.008f, sz.y * 0.878f, sz.x * 0.2f, sz.y * 0.042f));
  region((thing){ TH_POWER, -1, 0 }, cw_rect_make(sz.x * 0.008f, sz.y * 0.922f, sz.x * 0.2f, sz.y * 0.042f));
  int turn = bk_match_turn(g->match);
  bool person = turn >= 0 && !bw_game_is_cpu(g, turn);
  /* the person's own panel and the band's prompt stay clear */
  if (person) { /* and their works on the table */
    t3_vec3 a = ly_bay(n, turn, 0), b = ly_kept(n, turn, BW_KEEP - 1);
    float x0 = ly_works_x(n, turn), ww = LY_WORKS_W * ly_works_s(n, turn); /* fewer seats: a grown works */
    bk_tip_keepout(T.tip, project((t3_vec3){ x0 + ww * 0.5f, LY_TOP, (a.z - ht + b.z + 0.45f) * 0.5f }, ww * 0.5f, (b.z + 0.45f - (a.z - ht)) * 0.5f));
  }
  if (person) bk_tip_keepout(T.tip, bw_hud_panel_rect(turn, n));
  bk_tip_keepout(T.tip, cw_rect_make(sz.x * 0.25f, sz.y * 0.87f, sz.x * 0.5f, sz.y * 0.13f));
  bk_tip_draw(T.tip, g->sel, person ? turn : -1, dt);
}
