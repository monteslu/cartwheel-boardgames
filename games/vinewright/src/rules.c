/* Vinewright (vinewright): the rules. See rules.h. */
#include "rules.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define BIT(n) (1u << (n))
#define TRE BIT(S_TRELLIS)
#define CHA BIT(S_CHANNEL)

const uint8_t vw_field_value[VW_FIELDS] = { 5, 6, 7 };

const vw_vine_info vw_vine[VW_VINES] = {
  [V_R1] = { "Emberleaf", 1, 0, 0, 6 },       [V_W1] = { "Paleleaf", 0, 1, 0, 6 },
  [V_TWIN] = { "Twinvine", 1, 1, TRE, 6 },
  [V_R2] = { "Duskberry", 2, 0, TRE, 5 },     [V_W2] = { "Goldbud", 0, 2, TRE, 5 },
  [V_R3] = { "Copperstem", 3, 0, CHA, 4 },    [V_W3] = { "Sunpearl", 0, 3, CHA, 4 },
  [V_R4] = { "Crown Red", 4, 0, TRE | CHA, 3 }, [V_W4] = { "Crown White", 0, 4, TRE | CHA, 3 },
};

#define R W_RED
#define Wh W_WHITE
#define B W_BLUSH
#define S W_SPARKLING
const vw_order_info vw_order[VW_ORDERS] = {
  { 1, { R }, { 2 }, 3, 2 },          { 1, { Wh }, { 2 }, 3, 2 },
  { 2, { R, Wh }, { 3, 2 }, 4, 2 },   { 2, { Wh, R }, { 3, 2 }, 4, 2 },
  { 1, { R }, { 4 }, 4, 1 },          { 1, { Wh }, { 4 }, 4, 1 },
  { 2, { R, Wh }, { 5, 3 }, 5, 1 },   { 2, { Wh, R }, { 5, 3 }, 5, 1 },
  { 2, { R, Wh }, { 6, 6 }, 7, 1 },   { 1, { R }, { 7 }, 6, 1 },
  { 1, { Wh }, { 7 }, 6, 1 },         { 1, { B }, { 4 }, 4, 2 },
  { 1, { B }, { 6 }, 5, 1 },          { 2, { B, R }, { 5, 3 }, 6, 1 },
  { 2, { B, Wh }, { 7, 4 }, 7, 1 },   { 1, { S }, { 7 }, 7, 1 },
  { 2, { S, R }, { 8, 4 }, 9, 0 },    { 2, { R, Wh }, { 8, 8 }, 8, 0 },
};
#undef R
#undef Wh
#undef B
#undef S

const vw_struct_info vw_struct[VW_STRUCTS] = {
  [S_TRELLIS] = { "Trellis", 2, "Vines that climb (twin, 2 and 4) need it." },
  [S_CHANNEL] = { "Water Channel", 3, "Thirsty vines (3 and 4) need it." },
  [S_PLOUGH] = { "Ox Plough", 2, "Your own action, any season, once a year: uproot a vine or harvest a field." },
  [S_WINDPUMP] = { "Wind Pump", 5, "The first vine you plant each year earns a point." },
  [S_LODGE] = { "Guest Lodge", 4, "In fall you draw two visitors instead of one." },
  [S_HALL] = { "Tasting Hall", 6, "Once a year a tour earns a point too, if you have wine in the cellar." },
  [S_STONE_CELLAR] = { "Stone Cellar", 4, "Wines up to 6 keep here, and you can make blush wine." },
  [S_DEEP_CELLAR] = { "Deep Cellar", 6, "Wines up to 9 keep here, and you can make sparkling wine. Needs the stone cellar." },
};

const vw_action_info vw_action[VW_ACTIONS] = {
  [A_VINE] = { "Vine cards", "Draw a vine card.", "Draw two.", I_VINE },
  [A_TOUR] = { "Tours", "Show visitors round the estate: gain 2 coins.", "One coin more.", I_TOUR },
  [A_BUILD] = { "Build", "Build a structure, paying its cost.", "One coin off.", I_BUILD },
  [A_SVISIT] = { "Summer visitor", "Play a summer visitor from your hand.", "You may play a second one.", I_VISITOR },
  [A_SELL] = { "Market", "Sell grapes, or sell an empty field (or buy one back) for its value.", "A point too.", I_COIN },
  [A_PLANT] = { "Plant", "Plant a vine card in a field with room for it.", "You may plant a second vine.", I_PLANT },
  [A_ORDER] = { "Wine orders", "Draw a wine order.", "Draw two.", I_ORDER },
  [A_HARVEST] = { "Harvest", "Harvest a field: its red and white grapes go to your crush pad.", "You may harvest a second field.", I_HARVEST },
  [A_TRAIN] = { "Train", "Pay 4 coins: a new worker, ready next year.", "One coin off.", I_WORKER },
  [A_WVISIT] = { "Winter visitor", "Play a winter visitor from your hand.", "You may play a second one.", I_VISITOR },
  [A_MAKE] = { "Make wine", "Make up to two wines from your grapes.", "Up to three.", I_WINE },
  [A_FILL] = { "Fill an order", "Fill a wine order from your cellar: points and steady income.", "A point more.", I_FILL },
  [A_JOBS] = { "Odd jobs", "Gain a coin. Room for everyone.", "", I_COIN },
  [A_PLOUGH] = { "Ox Plough", "Your plough: uproot a vine or harvest a field, once a year.", "", I_UPROOT },
};

const char *const vw_wine_name[VW_WINES] = { "red", "white", "blush", "sparkling" };
const char *const vw_dawn_text[VW_DAWN_ROWS] = {
  "First to play. No gift.", "Draw a vine card.", "Draw a wine order.", "Gain a coin.",
  "Draw a visitor of either season.", "Gain a point.", "An extra worker for this year. Last to play.",
};

/* ── the visitors: each option is a coin cost and up to four steps (data), run by the same code as the actions ── */
#define ST(o, n, a, r) { o, n, a, r }
#define NOSTEP { 0, 0, 0, 0 }
const vw_visitor_info vw_visitor[VW_VISITORS] = {
  /* summer */
  { "Cooper", 1, { { 0, { ST(O_COIN, 2, 0, 0), ST(O_DRAW_VINE, 1, 0, 0) }, I_COIN, 2, "Gain 2 coins and draw a vine card." } } },
  { "Patron", 2, { { 0, { ST(O_COIN, 4, 0, 0) }, I_COIN, 4, "Gain 4 coins." },
                   { 0, { ST(O_VP, 1, 0, 0), ST(O_DRAW_ORDER, 1, 0, 0) }, I_STAR, 1, "Gain a point and draw a wine order." } } },
  { "Stonemason", 1, { { 0, { ST(O_BUILD, 1, 2, 1) }, I_BUILD, 2, "Build a structure for 2 coins less." } } },
  { "Field Hand", 1, { { 0, { ST(O_PLANT, 2, 0, 1) }, I_PLANT, 2, "Plant up to two vines." } } },
  { "Grape Broker", 1, { { 0, { ST(O_SELL_GRAPES, 2, 0, 1), ST(O_COIN, 1, 0, 0) }, I_GRAPE, 2, "Sell up to two grapes, then gain a coin." } } },
  { "Tour Guide", 2, { { 0, { ST(O_COIN, 3, 0, 0) }, I_COIN, 3, "Gain 3 coins." },
                       { 0, { ST(O_HAS_WINE, 1, 0, 1), ST(O_VP, 2, 0, 0) }, I_STAR, 2, "With any wine in your cellar: gain 2 points." } } },
  { "Carpenter", 1, { { 0, { ST(O_BUILD, 1, 0, 1), ST(O_VP, 1, 0, 0) }, I_BUILD, 1, "Build a structure at full cost, then gain a point." } } },
  { "Nurseryman", 1, { { 0, { ST(O_DRAW_VINE, 2, 0, 0), ST(O_COIN, 1, 0, 0) }, I_VINE, 2, "Draw two vine cards and gain a coin." } } },
  { "Uprooter", 2, { { 0, { ST(O_UPROOT, 1, 0, 1), ST(O_VP, 1, 0, 0) }, I_UPROOT, 1, "Uproot a vine to your hand and gain a point." },
                     { 0, { ST(O_PLANT, 1, 0, 1) }, I_PLANT, 1, "Plant a vine." } } },
  { "Wine Critic", 1, { { 0, { ST(O_HAS_WINE, 1, 0, 1), ST(O_VP_KINDS, 1, 0, 0) }, I_STAR, 1, "Gain a point for each kind of wine in your cellar." } } },
  { "Banker", 2, { { 3, { ST(O_RES, 1, 0, 0) }, I_INCOME, 1, "Pay 3 coins: steady income goes up by 1." },
                   { 0, { ST(O_COIN, 2, 0, 0) }, I_COIN, 2, "Gain 2 coins." } } },
  { "Merchant", 1, { { 0, { ST(O_DRAW_ORDER, 1, 0, 0), ST(O_DRAW_VINE, 1, 0, 0) }, I_ORDER, 1, "Draw a wine order and a vine card." } } },
  { "Planner", 2, { { 0, { ST(O_DRAW_WV, 2, 0, 0) }, I_VISITOR, 2, "Draw two winter visitors." },
                    { 1, { ST(O_VP, 1, 0, 0) }, I_STAR, 1, "Pay a coin: gain a point." } } },
  { "Handyman", 1, { { 0, { ST(O_BUILD, 1, 1, 1), ST(O_OTHERS_COIN, 1, 0, 0) }, I_BUILD, 1, "Build a structure for a coin less; every other player gains a coin." } } },
  { "Early Picker", 1, { { 0, { ST(O_HARVEST, 1, 0, 1) }, I_HARVEST, 1, "Harvest a field now, in summer." } } },
  { "Vine Trader", 2, { { 0, { ST(O_DISC_VINE, 1, 0, 1), ST(O_COIN, 3, 0, 0) }, I_COIN, 3, "Give up a vine card from your hand: gain 3 coins." },
                        { 0, { ST(O_DRAW_VINE, 1, 0, 0) }, I_VINE, 1, "Draw a vine card." } } },
  { "Apprentice", 1, { { 0, { ST(O_TRAIN, 1, 2, 1) }, I_WORKER, 2, "Train a worker for 2 coins less." } } },
  { "Festival Host", 2, { { 0, { ST(O_VP, 1, 0, 0), ST(O_OTHERS_COIN, 1, 0, 0) }, I_STAR, 1, "Gain a point; every other player gains a coin." },
                          { 0, { ST(O_COIN, 3, 0, 0) }, I_COIN, 3, "Gain 3 coins." } } },
  { "Surveyor", 2, { { 2, { ST(O_PLANT_FREE, 1, 0, 1) }, I_PLANT, 1, "Pay 2 coins: plant a vine without the structures it needs." },
                     { 0, { ST(O_DRAW_VINE, 2, 0, 0) }, I_VINE, 2, "Draw two vine cards." } } },
  { "Day Labourer", 2, { { 0, { ST(O_TEMP, 1, 0, 0) }, I_WORKER, 1, "An extra worker for the rest of this year." },
                         { 0, { ST(O_COIN, 2, 0, 0) }, I_COIN, 2, "Gain 2 coins." } } },
  /* winter */
  { "Cellar Hand", 1, { { 0, { ST(O_MAKE, 2, 0, 1), ST(O_COIN, 1, 0, 0) }, I_WINE, 2, "Make up to two wines, then gain a coin." } } },
  { "Sommelier", 1, { { 0, { ST(O_FILL, 1, 0, 1), ST(O_COIN, 2, 0, 0) }, I_FILL, 2, "Fill a wine order, then gain 2 coins." } } },
  { "Night Picker", 1, { { 0, { ST(O_HARVEST, 2, 0, 1) }, I_HARVEST, 2, "Harvest up to two fields." } } },
  { "Teacher", 1, { { 0, { ST(O_TRAIN, 1, 3, 1) }, I_WORKER, 1, "Train a worker for just 1 coin." } } },
  { "Old Friend", 2, { { 0, { ST(O_AGE, 1, 0, 0) }, I_GRAPE, 1, "Every grape on your crush pad ages by one." },
                       { 0, { ST(O_DRAW_ORDER, 2, 0, 0) }, I_ORDER, 2, "Draw two wine orders." } } },
  { "Agent", 1, { { 0, { ST(O_DRAW_ORDER, 1, 0, 0), ST(O_COIN, 2, 0, 0) }, I_ORDER, 1, "Draw a wine order and gain 2 coins." } } },
  { "Distributor", 1, { { 0, { ST(O_FILL, 1, 0, 1), ST(O_VP, 1, 0, 0) }, I_FILL, 1, "Fill a wine order, then gain a point." } } },
  { "Blender", 1, { { 0, { ST(O_MAKE, 3, 0, 1) }, I_WINE, 3, "Make up to three wines." } } },
  { "Taster", 1, { { 0, { ST(O_DISC_WINE, 1, 4, 1), ST(O_VP, 3, 0, 0) }, I_STAR, 3, "Pour out a wine of value 4 or more: gain 3 points." } } },
  { "Grape Buyer", 2, { { 0, { ST(O_GRAPE, 1, 0 * 16 + 1, 0), ST(O_GRAPE, 1, 1 * 16 + 1, 0) }, I_GRAPE, 1, "A red and a white grape of value 1 onto your crush pad." },
                        { 0, { ST(O_COIN, 2, 0, 0) }, I_COIN, 2, "Gain 2 coins." } } },
  { "Exporter", 2, { { 0, { ST(O_DISC_ORDER, 1, 0, 1), ST(O_VP, 2, 0, 0) }, I_STAR, 2, "Give up a wine order from your hand: gain 2 points." },
                     { 0, { ST(O_DRAW_ORDER, 1, 0, 0) }, I_ORDER, 1, "Draw a wine order." } } },
  { "Accountant", 1, { { 0, { ST(O_COIN_STRUCT, 1, 0, 0) }, I_COIN, 1, "Gain a coin for each structure you have built." } } },
  { "Professor", 2, { { 4, { ST(O_VP, 2, 0, 0) }, I_STAR, 2, "Pay 4 coins: gain 2 points." },
                      { 0, { ST(O_COIN, 1, 0, 0) }, I_COIN, 1, "Gain a coin." } } },
  { "Guild Steward", 1, { { 0, { ST(O_COIN, 1, 0, 0), ST(O_DRAW_SV, 1, 0, 0) }, I_VISITOR, 1, "Gain a coin and draw a summer visitor." } } },
  { "Cellar Builder", 2, { { 0, { ST(O_BUILD, 1, 1, 1) }, I_BUILD, 1, "Build a structure for a coin less, in winter." },
                           { 0, { ST(O_COIN, 2, 0, 0) }, I_COIN, 2, "Gain 2 coins." } } },
  { "Courier", 1, { { 0, { ST(O_DRAW_ORDER, 1, 0, 0), ST(O_COIN, 1, 0, 0) }, I_ORDER, 1, "Draw a wine order and gain a coin." } } },
  { "Auctioneer", 1, { { 0, { ST(O_SELL_WINE, 1, 0, 1) }, I_COIN, 9, "Sell a wine from your cellar for coins equal to its value." } } },
  { "Overseer", 1, { { 0, { ST(O_HARVEST, 1, 0, 1), ST(O_MAKE, 1, 0, 0) }, I_HARVEST, 1, "Harvest a field, then make a wine." } } },
  { "Reveler", 1, { { 0, { ST(O_VP, 2, 0, 0), ST(O_OTHERS_VP, 1, 0, 0) }, I_STAR, 2, "Gain 2 points; every other player gains a point." } } },
  { "Quartermaster", 2, { { 3, { ST(O_RES, 1, 0, 0) }, I_INCOME, 1, "Pay 3 coins: steady income goes up by 1." },
                          { 0, { ST(O_TRAIN, 1, 1, 1) }, I_WORKER, 1, "Train a worker for a coin less." } } },
};

