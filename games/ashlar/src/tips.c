/* Ashlar tooltips (boardkit/bk_tip.h): every thing on the table and the HUD in words, whatever the pad cursor is on or
 * the pointer rests on.
 *
 * The inventory (kinds):
 *   card      a card anywhere on the table (a hand lifted or waiting, a city, the discard pile): its kind and what it
 *             does, its cost and its chain, whose it is, and for the seat choosing what building it would cost (its
 *             face, close up)
 *   action    a plaque under the chosen card (build, raise a stage, sell): what it does and costs now (its face, close up)
 *   wonder    a seat's wonder on its plinth, and the stage count in its panel: the stages raised, what each costs and gives
 *   discard   the discard pile: how many cards, the top one (its face, close up)
 *   seat      a seat's panel: its city-state, who plays it, its neighbours, the score as the final count would make it
 *   points, coins, shields, learning, goods   the parts of a panel with their counts and what they are for (the
 *             coin stacks beside a wonder are its coins too)
 *   age       the age bar: the age, the pick, which way the hands pass, what the age's battles are worth
 *   order     the pick order chips: who picks in what order this round */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "boardkit/bk_tip.h"
#include "cartwheel/debug.h"
#include "view_internal.h"

static const char *const KINDS[] = { "card", "action", "wonder", "discard", "seat", "points", "coins", "shields", "learning", "goods", "age", "order", NULL };
static const char *const FACES[] = { "card", "action", "discard", NULL };
static const char *const ROMAN[4] = { "", "I", "II", "III" };
static const char *const LEVELS[3] = { "Computer, Easy", "Computer, Normal", "Computer, Hard" };

enum { TH_CARD, TH_TARGET, TH_WONDER, TH_DISCARD, TH_PART, TH_AGE, TH_ORDER };
typedef struct thing { int16_t what, a, b; } thing;

static struct {
  bk_tip *tip;
  thing reg[BK_TIP_REGIONS_MAX];
  int nreg;
} T;


/* the rules in words (bk_tip_rule_expect): every face with a rule says it in words, from the rules' own data; the
 * kit's control BK_TIP_DROP_RULE=<item> leaves one item's rule words out, which must fail */
static const char *rule_item(int id) {
  static char b[16];
  snprintf(b, sizeof b, "card%d", id);
  return b;
}
static bool drop_rule(int id) { return bk_tip_rule_dropped(rule_item(id)); }

static int turn_seat(void) { return AV.g->match && !bk_match_over(AV.g->match) ? bk_match_turn(AV.g->match) : -1; }
static cw_color seat_rgb(int p) { return cw_hex((as_city_rgb(p) << 8) | 0xff); }

/* a box in the world (centre, half extents, turned by q) on the canvas: the bounding box of its corners */
static cw_rect box3(t3_vec3 c, t3_vec3 half, t3_quat q) {
  float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
  for (int i = 0; i < 8; i++) {
    t3_vec3 o = { (i & 1 ? 1 : -1) * half.x, (i & 2 ? 1 : -1) * half.y, (i & 4 ? 1 : -1) * half.z };
    o = t3_vec3_apply_quat(o, q);
    cw_vec2 p = as_view_screen((t3_vec3){ c.x + o.x, c.y + o.y, c.z + o.z });
    x0 = fminf(x0, p.x), x1 = fmaxf(x1, p.x), y0 = fminf(y0, p.y), y1 = fmaxf(y1, p.y);
  }
  return cw_rect_make(x0, y0, x1 - x0, y1 - y0);
}
static const t3_quat FLAT = { 0, 0, 0, 1 };

/* goods and coins of a cost in words: "2 Timber, 1 Ore and 1 coin" */
static void cost_words(const uint8_t cost[AS_RES], int coins, char *buf, size_t cap) {
  buf[0] = 0;
  for (int r = 0; r < AS_RES; r++)
    if (cost[r]) snprintf(buf + strlen(buf), cap - strlen(buf), "%s%d %s", buf[0] ? ", " : "", cost[r], AS_RES_NAMES[r]);
  if (coins) snprintf(buf + strlen(buf), cap - strlen(buf), "%s%d coin%s", buf[0] ? ", " : "", coins, coins == 1 ? "" : "s");
  if (!buf[0]) snprintf(buf, cap, "nothing");
}

