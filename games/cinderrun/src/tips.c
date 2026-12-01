/* Cinder Run tooltips (bk_tip.h): whatever a person's cursor is on, or the pointer rests on, in words beside it.
 *
 * The inventory (TIP_KINDS):
 *   car     a running car on the road: its crew, kind, hull left, what it is good at (its profile drawn big)
 *   die     a movement die in the tray: how far it drives
 *   way     a mark where the chosen car ends: veer left, straight on, veer right, and what it meets
 *   token   the token: hold fire, or pass from the ridge
 *   lane    a lane mark from the ridge: roll a boulder down there
 *   hazard  a boulder, a burning wreck, an ash slick, a lava vent on the road
 *   road    the loose cinder edges and the finish line
 *   crew    a crew's panel across the top: points, cars, what became of them
 *   round   the round and the sections to the finish, at the foot
 * Every on target is also a HUD region (given last, so it wins at its spot) and every table thing a projected
 * region, so the pointer reaches each thing whatever is legal; a target and its region give the same words. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "boardkit/bk_tip.h"
#include "boardkit/bk_view.h"
#include "tips.h"
#include "view.h"

static const char *const TIP_KINDS[] = { "car", "die", "way", "token", "lane", "hazard", "road", "crew", "round", NULL };
static const char *const TIP_FACES[] = { "car", NULL };
static const char *const CREW[CR_MAX_TEAMS] = { "Ember", "Tide", "Sage", "Brass" };
static const char *const KIND_NAME[3] = { "Dart", "Hammer", "Sting" };
/* each kind's role, named with it in every car's tooltip */
static const char *const KIND_ROLE[3] = { "the fast car", "the rammer", "the gunner" };

enum { TH_TARGET, TH_CAR, TH_HAZARD, TH_CINDER, TH_FINISH, TH_CREW, TH_ROUND };
typedef struct thing { int8_t what, a, b; } thing;

static struct {
  bk_tip *tip;
  const cr_game *g;
  thing region[BK_TIP_REGIONS_MAX];
  int nregions;
} T;

/* what a confirm on move m would do, in plain words (a title and a detail) */
static void choice_words(const cr_state *s, bk_move m, char *out, size_t cap, char *detail, size_t dcap) {
  out[0] = detail[0] = 0;
  switch (CR_MV_KIND(m)) {
  case CR_M_DIE: {
    int v = s->dice[CR_MV_A(m)];
    snprintf(out, cap, "Drive %d rows with this die", v);
    snprintf(detail, dcap, "A Dart drives one row further; a car at the back rides the ash wind two further");
    break;
  }
  case CR_M_CAR: {
    const cr_car *c = &s->car[CR_MV_A(m)];
    int reach = cr_reach(c->kind, s->dice[s->die]) + (c->row < CR_SEC_ROWS ? CR_TAILWIND : 0);
    snprintf(out, cap, "Drive it: up to %d rows", reach);
    break;
  }
  case CR_M_PATH: {
    cr_drive d;
    int a = CR_MV_A(m);
    if (!cr_simulate(s, s->pick_car, s->dice[s->die], a - 1, &d)) return;
    const char *way = a == 0 ? "Veer left" : a == 1 ? "Straight on" : "Veer right";
    int rows = d.row[d.n - 1] - d.row[0];
    if (d.home) snprintf(out, cap, "%s: across the finish line", way);
    else snprintf(out, cap, "%s: %d row%s", way, rows, rows == 1 ? "" : "s");
    if (d.hit_car >= 0) {
      const cr_car *o = &s->car[d.hit_car];
      const char *verb = d.bump == CR_B_RAM ? "Rams" : d.bump == CR_B_SWIPE ? "Shoves aside" : d.bump == CR_B_PINNED ? "Pins" : "Shoves off the road";
      snprintf(detail, dcap, "%s %s's %s%s%s", verb, CREW[o->team], o->team == s->team ? "own " : "", KIND_NAME[o->kind],
               d.wrecked_hit ? ": wrecks it" : d.hit_damage == 2 ? ": two hits" : ": one hit");
    } else if (d.bump == CR_B_CRASH) snprintf(detail, dcap, "Crashes into %s: one hit", CR_TKIND(s->terrain[d.bump_row][d.bump_lane]) == CR_T_WRECK ? "a wreck" : "a boulder");
    else if (d.event[d.n - 1] == CR_E_SLICK) snprintf(detail, dcap, "Spins to a stop on the ash");
    else if (d.bump == CR_B_EDGE) snprintf(detail, dcap, "Stops at the end of the laid road");
    else if (d.bump == CR_B_STUCK) snprintf(detail, dcap, "Bogs down in loose cinder");
    if (d.self_damage && d.bump != CR_B_CRASH) {
      size_t l = strlen(detail);
      snprintf(detail + l, dcap - l, "%s%s", l ? "; " : "", d.wrecked_self ? "it is wrecked" : "it takes a hit");
    }
    break;
  }
  case CR_M_TARGET: {
    const cr_car *o = &s->car[CR_MV_A(m)];
    snprintf(out, cap, "Fire at it: 4 or 5 one hit, 6 two hits");
    snprintf(detail, dcap, "It has %d hull left", o->hull);
    break;
  }
  case CR_M_HOLD: snprintf(out, cap, "Hold fire and end the turn"); break;
  case CR_M_ROCK: snprintf(out, cap, "Roll a boulder down here"); snprintf(detail, dcap, "A car that hits it gives you a point, three if it wrecks"); break;
  case CR_M_PASS: snprintf(out, cap, "Pass: no boulder this turn"); break;
  default: break;
  }
}

