/* Kitamae tooltips (view.h, boardkit/bk_tip.h): whatever a person's cursor is on, or the pointer rests on, in words
 * beside it, and the cards, seals and plaques close up. The same words for a cursor target and the HUD region over
 * the same thing (a card, a town, a seal, a pile, a traveller), so the pad and the pointer never disagree.
 *
 * The inventory (KINDS): every kind of thing that carries an icon, on the table and in the HUD.
 *   card        a card in the hand on the table, in the market, or a chip of a seat panel's open hand
 *   pile        a seat's discard pile (its top card close up)
 *   route       a road or sea lane's stopping spot (lit while a traveller moves)
 *   traveller   a porter or a boat on the map
 *   town        a town, its goods token and its houses
 *   hire        a town's spot to hire a porter or a boat
 *   seal        a province's seal, face up or down
 *   trade       a buy or sell plaque of the market (while a Merchant trades)
 *   plaque      End turn, Start building, Take coins
 *   goods       a good's icon and count on a seat panel
 *   seat        a seat panel's name and points
 *   coins       a seat's coins
 *   houses      a seat's houses built
 *   travellers  a seat's porters or boats on the map
 *   store       a seat's storehouse
 *   chief       the chief's seal by its holder's name
 *   bonus       the bonus card by its holder's name
 *   round       the round count at the foot
 *   deck        the cards left to buy, at the foot
 * Close-ups (FACES): card, pile, seal, trade, plaque. */
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "boardkit/bk_tip.h"
#include "cartwheel/debug.h"
#include "view_internal.h"

static const char *const KINDS[] = { "card", "pile", "route", "traveller", "town", "hire", "seal", "trade", "plaque", "goods",
                                     "seat", "coins", "houses", "travellers", "store", "chief", "bonus", "round", "deck", NULL };
static const char *const FACES[] = { "card", "pile", "seal", "trade", "plaque", NULL };

/* a thing, by what it is */
enum { O_NONE, O_HAND, O_MARKET, O_CHIP, O_PILE, O_ROUTE, O_TRAV, O_TOWN, O_HIRE, O_SEAL, O_TRADE, O_PLAQUE,
       O_GOOD, O_SEAT, O_COINS, O_HOUSES, O_PORTERS, O_BOATS, O_STORE, O_CHIEF, O_BONUS, O_ROUND, O_DECK };
typedef struct obj { int kind, a, b; cw_rect bounds; } obj;

static bk_tip *TIP;
static obj REG[BK_TIP_REGIONS_MAX]; /* this frame's HUD regions */
static int NREG;

static cw_color seat_rgb(int p) { return cw_hex((KI_SEAT_RGB[p] << 8) | 0xff); }
static const char *name_of(int p) { return KI_SEAT_NAMES[p]; }
static const char *plural(int n) { return n == 1 ? "" : "s"; }
static void good_title(char *buf, size_t cap, int g) {
  snprintf(buf, cap, "%s", KI_GOOD_NAMES[g]);
  if (buf[0] >= 'a' && buf[0] <= 'z') buf[0] = (char)(buf[0] - 32);
}
/* a long text as tooltip lines, cut after a clause or else at a space (the lines joined by a space give the text back);
 * tests/test_rules.c counts the lines the same way */
static void long_line(bk_tip_text *t, const char *s) {
  const size_t max = 108;
  while (*s) {
    size_t n = strlen(s), cut = n;
    if (n > max) {
      cut = 0;
      for (size_t i = 40; i < max; i++) /* after a clause's punctuation, where one ends in reach */
        if ((s[i] == '.' || s[i] == ';' || s[i] == ':' || s[i] == ',' || s[i] == ')') && s[i + 1] == ' ') cut = i + 1;
      if (cut == 0) { cut = max; while (cut > 0 && s[cut] != ' ') cut--; }
      if (cut == 0) cut = max;
    }
    bk_tip_line(t, "%.*s", (int)cut, s);
    s += cut;
    while (*s == ' ') s++;
  }
}