/* where a card instance lies: 0 a hand (*seat), 1 a city, 2 under a wonder, 3 the discard pile, -1 nowhere */
static int where(const as_state *s, int inst, int *seat) {
  for (int p = 0; p < s->players; p++) {
    const as_player *pl = &s->p[p];
    *seat = p;
    for (int i = 0; i < pl->hand_n; i++)
      if (pl->hand[i] == inst) return 0;
    for (int i = 0; i < pl->city_n; i++)
      if (pl->city[i] == inst) return 1;
    for (int k = 0; k < pl->stages; k++)
      if (pl->stage_card[k] == inst) return 2;
  }
  *seat = -1;
  for (int k = 0; k < s->discard_n; k++)
    if (s->discard[k] == inst) return 3;
  return -1;
}

static void say_card(const as_state *s, int inst, bk_tip_text *t) {
  int card = as_type(inst), seat, at = where(s, inst, &seat), me = turn_seat();
  const as_card *c = &AS_CARDS[card];
  const as_parsed *pc = as_card_parsed(card);
  char w[200];
  t->kind = "card";
  bk_tip_title(t, "%s", c->name);
  as_card_words(card, w, sizeof w);
  if (drop_rule(card - 1)) w[0] = 0;
  bk_tip_line(t, "%s card. %s", AS_KIND_NAMES[c->kind], w);
  cost_words(pc->cost, pc->coin_cost, w, sizeof w);
  char chain[96] = "";
  for (int k = 0; k < 2; k++)
    if (c->from[k]) snprintf(chain + strlen(chain), sizeof chain - strlen(chain), "%s%s", chain[0] ? " or " : "", AS_CARDS[c->from[k]].name);
  if (chain[0]) bk_tip_line(t, "Costs %s; free with %s", w, chain);
  else bk_tip_line(t, "Costs %s", w);
  char leads[96] = "";
  for (int k = 1; k < AS_CARD_TYPES; k++)
    if (AS_CARDS[k].from[0] == card || AS_CARDS[k].from[1] == card)
      snprintf(leads + strlen(leads), sizeof leads - strlen(leads), "%s%s", leads[0] ? ", " : "", AS_CARDS[k].name);
  if (leads[0]) bk_tip_line(t, "Makes free later: %s", leads);
  if (seat >= 0) t->accent = seat_rgb(seat);
  switch (at) {
  case 0:
    if (seat == s->neutral) bk_tip_line(t, "In the neutral city's face-up pile (%s)", as_civ_name(s, seat));
    else bk_tip_line(t, "In %s's hand", as_civ_name(s, seat));
    break;
  case 1: bk_tip_line(t, "Built in %s's city", as_civ_name(s, seat)); break;
  case 2: bk_tip_line(t, "Set under %s's wonder", as_civ_name(s, seat)); break;
  case 3: bk_tip_line(t, "On the discard pile"); break;
  default: break;
  }
  if (at == 0 && me >= 0 && seat == me && (s->phase == AS_PH_PICK || s->phase == AS_PH_ACT)) {
    as_build_words(s, s->cur, card, w, sizeof w); /* the city it would go to (the neutral city's, on its pick) */
    bk_tip_line(t, "%s", w);
  }
  bk_tip_card(t, card);
}

static void say_action(const as_state *s, int k, bk_tip_text *t) {
  int me = turn_seat();
  static const char *const TITLE[3] = { "Build it", "Raise a wonder stage", "Sell it" };
  t->kind = "action";
  bk_tip_title(t, "%s", TITLE[k]);
  char w[320] = "";
  if (me >= 0 && s->phase == AS_PH_ACT && s->slot >= 0 && s->slot < s->p[me].hand_n) {
    int card = as_type(s->p[me].hand[s->slot]);
    t->accent = seat_rgb(me);
    int city = s->cur;
    const char *whose = as_neutral_turn(s) ? "the neutral city's" : "your";
    if (k == 0) {
      bk_tip_line(t, "Put %s into %s city", AS_CARDS[card].name, whose);
      as_build_words(s, city, card, w, sizeof w);
    } else if (k == 1) {
      bk_tip_line(t, "Set %s face down under %s wonder", AS_CARDS[card].name, whose);
      as_stage_words(s, city, w, sizeof w);
      if (!w[0]) snprintf(w, sizeof w, "Every stage is raised already");
    } else as_sell_words(s, w, sizeof w);
    bk_tip_line(t, "%s", w);
  }
  bk_tip_card(t, AV.plaque_face[k]);
  t->face_aspect = LY_PLAQUE_W / LY_PLAQUE_H;
}

