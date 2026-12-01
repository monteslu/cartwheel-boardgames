/* Smokestack tooltips (boardkit/bk_tip.h): every thing on the table and the HUD in words, whatever the pad cursor is
 * on or the pointer rests on.
 *
 * The inventory (kinds):
 *   hex      a hex of the valley: its ground and what a tile there costs, its track and whose link it is, any lit
 *            choice in it (an edge to start a link from, the way a tile leaves)
 *   edge     a lit edge (a board choice while laying track): what laying the tile there costs and does
 *   city     a city: the colour of goods it wants, the goods waiting in it, the finished links that reach it
 *   town     a town: wants nothing until chartered, a tile ending in it costs 1 more
 *   good     a goods cube in a city: its colour, where it may go, what hauling it pays
 *   job      a job card on the right: what it gives this round, whose it is (its face, close up)
 *   option   an option plaque along the near edge (raise, drop out, end building, a share, charter, pass, grow
 *            the engine, a colour, income or points): what choosing it does (its face, close up)
 *   seat     a seat's panel: who plays it, the score as the final count would make it
 *   money, points, income, engine, shares   the parts of a seat's panel with their counts and what they are for
 *   round    the round and the phase at the top right: how the game ends
 *   order    the turn order chips: who goes first, how the bid sets it */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "boardkit/bk_tip.h"
#include "cartwheel/debug.h"
#include "cartwheel/pick3d.h"
#include "view_internal.h"

static const char *const KINDS[] = { "hex", "edge", "city", "town", "good", "job", "option", "seat", "money", "points", "income", "engine", "shares",
                                     "round", "order", NULL };
static const char *const FACES[] = { "job", "option", NULL };

enum { TH_HEX, TH_SET, TH_CUBE, TH_JOB, TH_TARGET, TH_SEAT, TH_ROUND, TH_ORDER };
enum { F_PANEL, F_MONEY, F_POINTS, F_INCOME, F_ENGINE, F_SHARES, F_COUNT };
typedef struct thing { int16_t what, a, b; } thing;

static struct {
  bk_tip *tip;
  const char *const *names;
  thing reg[BK_TIP_REGIONS_MAX];
  int nreg;
} T;

static const char *const GROUND[] = { "Open ground", "Forest", "River", "Hills", "Lake", "Mountain peak" };
static const char *const LEVELS[3] = { "Computer, Easy", "Computer, Normal", "Computer, Hard" };


/* the rule-words check (the sweep): every face with a rule says it in words, from the rules' own data; the control
 * SMOKESTACK_TIP_DROP_RULE=1 empties one rule's words, which must fail */
static int32_t RULE_MISSING = -1;
static bool drop_rule(int id) {
  const char *d = cw_test_env("SMOKESTACK_TIP_DROP_RULE");
  return d && d[0] == '1' && id == 0;
}
static bool says(const bk_tip_text *t, const char *w) {
  if (!w[0]) return true;
  for (int i = 0; i < t->nlines; i++)
    if (strstr(t->lines[i], w)) return true;
  return false;
}

static int turn_seat(void) { return RV.g->match && !bk_match_over(RV.g->match) ? bk_match_turn(RV.g->match) : -1; }
static cw_color seat_rgb(int p) { return cw_hex((RL_SEAT_RGB[p] << 8) | 0xff); }
static cw_vec2 screen(t3_vec3 p) {
  cw_vec2 sz = cw_r2d_canvas_size();
  return cw_camera3d_world_to_screen(RV.cam, (cw_rect){ 0, 0, sz.x, sz.y }, p, NULL);
}
/* a flat rectangle of the table (half extents hx, hz) on the canvas: its bounding box */
static cw_rect box_of(t3_vec3 c, float hx, float hz) {
  cw_vec2 a = screen((t3_vec3){ c.x - hx, c.y, c.z - hz }), b = screen((t3_vec3){ c.x + hx, c.y, c.z + hz });
  cw_vec2 d = screen((t3_vec3){ c.x - hx, c.y, c.z + hz }), e = screen((t3_vec3){ c.x + hx, c.y, c.z - hz });
  float x0 = fminf(fminf(a.x, b.x), fminf(d.x, e.x)), x1 = fmaxf(fmaxf(a.x, b.x), fmaxf(d.x, e.x));
  float y0 = fminf(fminf(a.y, b.y), fminf(d.y, e.y)), y1 = fmaxf(fmaxf(a.y, b.y), fmaxf(d.y, e.y));
  return cw_rect_make(x0, y0, x1 - x0, y1 - y0);
}
static cw_rect around(t3_vec3 p, float half) {
  cw_vec2 c = screen(p);
  return cw_rect_make(c.x - half, c.y - half, 2 * half, 2 * half);
}