/* the target a thing stands on (-1 none), so a region over it says what choosing it does as the cursor would */
static int target_of(const obj *o) {
  const ki_state *s = ki_game_state(KV.g);
  switch (o->kind) {
  case O_HAND: return LY_T_HAND0 + o->b;
  case O_MARKET: return LY_T_MARKET0 + o->b;
  case O_PILE: return LY_T_PILE0 + o->a;
  case O_ROUTE: return LY_T_LINK0 + o->a;
  case O_TRAV: return o->a == s->cur ? LY_T_TRAV0 + o->b : -1;
  case O_TOWN: return LY_T_TOWN0 + o->a;
  case O_HIRE: return LY_T_HIRE0 + 2 * o->a + o->b;
  case O_SEAL: return LY_T_PROV0 + o->a;
  case O_TRADE: return LY_T_TRADE0 + 2 * o->a + o->b;
  case O_PLAQUE: return LY_T_BTN0 + o->a;
  default: return -1;
  }
}

/* the test switch KITAMAE_TEST_RULE_DROP=<card name, lower case>: that card's rule words left out of its tooltip (the
 * rule-words check's control) */
static bool rule_dropped(int card) {
  const char *d = cw_test_env("KITAMAE_TEST_RULE_DROP");
  if (!d || !d[0]) return false;
  const char *n = KI_CTYPE_NAMES[KI_CARD[card].type];
  for (size_t i = 0;; i++) {
    char a = n[i], b = d[i];
    if (a >= 'A' && a <= 'Z') a = (char)(a + 32);
    if (a != b) return false;
    if (!a) return true;
  }
}
/* a card's rule in words, from the rules' own numbers (ki_card_words, ki_patron_words): what it does, how it scores */
static void card_rule_lines(int card, bk_tip_text *t) {
  char w[512], p[200];
  ki_card_words(card, w, sizeof w);
  ki_patron_words(card, p, sizeof p);
  if (rule_dropped(card)) w[0] = 0;
  long_line(t, w);
  char line[260];
  snprintf(line, sizeof line, "%s patron: %s", KI_PATRON_NAMES[KI_CARD[card].patron], p);
  long_line(t, line);
}
static void card_words(const ki_state *s, int card, bk_tip_text *t) {
  const ki_card_def *d = &KI_CARD[card];
  bk_tip_title(t, "%s", KI_CTYPE_NAMES[d->type]);
  card_rule_lines(card, t);
  t->accent = cw_hex((KI_PATRON_RGB[d->patron] << 8) | 0xff);
  bk_tip_card(t, KI_FACE_CARD0 + card);
  (void)s;
}

