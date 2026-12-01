/* Fever Line tooltips (boardkit/bk_tip.h): every city, agent, track, deck, card and panel in words, whatever the pad
 * cursor is on or the pointer rests on.
 *
 * The inventory (kinds):
 *   city      a city on the map: its fever, the cubes of each fever on it, a clinic, the agents there, its roads,
 *             how the agent to act would get there, where its city card is
 *   agent     an agent (the pawn on the map, or the panel along the bottom): role and power, city, actions left,
 *             cards in hand and toward each cure
 *   plate     an action plate (treat, build, cure, share, rest, give, take, discard, back): what it does now
 *   outbreaks the outbreak track (on the table and in the top bar): how many, what an outbreak is, the limit
 *   rate      the spread-rate track: cards flipped a turn now, the steps ahead
 *   fever     a fever's panel in the top bar: cured or not, cubes left, cards a cure needs
 *   deck      the city deck or the fever deck (and the deck panel): cards left, surges left, what drawing does
 *   discard   a discard pile: its top card and what the pile is for (a surge on top says what a surge does)
 *   card      a city card in an agent's hand: the city, its fever, what it can be spent on
 * No close-ups: a city card's face is its name and its fever's emblem, which the words name. */
#include "tips.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "boardkit/bk_tip.h"
#include "cartwheel/ui.h"
#include "layout.h"
#include "view.h"

fv_tipgeo FV_TIPGEO;

static const char *const KINDS[] = { "city", "agent", "plate", "outbreaks", "rate", "fever", "deck", "discard", "card", NULL };
static const char *const COL_NAMES[FV_NCOL] = { "Ember", "Tide", "Moss", "Dusk" };
static const uint32_t ROLE_RGBA[FV_NROLES] = { 0xf2ecdcff, 0xf0c850ff, 0xf890c0ff, 0xe09a60ff, 0xa0c0e8ff }; /* view.c's */

/* HUD regions (ids) */
enum {
  R_CITY0 = 0,
  R_PAWN0 = R_CITY0 + FV_NCITY,
  R_OB_TRACK = R_PAWN0 + FV_MAX_R,
  R_RATE_TRACK,
  R_PDECK,
  R_FDECK,
  R_PDISC,
  R_FDISC,
  R_TOP_OB,
  R_TOP_RATE,
  R_TOP_FEVER0,
  R_TOP_DECK = R_TOP_FEVER0 + FV_NCOL,
  R_AGENT0,
  R_HAND0 = R_AGENT0 + FV_MAX_R,              /* + role * FV_TIP_HAND + i */
  R_COUNT = R_HAND0 + FV_MAX_R * FV_TIP_HAND,
};
_Static_assert(R_COUNT <= BK_TIP_REGIONS_MAX, "feverline: too many tooltip regions");

static bk_tip *TIP;
static const tg_game *G;

static const fv_state *S(void) { return &G->shown; }
static int acting(void) {
  const fv_state *s = S();
  if (G->over) return -1;
  return s->phase == FV_PH_DISCARD ? s->disc_role : s->cur;
}
static cw_color role_accent(int r) { return cw_hex(ROLE_RGBA[S()->role[r]]); }
static const char *role_of(int r) { return fv_role_name(S()->role[r]); }

/* where a city's card is now */
static void card_where(int c, char *b, size_t cap) {
  int at = S()->pcard[c];
  if (at < FV_MAX_R) snprintf(b, cap, "in the %s's hand", role_of(at));
  else if (at == FV_PC_DISCARD) snprintf(b, cap, "in the discards");
  else if (at == FV_PC_OUT) snprintf(b, cap, "out of the game");
  else snprintf(b, cap, "still in the deck");
}