/* ── small helpers ─────────────────────────────────────────────────── */

static int popc16(unsigned v) { int n = 0; while (v) { n += v & 1u; v >>= 1; } return n; }
static int popc64(uint64_t v) { int n = 0; while (v) { n += (int)(v & 1u); v >>= 1; } return n; }
#define SUMMER_MASK ((1ull << VW_SUMMER_VIS) - 1)
#define WINTER_MASK (((1ull << VW_VISITORS) - 1) & ~SUMMER_MASK)

int vw_spots(const vw_state *s) { return s->players <= 2 ? 1 : 2; }
static bool owns(const vw_player *pl, int st) { return (pl->structs >> st) & 1u; }
int vw_workers_free(const vw_player *pl) { return pl->workers + pl->temp - pl->used; }

int vw_hand(const vw_player *pl) {
  int n = popc64(pl->visitors);
  for (int k = 0; k < VW_VINES; k++) n += pl->vines[k];
  for (int k = 0; k < VW_ORDERS; k++) n += pl->orders[k];
  return n;
}

int vw_field_red(const vw_player *pl, int f) { int n = 0; for (int i = 0; i < pl->field_n[f]; i++) n += vw_vine[pl->field[f][i]].red; return n; }
int vw_field_white(const vw_player *pl, int f) { int n = 0; for (int i = 0; i < pl->field_n[f]; i++) n += vw_vine[pl->field[f][i]].white; return n; }
int vw_field_used(const vw_player *pl, int f) { return vw_field_red(pl, f) + vw_field_white(pl, f); }

bool vw_can_plant(const vw_player *pl, int v, int f, bool free) {
  if (v < 0 || v >= VW_VINES || f < 0 || f >= VW_FIELDS || !pl->vines[v]) return false;
  if ((pl->sold >> f) & 1u) return false;
  if (pl->field_n[f] >= VW_FIELD_VINES) return false;
  if (vw_field_used(pl, f) + vw_vine[v].red + vw_vine[v].white > vw_field_value[f]) return false;
  return free || (pl->structs & vw_vine[v].needs) == vw_vine[v].needs;
}
static bool any_plant(const vw_player *pl, bool free) {
  for (int v = 0; v < VW_VINES; v++)
    for (int f = 0; f < VW_FIELDS; f++)
      if (vw_can_plant(pl, v, f, free)) return true;
  return false;
}

int vw_build_cost(int st, int off) { int c = vw_struct[st].cost - off; return c < 0 ? 0 : c; }
static bool can_build(const vw_player *pl, int st, int off, int coins) {
  if (owns(pl, st)) return false;
  if (st == S_DEEP_CELLAR && !owns(pl, S_STONE_CELLAR)) return false;
  return coins >= vw_build_cost(st, off);
}
static bool any_build(const vw_player *pl, int off, int coins) {
  for (int st = 0; st < VW_STRUCTS; st++)
    if (can_build(pl, st, off, coins)) return true;
  return false;
}

static bool harvestable(const vw_player *pl, int f) { return pl->field_n[f] > 0 && !((pl->harvested >> f) & 1u); }
static bool any_harvest(const vw_player *pl) { for (int f = 0; f < VW_FIELDS; f++) if (harvestable(pl, f)) return true; return false; }
static bool any_vine_planted(const vw_player *pl) { for (int f = 0; f < VW_FIELDS; f++) if (pl->field_n[f]) return true; return false; }

static int cellar_cap(const vw_player *pl) { return owns(pl, S_DEEP_CELLAR) ? 9 : owns(pl, S_STONE_CELLAR) ? 6 : 3; }

/* a token placed at value v, or the next lower free one (none: lost) */
static void place_token(uint16_t *mask, int v, int lo) {
  if (v > 9) v = 9;
  while (v >= lo && ((*mask >> v) & 1u)) v--;
  if (v >= lo) *mask |= (uint16_t)BIT(v);
}

int vw_wine_value(const vw_state *s, int seat, int kind, int a, int b, int c) {
  const vw_player *pl = &s->p[seat];
  int raw, lo = 1;
  switch (kind) {
  case W_RED: if (a < 1 || a > 9 || !((pl->red >> a) & 1u)) return 0; raw = a; break;
  case W_WHITE: if (a < 1 || a > 9 || !((pl->white >> a) & 1u)) return 0; raw = a; break;
  case W_BLUSH:
    if (!owns(pl, S_STONE_CELLAR)) return 0;
    if (a < 1 || a > 9 || b < 1 || b > 9 || !((pl->red >> a) & 1u) || !((pl->white >> b) & 1u)) return 0;
    raw = a + b, lo = 4;
    break;
  case W_SPARKLING:
    if (!owns(pl, S_DEEP_CELLAR)) return 0;
    if (a <= b || b < 1 || a > 9 || c < 1 || c > 9 || !((pl->red >> a) & 1u) || !((pl->red >> b) & 1u) || !((pl->white >> c) & 1u)) return 0;
    raw = a + b + c, lo = 7;
    break;
  default: return 0;
  }
  if (raw < lo) return 0;
  int v = raw > cellar_cap(pl) ? cellar_cap(pl) : raw;
  while (v >= lo && ((pl->wine[kind] >> v) & 1u)) v--;
  return v >= lo ? v : 0;
}

/* every recipe the player can make now, as M_MAKE moves */
static int recipes(const vw_state *s, int seat, bk_move *out, int cap) {
  const vw_player *pl = &s->p[seat];
  int n = 0;
  for (int a = 1; a <= 9; a++) {
    if (n < cap && vw_wine_value(s, seat, W_RED, a, 0, 0)) out[n++] = vw_move(M_MAKE, W_RED, a, 0, 0);
    if (n < cap && vw_wine_value(s, seat, W_WHITE, a, 0, 0)) out[n++] = vw_move(M_MAKE, W_WHITE, a, 0, 0);
  }
  if (owns(pl, S_STONE_CELLAR))
    for (int a = 1; a <= 9; a++)
      for (int b = 1; b <= 9; b++)
        if (n < cap && vw_wine_value(s, seat, W_BLUSH, a, b, 0)) out[n++] = vw_move(M_MAKE, W_BLUSH, a, b, 0);
  if (owns(pl, S_DEEP_CELLAR))
    for (int a = 2; a <= 9; a++)
      for (int b = 1; b < a; b++)
        for (int c = 1; c <= 9; c++)
          if (n < cap && vw_wine_value(s, seat, W_SPARKLING, a, b, c)) out[n++] = vw_move(M_MAKE, W_SPARKLING, a, b, c);
  return n;
}
static bool any_make(const vw_state *s, int seat) { bk_move m[4]; return recipes(s, seat, m, 1) > 0; }

/* the wines an order would take: the lowest of each kind that is enough (mask copy); false when not fillable */
static bool order_take(const vw_player *pl, int k, uint16_t take[VW_WINES]) {
  uint16_t left[VW_WINES];
  memcpy(left, pl->wine, sizeof left);
  memset(take, 0, sizeof(uint16_t) * VW_WINES);
  const vw_order_info *o = &vw_order[k];
  for (int i = 0; i < o->nwine; i++) {
    int kind = o->kind[i], v = o->min[i];
    while (v <= 9 && !((left[kind] >> v) & 1u)) v++;
    if (v > 9) return false;
    left[kind] &= (uint16_t)~BIT(v);
    take[kind] |= (uint16_t)BIT(v);
  }
  return true;
}
bool vw_can_fill(const vw_player *pl, int k) {
  uint16_t t[VW_WINES];
  return pl->orders[k] > 0 && order_take(pl, k, t);
}
static bool any_fill(const vw_player *pl) { for (int k = 0; k < VW_ORDERS; k++) if (vw_can_fill(pl, k)) return true; return false; }