static bool describe_obj(const obj *o, bk_tip_text *t) {
  const ki_state *s = ki_game_state(KV.g);
  char w[160];
  int goods[KI_GOODS];
  t->bounds = o->bounds;
  switch (o->kind) {
  case O_HAND:
  case O_MARKET:
  case O_CHIP: {
    int card = o->a;
    if (card < 0) { t->absent = true; return false; }
    t->kind = "card";
    card_words(s, card, t);
    if (o->kind == O_MARKET) { /* the price in the title: the rule may take every line */
      ki_card_cost(s, o->b, s->phase != KI_PH_BUYCARD || s->surcharge, goods);
      ki_goods_text(goods, w, sizeof w);
      bk_tip_title(t, "%s, costs %s", KI_CTYPE_NAMES[KI_CARD[card].type], w);
    } else if (o->kind == O_HAND)
      bk_tip_line(t, "In %s's hand", name_of(KV.g->hand_seat));
    else {
      int n = 0;
      for (int c = 0; c < KI_NCARD; c++)
        n += s->where[c] == KI_W_HAND + o->b && KI_CARD[c].type == KI_CARD[card].type && KI_CARD[c].patron == KI_CARD[card].patron;
      bk_tip_line(t, "%s holds %d like this in hand", name_of(o->b), n);
    }
    return true;
  }
  case O_PILE: {
    int top = ki_discard_top(s, o->a);
    if (top < 0) { t->absent = true; return false; }
    int n = 0;
    for (int c = 0; c < KI_NCARD; c++) n += s->where[c] == KI_W_DISCARD + o->a;
    t->kind = "pile";
    t->accent = seat_rgb(o->a);
    bk_tip_title(t, "%s's discard pile", name_of(o->a));
    bk_tip_line(t, "%d card%s played; on top a %s, which an Envoy may copy:", n, plural(n), KI_CTYPE_NAMES[KI_CARD[top].type]);
    card_rule_lines(top, t);
    bk_tip_card(t, KI_FACE_CARD0 + top);
    return true;
  }
  case O_ROUTE: {
    const ki_link_def *l = &KI_LINKS[o->a];
    t->kind = "route";
    bk_tip_title(t, "%s: %s to %s", l->sea ? "Sea lane" : "Road", KI_TOWNS[l->a].name, KI_TOWNS[l->b].name);
    bk_tip_line(t, "%s stop here; a traveller here may build in either town", l->sea ? "Boats" : "Porters");
    w[0] = 0;
    for (int p = 0; p < s->players; p++)
      for (int i = 0; i < KI_TRAVELLERS; i++)
        if (s->p[p].loc[i] == o->a) {
          size_t k = strlen(w);
          snprintf(w + k, sizeof w - k, "%s%s's %s", k ? ", " : "", name_of(p), i >= 3 ? "boat" : "porter");
        }
    if (w[0]) bk_tip_line(t, "Here now: %s", w);
    else bk_tip_line(t, "Nobody stands here now");
    return true;
  }
  case O_TRAV: {
    int loc = s->p[o->a].loc[o->b];
    if (loc == KI_LOC_STORE) { t->absent = true; return false; }
    bool sea = o->b >= 3;
    t->kind = "traveller";
    t->accent = seat_rgb(o->a);
    bk_tip_title(t, "%s's %s", name_of(o->a), sea ? "boat" : "porter");
    if (loc >= KI_LOC_TOWN) bk_tip_line(t, "Waiting in %s", KI_TOWNS[loc - KI_LOC_TOWN].name);
    else {
      ki_link_text(loc, w, sizeof w);
      bk_tip_line(t, "On %s", w);
    }
    bk_tip_line(t, "Moves on %s; builds in the towns at either end", sea ? "sea lanes" : "roads");
    bk_tip_line(t, "Every traveller on the map gives a Builder one more step");
    return true;
  }
  case O_TOWN: {
    int tn = o->a, g = s->good[tn];
    t->kind = "town";
    if (KI_TOWNS[tn].prov < 0) {
      bk_tip_title(t, "%s, the capital", KI_TOWNS[tn].name);
      bk_tip_line(t, "Makes no goods and takes no houses");
      bk_tip_line(t, "Every player's travellers start here, and new ones may be hired here");
      return true;
    }
    bk_tip_title(t, "%s", KI_TOWNS[tn].name);
    if (g >= 0) bk_tip_line(t, "Makes %s, in %s", KI_GOOD_NAMES[g], KI_PROVS[KI_TOWNS[tn].prov].name);
    else bk_tip_line(t, "In %s", KI_PROVS[KI_TOWNS[tn].prov].name);
    w[0] = 0;
    for (int p = 0; p < s->players; p++)
      if (s->house[tn] & (1u << p)) {
        size_t k = strlen(w);
        snprintf(w + k, sizeof w - k, "%s%s", k ? ", " : "", name_of(p));
      }
    if (w[0]) bk_tip_line(t, "Houses: %s", w);
    else bk_tip_line(t, "No houses yet");
    if (g >= 0 && s->cur >= 0 && s->cur < s->players && !(s->house[tn] & (1u << s->cur))) {
      char gw[64];
      int coins = ki_build_cost(s, tn, goods);
      ki_goods_text(goods, gw, sizeof gw);
      bk_tip_line(t, "A house here for %s: %d coins and %s", name_of(s->cur), coins, gw);
    }
    return true;
  }
  case O_HIRE: {
    t->kind = "hire";
    bk_tip_title(t, "Hire a %s in %s", o->b ? "boat" : "porter", KI_TOWNS[o->a].name);
    bk_tip_line(t, "Costs a rice and an iron");
    bk_tip_line(t, "It comes out of the storehouse and starts here");
    return true;
  }
  case O_SEAL: {
    int p = o->a, bonus = s->prov_bonus[p], coins = bonus >= 0 ? KI_RULE.seal_coins[bonus] : 0;
    t->kind = "seal";
    bk_tip_title(t, "Seal of %s", KI_PROVS[p].name);
    if (bonus >= 0 && s->prov_up[p]) {
      bk_tip_line(t, "Face up: a Steward may choose it");
      bk_tip_line(t, "Each house in %s makes one of its town's good for its owner; the Steward takes %d %s more (%d with the chief's seal)", KI_PROVS[p].name, KI_RULE.steward_take, KI_GOOD_NAMES[bonus], KI_RULE.chief_take);
    } else if (bonus >= 0) {
      bk_tip_line(t, "Face down: it made goods already");
      bk_tip_line(t, "A Steward who takes coins gets %d coin%s for it and turns every seal up", coins, plural(coins));
    }
    int n = 0;
    for (int tn = 1; tn < KI_NTOWN; tn++) n += KI_TOWNS[tn].prov == p && ki_houses_in(s, tn) > 0;
    bk_tip_line(t, "%d town%s here with houses", n, plural(n));
    if (bonus >= 0) bk_tip_card(t, s->prov_up[p] ? KI_FACE_SEAL_UP0 + bonus : KI_FACE_SEAL_DOWN0 + coins);
    return true;
  }
  case O_TRADE: {
    int g = o->a, p = s->cur;
    t->kind = "trade";
    good_title(w, sizeof w, g);
    bk_tip_title(t, "%s %s", o->b ? "Sell" : "Buy", w);
    bk_tip_line(t, "%d coins each, at the market's price", KI_PRICE[g]);
    bk_tip_line(t, "%s has %d %s and %d coins", name_of(p), s->p[p].goods[g], KI_GOOD_NAMES[g], s->p[p].money);
    bk_tip_card(t, KI_FACE_TRADE0 + 2 * g + o->b);
    return true;
  }
  case O_PLAQUE: {
    static const char *const T[LY_BTNS] = { "End turn", "Start building", "Take coins" };
    static const char *const L[LY_BTNS] = { "Finish this card's work and pass the turn", "Stop moving travellers and build houses",
                                            "Coins instead of the other choices" };
    t->kind = "plaque";
    bk_tip_title(t, "%s", T[o->a]);
    bk_tip_line(t, "%s", L[o->a]);
    bk_tip_card(t, KI_FACE_BTN0 + o->a);
    return true;
  }
  case O_GOOD: {
    int p = o->a, g = o->b, towns = 0;
    for (int tn = 1; tn < KI_NTOWN; tn++) towns += s->good[tn] == g;
    t->kind = "goods";
    good_title(w, sizeof w, g);
    bk_tip_title(t, "%s", w);
    bk_tip_line(t, "%s has %d", name_of(p), s->p[p].goods[g]);
    bk_tip_line(t, "The market buys and sells it for %d coins", KI_PRICE[g]);
    bk_tip_line(t, "%d town%s make%s it; a house in one costs %d coins times one more than the houses already there", towns, plural(towns), towns == 1 ? "s" : "", KI_BASE[g]);
    bk_tip_line(t, "%s", g == KI_TIMBER ? "Every house takes a timber (a timber town's house takes rice too)" : "A house in one of its towns takes one of it and a timber");
    return true;
  }
  case O_SEAT: {
    int p = o->a, turn = bk_match_turn(KV.g->match), hand = 0, pile = 0;
    for (int c = 0; c < KI_NCARD; c++) hand += s->where[c] == KI_W_HAND + p, pile += s->where[c] == KI_W_DISCARD + p;
    const bk_seat *st = &KV.g->seat[p];
    t->kind = "seat";
    t->accent = seat_rgb(p);
    bk_tip_title(t, "%s%s", name_of(p), turn == p ? ", to play" : "");
    bk_tip_line(t, "%d point%s if the game ended now", ki_final_score(s, p), plural(ki_final_score(s, p)));
    bk_tip_line(t, "%d card%s in hand, %d in the discard pile", hand, plural(hand), pile);
    bk_tip_line(t, "%s", st->kind == BK_SEAT_CPU ? (st->level == 0 ? "Computer, Easy" : st->level == 1 ? "Computer, Normal" : "Computer, Hard") : "A person");
    return true;
  }
  case O_COINS:
    t->kind = "coins";
    t->accent = seat_rgb(o->a);
    bk_tip_title(t, "Coins");
    bk_tip_line(t, "%s has %d coins", name_of(o->a), s->p[o->a].money);
    bk_tip_line(t, "Houses and goods are paid for in coins");
    bk_tip_line(t, "At the end coins score only for the Coin patron: 1 point per %d", KI_RULE.coin_per_point);
    return true;
  case O_HOUSES:
    t->kind = "houses";
    t->accent = seat_rgb(o->a);
    bk_tip_title(t, "Houses");
    bk_tip_line(t, "%s has built %d of %d", name_of(o->a), s->p[o->a].houses, KI_MAX_HOUSES);
    bk_tip_line(t, "Each house makes its town's good when a Steward picks its province");
    bk_tip_line(t, "A house number %d ends the game and takes the %d-point bonus card", KI_MAX_HOUSES, KI_BONUS_POINTS);
    return true;
  case O_PORTERS:
  case O_BOATS: {
    bool sea = o->kind == O_BOATS;
    int n = 0;
    for (int i = sea ? 3 : 0; i < (sea ? 6 : 3); i++) n += s->p[o->a].loc[i] != KI_LOC_STORE;
    t->kind = "travellers";
    t->accent = seat_rgb(o->a);
    bk_tip_title(t, "%s", sea ? "Boats" : "Porters");
    bk_tip_line(t, "%s has %d of 3 on the map; the rest wait in the storehouse", name_of(o->a), n);
    bk_tip_line(t, "%s; a Settler or a Magistrate hires more", sea ? "Boats sail sea lanes" : "Porters walk roads");
    bk_tip_line(t, "Every traveller on the map gives a Builder one more step");
    return true;
  }
  case O_STORE:
    t->kind = "store";
    t->accent = seat_rgb(o->a);
    bk_tip_title(t, "Storehouse");
    bk_tip_line(t, "%s uses %d of %d spaces", name_of(o->a), ki_store_used(s, o->a), KI_STORE);
    bk_tip_line(t, "It holds goods and the travellers not yet hired");
    bk_tip_line(t, "Goods that do not fit are lost");
    return true;
  case O_CHIEF:
    t->kind = "chief";
    bk_tip_title(t, "The chief's seal");
    bk_tip_line(t, "%s holds it", name_of(o->a));
    bk_tip_line(t, "A Steward who holds it takes %d of a province's best good, not %d", KI_RULE.chief_take, KI_RULE.steward_take);
    bk_tip_line(t, "Then it passes to the player before");
    return true;
  case O_BONUS:
    t->kind = "bonus";
    bk_tip_title(t, "The bonus card");
    bk_tip_line(t, "%s ended the game: %d points", name_of(o->a), KI_BONUS_POINTS);
    bk_tip_line(t, "Everyone else has one more turn");
    return true;
  case O_ROUND:
    t->kind = "round";
    bk_tip_title(t, "Round %d", ki_round(s) > s->rounds ? s->rounds : ki_round(s));
    bk_tip_line(t, "A round is a turn for every player");
    bk_tip_line(t, "The game ends when someone builds a fifteenth house or buys the market's last card");
    return true;
  case O_DECK: {
    int in_market = 0;
    for (int k = 0; k < KI_MARKET; k++) in_market += s->market[k] >= 0;
    t->kind = "deck";
    bk_tip_title(t, "Cards left to buy");
    bk_tip_line(t, "%d in the market, %d still in the deck", in_market, ki_deck_left(s));
    if (s->end_by >= 0) bk_tip_line(t, "The game is ending: %d last turn%s left", s->final_left, plural(s->final_left));
    else bk_tip_line(t, "Buying the last one ends the game");
    return true;
  }
  default: return false;
  }
}