/* the site move legal now for a settlement (a city to place a good in, a town to charter, a destination), a cube, or
 * a start or exit edge in a hex (BK_MOVE_NONE: none) */
static bk_move site_move(int kind, int a, int b) {
  for (int t = RL_T_SITE0; t < RL_TARGETS; t++) {
    bk_move m = RV.g->tmove[t];
    if (m == BK_MOVE_NONE) continue;
    int k = rl_mv_kind(m);
    if (kind == TH_SET && (k == RL_MV_PLACE || k == RL_MV_TOWN || k == RL_MV_DEST) && rl_mv_a(m) == a) return m;
    if (kind == TH_CUBE && k == RL_MV_GOOD && rl_mv_a(m) == a && rl_mv_b(m) == b) return m;
  }
  return BK_MOVE_NONE;
}
static void choice_line(const rl_state *s, bk_move m, bk_tip_text *t) {
  int me = turn_seat();
  if (m == BK_MOVE_NONE || me < 0) return;
  char w[160];
  rl_choice_words(s, me, m, w, sizeof w);
  if (w[0]) bk_tip_line(t, "%s's choice: %s", T.names[me], w);
}

static int finished_links_at(const rl_state *s, int set) {
  int n = 0;
  for (int l = 0; l < s->nlink; l++)
    if (s->link[l].owner >= 0 && s->link[l].done && (s->link[l].from == set || s->link[l].to == set)) n++;
  return n;
}

static void say_hex(const rl_state *s, int h, bk_tip_text *t) {
  const rl_map_def *mp = rl_map(s->map);
  int ter = mp->terrain[h];
  t->kind = "hex";
  bk_tip_title(t, "%s", GROUND[ter]);
  if (ter == RL_T_LAKE || ter == RL_T_PEAK) bk_tip_line(t, "No track can be laid here");
  else bk_tip_line(t, "A tile here costs $%d (1 more where it ends in a town)", rl_tile_cost(s, h));
  int l = s->tile_link[h];
  if (l >= 0) {
    const rl_link *k = &s->link[l];
    if (k->owner >= 0) t->accent = seat_rgb(k->owner);
    if (k->done) bk_tip_line(t, "%s's link from %s to %s, %d tile%s: worth 2 points at the end", T.names[k->owner], mp->set_name[k->from],
                             mp->set_name[k->to], k->tiles, k->tiles == 1 ? "" : "s");
    else bk_tip_line(t, "%s's unfinished link from %s: carried on next turn or torn up", T.names[k->owner], mp->set_name[k->from]);
  } else bk_tip_line(t, "No track yet");
  /* lit choices in this hex */
  int lit = 0;
  bk_move first = BK_MOVE_NONE;
  for (int tg = RL_T_SITE0; tg < RL_TARGETS; tg++) {
    bk_move m = RV.g->tmove[tg];
    if (m == BK_MOVE_NONE) continue;
    int k = rl_mv_kind(m);
    bool here = (k == RL_MV_START && rl_mv_a(m) == h) || (k == RL_MV_EXIT && rl_next_tile(s, rl_current(s), NULL, NULL) == h);
    if (here) lit++, first = first == BK_MOVE_NONE ? m : first;
  }
  if (lit) {
    choice_line(s, first, t);
    if (lit > 1) bk_tip_line(t, "%d lit edges here: each is a way the track can go", lit);
  }
}