int vw_grape_price(int v) { return v <= 3 ? 1 : v <= 6 ? 2 : 3; }
static bool any_wine(const vw_player *pl, int min) {
  for (int k = 0; k < VW_WINES; k++)
    if (pl->wine[k] >> (min < 1 ? 1 : min)) return true;
  return false;
}
static bool field_sellable(const vw_player *pl, int f) { return !((pl->sold >> f) & 1u) && pl->field_n[f] == 0; }
static bool field_buyable(const vw_player *pl, int f) { return ((pl->sold >> f) & 1u) && pl->coins >= vw_field_value[f]; }
static bool can_train(const vw_player *pl, int off, int coins) {
  int cost = 4 - off < 0 ? 0 : 4 - off;
  return pl->workers + pl->trained < VW_MAX_WORKERS && coins >= cost;
}
static int deck_total(const vw_state *s, int d, bool discard) {
  int n = 0;
  if (d == D_VINE) for (int k = 0; k < VW_VINES; k++) n += discard ? s->vine_disc[k] : s->vine_deck[k];
  else if (d == D_ORDER) for (int k = 0; k < VW_ORDERS; k++) n += discard ? s->order_disc[k] : s->order_deck[k];
  else n = popc64((discard ? s->vis_disc : s->vis_deck) & (d == D_SUMMER ? SUMMER_MASK : WINTER_MASK));
  return n;
}
static bool visit_ok(const vw_state *s, int seat, int season) {
  const vw_player *pl = &s->p[seat];
  for (int v = season == SEASON_SUMMER ? 0 : VW_SUMMER_VIS; v < (season == SEASON_SUMMER ? VW_SUMMER_VIS : VW_VISITORS); v++)
    if ((pl->visitors >> v) & 1u)
      for (int o = 0; o < vw_visitor[v].noptions; o++)
        if (vw_option_ok(s, seat, v, o)) return true;
  return false;
}

bool vw_doable(const vw_state *s, int seat, int op, int arg) {
  const vw_player *pl = &s->p[seat];
  switch (op) {
  case O_PLANT: return any_plant(pl, false);
  case O_PLANT_FREE: return any_plant(pl, true);
  case O_BUILD: return any_build(pl, arg, pl->coins);
  case O_HARVEST: return any_harvest(pl);
  case O_MAKE: return any_make(s, seat);
  case O_FILL: return any_fill(pl);
  case O_SELL: {
    if (pl->red || pl->white) return true;
    for (int f = 0; f < VW_FIELDS; f++) if (field_sellable(pl, f) || field_buyable(pl, f)) return true;
    return false;
  }
  case O_SELL_GRAPES: return pl->red || pl->white;
  case O_TRAIN: return can_train(pl, arg, pl->coins);
  case O_UPROOT: return any_vine_planted(pl);
  case O_DISC_WINE: return any_wine(pl, arg);
  case O_SELL_WINE: case O_HAS_WINE: return any_wine(pl, 1);
  case O_DISC_VINE: { for (int k = 0; k < VW_VINES; k++) if (pl->vines[k]) return true; return false; }
  case O_DISC_ORDER: { for (int k = 0; k < VW_ORDERS; k++) if (pl->orders[k]) return true; return false; }
  case O_VISIT: return visit_ok(s, seat, arg);
  case O_PICK_DECK: return deck_total(s, D_SUMMER, false) + deck_total(s, D_SUMMER, true) + deck_total(s, D_WINTER, false) + deck_total(s, D_WINTER, true) > 0;
  case O_PLOUGH: return any_vine_planted(pl) || any_harvest(pl);
  case O_TRIM: return vw_hand(pl) > VW_HAND_LIMIT;
  default: return true;
  }
}

bool vw_option_ok(const vw_state *s, int seat, int v, int o) {
  if (v < 0 || v >= VW_VISITORS || o < 0 || o >= vw_visitor[v].noptions) return false;
  const vw_option *op = &vw_visitor[v].opt[o];
  if (s->p[seat].coins < op->pay) return false;
  vw_state t = *s; /* doable after paying */
  t.p[seat].coins = (uint8_t)(t.p[seat].coins - op->pay);
  for (int i = 0; i < VW_OPT_STEPS; i++)
    if (op->step[i].op && op->step[i].req && !vw_doable(&t, seat, op->step[i].op, op->step[i].arg)) return false;
  return true;
}

bool vw_action_ok(const vw_state *s, int seat, int a, bool bonus) {
  const vw_player *pl = &s->p[seat];
  switch (a) {
  case A_BUILD: return any_build(pl, bonus ? 1 : 0, pl->coins);
  case A_SVISIT: return visit_ok(s, seat, SEASON_SUMMER);
  case A_WVISIT: return visit_ok(s, seat, SEASON_WINTER);
  case A_SELL: return vw_doable(s, seat, O_SELL, 0);
  case A_PLANT: return any_plant(pl, false);
  case A_HARVEST: return any_harvest(pl);
  case A_TRAIN: return can_train(pl, bonus ? 1 : 0, pl->coins);
  case A_MAKE: return any_make(s, seat);
  case A_FILL: return any_fill(pl);
  case A_PLOUGH: return owns(pl, S_PLOUGH) && !(pl->flags & 4) && vw_doable(s, seat, O_PLOUGH, 0);
  default: return true;
  }
}

int vw_wine_total(const vw_player *pl) {
  int n = 0;
  for (int k = 0; k < VW_WINES; k++)
    for (int v = 1; v <= 9; v++) if ((pl->wine[k] >> v) & 1u) n += v;
  return n;
}
int vw_grape_total(const vw_player *pl) {
  int n = 0;
  for (int v = 1; v <= 9; v++) n += (((pl->red >> v) & 1u) + ((pl->white >> v) & 1u)) * v;
  return n;
}

/* ── the step queue ────────────────────────────────────────────────── */

static bool is_decision(int op) {
  switch (op) {
  case O_PICK_DECK: case O_PLANT: case O_PLANT_FREE: case O_BUILD: case O_HARVEST: case O_MAKE: case O_FILL: case O_SELL:
  case O_SELL_GRAPES: case O_UPROOT: case O_DISC_WINE: case O_DISC_VINE: case O_DISC_ORDER: case O_SELL_WINE: case O_VISIT:
  case O_OPTION: case O_PLOUGH: case O_TRIM: case O_FILL_WINE: return true;
  default: return false;
  }
}

static void push_back(vw_state *s, int op, int n, int min, int arg) {
  if (s->ntask >= VW_TASKS) CW_FATAL("vinewright: the step queue is full");
  s->task[s->ntask++] = (vw_task){ (uint8_t)op, (uint8_t)n, (uint8_t)min, (uint8_t)arg };
}
static void push_front(vw_state *s, const vw_task *t, int n) {
  if (s->ntask + n > VW_TASKS) CW_FATAL("vinewright: the step queue is full");
  memmove(&s->task[n], &s->task[0], sizeof(vw_task) * s->ntask);
  memcpy(&s->task[0], t, sizeof(vw_task) * (size_t)n);
  s->ntask = (uint8_t)(s->ntask + n);
}
static void pop(vw_state *s) {
  if (!s->ntask) CW_FATAL("vinewright: pop of an empty step queue");
  memmove(&s->task[0], &s->task[1], sizeof(vw_task) * (size_t)(s->ntask - 1));
  s->ntask--;
  memset(&s->task[s->ntask], 0, sizeof(vw_task));
}
/* one round of the step at the head done */
static void step_done(vw_state *s) {
  vw_task *t = &s->task[0];
  if (t->min) t->min--;
  if (t->n) t->n--;
  if (!t->n) pop(s);
}
static void add_draw(vw_state *s, int seat, int deck) {
  if (s->ndraw >= VW_DRAWS) CW_FATAL("vinewright: the draw queue is full");
  s->draw[s->ndraw++] = (vw_draw){ (uint8_t)seat, (uint8_t)deck };
}
/* the next draw can be made: a deck with nothing left takes its discards back, an empty one draws nothing */
static void settle_draws(vw_state *s) {
  while (s->ndraw) {
    int d = s->draw[0].deck;
    if (deck_total(s, d, false) > 0) return;
    if (deck_total(s, d, true) > 0) {
      if (d == D_VINE) for (int k = 0; k < VW_VINES; k++) s->vine_deck[k] = s->vine_disc[k], s->vine_disc[k] = 0;
      else if (d == D_ORDER) for (int k = 0; k < VW_ORDERS; k++) s->order_deck[k] = s->order_disc[k], s->order_disc[k] = 0;
      else {
        uint64_t m = d == D_SUMMER ? SUMMER_MASK : WINTER_MASK;
        s->vis_deck |= s->vis_disc & m;
        s->vis_disc &= ~m;
      }
      return;
    }
    memmove(&s->draw[0], &s->draw[1], sizeof(vw_draw) * (size_t)(s->ndraw - 1));
    s->ndraw--;
    memset(&s->draw[s->ndraw], 0, sizeof(vw_draw));
  }
}

/* ── the year ──────────────────────────────────────────────────────── */

static void run(vw_state *s);

static bool any_place(const vw_state *s, int seat);

static void start_year(vw_state *s) {
  s->year++;
  s->first = (uint8_t)((s->first + 1) % s->players);
  s->season = SEASON_SPRING;
  for (int i = 0; i < s->players; i++) {
    vw_player *pl = &s->p[i];
    pl->workers = (uint8_t)(pl->workers + pl->trained);
    pl->trained = pl->temp = pl->used = pl->foreman_used = pl->passed = 0;
    pl->dawn = VW_NONE;
    pl->harvested = 0;
    pl->flags = 0;
  }
  memset(s->spot, 0, sizeof s->spot);
  memset(s->beside, 0, sizeof s->beside);
  memset(s->jobs, 0, sizeof s->jobs);
  s->plough = 0;
  memset(s->dawn_seat, VW_NONE, sizeof s->dawn_seat);
  s->ctx = CX_WAKE;
  s->order_i = 0;
  s->actor = s->first;
  s->phase = PH_WAKE;
}

static void season_end(vw_state *s);

/* the next seat to place a worker from order index i on; a seat with nothing it may place passes */
static void next_placer(vw_state *s, int from) {
  for (int k = 0; k < s->players; k++) {
    int i = (from + k) % s->players, seat = s->order[i];
    if (s->p[seat].passed) continue;
    if (!any_place(s, seat)) { s->p[seat].passed = 1; continue; }
    s->order_i = (uint8_t)i;
    s->actor = (uint8_t)seat;
    s->ctx = CX_PLACE;
    s->phase = PH_PLACE;
    return;
  }
  season_end(s);
}

static void start_season(vw_state *s, int season) {
  s->season = (uint8_t)season;
  for (int i = 0; i < s->players; i++) s->p[i].passed = 0;
  next_placer(s, 0);
}

static void fall_turn(vw_state *s, int k) {
  if (k >= s->players) { start_season(s, SEASON_WINTER); return; }
  s->ctx = CX_FALL;
  s->order_i = (uint8_t)k;
  s->actor = s->order[k];
  push_back(s, O_PICK_DECK, owns(&s->p[s->actor], S_LODGE) ? 2 : 1, owns(&s->p[s->actor], S_LODGE) ? 2 : 1, 0);
  run(s);
}