/* a cursor target as a thing */
static obj target_obj(int tg) {
  const ki_state *s = ki_game_state(KV.g);
  obj o = { O_NONE, 0, 0, { 0, 0, 0, 0 } };
  if (tg < LY_T_MARKET0) o.kind = O_HAND, o.a = KV.g->hand_card[tg - LY_T_HAND0], o.b = tg - LY_T_HAND0;
  else if (tg < LY_T_PILE0) o.kind = O_MARKET, o.a = s->market[tg - LY_T_MARKET0], o.b = tg - LY_T_MARKET0;
  else if (tg < LY_T_LINK0) o.kind = O_PILE, o.a = tg - LY_T_PILE0;
  else if (tg < LY_T_TRAV0) o.kind = O_ROUTE, o.a = tg - LY_T_LINK0;
  else if (tg < LY_T_TOWN0) o.kind = O_TRAV, o.a = s->cur, o.b = tg - LY_T_TRAV0;
  else if (tg < LY_T_HIRE0) o.kind = O_TOWN, o.a = tg - LY_T_TOWN0;
  else if (tg < LY_T_PROV0) o.kind = O_HIRE, o.a = (tg - LY_T_HIRE0) / 2, o.b = (tg - LY_T_HIRE0) % 2;
  else if (tg < LY_T_TRADE0) o.kind = O_SEAL, o.a = tg - LY_T_PROV0;
  else if (tg < LY_T_BTN0) o.kind = O_TRADE, o.a = (tg - LY_T_TRADE0) / 2, o.b = (tg - LY_T_TRADE0) % 2;
  else o.kind = O_PLAQUE, o.a = tg - LY_T_BTN0;
  return o;
}