static void say_city(int c, bk_tip_text *t) {
  const fv_state *s = S();
  char b[96];
  int col = fv_colour(c);
  t->kind = "city";
  bk_tip_title(t, "%s, %s fever", FV_CITIES[c].name, COL_NAMES[col]);
  size_t n = 0;
  b[0] = 0;
  for (int k = 0; k < FV_NCOL; k++)
    if (s->cubes[c][k]) n += (size_t)snprintf(b + n, sizeof b - n, "%s%d %s", n ? ", " : "", s->cubes[c][k], COL_NAMES[k]);
  if (n) bk_tip_line(t, "Cubes: %s%s", b, s->cubes[c][col] == 3 ? " (a fourth breaks out)" : "");
  else bk_tip_line(t, "No cubes");
  n = 0;
  b[0] = 0;
  for (int r = 0; r < G->roles; r++)
    if (s->loc[r] == c) n += (size_t)snprintf(b + n, sizeof b - n, "%s%s", n ? ", " : "", role_of(r));
  if (s->clinic[c]) bk_tip_line(t, "A clinic%s%s", n ? "; here: " : "", b);
  else if (n) bk_tip_line(t, "Here: %s", b);
  bk_tip_line(t, "%d road%s out", FV_CITIES[c].nnb, FV_CITIES[c].nnb == 1 ? "" : "s");
  card_where(c, b, sizeof b);
  bk_tip_line(t, "Its city card is %s", b);
  int me = acting();
  if (me >= 0 && s->phase == FV_PH_ACT && s->loc[me] != c) {
    bk_move m = BK_MOVE_NONE;
    for (int i = 0; i < G->ntargets; i++)
      if (G->target[i].kind == TG_CITY && G->target[i].city == c) m = G->target[i].move;
    int k = m == BK_MOVE_NONE ? 0 : bk_move_field(m, 0);
    const char *how = k == FV_M_DRIVE ? "drive along the road" : k == FV_M_SHUTTLE ? "shuttle between clinics" : k == FV_M_FLY ? "fly, spending this city's card"
                    : k == FV_M_CHARTER ? "charter, spending the card of the city it stands in" : NULL;
    if (how) bk_tip_line(t, "The %s can %s (1 action)", role_of(me), how);
    else bk_tip_line(t, "Out of the %s's reach with one action (%d roads away)", role_of(me), fv_dist(s->loc[me], c));
  }
}

static void say_agent(int r, bk_tip_text *t) {
  const fv_state *s = S();
  t->kind = "agent";
  t->accent = role_accent(r);
  bool cpu = tg_role_cpu(G, r);
  bk_tip_title(t, "The %s%s", role_of(r), acting() == r ? ", acting" : "");
  char item[24];
  snprintf(item, sizeof item, "role %d", s->role[r]);
  if (!bk_tip_rule_dropped(item)) bk_tip_line(t, "%s", fv_role_power(s->role[r])); /* the rules check's control leaves it out */
  if (acting() == r && s->phase == FV_PH_ACT) bk_tip_line(t, "In %s, %d action%s left", FV_CITIES[s->loc[r]].name, s->acts, s->acts == 1 ? "" : "s");
  else bk_tip_line(t, "In %s", FV_CITIES[s->loc[r]].name);
  bk_tip_line(t, "%d of %d cards in hand; %s", fv_hand_count(s, r), FV_HAND_MAX, cpu ? "a computer plays it" : "a person plays it");
  char b[96];
  size_t n = 0;
  b[0] = 0;
  for (int c = 0; c < FV_NCOL; c++) {
    int have = fv_hand_colour(s, r, c);
    if (have && !s->cured[c]) n += (size_t)snprintf(b + n, sizeof b - n, "%s%s %d of %d", n ? ", " : "", COL_NAMES[c], have, fv_cure_need(s, r));
  }
  if (n) bk_tip_line(t, "Toward cures: %s", b);
}

static void say_card(int r, int c, bk_tip_text *t) {
  const fv_state *s = S();
  int col = fv_colour(c);
  t->kind = "card";
  t->accent = role_accent(r);
  bk_tip_title(t, "%s card, %s fever", FV_CITIES[c].name, COL_NAMES[col]);
  bk_tip_line(t, "In the %s's hand", role_of(r));
  bk_tip_line(t, "Spend it to fly to %s, to charter from there, or to build its clinic", FV_CITIES[c].name);
  if (!s->cured[col]) bk_tip_line(t, "Or one of %d %s cards for the cure", fv_cure_need(s, r), COL_NAMES[col]);
  if (s->loc[r] == c) bk_tip_line(t, "The %s stands there: it can be shared with an agent beside it", role_of(r));
}