static void age(vw_player *pl) {
  for (int v = 8; v >= 1; v--) {
    if (((pl->red >> v) & 1u) && !((pl->red >> (v + 1)) & 1u)) pl->red = (uint16_t)((pl->red & ~BIT(v)) | BIT(v + 1));
    if (((pl->white >> v) & 1u) && !((pl->white >> (v + 1)) & 1u)) pl->white = (uint16_t)((pl->white & ~BIT(v)) | BIT(v + 1));
  }
}
static void age_wines(vw_player *pl) {
  int cap = cellar_cap(pl);
  for (int k = 0; k < VW_WINES; k++)
    for (int v = cap - 1; v >= 1; v--)
      if (((pl->wine[k] >> v) & 1u) && !((pl->wine[k] >> (v + 1)) & 1u)) pl->wine[k] = (uint16_t)((pl->wine[k] & ~BIT(v)) | BIT(v + 1));
}

static void trim_turn(vw_state *s, int from) {
  for (int k = from; k < s->players; k++) {
    int seat = (s->first + k) % s->players;
    int over = vw_hand(&s->p[seat]) - VW_HAND_LIMIT;
    if (over <= 0) continue;
    s->ctx = CX_TRIM;
    s->order_i = (uint8_t)k;
    s->actor = (uint8_t)seat;
    push_back(s, O_TRIM, over, over, 0);
    run(s);
    return;
  }
  start_year(s);
}

static void year_end(vw_state *s) {
  bool over = s->year >= VW_YEAR_CAP;
  for (int i = 0; i < s->players; i++) {
    vw_player *pl = &s->p[i];
    age(pl);
    age_wines(pl);
    int c = pl->coins + pl->income;
    pl->coins = (uint8_t)(c > 250 ? 250 : c);
    if (pl->vp >= VW_WIN_POINTS) over = true;
  }
  if (over) {
    s->ended = 1;
    s->phase = PH_OVER;
    return;
  }
  trim_turn(s, 0);
}

static void season_end(vw_state *s) {
  if (s->season == SEASON_SUMMER) { s->season = SEASON_FALL; fall_turn(s, 0); }
  else year_end(s);
}

/* the dawn track has everyone: the year's order by row */
static void dawn_order(vw_state *s) {
  int n = 0;
  for (int r = 0; r < VW_DAWN_ROWS; r++)
    if (s->dawn_seat[r] != VW_NONE) s->order[n++] = s->dawn_seat[r];
}

static void end_turn(vw_state *s) {
  switch (s->ctx) {
  case CX_SETUP: start_year(s); break;
  case CX_WAKE:
    s->order_i++;
    if (s->order_i >= s->players) { dawn_order(s); start_season(s, SEASON_SUMMER); }
    else { s->actor = (uint8_t)((s->first + s->order_i) % s->players); s->phase = PH_WAKE; }
    break;
  case CX_PLACE: next_placer(s, s->order_i + 1); break;
  case CX_FALL: fall_turn(s, s->order_i + 1); break;
  case CX_TRIM: trim_turn(s, s->order_i + 1); break;
  default: CW_FATAL("vinewright: end of a turn in context %d", s->ctx);
  }
}

static void gain_vp(vw_player *pl, int n) {
  int v = pl->vp + n;
  pl->vp = (int8_t)(v < -5 ? -5 : v > 99 ? 99 : v);
}
static void gain_coins(vw_player *pl, int n) {
  int c = pl->coins + n;
  pl->coins = (uint8_t)(c < 0 ? 0 : c > 250 ? 250 : c);
}

static void plant(vw_state *s, int seat, int v, int f) {
  vw_player *pl = &s->p[seat];
  pl->vines[v]--;
  pl->field[f][pl->field_n[f]++] = (uint8_t)v;
  if (owns(pl, S_WINDPUMP) && !(pl->flags & 1)) { pl->flags |= 1; gain_vp(pl, 1); }
}
static void harvest(vw_player *pl, int f) {
  int r = vw_field_red(pl, f), w = vw_field_white(pl, f);
  if (r) place_token(&pl->red, r, 1);
  if (w) place_token(&pl->white, w, 1);
  pl->harvested |= (uint8_t)BIT(f);
}

/* the wines that may go to the order's next want: its kind, at least its value */
static int fill_candidates(const vw_state *s, bk_move *out, int cap) {
  const vw_order_info *o = &vw_order[s->fill_order];
  const vw_player *pl = &s->p[s->actor];
  int kind = o->kind[s->fill_i], n = 0;
  for (int v = o->min[s->fill_i]; v <= 9 && n < cap; v++)
    if ((pl->wine[kind] >> v) & 1u) out[n++] = vw_move(M_WINE, kind, v, 0, 0);
  return n;
}

static void gain_vp(vw_player *pl, int n);
/* a wine put to the order; the last want fills it */
static void fill_pick(vw_state *s, int kind, int v) {
  vw_player *pl = &s->p[s->actor];
  const vw_order_info *o = &vw_order[s->fill_order];
  if (kind != o->kind[s->fill_i] || v < o->min[s->fill_i] || !((pl->wine[kind] >> v) & 1u)) CW_FATAL("vinewright: a wine that does not suit the order");
  pl->wine[kind] &= (uint16_t)~BIT(v);
  s->fill_i++;
  step_done(s);
  if (s->fill_i < o->nwine) return;
  int k = s->fill_order;
  pl->orders[k]--;
  s->order_disc[k]++;
  gain_vp(pl, o->vp);
  pl->income = (uint8_t)(pl->income + o->income > 5 ? 5 : pl->income + o->income);
}

/* run the queue until a decision, a draw, or the turn's end */
static void run(vw_state *s) {
  for (;;) {
    settle_draws(s);
    if (s->ndraw) return;
    if (s->phase == PH_OVER) return;
    if (!s->ntask) { end_turn(s); return; }
    vw_task *t = &s->task[0];
    int seat = s->actor;
    vw_player *pl = &s->p[seat];
    if (!t->n) { pop(s); continue; }
    s->last_op = t->op, s->last_seat = (uint8_t)seat;
    if (is_decision(t->op)) {
      if (!vw_doable(s, seat, t->op, t->arg)) { pop(s); continue; }
      if (t->op == O_FILL_WINE) { /* one wine that suits: it goes without asking */
        bk_move c[16];
        if (fill_candidates(s, c, 16) == 1) { fill_pick(s, vw_ma(c[0]), vw_mb(c[0])); continue; }
      }
      if (t->op == O_OPTION) {
        int ok = 0, last = 0;
        for (int o = 0; o < vw_visitor[s->vis].noptions; o++)
          if (vw_option_ok(s, seat, s->vis, o)) ok++, last = o;
        if (ok == 0) { pop(s); continue; }
        if (ok == 1) { /* one option: it happens */
          pop(s);
          const vw_option *op = &vw_visitor[s->vis].opt[last];
          gain_coins(pl, -op->pay);
          vw_task st[VW_OPT_STEPS];
          int n = 0;
          for (int i = 0; i < VW_OPT_STEPS; i++)
            if (op->step[i].op) st[n++] = (vw_task){ op->step[i].op, op->step[i].n, (uint8_t)(is_decision(op->step[i].op) ? 1 : 0), op->step[i].arg };
          push_front(s, st, n);
          continue;
        }
      }
      s->phase = PH_TASK;
      return;
    }
    int n = t->n, arg = t->arg, op = t->op;
    pop(s);
    switch (op) {
    case O_COIN: gain_coins(pl, n); break;
    case O_VP: gain_vp(pl, n); break;
    case O_RES: pl->income = (uint8_t)(pl->income + n > 5 ? 5 : pl->income + n); break;
    case O_PAY: gain_coins(pl, -n); break;
    case O_DRAW_VINE: for (int i = 0; i < n; i++) add_draw(s, seat, D_VINE); break;
    case O_DRAW_ORDER: for (int i = 0; i < n; i++) add_draw(s, seat, D_ORDER); break;
    case O_DRAW_SV: for (int i = 0; i < n; i++) add_draw(s, seat, D_SUMMER); break;
    case O_DRAW_WV: for (int i = 0; i < n; i++) add_draw(s, seat, D_WINTER); break;
    case O_TRAIN: if (can_train(pl, arg, pl->coins)) { gain_coins(pl, -(4 - arg < 0 ? 0 : 4 - arg)); pl->trained++; } break;
    case O_GRAPE: place_token(arg / 16 ? &pl->white : &pl->red, arg % 16, 1); break;
    case O_AGE: age(pl); break;
    case O_TEMP: pl->temp++; break;
    case O_OTHERS_COIN: for (int i = 0; i < s->players; i++) if (i != seat) gain_coins(&s->p[i], n); break;
    case O_OTHERS_VP: for (int i = 0; i < s->players; i++) if (i != seat) gain_vp(&s->p[i], n); break;
    case O_VP_KINDS: { int k = 0; for (int w = 0; w < VW_WINES; w++) k += pl->wine[w] != 0; gain_vp(pl, k); break; }
    case O_COIN_STRUCT: gain_coins(pl, popc16(pl->structs)); break;
    case O_HAS_WINE: break;
    case O_TOUR:
      gain_coins(pl, 2);
      if (owns(pl, S_HALL) && !(pl->flags & 2) && any_wine(pl, 1)) { pl->flags |= 2; gain_vp(pl, 1); }
      break;
    default: CW_FATAL("vinewright: step %d has no code", op);
    }
  }
}

/* ── moves ─────────────────────────────────────────────────────────── */

static int season_actions(const vw_state *s, int *lo, int *hi) {
  if (s->season == SEASON_SUMMER) { *lo = 0; *hi = VW_SUMMER_ACTIONS; }
  else { *lo = VW_SUMMER_ACTIONS; *hi = VW_BOARD_ACTIONS; }
  return *hi - *lo;
}

static int place_moves(const vw_state *s, int seat, bk_move *out, int cap) {
  const vw_player *pl = &s->p[seat];
  int n = 0, lo, hi, sp = vw_spots(s);
  bool reg = vw_workers_free(pl) > 0, fore = !pl->foreman_used;
  season_actions(s, &lo, &hi);
  for (int a = lo; a < hi && n < cap - 4; a++) {
    if (a == A_JOBS) {
      if (reg) out[n++] = vw_move(M_PLACE, a, 0, 0, 0);
      if (fore) out[n++] = vw_move(M_PLACE, a, 0, 1, 0);
      continue;
    }
    int top = -1;
    for (int b = 0; b < sp; b++) {
      if (s->spot[a][b]) continue;
      top = b;
      if (reg && vw_action_ok(s, seat, a, b == 1)) out[n++] = vw_move(M_PLACE, a, b, 0, 0);
    }
    if (fore) {
      if (top >= 0) { if (vw_action_ok(s, seat, a, top == 1)) out[n++] = vw_move(M_PLACE, a, top, 1, 0); }
      else if (vw_action_ok(s, seat, a, false)) out[n++] = vw_move(M_PLACE, a, 2, 1, 0);
    }
  }
  if (reg && !((s->plough >> seat) & 1u) && vw_action_ok(s, seat, A_PLOUGH, false)) out[n++] = vw_move(M_PLACE, A_PLOUGH, 0, 0, 0);
  return n;
}
static bool any_place(const vw_state *s, int seat) { bk_move m[128]; return place_moves(s, seat, m, 128) > 0; }

static int uproot_moves(const vw_player *pl, bk_move *out, int n, int cap) {
  for (int f = 0; f < VW_FIELDS; f++)
    for (int i = 0; i < pl->field_n[f] && n < cap; i++) {
      bool dup = false;
      for (int j = 0; j < i; j++) dup |= pl->field[f][j] == pl->field[f][i];
      if (!dup) out[n++] = vw_move(M_UPROOT, f, i, 0, 0);
    }
  return n;
}

int vw_task_op(const vw_state *s) { return s->phase == PH_TASK && s->ntask ? s->task[0].op : O_NONE; }