static void say_wonder(const as_state *s, int p, bk_tip_text *t) {
  const as_player *pl = &s->p[p];
  t->kind = "wonder";
  t->accent = seat_rgb(p);
  if (pl->civ < 0) {
    bk_tip_title(t, "%s's wonder", AS_SEAT_NAMES[p]);
    bk_tip_line(t, "Its city-state is dealt at the start");
    return;
  }
  const as_civ *cv = &AS_CIV[pl->civ];
  bk_tip_title(t, "%s's wonder, %s", cv->name, cv->wonder);
  bk_tip_line(t, "Stages raised: %d of 3, each by setting a card from hand under it", pl->stages);
  for (int k = 0; k < 3; k++) {
    uint8_t cost[AS_RES];
    uint8_t coins;
    char c[96], g[80];
    as_parse_cost(cv->stage[k].cost, cost, &coins);
    cost_words(cost, coins, c, sizeof c);
    as_stage_gain(&cv->stage[k], g, sizeof g);
    bk_tip_line(t, "Stage %d%s: costs %s, gives %s", k + 1, k < pl->stages ? " (raised)" : "", c, g);
  }
  bk_tip_line(t, "%s makes 1 %s every turn from the start", cv->name, AS_RES_NAMES[cv->base]);
}

static void say_part(const as_state *s, int p, int part, bk_tip_text *t) {
  const as_player *pl = &s->p[p];
  const char *who = as_civ_name(s, p);
  as_breakdown b = as_score(s, p);
  t->accent = seat_rgb(p);
  switch (part) {
  case AS_PART_PANEL: {
    const bk_seat *st = &AV.g->seat[p];
    t->kind = "seat";
    bk_tip_title(t, "%s%s", who, s->cur == p && s->phase != AS_PH_OVER ? ", choosing" : "");
    if (p == s->neutral) bk_tip_line(t, "The neutral city: the player holding its marker picks its card; it cannot win");
    else bk_tip_line(t, "%s: %s", AS_SEAT_NAMES[p], st->kind == BK_SEAT_CPU ? LEVELS[st->level < 0 ? 0 : st->level > 2 ? 2 : st->level] : "a person");
    bk_tip_line(t, "Left neighbour %s, right neighbour %s", as_civ_name(s, as_left(s, p)), as_civ_name(s, as_right(s, p)));
    bk_tip_line(t, "Cards built: %d; wonder stages: %d of 3", pl->city_n, pl->stages);
    bk_tip_line(t, "If it ended now: %d points", b.total);
    break;
  }
  case AS_PART_POINTS:
    t->kind = "points";
    bk_tip_title(t, "%s's points: %d", who, b.total);
    bk_tip_line(t, "Battles %d, coins %d, wonder %d, civic %d", b.military, b.treasury, b.wonder, b.civic);
    bk_tip_line(t, "Trade %d, societies %d, learning %d", b.trade, b.guild, b.science);
    bk_tip_line(t, "As the final count would make it now");
    break;
  case AS_PART_COINS:
    t->kind = "coins";
    bk_tip_title(t, "%s's coins: %d", who, pl->coins);
    bk_tip_line(t, "Pay for cards and for goods bought from a neighbour (2 each, 1 with a trading card)");
    bk_tip_line(t, "Selling a card brings 3; every 3 coins left are 1 point at the end");
    break;
  case AS_PART_SHIELDS:
    t->kind = "shields";
    bk_tip_title(t, "%s's shields: %d", who, as_shields(s, p));
    bk_tip_line(t, "At the end of each age, compared with both neighbours: more wins 1, 3 or 5 points, fewer loses 1");
    bk_tip_line(t, "%s has %d, %s has %d", as_civ_name(s, as_left(s, p)), as_shields(s, as_left(s, p)), as_civ_name(s, as_right(s, p)),
                as_shields(s, as_right(s, p)));
    bk_tip_line(t, "Battle points won: %d; defeats: %d", pl->mil_vp, pl->defeats);
    break;
  case AS_PART_STAGES: say_wonder(s, p, t); break;
  case AS_PART_LEARNING:
    t->kind = "learning";
    bk_tip_title(t, "%s's learning: %d points", who, b.science);
    bk_tip_line(t, "%s %d, %s %d, %s %d", AS_SYM_NAMES[0], as_sym_count(s, p, 0), AS_SYM_NAMES[1], as_sym_count(s, p, 1), AS_SYM_NAMES[2],
                as_sym_count(s, p, 2));
    if (as_sym_wild(s, p)) bk_tip_line(t, "%d symbol%s of its choice, counted where it scores most", as_sym_wild(s, p), as_sym_wild(s, p) == 1 ? "" : "s");
    bk_tip_line(t, "Each symbol's count squared, plus 7 for every full set of three");
    break;
  default: {
    int fixed[AS_RES], nc;
    uint8_t masks[AS_CITY + 4];
    as_production(s, p, fixed, &nc, masks, false);
    char w[112] = "";
    for (int g = 0; g < AS_RES; g++)
      if (fixed[g]) snprintf(w + strlen(w), sizeof w - strlen(w), "%s%d %s", w[0] ? ", " : "", fixed[g], AS_RES_NAMES[g]);
    t->kind = "goods";
    bk_tip_title(t, "Goods %s makes each turn", who);
    bk_tip_line(t, "%s", w[0] ? w : "none fixed");
    if (nc) {
      char c[112] = "";
      for (int i = 0; i < nc; i++) {
        char one[64] = "";
        for (int g = 0; g < AS_RES; g++)
          if (masks[i] >> g & 1) snprintf(one + strlen(one), sizeof one - strlen(one), "%s%s", one[0] ? " or " : "", AS_RES_NAMES[g]);
        snprintf(c + strlen(c), sizeof c - strlen(c), "%s%s", c[0] ? "; " : "", one);
      }
      bk_tip_line(t, "And one of: %s", c);
    }
    bk_tip_line(t, "A good it lacks can be bought from a neighbour that makes it");
    break;
  }
  }
}

