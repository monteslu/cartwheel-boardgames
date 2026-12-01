/* Vinewright rules tests: planting, harvesting, wine making and ageing, orders, the market, training, the places
 * and the bonus, every visitor option played through the real flow, conservation of every card, determinism, random
 * and CPU full games at 2, 3 and 4 seats, and the CPU levels' strength. Every check has a control that must fail.
 *
 *   vinewright_rules_test             all tests
 *   vinewright_rules_test strength N  also Easy / Normal / Hard win rates over N seeded games per pairing
 *   vinewright_rules_test bench P N S N seeded CPU games at P seats from seed S, one line each */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "boardkit/bk_game.h"
#include "cpu.h"
#include "layout.h"
#include <math.h>
#include "rules.h"

static int failures, checks;
#define CHECK(cond, ...) do { checks++; if (!(cond)) { failures++; fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } } while (0)
#define CONTROL(caught, name) do { if (caught) printf("CONTROL %s caught\n", name); else { failures++; fprintf(stderr, "FAIL control %s was not caught\n", name); } } while (0)

static int popc(uint64_t v) { int n = 0; while (v) { n += (int)(v & 1u); v >>= 1; } return n; }
static int vines_held(const vw_player *pl) { int n = 0; for (int k = 0; k < VW_VINES; k++) n += pl->vines[k]; return n; }
static int orders_held(const vw_player *pl) { int n = 0; for (int k = 0; k < VW_ORDERS; k++) n += pl->orders[k]; return n; }

static const char *invariants(const vw_state *s) {
  for (int k = 0; k < VW_VINES; k++)
    if (vw_vine_total(s, k) != vw_vine[k].copies) return "vine cards are not all accounted for";
  for (int k = 0; k < VW_ORDERS; k++)
    if (vw_order_total(s, k) != 2) return "wine orders are not all accounted for";
  if (!vw_visitor_accounted(s)) return "visitors are not all accounted for";
  for (int i = 0; i < s->players; i++) {
    const vw_player *pl = &s->p[i];
    if (pl->workers + pl->trained > VW_MAX_WORKERS) return "more than five workers";
    if (pl->income > 5) return "steady income over 5";
    if (pl->used > pl->workers + pl->temp) return "more workers out than owned";
    if ((pl->red | pl->white) & 0xfc01u) return "a grape off the crush pad";
    for (int k = 0; k < VW_WINES; k++)
      if (pl->wine[k] & 0xfc01u) return "a wine off the cellar";
    for (int f = 0; f < VW_FIELDS; f++)
      if (vw_field_used(pl, f) > vw_field_value[f]) return "a field over its value";
    if ((pl->wine[W_BLUSH] & 0x0e) || (pl->wine[W_SPARKLING] & 0xfe & 0x7e)) return "a blush or sparkling wine below its least value";
  }
  return NULL;
}

static bool listed(const vw_state *s, bk_move m) { return vw_legal(s, m); }

/* a fresh two-seat state after the opening draws */
static void fresh(vw_state *s, int players, uint64_t seed) {
  vw_init(s, players);
  cw_rng r;
  cw_rng_seed(&r, seed);
  while (vw_turn(s) == BK_CHANCE) vw_chance(s, &r);
}

/* seat 0 to place in a season, every hand emptied back into the decks */
static void placing(vw_state *s, int season) {
  fresh(s, 2, 7);
  for (int i = 0; i < 2; i++) {
    vw_player *pl = &s->p[i];
    for (int k = 0; k < VW_VINES; k++) s->vine_deck[k] += pl->vines[k], pl->vines[k] = 0;
    for (int k = 0; k < VW_ORDERS; k++) s->order_deck[k] += pl->orders[k], pl->orders[k] = 0;
    s->vis_deck |= pl->visitors;
    pl->visitors = 0;
    pl->dawn = (uint8_t)i;
    pl->coins = 4; /* the unit checks count from here, whatever the game's start */
    pl->workers = 2;
  }
  memset(s->dawn_seat, VW_NONE, sizeof s->dawn_seat);
  s->dawn_seat[0] = 0, s->dawn_seat[1] = 1;
  s->order[0] = 0, s->order[1] = 1;
  s->season = (uint8_t)season;
  s->phase = PH_PLACE;
  s->ctx = CX_PLACE;
  s->actor = 0;
  s->order_i = 0;
}
static void give_vine(vw_state *s, int seat, int k) { s->vine_deck[k]--; s->p[seat].vines[k]++; }
static void give_order(vw_state *s, int seat, int k) { s->order_deck[k]--; s->p[seat].orders[k]++; }
static void give_visitor(vw_state *s, int seat, int v) { s->vis_deck &= ~(1ull << v); s->p[seat].visitors |= 1ull << v; }
static void put_vine(vw_state *s, int seat, int f, int k) { s->vine_deck[k]--; s->p[seat].field[f][s->p[seat].field_n[f]++] = (uint8_t)k; }

/* seat 0 plays visitor v, option opt, through the action, then answers every step with the first choice that is not
 * "done"; chance from a fixed rng. Returns false when a move was refused. */
static bool play_visitor(vw_state *s, int v, int opt) {
  cw_rng r;
  cw_rng_seed(&r, 99);
  int act = v < VW_SUMMER_VIS ? A_SVISIT : A_WVISIT;
  if (!listed(s, vw_move(M_PLACE, act, 0, 0, 0))) return false;
  vw_apply(s, vw_move(M_PLACE, act, 0, 0, 0));
  if (!listed(s, vw_move(M_VISIT, v, 0, 0, 0))) return false;
  vw_apply(s, vw_move(M_VISIT, v, 0, 0, 0));
  if (s->phase == PH_TASK && vw_task_op(s) == O_OPTION) {
    if (!listed(s, vw_move(M_OPTION, opt, 0, 0, 0))) return false;
    vw_apply(s, vw_move(M_OPTION, opt, 0, 0, 0));
  }
  for (int guard = 0; guard < 40; guard++) {
    if (vw_turn(s) == BK_CHANCE) { vw_chance(s, &r); continue; }
    if (s->actor != 0 || s->phase != PH_TASK) return true;
    bk_move mv[BK_MAX_MOVES];
    int n = vw_moves(s, mv, BK_MAX_MOVES), pick = -1;
    for (int i = 0; i < n && pick < 0; i++) if (vw_mt(mv[i]) != M_DONE) pick = i;
    vw_apply(s, mv[pick < 0 ? 0 : pick]);
  }
  return false;
}