int vw_moves(const vw_state *s, bk_move *out, int cap) {
  int n = 0, seat = s->actor;
  const vw_player *pl = &s->p[seat];
  if (s->ndraw || s->phase == PH_OVER) return 0;
  switch (s->phase) {
  case PH_WAKE:
    for (int r = 0; r < VW_DAWN_ROWS; r++)
      if (s->dawn_seat[r] == VW_NONE) out[n++] = vw_move(M_WAKE, r, 0, 0, 0);
    return n;
  case PH_PLACE:
    n = place_moves(s, seat, out, cap - 1);
    out[n++] = vw_move(M_PASS, 0, 0, 0, 0);
    return n;
  case PH_TASK: {
    const vw_task *t = &s->task[0];
    switch (t->op) {
    case O_PLANT: case O_PLANT_FREE:
      for (int v = 0; v < VW_VINES; v++)
        for (int f = 0; f < VW_FIELDS; f++)
          if (vw_can_plant(pl, v, f, t->op == O_PLANT_FREE)) out[n++] = vw_move(M_PLANT, v, f, 0, 0);
      break;
    case O_BUILD:
      for (int st = 0; st < VW_STRUCTS; st++)
        if (can_build(pl, st, t->arg, pl->coins)) out[n++] = vw_move(M_BUILD, st, 0, 0, 0);
      break;
    case O_HARVEST:
      for (int f = 0; f < VW_FIELDS; f++)
        if (harvestable(pl, f)) out[n++] = vw_move(M_HARVEST, f, 0, 0, 0);
      break;
    case O_PLOUGH:
      for (int f = 0; f < VW_FIELDS; f++)
        if (harvestable(pl, f)) out[n++] = vw_move(M_HARVEST, f, 0, 0, 0);
      n = uproot_moves(pl, out, n, cap - 1);
      break;
    case O_MAKE: n = recipes(s, seat, out, cap - 1); break;
    case O_FILL:
      for (int k = 0; k < VW_ORDERS; k++)
        if (vw_can_fill(pl, k)) out[n++] = vw_move(M_FILL, k, 0, 0, 0);
      break;
    case O_SELL: case O_SELL_GRAPES:
      for (int v = 1; v <= 9; v++) {
        if ((pl->red >> v) & 1u) out[n++] = vw_move(M_SELLGRAPE, 0, v, 0, 0);
        if ((pl->white >> v) & 1u) out[n++] = vw_move(M_SELLGRAPE, 1, v, 0, 0);
      }
      if (t->op == O_SELL)
        for (int f = 0; f < VW_FIELDS; f++)
          if (field_sellable(pl, f) || field_buyable(pl, f)) out[n++] = vw_move(M_FIELD, f, 0, 0, 0);
      break;
    case O_UPROOT: n = uproot_moves(pl, out, n, cap - 1); break;
    case O_DISC_WINE: case O_SELL_WINE: {
      int min = t->op == O_DISC_WINE ? t->arg : 1;
      for (int k = 0; k < VW_WINES; k++)
        for (int v = min < 1 ? 1 : min; v <= 9; v++)
          if ((pl->wine[k] >> v) & 1u) out[n++] = vw_move(M_WINE, k, v, 0, 0);
      break;
    }
    case O_FILL_WINE: n = fill_candidates(s, out, cap - 1); break;
    case O_DISC_VINE: for (int k = 0; k < VW_VINES; k++) if (pl->vines[k]) out[n++] = vw_move(M_DISCARD, 0, k, 0, 0); break;
    case O_DISC_ORDER: for (int k = 0; k < VW_ORDERS; k++) if (pl->orders[k]) out[n++] = vw_move(M_DISCARD, 1, k, 0, 0); break;
    case O_TRIM:
      for (int k = 0; k < VW_VINES; k++) if (pl->vines[k]) out[n++] = vw_move(M_DISCARD, 0, k, 0, 0);
      for (int k = 0; k < VW_ORDERS; k++) if (pl->orders[k]) out[n++] = vw_move(M_DISCARD, 1, k, 0, 0);
      for (int k = 0; k < VW_VISITORS; k++) if ((pl->visitors >> k) & 1u) out[n++] = vw_move(M_DISCARD, 2, k, 0, 0);
      break;
    case O_VISIT: {
      int lo = t->arg == SEASON_SUMMER ? 0 : VW_SUMMER_VIS, hi = t->arg == SEASON_SUMMER ? VW_SUMMER_VIS : VW_VISITORS;
      for (int v = lo; v < hi; v++) {
        if (!((pl->visitors >> v) & 1u)) continue;
        bool ok = false;
        for (int o = 0; o < vw_visitor[v].noptions; o++) ok |= vw_option_ok(s, seat, v, o);
        if (ok) out[n++] = vw_move(M_VISIT, v, 0, 0, 0);
      }
      break;
    }
    case O_OPTION:
      for (int o = 0; o < vw_visitor[s->vis].noptions; o++)
        if (vw_option_ok(s, seat, s->vis, o)) out[n++] = vw_move(M_OPTION, o, 0, 0, 0);
      break;
    case O_PICK_DECK:
      if (deck_total(s, D_SUMMER, false) + deck_total(s, D_SUMMER, true)) out[n++] = vw_move(M_DECK, D_SUMMER, 0, 0, 0);
      if (deck_total(s, D_WINTER, false) + deck_total(s, D_WINTER, true)) out[n++] = vw_move(M_DECK, D_WINTER, 0, 0, 0);
      break;
    default: CW_FATAL("vinewright: no moves for step %d", t->op);
    }
    if (t->min == 0 && n < cap) out[n++] = vw_move(M_DONE, 0, 0, 0, 0);
    if (n == 0) CW_FATAL("vinewright: a step with no moves (%d)", t->op);
    return n;
  }
  default: return 0;
  }
}

bool vw_legal(const vw_state *s, bk_move m) {
  bk_move mv[BK_MAX_MOVES];
  int n = vw_moves(s, mv, BK_MAX_MOVES);
  for (int i = 0; i < n; i++)
    if (mv[i] == m) return true;
  return false;
}

static void place(vw_state *s, int seat, int a, int b, int fore) {
  vw_player *pl = &s->p[seat];
  if (fore) pl->foreman_used = 1;
  else pl->used++;
  bool bonus = false;
  if (a == A_JOBS) s->jobs[seat]++;
  else if (a == A_PLOUGH) { s->plough |= (uint8_t)BIT(seat); pl->flags |= 4; }
  else if (b < 2) { s->spot[a][b] = (uint8_t)((seat + 1) | (fore ? 0x80 : 0)); bonus = b == 1; }
  else s->beside[a] |= (uint8_t)BIT(seat);
  switch (a) {
  case A_VINE: push_back(s, O_DRAW_VINE, bonus ? 2 : 1, 0, 0); break;
  case A_TOUR: push_back(s, O_TOUR, 1, 0, 0); if (bonus) push_back(s, O_COIN, 1, 0, 0); break;
  case A_BUILD: push_back(s, O_BUILD, 1, 1, bonus ? 1 : 0); break;
  case A_SVISIT: push_back(s, O_VISIT, 1, 1, SEASON_SUMMER); if (bonus) push_back(s, O_VISIT, 1, 0, SEASON_SUMMER); break;
  case A_SELL: push_back(s, O_SELL, 18, 1, 0); if (bonus) push_back(s, O_VP, 1, 0, 0); break;
  case A_PLANT: push_back(s, O_PLANT, 1, 1, 0); if (bonus) push_back(s, O_PLANT, 1, 0, 0); break;
  case A_ORDER: push_back(s, O_DRAW_ORDER, bonus ? 2 : 1, 0, 0); break;
  case A_HARVEST: push_back(s, O_HARVEST, 1, 1, 0); if (bonus) push_back(s, O_HARVEST, 1, 0, 0); break;
  case A_TRAIN: push_back(s, O_TRAIN, 1, 0, bonus ? 1 : 0); break;
  case A_WVISIT: push_back(s, O_VISIT, 1, 1, SEASON_WINTER); if (bonus) push_back(s, O_VISIT, 1, 0, SEASON_WINTER); break;
  case A_MAKE: push_back(s, O_MAKE, bonus ? 3 : 2, 1, 0); break;
  case A_FILL: push_back(s, O_FILL, 1, 1, 0); if (bonus) push_back(s, O_VP, 1, 0, 0); break;
  case A_JOBS: push_back(s, O_COIN, 1, 0, 0); break;
  case A_PLOUGH: push_back(s, O_PLOUGH, 1, 1, 0); break;
  default: CW_FATAL("vinewright: action %d", a);
  }
}

static void give_card(vw_state *s, int seat, int deck, int card) {
  vw_player *pl = &s->p[seat];
  switch (deck) {
  case D_VINE:
    if (card >= VW_VINES || !s->vine_deck[card]) CW_FATAL("vinewright: drew vine %d not in the deck", card);
    s->vine_deck[card]--, pl->vines[card]++;
    break;
  case D_ORDER:
    if (card >= VW_ORDERS || !s->order_deck[card]) CW_FATAL("vinewright: drew order %d not in the deck", card);
    s->order_deck[card]--, pl->orders[card]++;
    break;
  default:
    if (card >= VW_VISITORS || !((s->vis_deck >> card) & 1u)) CW_FATAL("vinewright: drew visitor %d not in the deck", card);
    s->vis_deck &= ~(1ull << card);
    pl->visitors |= 1ull << card;
  }
}