static void say_set(const rl_state *s, int k, bk_tip_text *t) {
  const rl_map_def *mp = rl_map(s->map);
  int n = rl_cubes(s, k), links = finished_links_at(s, k);
  if (s->set_kind[k] == RL_CITY) {
    int c = s->set_color[k];
    t->kind = "city";
    t->accent = cw_hex((RL_GOODS_RGB[c] << 8) | 0xff);
    bk_tip_title(t, "%s, a %s city", mp->set_name[k], RL_COLOR_NAMES[c]);
    bk_tip_line(t, "Wants %s goods: a %s good hauled here is delivered", RL_COLOR_NAMES[c], RL_COLOR_NAMES[c]);
    if (n) {
      char g[96] = "";
      for (int i = 0; i < n; i++) snprintf(g + strlen(g), sizeof g - strlen(g), "%s%s", i ? ", " : "", RL_COLOR_NAMES[s->cube[k][i] - 1]);
      bk_tip_line(t, "Goods waiting here: %s (room for %d)", g, RL_CITY_CUBES);
    } else bk_tip_line(t, "No goods waiting (room for %d)", RL_CITY_CUBES);
  } else {
    t->kind = "town";
    bk_tip_title(t, "%s, a town", mp->set_name[k]);
    bk_tip_line(t, "Wants no goods until someone charters it into a city");
    bk_tip_line(t, "A tile that ends a link here costs $1 more");
  }
  bk_tip_line(t, "Finished links reaching it: %d", links);
  choice_line(s, site_move(TH_SET, k, 0), t);
}

static void say_cube(const rl_state *s, int k, int slot, bk_tip_text *t) {
  const rl_map_def *mp = rl_map(s->map);
  int c = s->cube[k][slot] - 1, me = turn_seat();
  t->kind = "good";
  t->accent = cw_hex((RL_GOODS_RGB[c] << 8) | 0xff);
  bk_tip_title(t, "A %s good in %s", RL_COLOR_NAMES[c], mp->set_name[k]);
  bk_tip_line(t, "Hauled over finished links to the first %s city on its way", RL_COLOR_NAMES[c]);
  bk_tip_line(t, "Each link it rides pays its owner 1; it rides as many links as the engine has cars");
  if (me >= 0) {
    rl_route r[RL_MAX_ROUTES];
    int nr = rl_routes(s, k, slot, me, r, RL_MAX_ROUTES);
    if (nr) bk_tip_line(t, "%s could haul it to %d cit%s now", T.names[me], nr, nr == 1 ? "y" : "ies");
    else bk_tip_line(t, "%s has no route for it now", T.names[me]);
  }
  choice_line(s, site_move(TH_CUBE, k, slot), t);
}

static void say_job(const rl_state *s, int a, bk_tip_text *t) {
  t->kind = "job";
  bk_tip_title(t, "%s", RL_ACTION_NAMES[a]);
  static const char *const HOW[RL_ACTIONS] = {
    "Four tiles this round instead of three",
    "Once this round: a town you choose becomes a city of a colour you pick, and two goods go into it",
    "Your engine grows by one car at once (at most 6)",
    "Two goods come out of the bag and you put each in a city with room",
    "You lay track first this round, ahead of the turn order",
    "You haul first this round, ahead of the turn order",
  };
  if (!drop_rule(a)) bk_tip_line(t, "What it does: %s", RL_ACTION_TEXT[a]); /* the rules' own words */
  bk_tip_line(t, "%s", HOW[a]);
  bk_tip_line(t, "One job each a round, chosen in turn order after the bid");
  int o = s->action_owner[a];
  if (o >= 0) {
    t->accent = seat_rgb(o);
    bk_tip_line(t, "Taken by %s this round", T.names[o]);
  } else bk_tip_line(t, "Free this round");
  bk_tip_card(t, RL_FACE_JOB0 + a);
  t->face_aspect = 1.55f / 1.12f;
}

static const char *const OPT_TITLE[] = { "Drop out", "Raise 1", "Raise 2", "Raise 5", "End building", "Issue share", "Charter a town", "Pass", "Grow engine",
                                         "As income", "As points" };