/* a car's profile drawn big (the panels' icon, in its crew's colour) */
static void car_face(int th, cw_rect r, void *user) {
  (void)user;
  const cr_state *s = view_table_state();
  int c = -1;
  if (th >= BK_TIP_REGION) {
    thing x = T.region[th - BK_TIP_REGION];
    c = x.what == TH_CAR ? x.a : x.what == TH_TARGET && x.a >= CR_T_CAR0 && x.a < CR_T_CAR0 + CR_MAX_CARS ? x.a - CR_T_CAR0 : -1;
  } else if (th >= CR_T_CAR0 && th < CR_T_CAR0 + CR_MAX_CARS) c = th - CR_T_CAR0;
  cw_r2d_round_rect(r, r.h * 0.06f, 8, cw_rgba(0.93f, 0.89f, 0.8f, 1));
  if (c < 0) return;
  cw_color body = bk_seat_color(s->car[c].team);
  float w = r.w * 0.84f;
  cr_car_icon(s->car[c].kind, r.x + (r.w - w) * 0.5f, r.y + (r.h - w * 0.5f) * 0.5f, w, body, cw_rgba(0.08f, 0.06f, 0.05f, 1));
}

/* what a kind of car does, every number from the rules */
static void kind_rules(int kind, bk_tip_text *t) {
  char item[8];
  snprintf(item, sizeof item, "car%d", kind);
  if (bk_tip_rule_dropped(item)) return; /* the rules check's control */
  int extra = cr_reach(kind, 0);
  if (extra) bk_tip_line(t, "Drives the die's number of rows and %d more", extra);
  else bk_tip_line(t, "Drives the die's number of rows");
  int self = cr_ram_self(kind);
  if (self) bk_tip_line(t, "Ramming deals %d hit%s and takes %d", cr_ram_damage(kind), cr_ram_damage(kind) == 1 ? "" : "s", self);
  else bk_tip_line(t, "Ramming deals %d hits and takes none", cr_ram_damage(kind));
  if (kind == CR_STING) bk_tip_line(t, "Fires at a rival up to %d rows off (a lane either side): 4 or 5 is %d hit, 6 is %d", cr_range(CR_STING), cr_shot_hits(4), cr_shot_hits(6));
}

