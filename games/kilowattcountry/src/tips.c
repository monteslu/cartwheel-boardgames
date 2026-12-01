/* Kilowatt Country tooltips (bk_tip.h): whatever the pad cursor is on or the pointer rests on, in words beside it, with
 * a plant card's face big above the words, and the held look closer.
 *
 * The inventory (TIP_KINDS):
 *   plant    a plant card in the market, a company's tray or set aside: its number, what it burns and stores, the
 *            cities it lights, whose, the fuel on it, what bidding on it costs (close-up: its face)
 *   deck     the face-down plant deck: plants left, what step 3 does
 *   fuel     a fuel's track: cubes left, the next price, the cheapest few, what the mover needs and can store
 *   city     a city on the map (its plinth or its name): its region, whose houses, rooms open in this step, what
 *            building there costs the mover
 *   count    a how-many chip while buying fuel: the cubes and their price
 *   option   a plate under the map: a bid, drop out, pass, done
 *   tray     a company's tray: its plants and the fuel they hold, cities they could light
 *   company  a company's panel along the top: money, cities, plants, turn order, what it lit last round
 *   round    the round line: round, step, phase, the city goal
 * Things: the cursor's targets (every one is live), and a HUD region per table thing (projected each frame) so the
 * pointer reaches every plant, city, fuel track, tray and panel whatever is legal; a target and the region at its
 * spot give the same words. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "boardkit/bk_tip.h"
#include "cartwheel/debug.h"
#include "cartwheel/render2d.h"
#include "layout.h"
#include "view.h"

static const char *const TIP_KINDS[] = { "plant", "deck", "fuel", "city", "count", "option", "tray", "company", "round", NULL };
static const char *const TIP_FACES[] = { "plant", NULL };
enum {
  R_CITY0 = 0,
  R_NAME0 = R_CITY0 + KC_NCITY,
  R_PLANT0 = R_NAME0 + KC_NCITY,
  R_FUEL0 = R_PLANT0 + KC_NPLANT,
  R_TRAY0 = R_FUEL0 + KC_NFUEL,
  R_SEAT0 = R_TRAY0 + KC_MAX_P,
  R_DECK = R_SEAT0 + KC_MAX_P,
  R_ROUND,
  R_FOCUS,
  R_COUNT
};
static bk_tip *TIP;
static const kg_game *G;
static const char *const FUEL_NAME[KC_NFUEL] = { "Coal", "Oil", "Garbage", "Uranium" };
static const uint32_t SEAT_ACCENT[KC_MAX_P] = { 0xf4b04cffu, 0x6a9cf0ffu, 0xf07c98ffu, 0x5cd29affu };

static int owner_of(const kc_state *s, int plant, int *k) {
  for (int i = 0; i < s->players; i++)
    for (int j = 0; j < 3; j++)
      if (s->p[i].plants[j] == plant) return *k = j, i;
  return -1;
}
static int mover(void) { return G->over || G->turn < 0 ? -1 : G->turn; }

static void plant_words(const kc_state *s, int plant, bk_tip_text *t) {
  const kc_plant_def *d = &kc_plants[plant];
  t->kind = "plant";
  bk_tip_title(t, "Plant %d", d->number);
  const char *drop = cw_test_env("KILOWATTCOUNTRY_TEST_RULE_WORDS"); /* drop: the first plant's rule left out (the check's control) */
  if (drop && !strcmp(drop, "drop") && plant == 0) (void)0;
  else if (d->kind == KC_K_GREEN) bk_tip_line(t, "Wind and sun: needs no fuel");
  else bk_tip_line(t, "Burns %d %s a round, stores up to %d", d->need, kc_kind_name(d->kind), d->need * 2);
  if (!(drop && !strcmp(drop, "drop") && plant == 0)) bk_tip_line(t, "Lights %d %s", d->cities, d->cities == 1 ? "city" : "cities");
  int k = 0, o = owner_of(s, plant, &k);
  if (s->loc[plant] == KC_L_MARKET) {
    int slot = 0;
    for (int i = 0; i < s->nmarket; i++)
      if (s->market[i] == plant) slot = i;
    if (s->auc_plant == plant) bk_tip_line(t, "Up for auction: high bid $%d by %s", s->auc_bid, kg_seat_name(s->auc_high));
    else if (slot < kc_market_open(s)) bk_tip_line(t, "For sale now: the opening bid is $%d", d->number);
    else bk_tip_line(t, "Coming later: not for sale yet");
  } else if (s->loc[plant] == KC_L_ASIDE) bk_tip_line(t, "Set aside: out of this game");
  else if (o >= 0) {
    t->accent = cw_hex(SEAT_ACCENT[o]);
    const kc_player *p = &s->p[o];
    bk_tip_line(t, "%s's plant", kg_seat_name(o));
    char fu[96] = "";
    for (int f = 0; f < KC_NFUEL; f++)
      if (p->fuel[f]) {
        size_t L = strlen(fu);
        snprintf(fu + L, sizeof fu - L, "%s%d %s", fu[0] ? ", " : "", p->fuel[f], kc_fuel_name(f));
      }
    if (d->kind != KC_K_GREEN) bk_tip_line(t, "%s's fuel: %s", kg_seat_name(o), fu[0] ? fu : "none");
  }
  bk_tip_card(t, plant);
}
static void city_words(const kc_state *s, int c, bk_tip_text *t) {
  t->kind = "city";
  bk_tip_title(t, "%s", kc_cities[c].name);
  if (!kc_region_in(s, kc_cities[c].region)) {
    bk_tip_line(t, "Out of play with this many companies");
    return;
  }
  char who[96] = "";
  int n = 0;
  for (int k = 0; k < 3; k++)
    if (s->occ[c][k] >= 0) {
      size_t L = strlen(who);
      snprintf(who + L, sizeof who - L, "%s%s", n++ ? ", " : "", kg_seat_name(s->occ[c][k]));
    }
  if (n) bk_tip_line(t, "Houses: %s", who);
  else bk_tip_line(t, "No houses yet");
  int rooms = s->step;
  if (n >= rooms) bk_tip_line(t, "Full in step %d (%d compan%s)", s->step, rooms, rooms == 1 ? "y" : "ies");
  else bk_tip_line(t, "Next house costs $%d (step %d: room for %d)", n == 0 ? 10 : n == 1 ? 15 : 20, s->step, rooms);
  int m = mover();
  if (m >= 0 && s->phase == KC_PH_BUILD) {
    if (kc_has_house(s, m, c)) bk_tip_line(t, "%s has a house here", kg_seat_name(m));
    else {
      int route = 0, cost = kc_build_cost(s, m, c, &route);
      if (cost >= 0) bk_tip_line(t, "%s could build here for $%d (links $%d)", kg_seat_name(m), cost, route);
    }
  }
}
static void fuel_words(const kc_state *s, int f, bk_tip_text *t) {
  t->kind = "fuel";
  bk_tip_title(t, "%s", FUEL_NAME[f]);
  int left = s->fuel_mkt[f];
  if (left) bk_tip_line(t, "%d left; the next costs $%d (the cheapest sets the price)", left, kc_fuel_price(s, f));
  else bk_tip_line(t, "None left in the market");
  int three = kc_fuel_cost(s, f, 3);
  if (three > 0) bk_tip_line(t, "Three would cost $%d", three);
  bk_tip_line(t, "%d more in the supply; the market refills a little each round", kc_bank(s, f));
  int m = mover();
  if (m >= 0) bk_tip_line(t, "%s can store %d more, needs %d to run every plant", kg_seat_name(m), kc_store_room(&s->p[m], f), kc_fuel_needed(s, m, f));
}
static void tray_words(const kc_state *s, int i, bk_tip_text *t) {
  const kc_player *p = &s->p[i];
  t->kind = "tray";
  t->accent = cw_hex(SEAT_ACCENT[i]);
  bk_tip_title(t, "%s's tray", kg_seat_name(i));
  bk_tip_line(t, "%d plant%s (three at most)", kc_nplants(p), kc_nplants(p) == 1 ? "" : "s");
  bk_tip_line(t, "With the fuel held it can light %d of %d %s", kc_can_power(p), p->ncity, p->ncity == 1 ? "city" : "cities");
  bk_tip_line(t, "Its plants could light %d with fuel", kc_capacity(p));
  bk_tip_line(t, "Fuel: %d coal, %d oil, %d garbage, %d uranium", p->fuel[KC_COAL], p->fuel[KC_OIL], p->fuel[KC_GARBAGE], p->fuel[KC_URANIUM]);
}
static void company_words(const kc_state *s, int i, bk_tip_text *t) {
  const kc_player *p = &s->p[i];
  t->kind = "company";
  t->accent = cw_hex(SEAT_ACCENT[i]);
  int ord = 0;
  for (int k = 0; k < s->players; k++)
    if (s->order[k] == i) ord = k;
  bk_tip_title(t, "%s%s", kg_seat_name(i), mover() == i ? ", to play" : "");
  bk_tip_line(t, "%s", kg_seat_cpu(G, i) ? (G->cpu_level[i] == 0 ? "Computer, Easy" : G->cpu_level[i] == 1 ? "Computer, Normal" : "Computer, Hard") : "A person");
  bk_tip_line(t, "$%d; %d of %d cities toward the end", p->money, p->ncity, kc_end_cities(s));
  bk_tip_line(t, "Number %d in turn order (most cities goes first)", ord + 1);
  bk_tip_line(t, "Last power: lit %d, earned $%d; spent $%d this round", p->powered, p->earned, p->spent);
}
static void round_words(const kc_state *s, bk_tip_text *t) {
  static const char *const PH[] = { "Plants: open an auction or pass", "Plants: a fourth plant, scrap one", "Fuel: last in order buys first",
                                    "Build: last in order builds first", "Game over" };
  t->kind = "round";
  bk_tip_title(t, "Round %d, step %d", s->round, s->step);
  bk_tip_line(t, "%s", PH[s->phase < 5 ? s->phase : 4]);
  bk_tip_line(t, "Step 2 starts at %d cities; step 3 when the deck runs out", kc_step2_cities(s));
  bk_tip_line(t, "The game ends after a company reaches %d cities", kc_end_cities(s));
}
static void option_words(const kc_state *s, const kg_target *tg, bk_tip_text *t) {
  int kind = bk_move_field(tg->move, 0);
  t->kind = "option";
  if (kind == KC_M_RAISE) {
    int bid = s->auc_bid + KC_RAISES[bk_move_field(tg->move, 1)];
    bk_tip_title(t, "Bid $%d", bid);
    bk_tip_line(t, "Raise the bid for plant %d to $%d", kc_plants[s->auc_plant].number, bid);
    bk_tip_line(t, "The last company still bidding pays its bid");
  } else if (kind == KC_M_DROP) {
    bk_tip_title(t, "Drop out");
    bk_tip_line(t, "Leave this auction (you may still buy another plant this round)");
  } else if (kind == KC_M_PASS) {
    bk_tip_title(t, "Pass");
    bk_tip_line(t, "Buy no plant this round and stay out of its auctions");
  } else {
    bk_tip_title(t, "Done");
    bk_tip_line(t, s->phase == KC_PH_FUEL ? "Stop buying fuel this round" : "Stop building this round");
  }
}