static bool say(thing x, bk_tip_text *t) {
  const as_state *s = as_game_state(AV.g);
  switch (x.what) {
  case TH_CARD: say_card(s, x.a, t); return true;
  case TH_TARGET: {
    int tg = x.a;
    if (tg >= LY_T_BUILD) say_action(s, tg - LY_T_BUILD, t);
    else {
      int me = turn_seat();
      say_card(s, s->p[me].hand[tg - LY_T_HAND0], t);
    }
    return true;
  }
  case TH_WONDER: say_wonder(s, x.a, t); return true;
  case TH_DISCARD: {
    int top = s->discard[s->discard_n - 1];
    t->kind = "discard";
    bk_tip_title(t, "Discard pile: %d card%s", s->discard_n, s->discard_n == 1 ? "" : "s");
    bk_tip_line(t, "Sold cards, and the last card of each hand at the end of an age");
    char w[200];
    as_card_words(as_type(top), w, sizeof w);
    bk_tip_line(t, "On top: %s. %s", AS_CARDS[as_type(top)].name, w);
    bk_tip_card(t, as_type(top));
    return true;
  }
  case TH_PART: say_part(s, x.a, x.b, t); return true;
  case TH_AGE:
    t->kind = "age";
    if (s->age < 1) {
      bk_tip_title(t, "Before the first age");
      bk_tip_line(t, "The city-states and the first hands are dealt");
      return true;
    }
    bk_tip_title(t, "Age %s, pick %d of 6", ROMAN[s->age], s->pick + 1);
    bk_tip_line(t, "After each round the hands pass %s this age", s->age == 2 ? "right" : "left");
    bk_tip_line(t, "At its end the battles: a win is %d points, a defeat costs 1", as_battle_points(s->age));
    bk_tip_line(t, "Three ages; the most points at the end wins");
    return true;
  default: {
    char o[112] = "";
    for (int k = 0; k < s->players; k++)
      snprintf(o + strlen(o), sizeof o - strlen(o), "%s%s", k ? ", " : "", as_civ_name(s, (s->first + k) % s->players));
    t->kind = "order";
    bk_tip_title(t, "Pick order this round");
    bk_tip_line(t, "%s", o);
    bk_tip_line(t, "One seat at a time; the first to pick moves on one seat every round");
    if (s->order_i < s->players) bk_tip_line(t, "Choosing now: %s", as_civ_name(s, (s->first + s->order_i) % s->players));
    return true;
  }
  }
}