static void say_outbreaks(bk_tip_text *t) {
  const fv_state *s = S();
  t->kind = "outbreaks";
  bk_tip_title(t, "Outbreaks: %d of %d", s->outbreaks, FV_MAX_OUTBREAKS);
  bk_tip_line(t, "A city with 3 cubes of a fever that gets another breaks out instead");
  bk_tip_line(t, "Every city on its roads gets a cube, and it can chain");
  bk_tip_line(t, "The team loses at the %dth", FV_MAX_OUTBREAKS);
}

static void say_rate(bk_tip_text *t) {
  const fv_state *s = S();
  char b[64];
  size_t n = 0;
  for (int k = 0; k < FV_NRATES; k++) n += (size_t)snprintf(b + n, sizeof b - n, "%s%d", k ? ", " : "", FV_RATES[k]);
  t->kind = "rate";
  bk_tip_title(t, "Spread rate: %d cards a turn", fv_rate(s));
  bk_tip_line(t, "After each turn this many fever cards flip, a cube on each city");
  bk_tip_line(t, "Every surge moves it a step: %s", b);
  if (s->calm) bk_tip_line(t, "A calm card: the next spread flips %d fewer", s->calm);
}

static void say_fever(int c, bk_tip_text *t) {
  const fv_state *s = S();
  t->kind = "fever";
  bk_tip_title(t, "%s fever: %s", COL_NAMES[c], s->cured[c] == 2 ? "wiped out" : s->cured[c] ? "cured" : "spreading");
  bk_tip_line(t, "%d cubes left in the supply, %d on the map", s->supply[c], fv_cubes_on_map(s, c));
  if (s->cured[c] == 2) bk_tip_line(t, "Its cards spread nothing any more");
  else if (s->cured[c]) bk_tip_line(t, "Treat takes every cube of it; with none left on the map it is wiped out");
  else {
    bk_tip_line(t, "Cure it at a clinic with %d %s cards (the Analyst needs one fewer)", fv_cure_base(), COL_NAMES[c]);
    bk_tip_line(t, "If a cube is needed and none are left, the team loses");
  }
}

static void say_deck(bool fever, bk_tip_text *t) {
  const fv_state *s = S();
  t->kind = "deck";
  if (fever) {
    int left = 0;
    for (int c = 0; c < FV_N; c++) left += s->icard[c] != 0;
    bk_tip_title(t, "Fever deck: %d cards", left);
    bk_tip_line(t, "Each flip puts a cube of its city's fever on that city");
    bk_tip_line(t, "A surge shuffles the fever discards back on top");
    return;
  }
  int surges = 0;
  for (int c = FV_SURGE0; c < FV_CALM0; c++) surges += s->pcard[c] >= FV_PC_DECK && s->pcard[c] < FV_PC_DISCARD;
  bk_tip_title(t, "City deck: %d cards", fv_deck_left(s));
  bk_tip_line(t, "Each turn ends with two drawn; an empty deck loses the game");
  bk_tip_line(t, "%d surge%s still inside: rate up, 3 cubes on a city, the fever discards back on top", surges, surges == 1 ? "" : "s");
  bk_tip_line(t, "%s, %s setup", FV_MAPS[s->map].title, tg_setup_name(s->setup));
}

static void say_discard_face(bool fever, int face, bk_tip_text *t);
static void say_discard(bool fever, bk_tip_text *t) {
  int face = view_discard_face(fever);
  if (face < 0) { t->absent = true; return; }
  say_discard_face(fever, face, t);
}
static void say_discard_face(bool fever, int face, bk_tip_text *t) {
  t->kind = "discard";
  if (fever) {
    int c = (face - 1000) % 64;
    bk_tip_title(t, "Fever discards: %s on top", FV_CITIES[c].name);
    bk_tip_line(t, "%s caught a %s cube from this card", FV_CITIES[c].name, COL_NAMES[fv_colour(c)]);
    bk_tip_line(t, "The cities that caught a cube lately; a surge shuffles them back on top of the fever deck");
  } else if (face == 3000) {
    bk_tip_title(t, "City card discards: a surge on top");
    if (!bk_tip_rule_dropped("surge")) {
      bk_tip_line(t, "A surge: the spread rate goes up a step, the city at the bottom of the fever deck gets 3 cubes,");
      bk_tip_line(t, "and the fever discards are shuffled and laid back on top of the fever deck");
    }
  } else {
    int c = (face - 1) % 64;
    bk_tip_title(t, "City card discards: %s on top", FV_CITIES[c].name);
    bk_tip_line(t, "Cards spent on flights, charters, clinics and cures, and the surges drawn");
  }
}