void vw_apply(vw_state *s, bk_move m) {
  int t = vw_mt(m), a = vw_ma(m), b = vw_mb(m), c = vw_mc(m), d = vw_md(m);
  if (s->ndraw) { /* chance: the top draw */
    if (t != M_DRAW || a != s->draw[0].deck) CW_FATAL("vinewright: move %llx at a draw", (unsigned long long)m);
    give_card(s, s->draw[0].seat, a, b);
    memmove(&s->draw[0], &s->draw[1], sizeof(vw_draw) * (size_t)(s->ndraw - 1));
    s->ndraw--;
    memset(&s->draw[s->ndraw], 0, sizeof(vw_draw));
    run(s);
    return;
  }
  int seat = s->actor;
  vw_player *pl = &s->p[seat];
  s->moves_played++;
  switch (t) {
  case M_WAKE:
    s->dawn_seat[a] = (uint8_t)seat;
    pl->dawn = (uint8_t)a;
    switch (a) {
    case 1: push_back(s, O_DRAW_VINE, 1, 0, 0); break;
    case 2: push_back(s, O_DRAW_ORDER, 1, 0, 0); break;
    case 3: push_back(s, O_COIN, 1, 0, 0); break;
    case 4: push_back(s, O_PICK_DECK, 1, 1, 0); break;
    case 5: push_back(s, O_VP, 1, 0, 0); break;
    case 6: push_back(s, O_TEMP, 1, 0, 0); break;
    default: break;
    }
    s->phase = PH_TASK;
    run(s);
    return;
  case M_PLACE: place(s, seat, a, b, c); s->phase = PH_TASK; run(s); return;
  case M_PASS: pl->passed = 1; next_placer(s, s->order_i + 1); return;
  case M_DONE: pop(s); run(s); return;
  default: break;
  }
  /* a step's decision */
  switch (t) {
  case M_PLANT: plant(s, seat, a, b); step_done(s); break;
  case M_BUILD: gain_coins(pl, -vw_build_cost(a, s->task[0].arg)); pl->structs |= (uint8_t)BIT(a); step_done(s); break;
  case M_HARVEST: harvest(pl, a); step_done(s); break;
  case M_MAKE: {
    int v = vw_wine_value(s, seat, a, b, c, d);
    if (!v) CW_FATAL("vinewright: a wine that cannot be made");
    if (a == W_RED) pl->red &= (uint16_t)~BIT(b);
    else if (a == W_WHITE) pl->white &= (uint16_t)~BIT(b);
    else if (a == W_BLUSH) pl->red &= (uint16_t)~BIT(b), pl->white &= (uint16_t)~BIT(c);
    else pl->red &= (uint16_t)~(BIT(b) | BIT(c)), pl->white &= (uint16_t)~BIT(d);
    pl->wine[a] |= (uint16_t)BIT(v);
    step_done(s);
    break;
  }
  case M_FILL: { /* the order chosen; then a wine for each of its wants (the lowest that suits comes first) */
    uint16_t take[VW_WINES];
    if (!order_take(pl, a, take)) CW_FATAL("vinewright: an order that cannot be filled");
    step_done(s);
    s->fill_order = (uint8_t)a;
    s->fill_i = 0;
    vw_task w = { O_FILL_WINE, vw_order[a].nwine, vw_order[a].nwine, 0 };
    push_front(s, &w, 1);
    break;
  }
  case M_SELLGRAPE:
    if (a) pl->white &= (uint16_t)~BIT(b);
    else pl->red &= (uint16_t)~BIT(b);
    gain_coins(pl, vw_grape_price(b));
    step_done(s);
    break;
  case M_FIELD:
    if ((pl->sold >> a) & 1u) { gain_coins(pl, -vw_field_value[a]); pl->sold &= (uint8_t)~BIT(a); }
    else { gain_coins(pl, vw_field_value[a]); pl->sold |= (uint8_t)BIT(a); }
    pop(s); /* one field ends the market action */
    break;
  case M_UPROOT: {
    int v = pl->field[a][b];
    memmove(&pl->field[a][b], &pl->field[a][b + 1], (size_t)(pl->field_n[a] - b - 1));
    pl->field_n[a]--;
    pl->field[a][pl->field_n[a]] = 0;
    pl->vines[v]++;
    step_done(s);
    break;
  }
  case M_WINE:
    if (s->task[0].op == O_FILL_WINE) { fill_pick(s, a, b); break; }
    pl->wine[a] &= (uint16_t)~BIT(b);
    if (s->task[0].op == O_SELL_WINE) gain_coins(pl, b);
    step_done(s);
    break;
  case M_DISCARD:
    if (a == 0) pl->vines[b]--, s->vine_disc[b]++;
    else if (a == 1) pl->orders[b]--, s->order_disc[b]++;
    else pl->visitors &= ~(1ull << b), s->vis_disc |= 1ull << b;
    step_done(s);
    break;
  case M_VISIT:
    step_done(s);
    pl->visitors &= ~(1ull << a);
    s->vis_disc |= 1ull << a;
    s->vis = (uint8_t)a;
    { vw_task o = { O_OPTION, 1, 1, 0 }; push_front(s, &o, 1); }
    break;
  case M_OPTION: {
    pop(s);
    const vw_option *op = &vw_visitor[s->vis].opt[a];
    gain_coins(pl, -op->pay);
    vw_task st[VW_OPT_STEPS];
    int n = 0;
    for (int i = 0; i < VW_OPT_STEPS; i++)
      if (op->step[i].op) st[n++] = (vw_task){ op->step[i].op, op->step[i].n, (uint8_t)(is_decision(op->step[i].op) ? 1 : 0), op->step[i].arg };
    push_front(s, st, n);
    break;
  }
  case M_DECK: step_done(s); add_draw(s, seat, a); break;
  default: CW_FATAL("vinewright: move type %d", t);
  }
  run(s);
}

int vw_turn(const vw_state *s) { return s->ndraw ? BK_CHANCE : s->actor; }
bool vw_terminal(const vw_state *s) { return s->phase == PH_OVER; }

int vw_outcomes(const vw_state *s, bk_move *out, uint32_t *w, int cap) {
  if (!s->ndraw) return 0;
  int d = s->draw[0].deck, n = 0;
  if (d == D_VINE) {
    for (int k = 0; k < VW_VINES && n < cap; k++) if (s->vine_deck[k]) out[n] = vw_move(M_DRAW, d, k, 0, 0), w[n++] = s->vine_deck[k];
  } else if (d == D_ORDER) {
    for (int k = 0; k < VW_ORDERS && n < cap; k++) if (s->order_deck[k]) out[n] = vw_move(M_DRAW, d, k, 0, 0), w[n++] = s->order_deck[k];
  } else {
    uint64_t m = s->vis_deck & (d == D_SUMMER ? SUMMER_MASK : WINTER_MASK);
    for (int k = 0; k < VW_VISITORS && n < cap; k++) if ((m >> k) & 1u) out[n] = vw_move(M_DRAW, d, k, 0, 0), w[n++] = 1;
  }
  if (!n) CW_FATAL("vinewright: a draw from an empty deck");
  return n;
}

void vw_chance(vw_state *s, cw_rng *rng) {
  bk_move out[64];
  uint32_t w[64];
  int n = vw_outcomes(s, out, w, 64);
  uint32_t total = 0;
  for (int i = 0; i < n; i++) total += w[i];
  uint32_t r = (uint32_t)cw_rng_int(rng, 0, (int)total - 1);
  for (int i = 0; i < n; i++) {
    if (r < w[i]) { vw_apply(s, out[i]); return; }
    r -= w[i];
  }
  vw_apply(s, out[n - 1]);
}

void vw_init(vw_state *s, int players) {
  if (players < 2 || players > BK_MAX_SEATS) CW_FATAL("vinewright: %d players (2..4)", players);
  memset(s, 0, sizeof *s);
  s->players = (uint8_t)players;
  for (int k = 0; k < VW_VINES; k++) s->vine_deck[k] = vw_vine[k].copies;
  for (int k = 0; k < VW_ORDERS; k++) s->order_deck[k] = 2;
  s->vis_deck = (1ull << VW_VISITORS) - 1;
  s->vis = VW_NONE;
  s->first = (uint8_t)(players - 1); /* the first year's first chooser is seat 0 */
  memset(s->dawn_seat, VW_NONE, sizeof s->dawn_seat);
  for (int i = 0; i < players; i++) {
    vw_player *pl = &s->p[i];
    pl->coins = 6; /* with the third worker: the family's start, as the original's starting cards give one */
    pl->workers = 3;
    pl->dawn = VW_NONE;
    add_draw(s, i, D_VINE);
    add_draw(s, i, D_VINE);
    add_draw(s, i, D_ORDER);
    add_draw(s, i, D_SUMMER);
    add_draw(s, i, D_WINTER);
  }
  s->phase = PH_SETUP;
  s->ctx = CX_SETUP;
}

/* ── winners and the CPU's view ────────────────────────────────────── */

static int64_t rank_key(const vw_player *pl) {
  return ((int64_t)(pl->vp + 10) << 30) | ((int64_t)pl->coins << 18) | ((int64_t)vw_wine_total(pl) << 9) | (int64_t)vw_grape_total(pl);
}
unsigned vw_winners(const vw_state *s) {
  int64_t best = -1;
  unsigned w = 0;
  for (int i = 0; i < s->players; i++) {
    int64_t k = rank_key(&s->p[i]);
    if (k > best) best = k, w = BIT(i);
    else if (k == best) w |= BIT(i);
  }
  return w;
}

static const float STRUCT_WORTH[VW_STRUCTS] = { 1.0f, 1.0f, 0.6f, 1.6f, 1.0f, 1.2f, 1.6f, 1.6f };

/* how far along a player is toward an order (0..1): for each wine it wants, a wine in the cellar is all the way, grapes
 * that make it now most of it, a planted field that grows it about half, vine cards toward it a little; a wine the
 * cellar cannot keep yet counts less */
static float order_progress(const vw_player *pl, int k) {
  const vw_order_info *o = &vw_order[k];
  int cap = cellar_cap(pl);
  float sum = 0;
  for (int i = 0; i < o->nwine; i++) {
    int kind = o->kind[i], min = o->min[i];
    float p = 0;
    int red_best = 0, white_best = 0, field_red = 0, field_white = 0, field_both = 0;
    for (int v = 9; v >= 1; v--) { if (!red_best && ((pl->red >> v) & 1u)) red_best = v; if (!white_best && ((pl->white >> v) & 1u)) white_best = v; }
    for (int f = 0; f < VW_FIELDS; f++) {
      int r = vw_field_red(pl, f), w = vw_field_white(pl, f);
      if (r > field_red) field_red = r;
      if (w > field_white) field_white = w;
      if (r + w > field_both) field_both = r + w;
    }
    if (pl->wine[kind] >> min) p = 1.0f;
    else if (kind == W_RED) p = red_best >= min ? 0.7f : field_red >= min - 1 ? 0.45f : field_red > 0 ? 0.2f : 0.05f;
    else if (kind == W_WHITE) p = white_best >= min ? 0.7f : field_white >= min - 1 ? 0.45f : field_white > 0 ? 0.2f : 0.05f;
    else if (kind == W_BLUSH) p = red_best + white_best >= min && red_best && white_best ? 0.6f : field_red && field_white && field_red + field_white >= min - 2 ? 0.35f : 0.05f;
    else p = red_best && white_best ? 0.3f : field_red && field_white ? 0.2f : 0.03f;
    if (p < 1.0f && min > cap) p *= 0.5f;
    sum += p;
  }
  return sum / (float)o->nwine;
}

/* a player's standing in points: points now plus what the estate is likely to bring */
static float worth(const vw_state *s, int seat) {
  const vw_player *pl = &s->p[seat];
  int lead = 0;
  for (int i = 0; i < s->players; i++) if (s->p[i].vp > lead) lead = s->p[i].vp;
  /* the years left, roughly: a leader gains about three and a half points a year */
  float E = (float)(VW_WIN_POINTS - lead) / 3.5f;
  if (E < 0.3f) E = 0.3f;
  if (E > 5) E = 5;
  float E3 = E > 3 ? 3 : E;
  float v = (float)pl->vp;
  v += pl->coins <= 6 ? 0.25f * pl->coins : 1.5f + 0.06f * (pl->coins - 6); /* coins past a few are worth little: spend them */
  v += pl->income * 0.22f * E;
  v += (pl->workers + pl->trained) * 0.8f * E3 + pl->temp * 0.2f;
  for (int st = 0; st < VW_STRUCTS; st++) if (owns(pl, st)) v += STRUCT_WORTH[st] * 0.4f * E3;
  for (int f = 0; f < VW_FIELDS; f++) {
    v += 0.3f * (float)vw_field_used(pl, f) * E3;
    if (!((pl->sold >> f) & 1u)) v += 0.11f * (float)vw_field_value[f] * E3; /* room to plant: worth more than its price early */
  }
  v += 0.18f * (float)vw_grape_total(pl);
  /* wines: a share of their value; an order in hand is worth part of its points, more for each wine it wants that the
   * cellar holds, most when it can be filled */
  v += 0.4f * (float)vw_wine_total(pl);
  /* orders: the best three count in full, the rest hardly (a hand of orders that cannot be filled is not points) */
  float ov[24];
  int no = 0;
  for (int k = 0; k < VW_ORDERS; k++)
    for (int c = 0; c < pl->orders[k] && no < 24; c++) {
      const vw_order_info *od = &vw_order[k];
      float o = 0.25f * od->vp;
      if (vw_can_fill(pl, k)) o += 0.65f * (float)od->vp + 0.2f * od->income * E;
      else o += (0.75f * (float)od->vp + 0.15f * od->income * E) * order_progress(pl, k);
      ov[no++] = o;
    }
  for (int i = 0; i < no; i++)
    for (int j = i + 1; j < no; j++)
      if (ov[j] > ov[i]) { float x = ov[i]; ov[i] = ov[j]; ov[j] = x; }
  for (int i = 0; i < no; i++) v += ov[i] * (i < 3 ? 1.0f : 0.15f);
  for (int k = 0; k < VW_VINES; k++) v += pl->vines[k] * 0.15f * (float)(vw_vine[k].red + vw_vine[k].white + 1) * (E3 / 3);
  v += 0.4f * (float)popc64(pl->visitors);
  return v;
}