static bool describe(int th, bk_tip_text *t, void *user) {
  (void)user;
  if (!AV.g->match) { t->absent = true; return false; }
  if (th >= BK_TIP_REGION) {
    int id = th - BK_TIP_REGION;
    if (id >= T.nreg) { t->absent = true; return false; }
    return say(T.reg[id], t);
  }
  const as_state *s = as_game_state(AV.g);
  int me = turn_seat();
  if (th >= LY_TARGETS || AV.g->tmove[th] == BK_MOVE_NONE || me < 0) { t->absent = true; return false; } /* parked off the table */
  if (th < LY_T_BUILD && th - LY_T_HAND0 >= s->p[me].hand_n) { t->absent = true; return false; }
  return say((thing){ TH_TARGET, (int16_t)th, 0 }, t);
}

static void region(thing x, cw_rect r) {
  if (!(r.w > 0) || !(r.h > 0)) return;
  cw_vec2 sz = cw_r2d_canvas_size();
  if (r.x + r.w < 0 || r.y + r.h < 0 || r.x > sz.x || r.y > sz.y) return;
  if (T.nreg >= BK_TIP_REGIONS_MAX) CW_FATAL("ashlar: more than %d tooltip regions", BK_TIP_REGIONS_MAX);
  T.reg[T.nreg] = x;
  bk_tip_region(T.tip, T.nreg++, r);
}

void as_tips_init(void) {
  T.tip = bk_tip_new(&(bk_tip_desc){ .describe = describe, .kinds = KINDS, .face_kinds = FACES, .radius = 40 });
}

/* every card of the game, as its tooltip shows it: its effect in the rules' words */
static void audit_rules(const as_state *s) {
  bk_tip_rules_reset();
  for (int i = 0; i < AS_INSTANCES; i++) {
    int card = as_type(i);
    if (card <= 0) continue;
    bk_tip_text t;
    char w[200];
    memset(&t, 0, sizeof t);
    say_card(s, i, &t);
    as_card_words(card, w, sizeof w);
    bk_tip_rule_expect(&t, rule_item(card - 1), w);
  }
}

static void card_region(thing x, int inst) {
  float k = AV.scale[inst];
  region(x, box3(AV.pose[inst].pos, (t3_vec3){ LY_CARD_W * 0.5f * k, LY_CARD_T, LY_CARD_H * 0.5f * k }, AV.pose[inst].rot));
}