static bool describe(int thing, bk_tip_text *t, void *user) {
  (void)user;
  if (!KV.g->match) { t->absent = true; return false; }
  obj o;
  if (thing >= BK_TIP_REGION) {
    if (thing - BK_TIP_REGION >= NREG) { t->absent = true; return false; }
    o = REG[thing - BK_TIP_REGION];
  } else {
    if (thing >= LY_TARGETS || KV.g->tmove[thing] == BK_MOVE_NONE) { t->absent = true; return false; } /* parked off the table */
    o = target_obj(thing);
  }
  if (!describe_obj(&o, t)) return false;
  /* what choosing it does now (the same line for its region and its target) */
  int tg = target_of(&o);
  if (tg >= 0 && KV.g->tmove[tg] != BK_MOVE_NONE) {
    char w[200];
    const ki_state *s = ki_game_state(KV.g);
    ki_choice_words(s, s->cur, KV.g->tmove[tg], w, sizeof w);
    if (w[0]) long_line(t, w);
  }
  return true;
}

/* ── the frame's regions ── */
static void region(obj o) {
  if (NREG >= BK_TIP_REGIONS_MAX) return;
  REG[NREG] = o;
  bk_tip_region(TIP, NREG, o.bounds);
  NREG++;
}
static cw_rect card_rect(t3_vec3 p, float k) {
  cw_vec2 a = ki_view_screen((t3_vec3){ p.x - KI_CARD_W * 0.5f * k, p.y, p.z - KI_CARD_H * 0.5f * k });
  cw_vec2 b = ki_view_screen((t3_vec3){ p.x + KI_CARD_W * 0.5f * k, p.y, p.z + KI_CARD_H * 0.5f * k });
  return cw_rect_make(fminf(a.x, b.x), fminf(a.y, b.y), fabsf(b.x - a.x), fabsf(b.y - a.y));
}
static cw_rect spot_rect(t3_vec3 p, float r) {
  cw_vec2 c = ki_view_screen(p), e = ki_view_screen((t3_vec3){ p.x + r, p.y, p.z });
  float d = fabsf(e.x - c.x);
  return cw_rect_make(c.x - d, c.y - d, 2 * d, 2 * d);
}
static obj mk(int kind, int a, int b, cw_rect r) { return (obj){ kind, a, b, r }; }