static void say_plate(const tg_target *x, bk_tip_text *t) {
  const fv_state *s = S();
  char lab[96];
  tg_plate_label(G, x, lab, sizeof lab);
  t->kind = "plate";
  bk_tip_title(t, "%s", lab);
  int me = acting();
  if (x->plate == PL_SHARE_OPEN) bk_tip_line(t, "Give or take the card of this city with an agent standing here (1 action)");
  else if (x->plate == PL_BACK) bk_tip_line(t, "Back to the map");
  else if (x->move != BK_MOVE_NONE && me >= 0) {
    int k = bk_move_field(x->move, 0), a = bk_move_field(x->move, 1);
    switch (k) {
    case FV_M_TREAT: bk_tip_line(t, "Take %s %s cube%s off %s (1 action)", s->role[me] == FV_MEDIC || s->cured[a] ? "every" : "one", COL_NAMES[a],
                                 s->role[me] == FV_MEDIC || s->cured[a] ? "" : "", FV_CITIES[s->loc[me]].name); break;
    case FV_M_BUILD: bk_tip_line(t, s->role[me] == FV_ENGINEER ? "A clinic in %s, no card needed (1 action)" : "A clinic in %s: spends its card (1 action)", FV_CITIES[s->loc[me]].name);
      bk_tip_line(t, "Clinics: %d of %d built", fv_clinics(s), FV_MAX_CLINICS); break;
    case FV_M_CURE: bk_tip_line(t, "Spend %d %s cards to cure the %s fever (1 action)", fv_cure_need(s, me), COL_NAMES[a], COL_NAMES[a]); break;
    case FV_M_REST: bk_tip_line(t, "End this agent's actions now (%d left unused)", s->acts); break;
    case FV_M_DISCARD: bk_tip_line(t, "Over %d cards: let the %s card go", FV_HAND_MAX, FV_CITIES[a].name); break;
    case FV_M_GIVE: case FV_M_TAKE: bk_tip_line(t, "Hands the %s card over (1 action); over %d cards means a discard", FV_CITIES[a].name, FV_HAND_MAX); break;
    default: break;
    }
  }
  /* the plate as drawn (hud_choice): its box */
  cw_vec2 p = view_to_screen(x->at), sz = cw_r2d_canvas_size();
  float u = sz.y / 720.0f;
  float bw = fmaxf(160 * u, cw_font_measure(cw_ui_font_sans(), lab, &(cw_text_style){ .size = 17 * u }).width + 28 * u), bh = 36 * u;
  float bx = p.x - bw * 0.5f;
  if (bx + bw > sz.x - 6 * u) bx = sz.x - 6 * u - bw;
  t->bounds = (cw_rect){ bx, p.y - bh * 0.5f, bw, bh };
}

static bool describe(int thing, bk_tip_text *t, void *user) {
  (void)user;
  if (!G || !G->match || G->mode == UI_SETUP) { t->absent = true; return false; }
  if (thing < BK_TIP_REGION) {
    if (thing >= G->ntargets) { t->absent = true; return false; }
    const tg_target *x = &G->target[thing];
    if (x->kind == TG_CITY) say_city(x->city, t);
    else if (x->kind == TG_PLATE && !G->over && !tg_busy(G) && !G->dirty) say_plate(x, t);
    else t->absent = true; /* a setup plate, or a plate not drawn now */
    return !t->absent;
  }
  int r = thing - BK_TIP_REGION;
  if (r < R_PAWN0) say_city(r - R_CITY0, t);
  else if (r < R_OB_TRACK) say_agent(r - R_PAWN0, t);
  else if (r == R_OB_TRACK || r == R_TOP_OB) say_outbreaks(t);
  else if (r == R_RATE_TRACK || r == R_TOP_RATE) say_rate(t);
  else if (r == R_PDECK || r == R_TOP_DECK) say_deck(false, t);
  else if (r == R_FDECK) say_deck(true, t);
  else if (r == R_PDISC || r == R_FDISC) say_discard(r == R_FDISC, t);
  else if (r < R_TOP_DECK) say_fever(r - R_TOP_FEVER0, t);
  else if (r < R_HAND0) say_agent(r - R_AGENT0, t);
  else {
    int ro = (r - R_HAND0) / FV_TIP_HAND, i = (r - R_HAND0) % FV_TIP_HAND;
    say_card(ro, FV_TIPGEO.hand_city[ro][i], t);
  }
  return !t->absent;
}