static void car_words(const cr_state *s, int c, bk_tip_text *t) {
  const cr_car *car = &s->car[c];
  t->kind = "car";
  t->accent = bk_seat_color(car->team);
  bk_tip_title(t, "%s's %s, %s", CREW[car->team], KIND_NAME[car->kind], KIND_ROLE[car->kind]);
  bk_tip_line(t, "Hull %d of %d", car->hull, cr_hull_max(car->kind));
  kind_rules(car->kind, t);
  if (car->moved && car->team == s->team) bk_tip_line(t, "Has driven this turn");
  if (car->row < CR_SEC_ROWS) bk_tip_line(t, "On the last section: the ash wind adds two rows; it falls away soon");
  t->face = car_face, t->face_aspect = 2.0f;
}

static const char *const HAZARD_ITEM[] = { [CR_T_ROCK] = "rock", [CR_T_WRECK] = "wreck", [CR_T_SLICK] = "slick", [CR_T_VENT] = "vent", [CR_T_CINDER] = "cinder" };
/* a hazard on the road and what it does, every number from the rules */
static bool hazard_words(int k, bk_tip_text *t) {
  bool drop = k < (int)(sizeof HAZARD_ITEM / sizeof HAZARD_ITEM[0]) && HAZARD_ITEM[k] && bk_tip_rule_dropped(HAZARD_ITEM[k]);
  if (k == CR_T_ROCK) bk_tip_title(t, "Boulder");
  else if (k == CR_T_WRECK) bk_tip_title(t, "Burning wreck");
  else if (k == CR_T_SLICK) bk_tip_title(t, "Ash slick");
  else if (k == CR_T_VENT) bk_tip_title(t, "Lava vent");
  else if (k == CR_T_CINDER) bk_tip_title(t, "Loose cinder");
  else return false;
  t->kind = k == CR_T_CINDER ? "road" : "hazard";
  if (drop) return true;
  if (k == CR_T_ROCK || k == CR_T_WRECK) bk_tip_line(t, "A car driving into it crashes: %d hit, and it stops before it", CR_CRASH_HITS);
  else if (k == CR_T_SLICK) bk_tip_line(t, "A car that drives onto it spins and stops there");
  else if (k == CR_T_VENT) bk_tip_line(t, "A car crossing it takes %d hit and drives on", CR_VENT_HITS);
  else {
    bk_tip_line(t, "The road's soft edge: each step on it costs %d", cr_step_cost(CR_T_CINDER));
    bk_tip_line(t, "Shoved off past it, a car is wrecked");
  }
  return true;
}