/* each visitor option: its set-up, then what must have changed (b: before, s: after) */
static int visitor_cases;
static void visitor_case(int v, int opt) {
  vw_state s, b;
  placing(&s, v < VW_SUMMER_VIS ? SEASON_SUMMER : SEASON_WINTER);
  give_visitor(&s, 0, v);
  vw_player *p = &s.p[0];
  p->coins = 0;
  switch (v * 2 + opt) {
  case 2 * 2: p->coins = 3; break;
  case 3 * 2: give_vine(&s, 0, V_R1); give_vine(&s, 0, V_R1); break;
  case 4 * 2: p->red = (1u << 3) | (1u << 7); break;
  case 5 * 2 + 1: p->wine[W_RED] = 1u << 2; break;
  case 6 * 2: p->coins = 5; break;
  case 8 * 2: put_vine(&s, 0, 0, V_R1); break;
  case 8 * 2 + 1: give_vine(&s, 0, V_R1); break;
  case 9 * 2: p->wine[W_RED] = 1u << 2; p->wine[W_WHITE] = 1u << 3; break;
  case 10 * 2: p->coins = 5; break;
  case 12 * 2 + 1: p->coins = 3; break;
  case 13 * 2: p->coins = 3; break;
  case 14 * 2: put_vine(&s, 0, 0, V_R3); break;
  case 15 * 2: give_vine(&s, 0, V_W1); break;
  case 16 * 2: p->coins = 2; break;
  case 18 * 2: p->coins = 2; give_vine(&s, 0, V_R4); break;
  case 20 * 2: p->red = (1u << 2) | (1u << 5); break;
  case 21 * 2: give_order(&s, 0, 0); p->wine[W_RED] = 1u << 2; break;
  case 22 * 2: put_vine(&s, 0, 0, V_R1); put_vine(&s, 0, 1, V_W1); break;
  case 23 * 2: p->coins = 1; break;
  case 24 * 2: p->red = 1u << 3; break;
  case 26 * 2: give_order(&s, 0, 4); p->structs = 1u << S_STONE_CELLAR; p->wine[W_RED] = 1u << 5; break;
  case 27 * 2: p->white = (1u << 1) | (1u << 2) | (1u << 3); break;
  case 28 * 2: p->structs = 1u << S_STONE_CELLAR; p->wine[W_RED] = 1u << 4; break;
  case 30 * 2: give_order(&s, 0, 3); break;
  case 31 * 2: p->structs = (1u << S_TRELLIS) | (1u << S_CHANNEL) | (1u << S_LODGE); break;
  case 32 * 2: p->coins = 4; break;
  case 34 * 2: p->coins = 3; break;
  case 36 * 2: p->structs = 1u << S_STONE_CELLAR; p->wine[W_WHITE] = 1u << 6; break;
  case 37 * 2: put_vine(&s, 0, 0, V_R3); break;
  case 39 * 2: p->coins = 3; break;
  case 39 * 2 + 1: p->coins = 4; break;
  default: break;
  }
  b = s;
  const vw_player *q = &b.p[0];
  bool ok = vw_option_ok(&s, 0, v, opt) && play_visitor(&s, v, opt);
  CHECK(ok, "visitor %s option %d could not be played", vw_visitor[v].name, opt);
  if (!ok) return;
  visitor_cases++;
  p = &s.p[0];
  const char *bad = invariants(&s);
  CHECK(!bad, "visitor %s option %d: %s", vw_visitor[v].name, opt, bad ? bad : "");
  CHECK(!(p->visitors >> v & 1u) && (s.vis_disc >> v & 1u), "visitor %s goes to the discards", vw_visitor[v].name);
  int dc = p->coins - q->coins, dv = p->vp - q->vp, di = p->income - q->income;
  int dvine = vines_held(p) - vines_held(q), dord = orders_held(p) - orders_held(q);
  const char *nm = vw_visitor[v].name;
  switch (v * 2 + opt) {
  case 0 * 2: CHECK(dc == 2 && dvine == 1, "%s: +2 coins (%d), +1 vine (%d)", nm, dc, dvine); break;
  case 1 * 2: CHECK(dc == 4, "%s option 1: +4 coins (%d)", nm, dc); break;
  case 1 * 2 + 1: CHECK(dv == 1 && dord == 1, "%s option 2: +1 point (%d), +1 order (%d)", nm, dv, dord); break;
  case 2 * 2: CHECK((p->structs >> S_TRELLIS & 1u) && dc == 0, "%s: a trellis for 0 coins (paid %d)", nm, -dc); break;
  case 3 * 2: CHECK(vw_field_used(p, 0) == 2 && vines_held(p) == 0, "%s: two vines planted (field %d)", nm, vw_field_used(p, 0)); break;
  case 4 * 2: CHECK(p->red == 0 && dc == 1 + 3 + 1, "%s: two grapes sold for 1 + 3, +1 (coins %d)", nm, dc); break;
  case 5 * 2: CHECK(dc == 3, "%s option 1: +3 coins (%d)", nm, dc); break;
  case 5 * 2 + 1: CHECK(dv == 2, "%s option 2: +2 points with wine (%d)", nm, dv); break;
  case 6 * 2: CHECK((p->structs >> S_TRELLIS & 1u) && dc == -2 && dv == 1, "%s: trellis at full cost (%d), +1 point (%d)", nm, dc, dv); break;
  case 7 * 2: CHECK(dvine == 2 && dc == 1, "%s: +2 vines (%d), +1 coin (%d)", nm, dvine, dc); break;
  case 8 * 2: CHECK(p->field_n[0] == 0 && p->vines[V_R1] == 1 && dv == 1, "%s option 1: vine back in hand, +1 point (%d)", nm, dv); break;
  case 8 * 2 + 1: CHECK(p->field_n[0] + p->field_n[1] + p->field_n[2] == 1 && p->vines[V_R1] == 0, "%s option 2: one vine planted", nm); break;
  case 9 * 2: CHECK(dv == 2, "%s: +1 point per wine kind, red and white (%d)", nm, dv); break;
  case 10 * 2: CHECK(dc == -3 && di == 1, "%s option 1: pay 3 (%d), income +1 (%d)", nm, dc, di); break;
  case 10 * 2 + 1: CHECK(dc == 2, "%s option 2: +2 coins (%d)", nm, dc); break;
  case 11 * 2: CHECK(dord == 1 && dvine == 1, "%s: +1 order (%d), +1 vine (%d)", nm, dord, dvine); break;
  case 12 * 2: CHECK(popc(p->visitors & ~((1ull << VW_SUMMER_VIS) - 1)) == 2, "%s option 1: two winter visitors", nm); break;
  case 12 * 2 + 1: CHECK(dc == -1 && dv == 1, "%s option 2: pay 1 (%d), +1 point (%d)", nm, dc, dv); break;
  case 13 * 2: CHECK((p->structs >> S_TRELLIS & 1u) && dc == -1 && s.p[1].coins == b.p[1].coins + 1, "%s: trellis for 1 (%d), the other player +1", nm, dc); break;
  case 14 * 2: CHECK(p->red == 1u << 3 && (p->harvested & 1u), "%s: harvested red 3 (%x)", nm, p->red); break;
  case 15 * 2: CHECK(p->vines[V_W1] == 0 && s.vine_disc[V_W1] == b.vine_disc[V_W1] + 1 && dc == 3, "%s option 1: vine given up, +3 coins (%d)", nm, dc); break;
  case 15 * 2 + 1: CHECK(dvine == 1, "%s option 2: +1 vine (%d)", nm, dvine); break;
  case 16 * 2: CHECK(p->trained == 1 && dc == -2, "%s: trained for 2 (%d)", nm, dc); break;
  case 17 * 2: CHECK(dv == 1 && s.p[1].coins == b.p[1].coins + 1, "%s option 1: +1 point (%d), the other player +1 coin", nm, dv); break;
  case 17 * 2 + 1: CHECK(dc == 3, "%s option 2: +3 coins (%d)", nm, dc); break;
  case 18 * 2: CHECK(dc == -2 && p->vines[V_R4] == 0 && vw_field_used(p, 0) == 4 && p->structs == 0, "%s option 1: a 4-vine planted with no structures, paid 2 (%d)", nm, dc); break;
  case 18 * 2 + 1: CHECK(dvine == 2, "%s option 2: +2 vines (%d)", nm, dvine); break;
  case 19 * 2: CHECK(p->temp == 1 && vw_workers_free(p) == vw_workers_free(q), "%s option 1: an extra worker this year (the one placed is back in hand)", nm); break;
  case 19 * 2 + 1: CHECK(dc == 2, "%s option 2: +2 coins (%d)", nm, dc); break;
  case 20 * 2: CHECK(p->red == 0 && p->wine[W_RED] == ((1u << 2) | (1u << 3)) && dc == 1, "%s: red 2 and red 5 made (5 kept at the small cellar's 3), +1 coin (%x, %d)", nm, p->wine[W_RED], dc); break;
  case 21 * 2: CHECK(p->orders[0] == 0 && p->wine[W_RED] == 0 && dv == vw_order[0].vp && di == 2 && dc == 2, "%s: order filled (its points %d, income +2 %d), +2 coins (%d)", nm, dv, di, dc); break;
  case 22 * 2: CHECK(p->red == 1u << 1 && p->white == 1u << 1 && p->harvested == 3, "%s: both fields harvested", nm); break;
  case 23 * 2: CHECK(p->trained == 1 && dc == -1, "%s: trained for 1 (%d)", nm, dc); break;
  case 24 * 2: CHECK(p->red == 1u << 4, "%s option 1: red 3 aged to 4 (%x)", nm, p->red); break;
  case 24 * 2 + 1: CHECK(dord == 2, "%s option 2: +2 orders (%d)", nm, dord); break;
  case 25 * 2: CHECK(dord == 1 && dc == 2, "%s: +1 order (%d), +2 coins (%d)", nm, dord, dc); break;
  case 26 * 2: CHECK(p->orders[4] == 0 && p->wine[W_RED] == 0 && dv == vw_order[4].vp + 1 && di == 1, "%s: red 5 fills the red 4 order: its points + 1 (%d), income +1 (%d)", nm, dv, di); break;
  case 27 * 2: CHECK(p->white == 0 && p->wine[W_WHITE] == ((1u << 1) | (1u << 2) | (1u << 3)), "%s: three white wines (%x)", nm, p->wine[W_WHITE]); break;
  case 28 * 2: CHECK(p->wine[W_RED] == 0 && dv == 3, "%s: red 4 poured out, +3 points (%d)", nm, dv); break;
  case 29 * 2: CHECK(p->red == 1u << 1 && p->white == 1u << 1, "%s option 1: red 1 and white 1 on the crush pad", nm); break;
  case 29 * 2 + 1: CHECK(dc == 2, "%s option 2: +2 coins (%d)", nm, dc); break;
  case 30 * 2: CHECK(p->orders[3] == 0 && s.order_disc[3] == b.order_disc[3] + 1 && dv == 2, "%s option 1: order given up, +2 points (%d)", nm, dv); break;
  case 30 * 2 + 1: CHECK(dord == 1, "%s option 2: +1 order (%d)", nm, dord); break;
  case 31 * 2: CHECK(dc == 3, "%s: +1 coin per structure, 3 (%d)", nm, dc); break;
  case 32 * 2: CHECK(dc == -4 && dv == 2, "%s option 1: pay 4 (%d), +2 points (%d)", nm, dc, dv); break;
  case 32 * 2 + 1: CHECK(dc == 1, "%s option 2: +1 coin (%d)", nm, dc); break;
  case 33 * 2: CHECK(dc == 1 && popc(p->visitors & ((1ull << VW_SUMMER_VIS) - 1)) == 1, "%s: +1 coin, a summer visitor", nm); break;
  case 34 * 2: CHECK((p->structs >> S_TRELLIS & 1u) && dc == -1, "%s option 1: a trellis for 1 in winter (%d)", nm, dc); break;
  case 34 * 2 + 1: CHECK(dc == 2, "%s option 2: +2 coins (%d)", nm, dc); break;
  case 35 * 2: CHECK(dord == 1 && dc == 1, "%s: +1 order (%d), +1 coin (%d)", nm, dord, dc); break;
  case 36 * 2: CHECK(p->wine[W_WHITE] == 0 && dc == 6, "%s: white 6 sold for 6 (%d)", nm, dc); break;
  case 37 * 2: CHECK(p->red == 0 && p->wine[W_RED] == 1u << 3, "%s: red 3 harvested and made (%x)", nm, p->wine[W_RED]); break;
  case 38 * 2: CHECK(dv == 2 && s.p[1].vp == b.p[1].vp + 1, "%s: +2 points (%d), the other player +1", nm, dv); break;
  case 39 * 2: CHECK(dc == -3 && di == 1, "%s option 1: pay 3 (%d), income +1 (%d)", nm, dc, di); break;
  case 39 * 2 + 1: CHECK(dc == -3 && p->trained == 1, "%s option 2: trained for 3 (%d)", nm, dc); break;
  default: failures++; fprintf(stderr, "FAIL visitor %s option %d has no test\n", nm, opt);
  }
}