static void say_target(const rl_state *s, int tg, bk_tip_text *t) {
  bk_move m = RV.g->tmove[tg];
  if (tg < RL_T_ACT0) {
    int face = rl_option_face(s, m);
    t->kind = "option";
    if (face >= RL_FACE_COLOR0) bk_tip_title(t, "A %s city", RL_COLOR_NAMES[face - RL_FACE_COLOR0]);
    else bk_tip_title(t, "%s", OPT_TITLE[face - RL_FACE_OPT0]);
    if (turn_seat() >= 0) { /* what it does, without the title said again */
      char w[160];
      rl_choice_words(s, turn_seat(), m, w, sizeof w);
      size_t n = strlen(t->title);
      const char *rest = !strncmp(w, t->title, n) && w[n] == ':' ? w + n + 2 : w;
      if (rest[0]) bk_tip_line(t, "%c%s", rest[0] >= 'a' && rest[0] <= 'z' ? rest[0] - 32 : rest[0], rest + 1);
    }
    if (s->phase == RL_PH_BID) bk_tip_line(t, "Bid now: $%d. The last one bidding goes first and pays", s->bid);
    bk_tip_card(t, face);
    t->face_aspect = 1.2f / 0.5f;
    return;
  }
  if (tg < RL_T_SITE0) {
    say_job(s, tg - RL_T_ACT0, t);
    return;
  }
  int k = rl_mv_kind(m), a = rl_mv_a(m), b = rl_mv_b(m);
  if (k == RL_MV_GOOD) say_cube(s, a, b, t);
  else if (k == RL_MV_PLACE || k == RL_MV_TOWN || k == RL_MV_DEST) say_set(s, a, t);
  else { /* a lit edge: where the track goes */
    const rl_map_def *mp = rl_map(s->map);
    int h = k == RL_MV_START ? a : rl_next_tile(s, rl_current(s), NULL, NULL);
    t->kind = "edge";
    bk_tip_title(t, k == RL_MV_START ? "Start a link here" : "The tile leaves this way");
    choice_line(s, m, t);
    bk_tip_line(t, "%s: a tile costs $%d", GROUND[mp->terrain[h]], rl_tile_cost(s, h));
    bk_tip_line(t, "A link runs from one settlement to another; finished, it is its builder's");
  }
}

static void say_seat(const rl_state *s, int p, int f, bk_tip_text *t) {
  const rl_player *pl = &s->p[p];
  t->accent = seat_rgb(p);
  int net = rl_net_income(pl);
  switch (f) {
  case F_PANEL: {
    const bk_seat *st = &RV.g->seat[p];
    t->kind = "seat";
    bk_tip_title(t, "%s%s", T.names[p], turn_seat() == p ? ", to play" : "");
    bk_tip_line(t, "%s", st->kind == BK_SEAT_CPU ? LEVELS[st->level < 0 ? 0 : st->level > 2 ? 2 : st->level] : "A person");
    bk_tip_line(t, "$%d, %d points, %d finished link%s, %d share%s", pl->money, pl->points, rl_links_done(s, p), rl_links_done(s, p) == 1 ? "" : "s",
                pl->shares, pl->shares == 1 ? "" : "s");
    bk_tip_line(t, "If it ended now: %d points", rl_final_score(s, p));
    if (pl->action >= 0 && pl->action < RL_ACTIONS && s->action_owner[pl->action] == p) bk_tip_line(t, "Job this round: %s", RL_ACTION_NAMES[pl->action]);
    break;
  }
  case F_MONEY:
    t->kind = "money";
    bk_tip_title(t, "%s's money: $%d", T.names[p], pl->money);
    bk_tip_line(t, "Pays for tiles and the bid");
    bk_tip_line(t, "Every $%d left at the end is 1 point", RL_MONEY_PER_POINT);
    break;
  case F_POINTS:
    t->kind = "points";
    bk_tip_title(t, "%s's points: %d", T.names[p], pl->points);
    bk_tip_line(t, "From goods riding %s's links, and own links taken as points", T.names[p]);
    bk_tip_line(t, "At the end: +2 a finished link, +1 per $%d, -1 a share: %d in all now", RL_MONEY_PER_POINT, rl_final_score(s, p));
    break;
  case F_INCOME:
    t->kind = "income";
    bk_tip_title(t, "%s's money each round: %s$%d", T.names[p], net < 0 ? "-" : "+", net < 0 ? -net : net);
    bk_tip_line(t, "Income %d, plus $%d mail, less $1 for each of %d share%s", pl->income, RL_BASE_INCOME, pl->shares, pl->shares == 1 ? "" : "s");
    bk_tip_line(t, "Raise it by taking your own links' pay as income when hauling");
    bk_tip_line(t, "Short at income time: the shortfall comes off the points");
    break;
  case F_ENGINE:
    t->kind = "engine";
    bk_tip_title(t, "%s's engine: %d car%s", T.names[p], pl->engine, pl->engine == 1 ? "" : "s");
    bk_tip_line(t, "A good hauled may ride up to %d link%s", pl->engine, pl->engine == 1 ? "" : "s");
    bk_tip_line(t, "Grow it on a haul turn, or at once with the New Engine job (at most %d)", RL_MAX_ENGINE);
    break;
  default:
    t->kind = "shares";
    bk_tip_title(t, "%s's shares: %d", T.names[p], pl->shares);
    bk_tip_line(t, "Each brought $5, costs $1 every round and 1 point at the end");
    bk_tip_line(t, "Issue one while holding less than $%d; %d more allowed now", RL_SHARE_BELOW, rl_share_room(s, p));
    break;
  }
}