static bool thing_words(thing x, bk_tip_text *t) {
  const cr_game *g = T.g;
  const cr_state *s = view_table_state();
  char out[160], detail[160];
  switch (x.what) {
  case TH_TARGET: {
    int tg = x.a;
    if (!cr_game_target_on(g, tg)) { t->absent = true; return false; } /* parked or not legal now */
    const cr_state *r = cr_game_state(g);
    bk_move m = cr_game_move_of(g, tg);
    choice_words(r, m, out, sizeof out, detail, sizeof detail);
    if (tg >= CR_T_CAR0 && tg < CR_T_CAR0 + CR_MAX_CARS) {
      car_words(r, tg - CR_T_CAR0, t);
      const cr_car *o = &r->car[tg - CR_T_CAR0];
      if (CR_MV_KIND(m) == CR_M_TARGET && o->team != r->team) t->accent = bk_seat_color(o->team);
    } else if (tg >= CR_T_DIE0 && tg < CR_T_DIE0 + CR_DICE) {
      t->kind = "die";
      bk_tip_title(t, "Movement die: %d", r->dice[tg - CR_T_DIE0]);
    } else if (tg >= CR_T_PATH0 && tg < CR_T_PATH0 + 3) {
      t->kind = "way";
      bk_tip_title(t, "%s", out);
      if (detail[0]) bk_tip_line(t, "%s", detail);
      return true;
    } else if (tg == CR_T_HOLD || tg == CR_T_PASS) {
      t->kind = "token";
      bk_tip_title(t, "%s", tg == CR_T_HOLD ? "Hold fire" : "Pass");
    } else {
      t->kind = "lane";
      bk_tip_title(t, "Lane %d from the ridge", tg - CR_T_LANE0 + 1);
    }
    if (out[0]) bk_tip_line(t, "%s", out);
    if (detail[0]) bk_tip_line(t, "%s", detail);
    return true;
  }
  case TH_CAR: {
    car_words(s, x.a, t);
    if (!g->busy && !bk_match_over(g->match)) { /* the same words as its target when it is a choice now */
      int tg = CR_T_CAR0 + x.a;
      if (cr_game_target_on(g, tg)) {
        choice_words(cr_game_state(g), cr_game_move_of(g, tg), out, sizeof out, detail, sizeof detail);
        if (out[0]) bk_tip_line(t, "%s", out);
        if (detail[0]) bk_tip_line(t, "%s", detail);
      }
    }
    return true;
  }
  case TH_HAZARD: {
    uint8_t b = s->terrain[x.a][x.b];
    int k = CR_TKIND(b), own = CR_TOWNER(b);
    t->kind = "hazard";
    if (!hazard_words(k, t)) return false;
    if (k == CR_T_ROCK && own >= 0) {
      bk_tip_line(t, "Rolled down by %s: a car that hits it gives %s %d point (a wreck it causes, %d)", CREW[own], CREW[own], CR_ROCK_POINTS, CR_WRECK_POINTS);
      t->accent = bk_seat_color(own);
    }
    return true;
  }
  case TH_CINDER:
    t->kind = "road";
    hazard_words(CR_T_CINDER, t);
    return true;
  case TH_FINISH:
    t->kind = "road";
    bk_tip_title(t, "The finish line");
    if (!bk_tip_rule_dropped("finish")) {
      char pts[64] = "";
      for (int i = 0; i < 6; i++) {
        size_t l = strlen(pts);
        snprintf(pts + l, sizeof pts - l, "%s%d", i ? ", " : "", cr_home_points(i));
      }
      bk_tip_line(t, "Cars across it score %s in the order they cross, %d after that", pts, cr_home_points(6));
    }
    return true;
  case TH_CREW: {
    int c = x.a;
    const bk_seat *st = &g->seat[c];
    t->kind = "crew";
    t->accent = bk_seat_color(c);
    bool now = !g->busy && !bk_match_over(g->match) && bk_match_turn(g->match) == c;
    bk_tip_title(t, "%s%s", CREW[c], now ? ", to play" : "");
    bk_tip_line(t, "%d point%s: %d car%s home, %d rival%s wrecked", s->points[c], s->points[c] == 1 ? "" : "s", s->home_n[c], s->home_n[c] == 1 ? "" : "s",
                s->wrecks[c], s->wrecks[c] == 1 ? "" : "s");
    char cars[112] = "";
    for (int k = 0; k < CR_CARS_PER; k++) {
      const cr_car *car = &s->car[c * CR_CARS_PER + k];
      char one[40];
      if (car->state == CR_RUN) snprintf(one, sizeof one, "%s (%s) hull %d", KIND_NAME[k], k == CR_DART ? "fast" : k == CR_HAMMER ? "ram" : "gun", car->hull);
      else snprintf(one, sizeof one, "%s %s", KIND_NAME[k], car->state == CR_WRECKED ? "wrecked" : car->state == CR_LOST ? "lost" : "home");
      size_t l = strlen(cars);
      snprintf(cars + l, sizeof cars - l, "%s%s", k ? ", " : "", one);
    }
    bk_tip_line(t, "%s", cars);
    if (!cr_running(s, c)) bk_tip_line(t, "No car on the road: rolls boulders down from the ridge");
    bk_tip_line(t, "%s", st->kind == BK_SEAT_CPU ? (st->level == 0 ? "Computer, Easy" : st->level == 1 ? "Computer, Normal" : "Computer, Hard") : "A person");
    return true;
  }
  case TH_ROUND:
    t->kind = "round";
    bk_tip_title(t, "Round %d", s->round + 1);
    if (s->finish_laid) bk_tip_line(t, "The finish is laid: the rear section falls away every round now");
    else bk_tip_line(t, "%d more section%s to the finish", CR_COURSE - s->placed, CR_COURSE - s->placed == 1 ? "" : "s");
    bk_tip_line(t, "When a round ends with a car in the front section, the rear one falls away with any car on it");
    return true;
  default: return false;
  }
}