static bool describe(int thing, bk_tip_text *t, void *user) {
  (void)user;
  if (!G || !G->match || G->setup) return false;
  const kc_state *s = &G->shown;
  if (thing >= BK_TIP_REGION) {
    int id = thing - BK_TIP_REGION;
    if (id < R_NAME0) city_words(s, id - R_CITY0, t);
    else if (id < R_PLANT0) city_words(s, id - R_NAME0, t);
    else if (id < R_FUEL0) plant_words(s, id - R_PLANT0, t);
    else if (id < R_TRAY0) fuel_words(s, id - R_FUEL0, t);
    else if (id < R_SEAT0) tray_words(s, id - R_TRAY0, t);
    else if (id < R_DECK) company_words(s, id - R_SEAT0, t);
    else if (id == R_DECK) {
      t->kind = "deck";
      bk_tip_title(t, "Plant deck");
      bk_tip_line(t, "%d plant%s left, face down", kc_deck_count(s), kc_deck_count(s) == 1 ? "" : "s");
      bk_tip_line(t, "Each plant bought is replaced from it");
      bk_tip_line(t, "When it runs out, step 3 begins: all six plants for sale");
    } else if (id == R_ROUND) round_words(s, t);
    else if (id == R_FOCUS) {
      if (s->auc_plant < 0) return t->absent = true, false;
      plant_words(s, s->auc_plant, t);
    } else return false;
    return true;
  }
  if (thing < 0 || thing >= G->ntargets || G->dirty) return t->absent = true, false;
  const kg_target *tg = &G->target[thing];
  switch (tg->kind) {
  case KG_T_PLANT: plant_words(s, s->market[tg->value], t); break;
  case KG_T_OWN: {
    int plant = s->p[G->turn].plants[tg->value];
    if (plant < 0) return t->absent = true, false;
    plant_words(s, plant, t);
    bk_tip_line(t, "Scrap it for the new plant (its fuel moves if there is room)");
    break;
  }
  case KG_T_FUEL: fuel_words(s, tg->value, t); break;
  case KG_T_COUNT:
    t->kind = "count";
    bk_tip_title(t, "Buy %d %s", tg->value, kc_fuel_name(G->count_fuel));
    bk_tip_line(t, "Costs $%d now", kc_fuel_cost(s, G->count_fuel, tg->value));
    bk_tip_line(t, "%s has $%d", kg_seat_name(G->turn), s->p[G->turn].money);
    break;
  case KG_T_CITY: city_words(s, tg->value, t); break;
  case KG_T_OPTION: option_words(s, tg, t); break;
  default: return t->absent = true, false; /* the setup card's plates: the tooltip is off there */
  }
  return true;
}