static bool say(thing x, bk_tip_text *t) {
  const rl_state *s = rl_game_state(RV.g);
  switch (x.what) {
  case TH_HEX: say_hex(s, x.a, t); return true;
  case TH_SET: say_set(s, x.a, t); return true;
  case TH_CUBE: say_cube(s, x.a, x.b, t); return true;
  case TH_JOB: say_job(s, x.a, t); return true;
  case TH_TARGET: say_target(s, x.a, t); return true;
  case TH_SEAT: say_seat(s, x.a, x.b, t); return true;
  case TH_ROUND:
    t->kind = "round";
    bk_tip_title(t, "Round %d of %d", s->round > s->rounds ? s->rounds : s->round, s->rounds);
    bk_tip_line(t, "A round: bid, choose jobs, lay track, haul twice, income, new goods");
    bk_tip_line(t, "The game ends after round %d: then each finished link is 2 points", s->rounds);
    return true;
  default: {
    t->kind = "order";
    char o[96] = "";
    for (int i = 0; i < s->players; i++) snprintf(o + strlen(o), sizeof o - strlen(o), "%s%s", i ? ", " : "", T.names[s->order[i]]);
    bk_tip_title(t, "Turn order");
    bk_tip_line(t, "%s", o);
    bk_tip_line(t, "Set by the bid each round: the last one bidding goes first and pays");
    return true;
  }
  }
}

static bool describe(int th, bk_tip_text *t, void *user) {
  (void)user;
  if (!RV.g->match || !T.names) { t->absent = true; return false; }
  if (th >= BK_TIP_REGION) {
    int id = th - BK_TIP_REGION;
    if (id >= T.nreg) { t->absent = true; return false; }
    return say(T.reg[id], t);
  }
  if (th >= RL_TARGETS || RV.g->tmove[th] == BK_MOVE_NONE) { t->absent = true; return false; } /* parked off the table */
  return say((thing){ TH_TARGET, (int16_t)th, 0 }, t);
}

static void region(thing x, cw_rect r) {
  if (!(r.w > 0) || !(r.h > 0)) return;
  cw_vec2 sz = cw_r2d_canvas_size();
  if (r.x + r.w < 0 || r.y + r.h < 0 || r.x > sz.x || r.y > sz.y) return;
  if (T.nreg >= BK_TIP_REGIONS_MAX) CW_FATAL("smokestack: more than %d tooltip regions", BK_TIP_REGIONS_MAX);
  T.reg[T.nreg] = x;
  bk_tip_region(T.tip, T.nreg++, r);
}

void rl_tips_init(void) {
  T.tip = bk_tip_new(&(bk_tip_desc){ .describe = describe, .kinds = KINDS, .face_kinds = FACES, .radius = 30 });
  cw_debug_i32("rl.tip_rule_missing", &RULE_MISSING);
}

static void audit_rules(const rl_state *s) {
  int miss = 0;
  for (int a = 0; a < RL_ACTIONS; a++) {
    bk_tip_text t;
    memset(&t, 0, sizeof t);
    say_job(s, a, &t);
    if (!says(&t, RL_ACTION_TEXT[a])) miss++;
  }
  RULE_MISSING = miss;
}