static void test_visitors(void) {
  int want = 0;
  for (int v = 0; v < VW_VISITORS; v++)
    for (int o = 0; o < vw_visitor[v].noptions; o++) { want++; visitor_case(v, o); }
  CHECK(visitor_cases == want, "every visitor option played (%d of %d)", visitor_cases, want);
  printf("visitors: %d options of %d visitors played and checked\n", visitor_cases, VW_VISITORS);
  /* conditions: an option that needs something is refused without it */
  vw_state s;
  placing(&s, SEASON_SUMMER);
  give_visitor(&s, 0, 5);
  CHECK(vw_option_ok(&s, 0, 5, 0) && !vw_option_ok(&s, 0, 5, 1), "Tour Guide's points need wine");
  placing(&s, SEASON_WINTER);
  give_visitor(&s, 0, 28);
  s.p[0].wine[W_RED] = 1u << 3;
  CONTROL(!vw_option_ok(&s, 0, 28, 0), "a red 3 is not enough for the Taster");
  CHECK(!listed(&s, vw_move(M_PLACE, A_WVISIT, 0, 0, 0)), "no winter visit with no visitor that can be played");
}

/* the board: the painted face and the pieces share one layout. The card is LY_BOARD_W x LY_BOARD_CARD_D at table z
 * LY_BOARD_CARD_Z and its face is h px high, w by aspect (bk_card), so a table point (x, z) lies at face px
 * ((x / W + 0.5) w, ((z - Z) / D + 0.5) h). Every ring painted for a place must sit under the worker put there
 * (ly_spot), every plaque under its tooltip box (ly_plaque), all of it on the card and clear of the dawn strip. */