void vw_evaluate(const vw_state *s, float sc[BK_MAX_SEATS]) {
  int P = s->players;
  if (s->phase == PH_OVER) {
    unsigned w = vw_winners(s);
    int nw = popc16(w);
    for (int i = 0; i < P; i++) sc[i] = (w >> i) & 1u ? (nw == 1 ? BK_WIN : 0.5f * BK_WIN) - (float)s->moves_played : BK_LOSS + (float)(s->p[i].vp * 1000);
    return;
  }
  float v[BK_MAX_SEATS];
  for (int i = 0; i < P; i++) v[i] = worth(s, i);
  for (int i = 0; i < P; i++) {
    float best = -1e9f;
    for (int j = 0; j < P; j++) if (j != i && v[j] > best) best = v[j];
    sc[i] = v[i] - best;
  }
}

uint64_t vw_hash(const vw_state *s) { return cw_hash_bytes(s, sizeof *s, 0); }

int vw_vine_total(const vw_state *s, int k) {
  int n = s->vine_deck[k] + s->vine_disc[k];
  for (int i = 0; i < s->players; i++) {
    n += s->p[i].vines[k];
    for (int f = 0; f < VW_FIELDS; f++)
      for (int j = 0; j < s->p[i].field_n[f]; j++) n += s->p[i].field[f][j] == k;
  }
  return n;
}
int vw_order_total(const vw_state *s, int k) {
  int n = s->order_deck[k] + s->order_disc[k];
  for (int i = 0; i < s->players; i++) n += s->p[i].orders[k];
  return n;
}
bool vw_visitor_accounted(const vw_state *s) {
  uint64_t all = s->vis_deck, seen = s->vis_deck;
  if (s->vis_disc & all) return false;
  all |= s->vis_disc;
  seen ^= 0;
  for (int i = 0; i < s->players; i++) {
    if (s->p[i].visitors & all) return false;
    all |= s->p[i].visitors;
  }
  (void)seen;
  return all == (1ull << VW_VISITORS) - 1;
}

void vw_move_label(const vw_state *s, bk_move m, char *buf, int cap) {
  static const char *const T[VW_MOVE_TYPES] = { "dawn", "place", "pass", "done", "plant", "build", "harvest", "make", "fill",
                                                "sell grape", "field", "visit", "option", "uproot", "wine", "discard", "deck", "draw" };
  (void)s;
  int t = vw_mt(m);
  snprintf(buf, (size_t)cap, "%s %d %d %d %d", t < VW_MOVE_TYPES ? T[t] : "?", vw_ma(m), vw_mb(m), vw_mc(m), vw_md(m));
}

/* ── the CPU's hints: a rough worth of a move to its maker (ordering, playouts) ── */

/* how much a structure helps its owner now (the CPU's sense of what to build) */
static float struct_use(const vw_state *s, int seat, int st) {
  const vw_player *pl = &s->p[seat];
  int need_t = 0, need_c = 0, need_stone = 0, need_deep = 0;
  for (int k = 0; k < VW_VINES; k++)
    if (pl->vines[k]) need_t += (vw_vine[k].needs >> S_TRELLIS) & 1u, need_c += (vw_vine[k].needs >> S_CHANNEL) & 1u;
  for (int k = 0; k < VW_ORDERS; k++)
    if (pl->orders[k])
      for (int i = 0; i < vw_order[k].nwine; i++) {
        if (vw_order[k].min[i] > 3 || vw_order[k].kind[i] == W_BLUSH) need_stone = 1;
        if (vw_order[k].min[i] > 6 || vw_order[k].kind[i] == W_SPARKLING) need_deep = 1;
      }
  bool early = s->year <= 4;
  float v;
  switch (st) {
  case S_TRELLIS: v = need_t ? 6.0f : early ? 2.0f : 0.8f; break;
  case S_CHANNEL: v = need_c ? 5.5f : early ? 1.6f : 0.6f; break;
  case S_STONE_CELLAR: v = need_stone ? 4.0f : 2.0f; break;
  case S_DEEP_CELLAR: v = need_deep ? 4.0f : 0.8f; break;
  case S_WINDPUMP: v = early ? 3.0f : 1.0f; break;
  case S_LODGE: v = early ? 2.0f : 0.5f; break;
  case S_HALL: v = 1.4f; break;
  default: v = 0.8f; break;
  }
  return s->year >= 8 ? v * 0.5f : v;
}

/* a visitor option's rough worth to the one playing it */
static float option_worth(const vw_state *s, int seat, int v, int o) {
  const vw_option *op = &vw_visitor[v].opt[o];
  bool early = s->year <= 5;
  float w = -0.5f * op->pay;
  for (int i = 0; i < VW_OPT_STEPS; i++) {
    int n = op->step[i].n;
    switch (op->step[i].op) {
    case O_VP: w += 2.2f * n; break;
    case O_COIN: w += 0.5f * n; break;
    case O_RES: w += early ? 3.0f : 1.0f; break;
    case O_DRAW_VINE: case O_DRAW_ORDER: case O_DRAW_SV: case O_DRAW_WV: w += 0.8f * n; break;
    case O_PLANT: case O_PLANT_FREE: case O_HARVEST: case O_MAKE: w += 2.5f; break;
    case O_FILL: w += 5.0f; break;
    case O_BUILD: w += 2.0f + 0.5f * op->step[i].arg; break;
    case O_TRAIN: w += early ? 3.0f : 0.3f; break;
    case O_VP_KINDS: { int k = 0; for (int x = 0; x < VW_WINES; x++) k += s->p[seat].wine[x] != 0; w += 2.2f * k; break; }
    case O_COIN_STRUCT: w += 0.5f * popc16(s->p[seat].structs); break;
    case O_SELL_WINE: w += 1.5f; break;
    case O_TEMP: w += 1.5f; break;
    case O_OTHERS_COIN: w -= 0.2f * (s->players - 1); break;
    case O_OTHERS_VP: w -= 1.0f * (s->players - 1); break;
    default: w += 0.5f;
    }
  }
  return w;
}

/* would making this wine let an order in hand be filled? */
static bool make_enables_fill(const vw_state *s, bk_move m) {
  const vw_player *pl = &s->p[s->actor];
  if (any_fill(pl)) return false;
  int v = vw_wine_value(s, s->actor, vw_ma(m), vw_mb(m), vw_mc(m), vw_md(m));
  if (!v) return false;
  vw_player q = *pl;
  q.wine[vw_ma(m)] |= (uint16_t)BIT(v);
  return any_fill(&q);
}

/* the CPU's sense of a move: the steady work of a vineyard (plant, harvest, make wine, fill orders early; build what
 * the vines and orders need; train in the first years), used for move ordering and as the playouts' policy */
float vw_move_worth(const vw_state *s, bk_move m) {
  int t = vw_mt(m), a = vw_ma(m), b = vw_mb(m), c = vw_mc(m), d = vw_md(m);
  int seat = s->actor;
  const vw_player *pl = &s->p[seat];
  int vines = 0, orders = 0;
  for (int k = 0; k < VW_VINES; k++) vines += pl->vines[k];
  for (int k = 0; k < VW_ORDERS; k++) orders += pl->orders[k];
  bool room = false;
  for (int f = 0; f < VW_FIELDS; f++) room |= !((pl->sold >> f) & 1u) && vw_field_used(pl, f) < vw_field_value[f] - 1;
  int free_now = vw_workers_free(pl) + !pl->foreman_used;
  switch (t) {
  case M_WAKE: {
    switch (a) {
    case 0: return 1.2f;
    case 1: return vines < 2 && room ? 1.6f : 0.6f;
    case 2: return orders < 2 ? 1.7f : 0.6f;
    case 3: return 0.8f;
    case 4: return 1.0f;
    case 5: return s->year >= 5 ? 1.8f : 1.2f;
    default: return s->year <= 6 ? 1.5f : 1.0f;
    }
  }
  case M_PASS:
    /* summer: keep three hands for winter's harvest, wine and orders */
    if (s->season == SEASON_SUMMER) return free_now <= 2 ? 2.5f : 0.05f;
    return 0.05f;
  case M_DONE: return 0.3f;
  case M_PLACE: {
    float w;
    switch (a) {
    case A_PLANT: { float best = 0; for (int k = 0; k < VW_VINES; k++) for (int f = 0; f < VW_FIELDS; f++) if (vw_can_plant(pl, k, f, false)) best = fmaxf(best, (float)(vw_vine[k].red + vw_vine[k].white)); w = best > 0 ? 6.0f + 0.5f * best : 0.1f; break; }
    case A_BUILD: { float best = 0; for (int st = 0; st < VW_STRUCTS; st++) if (can_build(pl, st, b == 1, pl->coins)) best = fmaxf(best, struct_use(s, seat, st)); w = best; break; }
    case A_VINE: w = vines < 2 && room ? 3.5f : 0.8f; break;
    case A_TOUR: w = pl->coins < 4 ? 3.2f : 1.2f; break;
    case A_SVISIT: case A_WVISIT: w = 2.5f; break;
    case A_SELL: w = pl->coins < 2 && (pl->red || pl->white) ? 2.0f : 0.4f; break;
    case A_PLOUGH: w = 0.5f; break;
    case A_FILL: { int best = 0; for (int k = 0; k < VW_ORDERS; k++) if (vw_can_fill(pl, k) && vw_order[k].vp > best) best = vw_order[k].vp; w = 12.0f + (float)best; break; }
    case A_MAKE: { bk_move r[BK_MAX_MOVES]; int n = recipes(s, seat, r, BK_MAX_MOVES); bool en = false; for (int i = 0; i < n && !en; i++) en = make_enables_fill(s, r[i]); w = en ? 9.0f : 7.0f; break; }
    case A_HARVEST: { int best = 0; for (int f = 0; f < VW_FIELDS; f++) if (harvestable(pl, f) && vw_field_used(pl, f) > best) best = vw_field_used(pl, f); w = 6.0f + 0.3f * (float)best - (popc16(pl->red) + popc16(pl->white) >= 2 ? 3.0f : 0); break; }
    case A_ORDER: w = orders == 0 ? 6.0f : orders == 1 ? 3.5f : orders == 2 ? 1.0f : 0.2f; break;
    case A_TRAIN: w = pl->workers + pl->trained < 4 && s->year <= 4 ? 7.0f : pl->workers + pl->trained < 5 && s->year <= 6 ? 3.0f : 0.3f; break;
    case A_JOBS: w = 0.6f; break;
    default: w = 0.5f;
    }
    if (b == 1) w += 1.0f;
    if (c) w -= 0.3f;
    return w > 0.05f ? w : 0.05f;
  }
  case M_PLANT: return 2.0f + (float)(vw_vine[a].red + vw_vine[a].white) + 0.05f * (float)b;
  case M_BUILD: return 0.3f + struct_use(s, seat, a);
  case M_HARVEST: return 1.0f + (float)vw_field_used(pl, a);
  case M_MAKE: {
    if (make_enables_fill(s, m)) return 6.0f;
    int v = vw_wine_value(s, seat, a, b, c, d);
    return 1.0f + 0.3f * (float)v + (a >= W_BLUSH ? 0.8f : 0);
  }
  case M_FILL: return 5.0f + (float)vw_order[a].vp;
  case M_WINE: return s->ntask && s->task[0].op == O_FILL_WINE ? 3.0f - 0.25f * (float)b : 0.5f + 0.1f * (float)b;
  case M_SELLGRAPE: return 0.3f;
  case M_FIELD: return s->year >= 8 && !((pl->sold >> a) & 1u) ? 0.5f : 0.1f;
  case M_VISIT: { float best = 0; for (int o = 0; o < vw_visitor[a].noptions; o++) if (vw_option_ok(s, seat, a, o)) best = fmaxf(best, option_worth(s, seat, a, o)); return fmaxf(0.1f, 1.0f + best * 0.5f); }
  case M_OPTION: return fmaxf(0.1f, 1.0f + option_worth(s, seat, s->vis, a) * 0.5f);
  case M_UPROOT: return 0.3f;
  case M_DISCARD: return a == 2 ? 1.0f : a == 0 ? (room ? 0.4f : 1.2f) : orders > 3 ? (vw_can_fill(pl, b) ? 0.2f : 1.5f + 0.1f * vw_order[b].min[0]) : 0.3f;
  case M_DECK: return a == D_WINTER ? 1.1f : 1.0f;
  default: return 0.5f;
  }
}