void rl_tips_draw(float dt, bool covered, const char *const *names) {
  if (!T.tip) return;
  T.names = names;
  T.nreg = 0;
  if (covered || !RV.g->match || bk_match_over(RV.g->match)) { bk_tip_hide(T.tip, dt); return; }
  const rl_state *s = rl_game_state(RV.g);
  const rl_map_def *mp = rl_map(s->map);
  cw_vec2 sz = cw_r2d_canvas_size();
  float u = sz.y / 1080.0f;
  if (cw_test_env("BK_TIP_SWEEP")) audit_rules(s);
  /* the valley: hexes (a settlement's hex is the settlement), then the goods, given later so they win */
  for (int h = 0; h < mp->nhex; h++) {
    t3_vec3 c = rl_hex_at(s->map, h, 0.0f);
    int set = mp->hex_set[h];
    region(set >= 0 ? (thing){ TH_SET, (int16_t)set, 0 } : (thing){ TH_HEX, (int16_t)h, 0 }, box_of(c, RL_HEX_SIZE * 0.78f, RL_HEX_SIZE * 0.66f));
  }
  for (int k = 0; k < mp->nset; k++)
    for (int i = 0; i < rl_cubes(s, k); i++) region((thing){ TH_CUBE, (int16_t)k, (int16_t)i }, around(rl_good_at(s->map, k, i), 13 * u));
  /* the job cards (with the token beside each) and the option plaques up now */
  for (int a = 0; a < RL_ACTIONS; a++) {
    t3_vec3 at = rl_act_at(s->map, a);
    region((thing){ TH_JOB, (int16_t)a, 0 }, box_of((t3_vec3){ at.x - 0.1f, at.y, at.z }, 0.88f, 0.56f));
  }
  for (int i = 0; i < RL_OPTS; i++)
    if (RV.g->tmove[RL_T_OPT0 + i] != BK_MOVE_NONE) {
      t3_vec3 at = rl_opt_at(s->map, i, rl_opt_count(s->phase));
      region((thing){ TH_TARGET, (int16_t)(RL_T_OPT0 + i), 0 }, box_of((t3_vec3){ at.x, at.y + 0.08f, at.z }, 0.6f, 0.24f));
    }
  /* the panels: the whole panel first, then its parts (the later wins under the pointer) */
  for (int p = 0; p < s->players; p++) {
    cw_rect r = rl_hud_panel_rect(p);
    float h = r.h;
    region((thing){ TH_SEAT, (int16_t)p, F_PANEL }, r);
    region((thing){ TH_SEAT, (int16_t)p, F_MONEY }, cw_rect_make(r.x + h * 0.2f, r.y + h * 0.33f, r.w * 0.53f - h * 0.2f, h * 0.36f));
    region((thing){ TH_SEAT, (int16_t)p, F_POINTS }, cw_rect_make(r.x + r.w * 0.53f, r.y + h * 0.33f, r.w * 0.45f, h * 0.36f));
    region((thing){ TH_SEAT, (int16_t)p, F_INCOME }, cw_rect_make(r.x + h * 0.2f, r.y + h * 0.69f, r.w * 0.5f - h * 0.2f, h * 0.29f));
    region((thing){ TH_SEAT, (int16_t)p, F_ENGINE }, cw_rect_make(r.x + r.w * 0.55f, r.y + h * 0.69f, r.w * 0.43f, h * 0.29f));
    region((thing){ TH_SEAT, (int16_t)p, F_SHARES }, cw_rect_make(r.x + r.w * 0.62f, r.y + h * 0.04f, r.w * 0.36f, h * 0.26f));
  }
  region((thing){ TH_ROUND, 0, 0 }, cw_rect_make(sz.x * 0.8f, sz.y * 0.015f, sz.x * 0.19f, sz.y * 0.077f));
  region((thing){ TH_ORDER, 0, 0 }, cw_rect_make(sz.x * 0.985f - sz.y * (0.032f * (float)s->players + 0.1f), sz.y * 0.095f,
                                                  sz.y * (0.032f * (float)s->players + 0.1f), sz.y * 0.04f));
  int turn = bk_match_turn(RV.g->match);
  bool person = turn >= 0 && !rl_game_is_cpu(RV.g, turn);
  if (person) bk_tip_keepout(T.tip, rl_hud_panel_rect(turn));
  bk_tip_keepout(T.tip, cw_rect_make(0, sz.y * 0.86f, sz.x, sz.y * 0.14f)); /* the band: the choice in words and the prompt */
  bk_tip_draw(T.tip, RV.g->sel, person ? turn : -1, dt);
}