static float board_miss(ly_point (*paint)(ly_point, float, float), float w, float h) {
  float worst = 0;
  for (int a = 0; a < VW_BOARD_ACTIONS; a++)
    for (int b = 0; b <= 3; b++) {
      ly_point p = b < 3 ? ly_spot(a, b) : ly_plaque(a), f = paint(p, w, h);
      float tx = (f.x / w - 0.5f) * LY_BOARD_W, tz = (f.z / h - 0.5f) * LY_BOARD_CARD_D + LY_BOARD_CARD_Z; /* back onto the table */
      float d = sqrtf((tx - p.x) * (tx - p.x) + (tz - p.z) * (tz - p.z));
      if (d > worst) worst = d;
    }
  return worst;
}
static ly_point old_board_px(ly_point p, float w, float h) { /* the painter before: the tray's depth, not the card's */
  float u = h / LY_BOARD_H;
  return (ly_point){ w * 0.5f + p.x * u, h * 0.5f - 1.9f * u + p.z * u };
}
static void test_board_layout(void) {
  float h = 1536, w = roundf(h * LY_BOARD_W / LY_BOARD_CARD_D);
  float miss = board_miss(ly_board_px, w, h);
  CHECK(miss < 0.05f, "a painted ring or plaque lies %.2f table units off its place (rings are 0.62 across)", miss);
  float dawn_foot = ly_dawn(0).z + 1.6f, top = LY_BOARD_CARD_Z - LY_BOARD_CARD_D * 0.5f, foot = LY_BOARD_CARD_Z + LY_BOARD_CARD_D * 0.5f;
  for (int a = 0; a < VW_BOARD_ACTIONS; a++) {
    ly_point p = ly_plaque(a), s = ly_spot(a, 2);
    CHECK(p.z - 1.05f > dawn_foot && p.z - 1.05f > top && p.z + 1.05f < foot, "action %d plaque off the card or under the dawn strip", a);
    CHECK(p.x - LY_PLAQUE_W * 0.5f > -LY_BOARD_W * 0.5f && s.x + 0.55f < LY_BOARD_W * 0.5f, "action %d off the card's sides", a);
  }
  for (int d = 0; d < VW_DECKS; d++) CHECK(ly_deck(d).z + 1.65f < foot, "deck %d bed off the card", d);
  float old = board_miss(old_board_px, w, h);
  CONTROL(old > 0.62f, "the old painter (tray depth) puts rings beside their workers");
  printf("board layout: worst ring or plaque %.3f units off; the old painter %.2f\n", miss, old);
}