static void regions(void) {
  const ki_state *s = ki_game_state(KV.g);
  NREG = 0;
  /* the foot: the round and the cards left */
  if (KV.foot[2] > 0) region(mk(O_ROUND, 0, 0, cw_rect_make(KV.foot[0], KV.foot[1], KV.foot[2], KV.foot[3])));
  if (KV.foot[6] > 0) region(mk(O_DECK, 0, 0, cw_rect_make(KV.foot[4], KV.foot[5], KV.foot[6], KV.foot[7])));
  if (s->phase == KI_PH_SETUP) return;
  /* the table: towns, seals, travellers, piles, the market, the hand on the table, the trade plaques (later ones win) */
  for (int t = 0; t < KI_NTOWN; t++) region(mk(O_TOWN, t, 0, spot_rect(ly_town(t), 0.4f)));
  for (int p = 0; p < KI_NPROV; p++) region(mk(O_SEAL, p, 0, spot_rect(ly_prov(p), 0.3f)));
  for (int p = 0; p < s->players; p++)
    for (int i = 0; i < KI_TRAVELLERS; i++)
      if (s->p[p].loc[i] != KI_LOC_STORE) region(mk(O_TRAV, p, i, spot_rect(ki_traveller_pos(s, p, i), 0.2f)));
  for (int p = 0; p < s->players; p++)
    if (ki_discard_top(s, p) >= 0) region(mk(O_PILE, p, 0, card_rect(ly_pile(p), 1)));
  for (int k = 0; k < KI_MARKET; k++)
    if (s->market[k] >= 0) region(mk(O_MARKET, s->market[k], k, card_rect(ly_market(k), 1)));
  for (int i = 0; i < KV.g->hand_n; i++) {
    int c = KV.g->hand_card[i];
    if (c >= 0 && KV.card_shown[c]) region(mk(O_HAND, c, i, card_rect(ly_hand(i, KV.g->hand_n), LY_HAND_W / KI_CARD_W)));
  }
  if (s->phase == KI_PH_TRADE && !bk_match_over(KV.g->match))
    for (int i = 0; i < 2 * KI_GOODS; i++) {
      t3_vec3 c = ly_trade(i / 2, i % 2);
      cw_vec2 a = ki_view_screen((t3_vec3){ c.x - LY_TRADE_W * 0.5f, c.y, c.z - LY_TRADE_H * 0.5f });
      cw_vec2 b = ki_view_screen((t3_vec3){ c.x + LY_TRADE_W * 0.5f, c.y, c.z + LY_TRADE_H * 0.5f });
      region(mk(O_TRADE, i / 2, i % 2, cw_rect_make(fminf(a.x, b.x), fminf(a.y, b.y), fabsf(b.x - a.x), fabsf(b.y - a.y))));
    }
  /* the seat panels, as the HUD drew them */
  const ki_hud_hit *h;
  int n = ki_hud_hits(&h);
  for (int i = 0; i < n; i++) {
    static const int KIND[] = { [KI_HIT_CARD] = O_CHIP, [KI_HIT_GOOD] = O_GOOD, [KI_HIT_SEAT] = O_SEAT, [KI_HIT_COINS] = O_COINS,
                                [KI_HIT_HOUSES] = O_HOUSES, [KI_HIT_PORTERS] = O_PORTERS, [KI_HIT_BOATS] = O_BOATS,
                                [KI_HIT_STORE] = O_STORE, [KI_HIT_CHIEF] = O_CHIEF, [KI_HIT_BONUS] = O_BONUS };
    int k = KIND[h[i].kind];
    if (k == O_CHIP) region(mk(O_CHIP, h[i].a, h[i].seat, h[i].r));
    else if (k == O_GOOD) region(mk(O_GOOD, h[i].seat, h[i].a, h[i].r));
    else region(mk(k, h[i].seat, 0, h[i].r));
  }
}