/* ── the bk_game ───────────────────────────────────────────────────── */

static int g_moves(const void *st, bk_move *out, int cap, void *u) { (void)u; return vw_moves(st, out, cap); }
static void g_apply(void *st, bk_move m, void *u) { (void)u; vw_apply(st, m); }
static int g_turn(const void *st, void *u) { (void)u; return vw_turn(st); }
static bool g_terminal(const void *st, void *u) { (void)u; return vw_terminal(st); }
static void g_evaluate(const void *st, float sc[BK_MAX_SEATS], void *u) { (void)u; vw_evaluate(st, sc); }
static uint64_t g_hash(const void *st, void *u) { (void)u; return vw_hash(st); }
static void g_chance(void *st, cw_rng *rng, void *u) { (void)u; vw_chance(st, rng); }
static int g_outcomes(const void *st, bk_move *out, uint32_t *w, int cap, void *u) { (void)u; return vw_outcomes(st, out, w, cap); }
static float g_priority(const void *st, bk_move m, void *u) { (void)u; return vw_move_worth(st, m); }
static bk_move g_playout(const void *st, const bk_move *moves, int n, cw_rng *rng, void *u) {
  (void)u;
  float w[BK_MAX_MOVES], total = 0;
  for (int i = 0; i < n; i++) {
    float x = vw_move_worth(st, moves[i]) + 0.05f;
    w[i] = x * x * x; /* near the best move most of the time */
    total += w[i];
  }
  float r = cw_rng_float(rng) * total;
  for (int i = 0; i < n; i++) {
    if (r < w[i]) return moves[i];
    r -= w[i];
  }
  return moves[n - 1];
}

void vw_game(bk_game *g, int players) {
  memset(g, 0, sizeof *g);
  g->players = players;
  g->state_size = sizeof(vw_state);
  g->moves = g_moves;
  g->apply = g_apply;
  g->turn = g_turn;
  g->terminal = g_terminal;
  g->evaluate = g_evaluate;
  g->hash = g_hash;
  g->chance = g_chance;
  g->outcomes = g_outcomes;
  g->priority = g_priority;
  g->playout = g_playout;
}

/* a test deal (VINEWRIGHT_RICH): seat 0 starts with something of everything, so a test reaches every kind of move in
 * a year or two. Every card comes out of its deck, so the cards stay accounted for. */
void vw_test_deal(vw_state *s) {
  vw_player *pl = &s->p[0];
  static const int VIS[] = { 1, 8, 15, 24, 28, 30, 36 };
  for (int i = 0; i < (int)(sizeof VIS / sizeof VIS[0]); i++) {
    int v = VIS[i];
    if (!((s->vis_deck >> v) & 1u)) continue;
    s->vis_deck &= ~(1ull << v);
    pl->visitors |= 1ull << v;
  }
  static const int VINES[] = { V_R1, V_W1, V_W1 };
  for (int i = 0; i < 3; i++) if (s->vine_deck[VINES[i]]) s->vine_deck[VINES[i]]--, pl->vines[VINES[i]]++;
  if (s->vine_deck[V_R1]) s->vine_deck[V_R1]--, pl->field[0][pl->field_n[0]++] = V_R1;
  for (int k = 0; k < 2; k++) if (s->order_deck[k]) s->order_deck[k]--, pl->orders[k]++;
  pl->coins = 30;
  pl->structs = 1u << S_STONE_CELLAR;
  pl->red = (1u << 3) | (1u << 6);
  pl->white = 1u << 3;
  pl->wine[W_RED] = (1u << 5) | (1u << 2);
  pl->wine[W_WHITE] = 1u << 2;
}

/* ── rules in words, from the same data the rules run (tooltips, the close look, the rules-in-words check) ── */

#include <stdarg.h>
static int wcat(char *buf, int cap, int n, const char *fmt, ...) {
  if (n >= cap) return n;
  va_list ap;
  va_start(ap, fmt);
  int k = vsnprintf(buf + n, (size_t)(cap - n), fmt, ap);
  va_end(ap);
  return k < 0 ? n : n + k > cap - 1 ? cap - 1 : n + k;
}
#define PL(x) ((x) == 1 ? "" : "s")

int vw_option_words(int v, int o, char *buf, int cap) {
  const vw_option *op = &vw_visitor[v].opt[o];
  int n = 0;
  buf[0] = 0;
  if (op->pay) n = wcat(buf, cap, n, "pay %d coin%s: ", op->pay, PL(op->pay));
  bool first = true;
  for (int i = 0; i < VW_OPT_STEPS; i++) {
    const vw_step *st = &op->step[i];
    if (!st->op) continue;
    if (st->op == O_HAS_WINE) { n = wcat(buf, cap, n, "with any wine in your cellar: "); first = true; continue; }
    if (!first) n = wcat(buf, cap, n, ", then ");
    first = false;
    int k = st->n, a = st->arg;
    switch (st->op) {
    case O_COIN: n = wcat(buf, cap, n, "gain %d coin%s", k, PL(k)); break;
    case O_VP: n = wcat(buf, cap, n, "gain %d point%s", k, PL(k)); break;
    case O_RES: n = wcat(buf, cap, n, "steady income +%d", k); break;
    case O_DRAW_VINE: n = wcat(buf, cap, n, "draw %d vine card%s", k, PL(k)); break;
    case O_DRAW_ORDER: n = wcat(buf, cap, n, "draw %d wine order%s", k, PL(k)); break;
    case O_DRAW_SV: n = wcat(buf, cap, n, "draw %d summer visitor%s", k, PL(k)); break;
    case O_DRAW_WV: n = wcat(buf, cap, n, "draw %d winter visitor%s", k, PL(k)); break;
    case O_PLANT: n = wcat(buf, cap, n, "plant up to %d vine%s", k, PL(k)); break;
    case O_PLANT_FREE: n = wcat(buf, cap, n, "plant %d vine without the structures it needs", k); break;
    case O_BUILD: n = a ? wcat(buf, cap, n, "build a structure for %d coin%s less", a, PL(a)) : wcat(buf, cap, n, "build a structure at full cost"); break;
    case O_HARVEST: n = wcat(buf, cap, n, "harvest up to %d field%s", k, PL(k)); break;
    case O_MAKE: n = wcat(buf, cap, n, "make up to %d wine%s", k, PL(k)); break;
    case O_FILL: n = wcat(buf, cap, n, "fill %d wine order", k); break;
    case O_SELL_GRAPES: n = wcat(buf, cap, n, "sell up to %d grape%s", k, PL(k)); break;
    case O_TRAIN: n = wcat(buf, cap, n, "train a worker for %d coin%s", 4 - a, PL(4 - a)); break;
    case O_UPROOT: n = wcat(buf, cap, n, "uproot %d vine back to your hand", k); break;
    case O_DISC_WINE: n = wcat(buf, cap, n, "pour out a wine worth %d or more", a); break;
    case O_DISC_VINE: n = wcat(buf, cap, n, "give up %d vine card", k); break;
    case O_DISC_ORDER: n = wcat(buf, cap, n, "give up %d wine order", k); break;
    case O_SELL_WINE: n = wcat(buf, cap, n, "sell %d wine for coins equal to its value", k); break;
    case O_GRAPE: n = wcat(buf, cap, n, "a %s grape worth %d onto your crush pad", a / 16 ? "white" : "red", a % 16); break;
    case O_AGE: n = wcat(buf, cap, n, "every grape on your crush pad ages by %d", k); break;
    case O_TEMP: n = wcat(buf, cap, n, "%d extra worker for this year", k); break;
    case O_OTHERS_COIN: n = wcat(buf, cap, n, "every other player gains %d coin%s", k, PL(k)); break;
    case O_OTHERS_VP: n = wcat(buf, cap, n, "every other player gains %d point%s", k, PL(k)); break;
    case O_VP_KINDS: n = wcat(buf, cap, n, "gain %d point for each kind of wine in your cellar", k); break;
    case O_COIN_STRUCT: n = wcat(buf, cap, n, "gain %d coin for each structure you have built", k); break;
    default: n = wcat(buf, cap, n, "(step %d)", st->op); break;
    }
  }
  return n;
}

int vw_order_words(int k, char *buf, int cap) {
  const vw_order_info *o = &vw_order[k];
  int n = 0;
  buf[0] = 0;
  n = wcat(buf, cap, n, "wants ");
  for (int i = 0; i < o->nwine; i++) n = wcat(buf, cap, n, "%s%s wine %d or more", i ? " and " : "", vw_wine_name[o->kind[i]], o->min[i]);
  n = wcat(buf, cap, n, ": %d point%s", o->vp, PL(o->vp));
  if (o->income) n = wcat(buf, cap, n, ", steady income +%d", o->income);
  return n;
}

int vw_struct_words(int st, char *buf, int cap) {
  return snprintf(buf, (size_t)cap, "%s Costs %d coins.", vw_struct[st].text, vw_struct[st].cost);
}

/* a long rule into lines of at most 100 characters, broken at spaces */
static int split_lines(const char *text, char lines[][112], int at, int max) {
  char buf[512];
  snprintf(buf, sizeof buf, "%s", text);
  char *p = buf;
  while (*p && at < max) {
    size_t n = strlen(p);
    if (n <= 100) { snprintf(lines[at++], 112, "%s", p); break; }
    size_t cut = 100;
    while (cut > 20 && p[cut] != ' ') cut--;
    p[cut] = 0;
    snprintf(lines[at++], 112, "%s", p);
    p += cut + 1;
  }
  return at;
}

int vw_card_lines(int cls, int kind, char lines[][112], int max) {
  char w[400];
  int n = 0;
  if (cls == 0) {
    const vw_vine_info *v = &vw_vine[kind];
    if (v->red && v->white) snprintf(w, sizeof w, "Grows red %d and white %d grapes", v->red, v->white);
    else snprintf(w, sizeof w, "Grows %s grapes worth %d", v->red ? "red" : "white", v->red + v->white);
    n = split_lines(w, lines, n, max);
    snprintf(w, sizeof w, "Needs %s", v->needs == 0 ? "no structure" : v->needs == (1u << S_TRELLIS) ? "a trellis" : v->needs == (1u << S_CHANNEL) ? "a water channel" : "a trellis and a water channel");
    n = split_lines(w, lines, n, max);
  } else if (cls == 1) {
    char o[300];
    vw_order_words(kind, o, sizeof o);
    snprintf(w, sizeof w, "Order: %s", o);
    n = split_lines(w, lines, n, max);
  } else {
    const vw_visitor_info *vi = &vw_visitor[kind];
    for (int o = 0; o < vi->noptions; o++) {
      char ow[300];
      vw_option_words(kind, o, ow, sizeof ow);
      snprintf(w, sizeof w, "%s%s", vi->noptions == 1 ? "" : o == 0 ? "Either: " : "Or: ", ow);
      n = split_lines(w, lines, n, max);
    }
  }
  return n;
}

int vw_struct_lines(int st, char lines[][112], int max) {
  char w[300];
  vw_struct_words(st, w, sizeof w);
  return split_lines(w, lines, 0, max);
}