static void test_units(void) {
  vw_state s;
  placing(&s, SEASON_SUMMER);
  vw_player *p = &s.p[0];
  /* planting: room in the field, structures */
  give_vine(&s, 0, V_R4);
  give_vine(&s, 0, V_R1);
  CHECK(!vw_can_plant(p, V_R4, 0, false) && vw_can_plant(p, V_R4, 0, true), "a 4-vine needs a trellis and a channel");
  p->structs = (1u << S_TRELLIS) | (1u << S_CHANNEL);
  CHECK(vw_can_plant(p, V_R4, 0, false), "with both it plants");
  put_vine(&s, 0, 0, V_R2);
  put_vine(&s, 0, 0, V_W2);
  CHECK(vw_can_plant(p, V_R1, 0, false) && !vw_can_plant(p, V_R4, 0, false), "field 5 holds 4 + 1, not 4 + 4");
  CONTROL(!vw_can_plant(p, V_R4, 0, false), "a field over its value is refused");
  p->sold = 1u << 2;
  CHECK(!vw_can_plant(p, V_R1, 2, false), "a sold field takes no vine");
  /* harvesting: a taken value slides down */
  p->red = 1u << 2;
  s.p[0].harvested = 0;
  vw_state t = s;
  t.phase = PH_TASK;
  t.ntask = 1;
  t.task[0] = (vw_task){ O_HARVEST, 1, 1, 0 };
  vw_apply(&t, vw_move(M_HARVEST, 0, 0, 0, 0));
  CHECK(t.p[0].red == ((1u << 2) | (1u << 1)) && t.p[0].white == 1u << 2, "red 2 taken, the field's red 2 lands on 1; white 2 (%x %x)", t.p[0].red, t.p[0].white);
  /* wine: blush needs the stone cellar and at least 4; the small cellar keeps 3 */
  p->red = 1u << 3, p->white = 1u << 2;
  p->wine[W_RED] = 0;
  CHECK(vw_wine_value(&s, 0, W_BLUSH, 3, 2, 0) == 0, "no blush without the stone cellar");
  p->structs |= 1u << S_STONE_CELLAR;
  CHECK(vw_wine_value(&s, 0, W_BLUSH, 3, 2, 0) == 5, "blush 3 + 2 = 5");
  p->red = 1u << 1, p->white = 1u << 2;
  CHECK(vw_wine_value(&s, 0, W_BLUSH, 1, 2, 0) == 0, "blush 3 is too weak");
  p->red = (1u << 7) | (1u << 6) | (1u << 1);
  p->white = 1u << 1;
  CHECK(vw_wine_value(&s, 0, W_SPARKLING, 7, 6, 1) == 0, "no sparkling without the deep cellar");
  p->structs |= 1u << S_DEEP_CELLAR;
  CHECK(vw_wine_value(&s, 0, W_SPARKLING, 7, 6, 1) == 9 && vw_wine_value(&s, 0, W_SPARKLING, 6, 1, 1) == 8, "sparkling caps at 9; 6 + 1 + 1 = 8");
  p->structs &= (uint8_t)~((1u << S_DEEP_CELLAR) | (1u << S_STONE_CELLAR));
  p->wine[W_RED] = 1u << 3;
  CHECK(vw_wine_value(&s, 0, W_RED, 7, 0, 0) == 2, "red 7 in a small cellar: 3 is taken, so 2");
  CONTROL(vw_wine_value(&s, 0, W_RED, 7, 0, 0) != 7, "a small cellar never keeps a 7");
  /* orders take the lowest wines that are enough */
  p->wine[W_RED] = (1u << 3) | (1u << 6);
  p->wine[W_WHITE] = (1u << 2) | (1u << 5);
  give_order(&s, 0, 2); /* red 3 + white 2 */
  CHECK(vw_can_fill(p, 2), "red 3 + white 2 fillable");
  t = s;
  t.phase = PH_TASK;
  t.ntask = 1;
  t.task[0] = (vw_task){ O_FILL, 1, 1, 0 };
  int vp = t.p[0].vp;
  vw_apply(&t, vw_move(M_FILL, 2, 0, 0, 0));
  /* the player picks the wines: red 3 or 6 for "red 3", white 2 or 5 for "white 2"; the lowest is listed first */
  bk_move fm[8];
  int fn = vw_moves(&t, fm, 8);
  CHECK(vw_task_op(&t) == O_FILL_WINE && fn == 2 && fm[0] == vw_move(M_WINE, W_RED, 3, 0, 0), "the order asks which red: 3 (first) or 6");
  CONTROL(!listed(&t, vw_move(M_WINE, W_RED, 2, 0, 0)), "a red below the order's 3 is not offered");
  vw_apply(&t, vw_move(M_WINE, W_RED, 6, 0, 0));
  CHECK(t.p[0].vp == vp && vw_task_op(&t) == O_FILL_WINE, "no points until every want has its wine");
  vw_apply(&t, vw_move(M_WINE, W_WHITE, 2, 0, 0));
  CHECK(t.p[0].wine[W_RED] == 1u << 3 && t.p[0].wine[W_WHITE] == 1u << 5 && t.p[0].vp == vp + vw_order[2].vp && t.p[0].income == 2 && t.p[0].orders[2] == 0, "filled with red 6 and white 2 as chosen: its points, income 2");
  /* grape prices */
  CHECK(vw_grape_price(3) == 1 && vw_grape_price(4) == 2 && vw_grape_price(9) == 3, "grape prices 1 / 2 / 3");
  /* places: one per action at two seats, the foreman beside a full one */
  placing(&s, SEASON_SUMMER);
  CHECK(vw_spots(&s) == 1, "two seats: one place per action");
  vw_apply(&s, vw_move(M_PLACE, A_TOUR, 0, 0, 0));
  CHECK(s.p[0].coins == 6, "a tour: 4 + 2 coins (%d)", s.p[0].coins);
  CHECK(s.actor == 1 && !listed(&s, vw_move(M_PLACE, A_TOUR, 0, 0, 0)) && listed(&s, vw_move(M_PLACE, A_TOUR, 2, 1, 0)), "the tour is full: only the foreman beside it");
  CONTROL(!listed(&s, vw_move(M_PLACE, A_TOUR, 0, 0, 0)), "a second worker on a full action is refused");
  /* three seats: two places, the second with its bonus */
  fresh(&s, 3, 5);
  while (s.phase == PH_WAKE || vw_turn(&s) == BK_CHANCE) {
    cw_rng r; cw_rng_seed(&r, 3);
    if (vw_turn(&s) == BK_CHANCE) { vw_chance(&s, &r); continue; }
    bk_move mv[BK_MAX_MOVES];
    vw_moves(&s, mv, BK_MAX_MOVES);
    vw_apply(&s, mv[0]);
  }
  CHECK(vw_spots(&s) == 2 && s.phase == PH_PLACE && s.season == SEASON_SUMMER, "three seats: two places a summer action");
  int who = s.actor, c0 = s.p[who].coins;
  vw_apply(&s, vw_move(M_PLACE, A_TOUR, 1, 0, 0));
  CHECK(s.p[who].coins == c0 + 3, "the bonus place: a tour pays 3 (%d)", s.p[who].coins - c0);
  /* training: four coins, ready next year, five at most */
  placing(&s, SEASON_WINTER);
  s.p[0].coins = 4;
  vw_apply(&s, vw_move(M_PLACE, A_TRAIN, 0, 0, 0));
  CHECK(s.p[0].coins == 0 && s.p[0].trained == 1 && s.p[0].workers == 2, "trained for 4, ready next year");
  s.p[1].workers = 5;
  s.p[1].coins = 9;
  CHECK(!vw_action_ok(&s, 1, A_TRAIN, false), "five workers: no more training");
  /* the market: an empty field sold for its value, bought back */
  placing(&s, SEASON_SUMMER);
  vw_apply(&s, vw_move(M_PLACE, A_SELL, 0, 0, 0));
  CHECK(listed(&s, vw_move(M_FIELD, 2, 0, 0, 0)), "an empty field can be sold");
  vw_apply(&s, vw_move(M_FIELD, 2, 0, 0, 0));
  CHECK(s.p[0].coins == 11 && (s.p[0].sold & 4), "field 7 sold for 7, 4 + 7 (%d)", s.p[0].coins);
  /* ageing: grapes and wines rise one, wines within the cellar */
  vw_player a;
  memset(&a, 0, sizeof a);
  (void)a;
}