/* the rules check (BK_TIP_RULES=1): each kind of car, each hazard and the finish say their rule, every number from
 * the rules */
static void rules_check(void) {
  bk_tip_rules_reset();
  char item[16], need[64];
  bk_tip_text t;
  for (int k = 0; k < CR_CARS_PER; k++) {
    memset(&t, 0, sizeof t);
    kind_rules(k, &t);
    snprintf(item, sizeof item, "car%d", k);
    if (cr_reach(k, 0)) snprintf(need, sizeof need, "rows %d more", cr_reach(k, 0)), bk_tip_rule_expect(&t, item, need);
    else bk_tip_rule_expect(&t, item, "drives rows");
    snprintf(need, sizeof need, "ramming deals %d hit", cr_ram_damage(k)), bk_tip_rule_expect(&t, item, need);
    if (cr_ram_self(k)) snprintf(need, sizeof need, "ramming takes %d", cr_ram_self(k));
    else snprintf(need, sizeof need, "ramming takes none");
    bk_tip_rule_expect(&t, item, need);
    if (k == CR_STING) {
      snprintf(need, sizeof need, "fires up to %d rows", cr_range(CR_STING)), bk_tip_rule_expect(&t, item, need);
      snprintf(need, sizeof need, "5 is %d hit 6 is %d", cr_shot_hits(5), cr_shot_hits(6)), bk_tip_rule_expect(&t, item, need);
    }
  }
  static const int HZ[] = { CR_T_ROCK, CR_T_WRECK, CR_T_SLICK, CR_T_VENT, CR_T_CINDER };
  for (int i = 0; i < 5; i++) {
    int k = HZ[i];
    memset(&t, 0, sizeof t);
    hazard_words(k, &t);
    const char *it = HAZARD_ITEM[k];
    if (k == CR_T_ROCK || k == CR_T_WRECK) snprintf(need, sizeof need, "crashes %d hit stops", CR_CRASH_HITS);
    else if (k == CR_T_SLICK) snprintf(need, sizeof need, "spins stops");
    else if (k == CR_T_VENT) snprintf(need, sizeof need, "takes %d hit drives on", CR_VENT_HITS);
    else snprintf(need, sizeof need, "step costs %d", cr_step_cost(CR_T_CINDER));
    bk_tip_rule_expect(&t, it, need);
  }
  memset(&t, 0, sizeof t);
  thing_words((thing){ TH_FINISH, 0, 0 }, &t);
  for (int i = 0; i < 7; i++) snprintf(need, sizeof need, "score %d", cr_home_points(i)), bk_tip_rule_expect(&t, "finish", need);
}

static bool describe(int th, bk_tip_text *t, void *user) {
  (void)user;
  if (!T.g || !T.g->match) return false;
  if (th >= BK_TIP_REGION) {
    int id = th - BK_TIP_REGION;
    return id < T.nregions && thing_words(T.region[id], t);
  }
  if (th < 0 || th >= CR_TARGETS) return false;
  return thing_words((thing){ TH_TARGET, (int8_t)th, 0 }, t);
}

static void region(thing x, cw_rect r) {
  if (T.nregions >= BK_TIP_REGIONS_MAX || !(r.w > 0) || !(r.h > 0)) return;
  cw_vec2 sz = cw_r2d_canvas_size();
  if (r.x + r.w < 0 || r.y + r.h < 0 || r.x > sz.x || r.y > sz.y) return;
  T.region[T.nregions] = x;
  bk_tip_region(T.tip, T.nregions++, r);
}

void cr_tips_init(void) {
  T.tip = bk_tip_new(&(bk_tip_desc){ .describe = describe, .kinds = TIP_KINDS, .face_kinds = TIP_FACES });
}