void as_tips_draw(float dt, bool covered) {
  if (!T.tip) return;
  T.nreg = 0;
  if (covered || !AV.g->match || bk_match_over(AV.g->match)) { bk_tip_hide(T.tip, dt); return; }
  const as_state *s = as_game_state(AV.g);
  cw_vec2 sz = cw_r2d_canvas_size();
  int turn = turn_seat();
  if (bk_tip_rules_on()) audit_rules(s);
  /* the table: wonders and their coins, the discard pile, then the cards in each city (oldest first: a later card
   * lies over the one before) and the hands, the lifted hand and the plaques last (later wins under the pointer) */
  for (int p = 0; p < s->players; p++) {
    t3_vec3 w = ly_wonder(p);
    float k = ly_s(p);
    region((thing){ TH_WONDER, (int16_t)p, 0 }, box3((t3_vec3){ w.x, 0.9f * k, w.z }, (t3_vec3){ 1.25f * k, 0.9f * k, 0.9f * k }, FLAT));
    if (s->p[p].coins > 0) { /* the coin stacks beside the wonder (view.c coin_at) */
      float side = ly_west(p) ? 1.0f : -1.0f;
      t3_vec3 c = LY_F[p].wide ? (t3_vec3){ w.x + 1.79f * k, 0.15f * k, w.z - 0.07f * k } : (t3_vec3){ w.x + side * 0.38f * k, 0.15f * k, w.z + 1.93f * k };
      region((thing){ TH_PART, (int16_t)p, AS_PART_COINS }, box3(c, (t3_vec3){ 0.36f * k, 0.15f * k, 0.36f * k }, FLAT));
    }
  }
  if (s->discard_n > 0) region((thing){ TH_DISCARD, 0, 0 }, box3(ly_discard(0), (t3_vec3){ LY_CARD_W * 0.6f, 0.05f, LY_CARD_H * 0.55f }, FLAT));
  for (int p = 0; p < s->players; p++) {
    const as_player *pl = &s->p[p];
    for (int i = 0; i < pl->city_n; i++)
      if (AV.vis[pl->city[i]]) card_region((thing){ TH_CARD, pl->city[i], 0 }, pl->city[i]);
    if (p != turn)
      for (int i = 0; i < pl->hand_n; i++)
        if (AV.vis[pl->hand[i]]) card_region((thing){ TH_CARD, pl->hand[i], 0 }, pl->hand[i]);
  }
  if (turn >= 0) { /* the seat choosing: its hand (lifted, or backed while the plaques are up), the chosen card */
    const as_player *pl = &s->p[turn];
    for (int i = 0; i < pl->hand_n; i++)
      if (AV.vis[pl->hand[i]] && !(s->phase == AS_PH_ACT && i == s->slot)) card_region((thing){ TH_CARD, pl->hand[i], 0 }, pl->hand[i]);
    if (s->phase == AS_PH_ACT && s->slot >= 0 && s->slot < pl->hand_n) card_region((thing){ TH_CARD, pl->hand[s->slot], 0 }, pl->hand[s->slot]);
    for (int k = 0; k < 3; k++)
      if (AV.g->tmove[LY_T_BUILD + k] != BK_MOVE_NONE && AV.plaque_pose[k].pos.y > -0.2f)
        region((thing){ TH_TARGET, (int16_t)(LY_T_BUILD + k), 0 },
               box3(AV.plaque_pose[k].pos, (t3_vec3){ LY_PLAQUE_W * 0.5f, 0.03f, LY_PLAQUE_H * 0.5f }, AV.plaque_pose[k].rot));
  }
  /* the HUD: the age bar and its pick order, each panel and its parts (the later wins under the pointer) */
  if (s->age >= 1) {
    region((thing){ TH_AGE, 0, 0 }, as_hud_age_rect(0));
    if (s->phase != AS_PH_OVER) region((thing){ TH_ORDER, 0, 0 }, as_hud_age_rect(1));
  }
  for (int p = 0; p < s->players; p++)
    for (int part = 0; part < AS_PARTS; part++) region((thing){ TH_PART, (int16_t)p, (int16_t)part }, as_hud_part(p, part));
  bool person = turn >= 0 && !as_game_is_cpu(AV.g, turn);
  if (person) bk_tip_keepout(T.tip, as_hud_part(turn, AS_PART_PANEL));
  for (int p = 0; p < s->players; p++) /* every other seat's panel: the box covers cards and the table before a panel */
    if (!(person && p == turn)) bk_tip_avoid(T.tip, as_hud_part(p, AS_PART_PANEL));
  bk_tip_keepout(T.tip, cw_rect_make(0, sz.y * 0.842f, sz.x, sz.y * 0.158f)); /* the band: the card, the choice and the prompt */
  /* the battles after an age (hud.c draw_battles) hold the table for a few seconds: no box over them or the panels (the
   * sweep's audit still reads every thing meanwhile) */
  if (AV.banner_t > 0) {
    const char *sw = cw_test_env("BK_TIP_SWEEP");
    if (sw && strcmp(sw, "0")) bk_tip_audit(T.tip, AV.g->sel, person ? turn : -1);
    bk_tip_hide(T.tip, dt);
    return;
  }
  bk_tip_draw(T.tip, AV.g->sel, person ? turn : -1, dt);
}