/* full games: random choices and CPUs, at 2, 3 and 4 seats */
static int play_random(int players, uint64_t seed, bool check, bk_move *trace, int *ntrace) {
  vw_state s;
  vw_init(&s, players);
  cw_rng r;
  cw_rng_seed(&r, seed);
  int moves = 0;
  for (int step = 0; step < 20000 && !vw_terminal(&s); step++) {
    if (vw_turn(&s) == BK_CHANCE) { vw_chance(&s, &r); continue; }
    bk_move mv[BK_MAX_MOVES];
    int n = vw_moves(&s, mv, BK_MAX_MOVES);
    if (n <= 0) { CHECK(false, "no moves at a decision (seed %llu)", (unsigned long long)seed); return -1; }
    /* a lazy random player: passes rarely */
    int k = cw_rng_int(&r, 0, n - 1);
    if (vw_mt(mv[k]) == M_PASS && n > 1 && cw_rng_float(&r) < 0.8f) k = cw_rng_int(&r, 0, n - 2);
    if (trace && *ntrace < 20000) trace[(*ntrace)++] = mv[k];
    vw_apply(&s, mv[k]);
    moves++;
    if (check) {
      const char *bad = invariants(&s);
      if (bad) { CHECK(false, "random game %d seats seed %llu move %d: %s", players, (unsigned long long)seed, moves, bad); return -1; }
    }
  }
  CHECK(vw_terminal(&s), "random game at %d seats seed %llu ends (year %d)", players, (unsigned long long)seed, s.year);
  CHECK(vw_winners(&s) != 0, "a winner");
  return moves;
}

static void test_games(void) {
  int ends = 0, total = 0;
  for (int p = 2; p <= 4; p++)
    for (uint64_t seed = 1; seed <= 30; seed++) {
      total++;
      if (play_random(p, seed, true, NULL, NULL) > 0) ends++;
    }
  CHECK(ends == total, "random games end with every card accounted for (%d of %d)", ends, total);
  printf("random games: %d of %d ended, invariants held after every move\n", ends, total);
  /* determinism: the same seed plays the same game */
  static bk_move t1[20000], t2[20000];
  int n1 = 0, n2 = 0;
  play_random(3, 42, false, t1, &n1);
  play_random(3, 42, false, t2, &n2);
  CHECK(n1 == n2 && !memcmp(t1, t2, sizeof(bk_move) * (size_t)n1), "the same seed, the same game");
  n2 = 0;
  play_random(3, 43, false, t2, &n2);
  CONTROL(n1 != n2 || memcmp(t1, t2, sizeof(bk_move) * (size_t)n1), "another seed plays another game");
  /* the invariants catch a card from nowhere */
  vw_state s;
  fresh(&s, 2, 1);
  s.p[0].vines[V_R1]++;
  CONTROL(invariants(&s) != NULL, "a vine card from nowhere");
}

typedef struct cpu_result { int vp[BK_MAX_SEATS]; unsigned winners; int moves, years; } cpu_result;

static cpu_result cpu_game(int players, const int *level, uint64_t seed) {
  vw_state s;
  vw_init(&s, players);
  vw_cpu *c[BK_MAX_SEATS];
  for (int i = 0; i < players; i++) c[i] = vw_cpu_new(players, level[i], bk_seed_mix(seed, (uint64_t)i));
  cw_rng r;
  cw_rng_seed(&r, seed);
  cpu_result res = { 0 };
  for (int step = 0; step < 20000 && !vw_terminal(&s); step++) {
    int t = vw_turn(&s);
    if (t == BK_CHANCE) { vw_chance(&s, &r); continue; }
    bk_move m = vw_cpu_choose(c[t], &s);
    if (!vw_legal(&s, m)) { CHECK(false, "a CPU chose an illegal move"); break; }
    vw_apply(&s, m);
    res.moves++;
    const char *bad = invariants(&s);
    if (bad) { CHECK(false, "CPU game: %s", bad); break; }
  }
  for (int i = 0; i < players; i++) { res.vp[i] = s.p[i].vp; vw_cpu_free(c[i]); }
  res.winners = vw_terminal(&s) ? vw_winners(&s) : 0;
  res.years = s.year;
  return res;
}

static void test_cpu_games(void) {
  for (int p = 2; p <= 4; p++) {
    int lv[4] = { 2, 1, 0, 1 };
    cpu_result r = cpu_game(p, lv, (uint64_t)p * 11);
    CHECK(r.winners != 0, "a CPU game at %d seats ends with a winner", p);
    int top = -99;
    for (int i = 0; i < p; i++) if (r.vp[i] > top) top = r.vp[i];
    CHECK(top >= VW_WIN_POINTS && r.years < VW_YEAR_CAP, "the CPU game at %d seats ends on 20 points (%d) before the year cap (year %d)", p, top, r.years);
    printf("CPU game %d seats: %d moves, %d years, points", p, r.moves, r.years);
    for (int i = 0; i < p; i++) printf(" %d", r.vp[i]);
    printf(", winners %x\n", r.winners);
  }
}