/* the rule words check (kc.rule_words_missing): every plant says in words what it burns (kind and number) and how many
 * cities it lights, from kc_plants (the table the rules read). Counts the plants that do not. */
static int32_t rule_missing = -1;
static bool tip_has(const bk_tip_text *t, const char *needle) {
  if (strstr(t->title, needle)) return true;
  for (int i = 0; i < t->nlines; i++)
    if (strstr(t->lines[i], needle)) return true;
  return false;
}
static int rule_words_check(const kc_state *s) {
  int miss = 0;
  char a[96], b[64];
  for (int p = 0; p < KC_NPLANT; p++) {
    const kc_plant_def *d = &kc_plants[p];
    bk_tip_text t;
    memset(&t, 0, sizeof t);
    plant_words(s, p, &t);
    if (d->kind == KC_K_GREEN) snprintf(a, sizeof a, "needs no fuel");
    else snprintf(a, sizeof a, "Burns %d %s", d->need, kc_kind_name(d->kind));
    snprintf(b, sizeof b, "Lights %d %s", d->cities, d->cities == 1 ? "city" : "cities");
    miss += !tip_has(&t, a) || !tip_has(&t, b);
  }
  return miss;
}

void tips_init(void) {
  TIP = bk_tip_new(&(bk_tip_desc){ .describe = describe, .kinds = TIP_KINDS, .face_kinds = TIP_FACES });
  cw_debug_i32("kc.rule_words_missing", &rule_missing);
}