/* the rule-words check (with BK_TIP_SWEEP): every card's tooltip, in a hand and on top of a pile, carries its whole rule
 * and its patron's scoring from the rules' words, not only its name (ki.tip_rules_missing; control
 * KITAMAE_TEST_RULE_DROP) */
static int32_t RULES_CHECKED, RULES_MISSING, RULES_OK; /* ok: checked at least once, nothing missing */
static bool has_words(const bk_tip_text *t, const char *w) {
  char all[BK_TIP_LINES * 112 + 8];
  all[0] = 0;
  for (int i = 0; i < t->nlines; i++) {
    size_t l = strlen(all);
    snprintf(all + l, sizeof all - l, "%s%s", i ? " " : "", t->lines[i]);
  }
  return w[0] && strstr(all, w) != NULL;
}
static void rules_check(void) {
  const ki_state *s = ki_game_state(KV.g);
  int missing = 0;
  for (int c = 0; c < KI_NCARD; c++) {
    char w[512], p[200];
    ki_card_words(c, w, sizeof w);
    ki_patron_words(c, p, sizeof p);
    obj o = { O_CHIP, c, 0, { 0, 0, 0, 0 } };
    bk_tip_text t;
    memset(&t, 0, sizeof t);
    bool ok = describe_obj(&o, &t) && has_words(&t, w) && has_words(&t, p);
    if (!ok && RULES_MISSING + missing < 4) cw_info("kitamae tips: card %d (%s) lacks its rule words", c, KI_CTYPE_NAMES[KI_CARD[c].type]);
    missing += !ok;
  }
  for (int q = 0; q < s->players; q++) {
    int top = ki_discard_top(s, q);
    if (top < 0) continue;
    char w[512];
    ki_card_words(top, w, sizeof w);
    obj o = { O_PILE, q, 0, { 0, 0, 0, 0 } };
    bk_tip_text t;
    memset(&t, 0, sizeof t);
    missing += !(describe_obj(&o, &t) && has_words(&t, w));
  }
  RULES_CHECKED++;
  RULES_MISSING += missing;
  RULES_OK = RULES_CHECKED > 0 && RULES_MISSING == 0;
}