/* the rules in words (BK_TIP_RULES=1): every agent on the table says its role's power (the portrait on its panel), and
 * a surge on the discard pile says what it does, from the rules' own words (fv_role_power) */
static void rules_check(void) {
  bk_tip_rules_reset();
  char item[24];
  for (int r = 0; r < G->roles; r++) {
    bk_tip_text t;
    memset(&t, 0, sizeof t);
    say_agent(r, &t);
    snprintf(item, sizeof item, "role %d", S()->role[r]);
    bk_tip_rule_expect(&t, item, fv_role_power(S()->role[r]));
  }
  bk_tip_text t;
  memset(&t, 0, sizeof t);
  say_discard_face(false, 3000, &t);
  bk_tip_rule_expect(&t, "surge", "spread rate step");
  bk_tip_rule_expect(&t, "surge", "3 cubes bottom fever deck");
  bk_tip_rule_expect(&t, "surge", "fever discards shuffled top");
}

void fv_tips_init(void) { TIP = bk_tip_new(&(bk_tip_desc){ .describe = describe, .kinds = KINDS, .radius = 40, .no_look = true }); }

static cw_rect flat(t3_vec3 c, float hx, float hz) {
  float x0 = INFINITY, y0 = INFINITY, x1 = -INFINITY, y1 = -INFINITY;
  for (int k = 0; k < 4; k++) {
    cw_vec2 q = view_to_screen((t3_vec3){ c.x + (k & 1 ? hx : -hx), c.y, c.z + (k & 2 ? hz : -hz) });
    x0 = fminf(x0, q.x), y0 = fminf(y0, q.y), x1 = fmaxf(x1, q.x), y1 = fmaxf(y1, q.y);
  }
  return (cw_rect){ x0, y0, x1 - x0, y1 - y0 };
}