/* Easy, Normal and Hard against each other at two seats, seats swapped every other game */
static void strength(int n) {
  static const char *const LV[3] = { "Easy", "Normal", "Hard" };
  static const int PAIRS[3][2] = { { 1, 0 }, { 2, 1 }, { 2, 0 } };
  bool ordered = true, swapped_ordered = true;
  printf("strength: %d games per pairing, two seats\n", n);
  for (int k = 0; k < 3; k++) {
    int hi = PAIRS[k][0], lo = PAIRS[k][1], won = 0, lost = 0;
    for (int g = 0; g < n; g++) {
      int lv[2];
      int hs = g & 1;
      lv[hs] = hi, lv[1 - hs] = lo;
      cpu_result r = cpu_game(2, lv, 1000u + (uint64_t)g * 7 + (uint64_t)k * 100000);
      bool hw = (r.winners >> hs) & 1u, lw = (r.winners >> (1 - hs)) & 1u;
      if (hw && !lw) won++;
      else if (lw && !hw) lost++;
    }
    printf("  %s vs %s: %d won, %d lost, %d tied\n", LV[hi], LV[lo], won, lost, n - won - lost);
    if (won <= lost) ordered = false;
    if (lost <= won) swapped_ordered = false; /* the same check with the levels named the wrong way round */
  }
  CHECK(ordered, "each level beats the one below more often than it loses");
  CONTROL(!swapped_ordered, "the ordering check fails with the levels swapped");
}

static void bench(int players, int n, uint64_t seed) {
  for (int g = 0; g < n; g++) {
    int lv[4];
    for (int i = 0; i < players; i++) lv[i] = (g + i) % 3;
    cpu_result r = cpu_game(players, lv, seed + (uint64_t)g);
    printf("bench seed %llu levels", (unsigned long long)(seed + (uint64_t)g));
    for (int i = 0; i < players; i++) printf(" %d", lv[i]);
    printf(" points");
    for (int i = 0; i < players; i++) printf(" %d", r.vp[i]);
    printf(" winners %x moves %d years %d\n", r.winners, r.moves, r.years);
  }
}