void ki_tips_init(void) {
  cw_debug_i32("ki.tip_rules_checked", &RULES_CHECKED);
  cw_debug_i32("ki.tip_rules_missing", &RULES_MISSING);
  cw_debug_i32("ki.tip_rules_ok", &RULES_OK);
  TIP = bk_tip_new(&(bk_tip_desc){ .describe = describe, .kinds = KINDS, .face_kinds = FACES });
}

void ki_tips_frame(float dt, bool hide) {
  if (!TIP) return;
  if (hide || !KV.g->match || bk_match_over(KV.g->match)) {
    NREG = 0;
    bk_tip_hide(TIP, dt);
    return;
  }
  regions();
  const char *sw = cw_test_env("BK_TIP_SWEEP");
  if (sw && sw[0] == '1') rules_check();
  int turn = bk_match_turn(KV.g->match);
  bool person = turn >= 0 && !ki_game_is_cpu(KV.g, turn);
  if (person) bk_tip_keepout(TIP, ki_hud_panel_rect(turn));
  cw_vec2 sz = cw_r2d_canvas_size();
  bk_tip_keepout(TIP, cw_rect_make(0, sz.y * 0.87f, sz.x, sz.y * 0.13f)); /* the band at the foot: whose turn, the choice, the prompts */
  bk_tip_draw(TIP, KV.g->sel, person ? turn : -1, dt);
  if (bk_tip_focus(TIP) >= 0) KV.stats.focus_shown++;
}