void fv_tips_draw(const tg_game *g, float dt, bool covered) {
  if (!TIP) return;
  G = g;
  if (covered || !g->match || g->over || g->mode == UI_SETUP) { bk_tip_hide(TIP, dt); return; }
  const fv_state *s = S();
  float u = cw_r2d_canvas_size().y / 720.0f;
  if (bk_tip_rules_on()) rules_check();
  /* the map: cities (the dot and its name), then the pawns over them */
  for (int c = 0; c < FV_N; c++) {
    cw_vec2 p = view_to_screen(ly_city(c));
    float w = fmaxf(cw_font_measure(cw_ui_font_sans(), FV_CITIES[c].name, &(cw_text_style){ .size = 15 * u }).width, 26 * u);
    bk_tip_region(TIP, R_CITY0 + c, (cw_rect){ p.x - w * 0.5f, p.y - 13 * u, w, 36 * u });
  }
  for (int r = 0; r < g->roles; r++) {
    t3_vec3 at = ly_pawn(s->loc[r], r);
    at.y += 0.3f;
    cw_vec2 p = view_to_screen(at);
    bk_tip_region(TIP, R_PAWN0 + r, (cw_rect){ p.x - 6 * u, p.y - 12 * u, 12 * u, 20 * u });
  }
  /* the left wing */
  t3_vec3 a = ly_ob_slot(0), b = ly_ob_slot(FV_MAX_OUTBREAKS);
  bk_tip_region(TIP, R_OB_TRACK, flat((t3_vec3){ a.x, a.y, (a.z + b.z) * 0.5f }, 0.32f, (b.z - a.z) * 0.5f + 0.3f));
  a = ly_rate_slot(0), b = ly_rate_slot(FV_NRATES - 1);
  bk_tip_region(TIP, R_RATE_TRACK, flat((t3_vec3){ a.x, a.y, (a.z + b.z) * 0.5f }, 0.32f, (b.z - a.z) * 0.5f + 0.3f));
  bk_tip_region(TIP, R_PDECK, flat((t3_vec3){ LY_PDECK_X, 0.3f, LY_DECK_Z }, LY_CARD_W * 0.5f, LY_CARD_H * 0.5f));
  bk_tip_region(TIP, R_FDECK, flat((t3_vec3){ LY_FDECK_X, 0.3f, LY_DECK_Z }, LY_CARD_W * 0.5f, LY_CARD_H * 0.5f));
  if (view_discard_face(0) >= 0) bk_tip_region(TIP, R_PDISC, flat((t3_vec3){ LY_PDECK_X, 0.05f, LY_DISCARD_Z }, LY_CARD_W * 0.5f, LY_CARD_H * 0.5f));
  if (view_discard_face(1) >= 0) bk_tip_region(TIP, R_FDISC, flat((t3_vec3){ LY_FDECK_X, 0.05f, LY_DISCARD_Z }, LY_CARD_W * 0.5f, LY_CARD_H * 0.5f));
  /* the HUD */
  if (FV_TIPGEO.outbreaks.w > 0) bk_tip_region(TIP, R_TOP_OB, FV_TIPGEO.outbreaks);
  if (FV_TIPGEO.rate.w > 0) bk_tip_region(TIP, R_TOP_RATE, FV_TIPGEO.rate);
  for (int c = 0; c < FV_NCOL; c++)
    if (FV_TIPGEO.fever[c].w > 0) bk_tip_region(TIP, R_TOP_FEVER0 + c, FV_TIPGEO.fever[c]);
  if (FV_TIPGEO.deck.w > 0) bk_tip_region(TIP, R_TOP_DECK, FV_TIPGEO.deck);
  for (int r = 0; r < g->roles; r++) {
    if (FV_TIPGEO.agent[r].w <= 0) continue;
    bk_tip_region(TIP, R_AGENT0 + r, FV_TIPGEO.agent[r]);
    for (int i = 0; i < FV_TIPGEO.nhand[r] && i < FV_TIP_HAND; i++) bk_tip_region(TIP, R_HAND0 + r * FV_TIP_HAND + i, FV_TIPGEO.hand[r][i]);
  }
  int me = acting();
  bool person = me >= 0 && g->turn >= 0 && !tg_role_cpu(g, g->turn);
  if (FV_TIPGEO.choice.w > 0) bk_tip_keepout(TIP, FV_TIPGEO.choice);
  if (person && FV_TIPGEO.agent[me].w > 0) bk_tip_keepout(TIP, FV_TIPGEO.agent[me]);
  /* every stack of cubes and its count badge: the box never hides how many cubes a city holds (the box beside a
   * city covered the stacks of the next one). More stacks than keep-outs left: the nearest the cursor's target */
  int ns = FV_TIPGEO.nstack, order[FV_NCITY * FV_NCOL], room = BK_TIP_KEEPOUTS_MAX - 2;
  float dist[FV_NCITY * FV_NCOL];
  int ct = tg_cursor(g);
  cw_vec2 fp = ct >= 0 && ct < g->ntargets ? view_to_screen(g->target[ct].at) : cw_v2(cw_r2d_canvas_size().x * 0.5f, cw_r2d_canvas_size().y * 0.5f);
  for (int k = 0; k < ns; k++) {
    cw_rect r = FV_TIPGEO.stack[k];
    float dx = r.x + r.w * 0.5f - fp.x, dy = r.y + r.h * 0.5f - fp.y;
    dist[k] = dx * dx + dy * dy, order[k] = k;
  }
  if (ns > room)
    for (int i = 1; i < ns; i++) /* insertion sort, nearest first */
      for (int j = i; j > 0 && dist[order[j]] < dist[order[j - 1]]; j--) { int t = order[j]; order[j] = order[j - 1], order[j - 1] = t; }
  for (int k = 0; k < ns && k < room; k++) bk_tip_keepout(TIP, FV_TIPGEO.stack[order[k]]);
  bk_tip_draw(TIP, g->sel, person ? tg_input_seat(g) : -1, dt);
}