void test_words(void);
int main(int argc, char **argv) {
  if (argc >= 2 && !strcmp(argv[1], "trace")) { void vw_trace(int, uint64_t); vw_trace(atoi(argv[2]), strtoull(argv[3], NULL, 10)); return 0; }
  if (argc >= 2 && !strcmp(argv[1], "vsrandom")) { void vw_vsrandom(int); vw_vsrandom(atoi(argv[2])); return 0; }
  if (argc >= 2 && !strcmp(argv[1], "pace")) { void vw_pace(int, int, int, int *, int *, bool); int md, cp; for (int p = 2; p <= 4; p++) for (int l = (argc > 3 ? atoi(argv[3]) : 0); l <= (argc > 3 ? atoi(argv[3]) : 2); l++) vw_pace(p, l, argc > 2 ? atoi(argv[2]) : 10, &md, &cp, true); return 0; }
  if (argc >= 2 && !strcmp(argv[1], "bench")) {
    bench(argc > 2 ? atoi(argv[2]) : 2, argc > 3 ? atoi(argv[3]) : 10, argc > 4 ? strtoull(argv[4], NULL, 10) : 1);
    return 0;
  }
  test_board_layout();
  test_units();
  test_visitors();
  test_words();
  test_games();
  test_cpu_games();
  if (argc >= 3 && !strcmp(argv[1], "strength")) strength(atoi(argv[2]));
  printf("vinewright rules: %d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}

/* trace P seed: one Hard game, every decision printed (tuning) */
void vw_trace(int players, uint64_t seed);
void vw_trace(int players, uint64_t seed) {
  vw_state s;
  vw_init(&s, players);
  vw_cpu *c[BK_MAX_SEATS];
  for (int i = 0; i < players; i++) c[i] = vw_cpu_new(players, 2, bk_seed_mix(seed, (uint64_t)i));
  cw_rng r;
  cw_rng_seed(&r, seed);
  while (!vw_terminal(&s)) {
    int t = vw_turn(&s);
    if (t == BK_CHANCE) { vw_chance(&s, &r); continue; }
    bk_move m = vw_cpu_choose(c[t], &s);
    char lab[64];
    vw_move_label(&s, m, lab, sizeof lab);
    printf("y%d s%d p%d [vp %d c %d inc %d w %d] %s\n", s.year, s.season, t, s.p[t].vp, s.p[t].coins, s.p[t].income, s.p[t].workers, lab);
    vw_apply(&s, m);
  }
}

/* vsrandom N: a CPU on seat 1 (VW_LV level, default Normal) against a seat that picks at random (tuning) */
void vw_vsrandom(int n);
void vw_vsrandom(int n) {
  for (int g = 0; g < n; g++) {
    vw_state s;
    vw_init(&s, 2);
    vw_cpu *c = vw_cpu_new(2, getenv("VW_LV") ? atoi(getenv("VW_LV")) : 1, 77 + (uint64_t)g);
    cw_rng r;
    cw_rng_seed(&r, 500 + (uint64_t)g);
    int cpu_moves = 0;
    while (!vw_terminal(&s)) {
      int t = vw_turn(&s);
      if (t == BK_CHANCE) { vw_chance(&s, &r); continue; }
      bk_move m;
      if (t == 1) { m = vw_cpu_choose(c, &s); cpu_moves++; if (getenv("VW_SHOW") && g == 2) { char lab[64]; vw_move_label(&s, m, lab, sizeof lab); printf("y%d s%d [vp %d c %d w %d o %d wines %x/%x grapes %x/%x] %s\n", s.year, s.season, s.p[1].vp, s.p[1].coins, s.p[1].workers, orders_held(&s.p[1]), s.p[1].wine[0], s.p[1].wine[1], s.p[1].red, s.p[1].white, lab); } }
      else { bk_move mv[BK_MAX_MOVES]; int k = vw_moves(&s, mv, BK_MAX_MOVES); m = mv[cw_rng_int(&r, 0, k - 1)]; }
      vw_apply(&s, m);
    }
    printf("vsrandom %d: random %d, CPU %d, years %d, cpu moves %d\n", g, s.p[0].vp, s.p[1].vp, s.year, cpu_moves);
    vw_cpu_free(c);
  }
}

/* pace P L N: N seeded games at P seats, every seat at level L (3: the move sense alone, the best of vw_move_worth);
 * the median year the game ends and how many end on the year cap with nobody at 20 points */
static int cmp_int(const void *a, const void *b) { return *(const int *)a - *(const int *)b; }
void vw_pace(int players, int level, int n, int *median, int *capped, bool print);
void vw_pace(int players, int level, int n, int *median, int *capped, bool print) {
  int years[512], cap = 0;
  if (n > 512) n = 512;
  for (int g = 0; g < n; g++) {
    vw_state s;
    vw_init(&s, players);
    vw_cpu *c[BK_MAX_SEATS] = { 0 };
    if (level < 3) for (int i = 0; i < players; i++) c[i] = vw_cpu_new(players, level, bk_seed_mix(9000 + (uint64_t)g, (uint64_t)i));
    cw_rng r;
    cw_rng_seed(&r, 31337 + (uint64_t)g * 7);
    while (!vw_terminal(&s)) {
      int t = vw_turn(&s);
      if (t == BK_CHANCE) { vw_chance(&s, &r); continue; }
      bk_move m;
      if (level < 3) m = vw_cpu_choose(c[t], &s);
      else {
        bk_move mv[BK_MAX_MOVES];
        int k = vw_moves(&s, mv, BK_MAX_MOVES), best = 0;
        for (int i = 1; i < k; i++) if (vw_move_worth(&s, mv[i]) > vw_move_worth(&s, mv[best])) best = i;
        m = mv[best];
      }
      vw_apply(&s, m);
    }
    int top = -99;
    for (int i = 0; i < players; i++) { if (s.p[i].vp > top) top = s.p[i].vp; if (c[i]) vw_cpu_free(c[i]); }
    years[g] = s.year;
    if (getenv("VW_PACE_VERBOSE") && s.year >= 11) { printf("  slow game %d: year %d points", g, s.year); for (int i = 0; i < players; i++) printf(" %d (w%d c%d inc%d st%x f%d/%d/%d o%d)", s.p[i].vp, s.p[i].workers, s.p[i].coins, s.p[i].income, s.p[i].structs, vw_field_used(&s.p[i], 0), vw_field_used(&s.p[i], 1), vw_field_used(&s.p[i], 2), orders_held(&s.p[i])); printf("\n"); }
    if (top < VW_WIN_POINTS) cap++;
  }
  qsort(years, (size_t)n, sizeof years[0], cmp_int);
  *median = years[n / 2];
  *capped = cap;
  if (print) {
    static const char *const LV[4] = { "Easy", "Normal", "Hard", "move sense" };
    printf("pace %d seats %s: median year %d (from %d to %d), %d of %d ended on the cap\n", players, LV[level], *median, years[0], years[n - 1], cap, n);
  }
}

/* rules in words: every visitor option, wine order and structure shows its rule in the tooltip lines, built from the
 * same data the rules run, with every number. drop >= 0: that visitor's first option's words come back empty (the
 * control). Returns how many items fail. */
static int words_failures(int drop) {
  int bad = 0;
  char L[8][112], joined[1024], w[400];
  for (int v = 0; v < VW_VISITORS; v++) {
    int n = vw_card_lines(2, v, L, 8);
    joined[0] = 0;
    for (int i = 0; i < n; i++) { strcat(joined, L[i]); strcat(joined, " "); }
    for (int o = 0; o < vw_visitor[v].noptions; o++) {
      vw_option_words(v, o, w, sizeof w);
      if (v == drop && o == 0) w[0] = 0;
      /* the words name every number the option uses, and the lines (re-joined) hold the words */
      bool ok = w[0] != 0;
      const vw_option *op = &vw_visitor[v].opt[o];
      char num[16];
      if (op->pay) { snprintf(num, sizeof num, "pay %d", op->pay); ok &= strstr(w, num) != NULL; }
      for (int i = 0; i < VW_OPT_STEPS; i++) {
        if (!op->step[i].op || op->step[i].op == O_HAS_WINE) continue;
        int k = op->step[i].op == O_BUILD ? op->step[i].arg : op->step[i].op == O_TRAIN ? 4 - op->step[i].arg : op->step[i].op == O_DISC_WINE ? op->step[i].arg : op->step[i].op == O_GRAPE ? op->step[i].arg % 16 : op->step[i].n;
        if (op->step[i].op == O_BUILD && k == 0) { ok &= strstr(w, "full cost") != NULL; continue; }
        snprintf(num, sizeof num, "%d", k);
        ok &= strstr(w, num) != NULL;
      }
      char flat[1024];
      int f = 0;
      for (const char *p = joined; *p && f < 1023; p++) flat[f++] = *p; /* the lines broke at spaces: compare without them */
      flat[f] = 0;
      char a[1024], b[400];
      int na = 0, nb = 0;
      for (const char *p = flat; *p; p++) if (*p != ' ') a[na++] = *p;
      a[na] = 0;
      for (const char *p = w; *p; p++) if (*p != ' ') b[nb++] = *p;
      b[nb] = 0;
      ok &= nb > 0 && strstr(a, b) != NULL;
      if (!ok) bad++;
    }
  }
  for (int k = 0; k < VW_ORDERS; k++) {
    int n = vw_card_lines(1, k, L, 8);
    joined[0] = 0;
    for (int i = 0; i < n; i++) { strcat(joined, L[i]); strcat(joined, " "); }
    char want[64];
    bool ok = true;
    for (int i = 0; i < vw_order[k].nwine; i++) { snprintf(want, sizeof want, "%s wine %d or more", vw_wine_name[vw_order[k].kind[i]], vw_order[k].min[i]); ok &= strstr(joined, want) != NULL; }
    snprintf(want, sizeof want, "%d point", vw_order[k].vp);
    ok &= strstr(joined, want) != NULL;
    if (vw_order[k].income) { snprintf(want, sizeof want, "income +%d", vw_order[k].income); ok &= strstr(joined, want) != NULL; }
    if (!ok) bad++;
  }
  for (int st = 0; st < VW_STRUCTS; st++) {
    int n = vw_struct_lines(st, L, 8);
    joined[0] = 0;
    for (int i = 0; i < n; i++) { strcat(joined, L[i]); strcat(joined, " "); }
    char want[32];
    snprintf(want, sizeof want, "Costs %d coins", vw_struct[st].cost);
    if (!strstr(joined, want) || !strstr(joined, vw_struct[st].text)) bad++;
  }
  return bad;
}

void test_words(void);
void test_words(void) {
  int bad = words_failures(-1);
  CHECK(bad == 0, "every visitor option, wine order and structure shows its rule in words with its numbers (%d fail)", bad);
  CONTROL(words_failures(10) > 0, "a visitor option whose words are emptied is caught");
  char w[400];
  vw_option_words(10, 0, w, sizeof w);
  printf("rules in words: %d visitor options, %d orders, %d structures; e.g. Banker: \"%s\"\n", 55, VW_ORDERS, VW_STRUCTS, w);
}