void cr_tips_hide(float dt) {
  T.nregions = 0;
  bk_tip_hide(T.tip, dt);
}

void cr_tips_draw(const cr_game *g, float dt) {
  T.g = g;
  if (bk_tip_rules_on()) rules_check();
  T.nregions = 0;
  const cr_state *s = view_table_state();
  cw_vec2 sz = cw_r2d_canvas_size();
  float hx = CR_CELL_X * 0.5f, hz = CR_CELL_Z * 0.5f;
  /* the road's edges and the finish line, then what lies on it, then the cars: nearer things win */
  for (int side = 0; side < 2; side++) {
    int lane = side ? CR_LANES - 1 : 0;
    t3_vec3 a = view_cell(0, (float)lane), b = view_cell((float)s->front_row, (float)lane);
    region((thing){ TH_CINDER, 0, 0 }, view_rect((t3_vec3){ (a.x + b.x) * 0.5f, 0, a.z }, (b.x - a.x) * 0.5f + hx, hz, sz));
  }
  for (int r = 0; r < CR_ROWS; r++) {
    bool fin = false;
    for (int l = 0; l < CR_LANES; l++) {
      int k = CR_TKIND(s->terrain[r][l]);
      if (k == CR_T_FINISH) fin = true;
      if (k == CR_T_ROCK || k == CR_T_WRECK || k == CR_T_SLICK || k == CR_T_VENT)
        region((thing){ TH_HAZARD, (int8_t)r, (int8_t)l }, view_rect(view_cell((float)r, (float)l), hx, hz, sz));
    }
    if (fin) {
      t3_vec3 c = view_cell((float)r, (CR_LANES - 1) * 0.5f);
      region((thing){ TH_FINISH, 0, 0 }, view_rect(c, hx, (float)CR_LANES * hz, sz));
    }
  }
  for (int c = 0; c < s->teams * CR_CARS_PER; c++) {
    t3_vec3 at;
    if (s->car[c].state == CR_RUN && view_car_at(c, &at)) region((thing){ TH_CAR, (int8_t)c, 0 }, view_rect((t3_vec3){ at.x, 0.3f, at.z }, hx * 0.9f, hz * 0.8f, sz));
  }
  /* every choice on now, at its mark: given last, it wins at its spot */
  int turn = g->busy || bk_match_over(g->match) ? -1 : bk_match_turn(g->match);
  if (turn >= 0) {
    float rr = 40 * sz.y / 1080.0f;
    for (int tg = 0; tg < CR_TARGETS; tg++) {
      if (!cr_game_target_on(g, tg) || (tg >= CR_T_CAR0 && tg < CR_T_CAR0 + CR_MAX_CARS)) continue; /* a car's own region is its target's */
      cw_vec2 q = cw_cursors_screen(bk_select_cursors(g->sel), turn, tg);
      region((thing){ TH_TARGET, (int8_t)tg, 0 }, cw_rect_make(q.x - rr, q.y - rr, 2 * rr, 2 * rr));
    }
  }
  /* the HUD: the crew panels across the top, the round at the foot */
  for (int c = 0; c < s->teams; c++) region((thing){ TH_CREW, (int8_t)c, 0 }, cr_panel_rect(c, s->teams, sz));
  float u = sz.y / 54.0f;
  region((thing){ TH_ROUND, 0, 0 }, cw_rect_make(u * 0.6f, sz.y - u * 2.4f, sz.x * 0.24f, u * 1.8f));
  bool person = turn >= 0 && !cr_game_is_cpu(g, turn) && g->standin_seat != turn;
  if (person) bk_tip_keepout(T.tip, cr_panel_rect(turn, s->teams, sz));
  bk_tip_keepout(T.tip, cw_rect_make(sz.x * 0.25f, sz.y - u * 3.2f, sz.x * 0.5f, u * 3.2f)); /* the prompt at the foot */
  bk_tip_draw(T.tip, g->sel, person ? turn : -1, dt);
}