static cw_rect proj(t3_vec3 c, float hx, float hz) {
  float minx = 1e9f, miny = 1e9f, maxx = -1e9f, maxy = -1e9f;
  for (int i = 0; i < 4; i++) {
    cw_vec2 q = view_to_screen((t3_vec3){ c.x + (i & 1 ? hx : -hx), c.y, c.z + (i & 2 ? hz : -hz) });
    minx = fminf(minx, q.x), miny = fminf(miny, q.y), maxx = fmaxf(maxx, q.x), maxy = fmaxf(maxy, q.y);
  }
  return cw_rect_make(minx, miny, maxx - minx, maxy - miny);
}
static cw_rect irect(const int32_t *r) { return cw_rect_make((float)r[0], (float)r[1], (float)r[2], (float)r[3]); }

void tips_draw(const kg_game *g, float dt) {
  G = g;
  if (g->match && !g->setup) rule_missing = rule_words_check(&g->shown);
  if (g->setup || !g->match || g->over || g->help) {
    bk_tip_hide(TIP, dt);
    return;
  }
  const kc_state *s = &g->shown;
  cw_vec2 sz = cw_r2d_canvas_size();
  float u = sz.y / 720.0f;
  for (int i = 0; i < s->players; i++) bk_tip_region(TIP, R_TRAY0 + i, proj(ly_tray(i, s->players), LY_TRAY_W * 0.5f, LY_TRAY_D * 0.5f));
  for (int f = 0; f < KC_NFUEL; f++)
    bk_tip_region(TIP, R_FUEL0 + f, proj((t3_vec3){ LY_FUEL_X0 + LY_FUEL_W * 0.5f, 0.05f, ly_fuel_row_z(f) }, LY_FUEL_W * 0.5f, 0.5f));
  if (kc_deck_count(s) > 0) bk_tip_region(TIP, R_DECK, proj(ly_deck(), LY_CARD_W * 0.5f, LY_CARD_D * 0.5f));
  static int32_t lr[8 * KC_NCITY];
  view_label_rects(lr);
  for (int c = 0; c < KC_NCITY; c++) {
    if (!kc_region_in(s, kc_cities[c].region)) continue;
    if (lr[4 * (KC_NCITY + c) + 2] > 0) bk_tip_region(TIP, R_CITY0 + c, irect(&lr[4 * (KC_NCITY + c)]));
    if (lr[4 * c + 2] > 0) bk_tip_region(TIP, R_NAME0 + c, irect(&lr[4 * c]));
  }
  for (int p = 0; p < KC_NPLANT; p++) {
    int loc = s->loc[p];
    if (loc != KC_L_MARKET && loc != KC_L_OWNED && loc != KC_L_ASIDE) continue;
    int k = 0;
    if (loc == KC_L_OWNED && owner_of(s, p, &k) < 0) continue; /* the new plant while one is scrapped: over the tray */
    float sc = loc == KC_L_ASIDE ? LY_ASIDE_SCALE : 1;
    bk_tip_region(TIP, R_PLANT0 + p, proj(view_card_at(p), LY_CARD_W * 0.5f * sc, LY_CARD_D * 0.5f * sc));
  }
  for (int i = 0; i < s->players; i++) bk_tip_region(TIP, R_SEAT0 + i, view_hud_panel(i, s->players));
  cw_rect rr = view_round_rect(), fr = view_focus_rect();
  if (rr.w > 0) bk_tip_region(TIP, R_ROUND, rr);
  if (fr.w > 0) bk_tip_region(TIP, R_FOCUS, fr), bk_tip_keepout(TIP, fr);
  int seat = g->turn;
  bool person = seat >= 0 && !kg_seat_cpu(g, seat);
  if (person) bk_tip_keepout(TIP, view_hud_panel(seat, s->players));
  bk_tip_keepout(TIP, cw_rect_make(sz.x * 0.5f - 500 * u, 100 * u, 1000 * u, 30 * u)); /* the choice line */
  bk_tip_keepout(TIP, cw_rect_make(0, sz.y - 44 * u, sz.x, 44 * u));                  /* the prompt */
  bk_tip_draw(TIP, g->sel, person ? seat : -1, dt);
}
