/* Facet tooltips (boardkit/bk_tip.h): every thing on the table and the HUD in words, whatever the pad cursor is on
 * or the pointer rests on.
 *
 * The inventory (kinds):
 *   stones   a stack of stones in the tray (five colours and the topaz): how many, what taking from it allows
 *   card     a commission card (in the market or set aside on a mat): points, its bonus stone, its cost, whose it is
 *            (the card panel at the top says what the seat to move would pay)
 *   deck     a tier's face-down deck: cards left, setting its top card aside unseen
 *   patron   a patron tile (on the table or won): points, the card bonuses it needs, who has it
 *   column   one colour on a seat's mat: loose stones, the bonus from its cards, what the two buy together
 *   row      a mat row's label (cards, stones, buys): what the row counts
 *   seat     a mat's name bar: whose, points, stones held, cards, set-asides and patrons
 *   plaque   the Take, Fulfil, Set aside, Hand back, Welcome or Pass plaque: what pressing it does now
 * No close-ups: the cards and patrons read at the table camera, so the words are the whole tooltip. */
#include "tips.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "boardkit/bk_tip.h"

static const char *const KINDS[] = {"stones", "card", "deck", "patron", "column", "row", "seat", "plaque", NULL};
static const char *const STONE[GM_NTOK] = {"Ruby", "Sapphire", "Emerald", "Amethyst", "Diamond", "Topaz"};

/* HUD regions (ids) */
enum {
  R_BANK0 = 0,
  R_CARD0 = R_BANK0 + GM_NTOK,          /* by card id (market and set-aside cards) */
  R_DECK0 = R_CARD0 + GM_NCARDS,
  R_PATRON0 = R_DECK0 + GM_TIERS,
  R_COL0 = R_PATRON0 + GM_NPATRONS,     /* + seat * 6 + colour */
  R_SEAT0 = R_COL0 + BK_MAX_SEATS * GM_NTOK,
  R_PLAQUE0 = R_SEAT0 + BK_MAX_SEATS,   /* + 0 the main plaque, 1 Set aside */
  R_ROW0 = R_PLAQUE0 + 2,               /* + seat * 3 + what the row counts (0 cards, 1 stones, 2 buys) */
  R_COUNT = R_ROW0 + BK_MAX_SEATS * 3,
};
_Static_assert(R_COUNT <= BK_TIP_REGIONS_MAX, "facet: too many tooltip regions");

static bk_tip *TIP;
static const fc_tipview *VW; /* this frame's view (describe reads it) */

static const gm_state *state(void) { return gm_game_state(VW->g); }
static int mover(void) { return gm_game_over(VW->g) ? -1 : state()->seat; }
static cw_color seat_accent(int s) { cw_color c = bk_seat_color(s); c.a = 1; return c; }

/* "3 Ruby, 2 Emerald" from five counts (nothing: "nothing") */
static void stones_words(const uint8_t *n, int count, char *b, size_t cap) {
  size_t k = 0;
  b[0] = 0;
  for (int c = 0; c < count && k < cap; c++)
    if (n[c]) k += (size_t)snprintf(b + k, cap - k, "%s%d %s", k ? ", " : "", n[c], STONE[c]);
  if (!k) snprintf(b, cap, "nothing");
}

static void say_stones(int c, bk_tip_text *t) {
  const gm_state *st = state();
  int n = st->bank[c];
  t->kind = "stones";
  if (c == GM_WILD) {
    bk_tip_title(t, "Topaz: %d in the tray", n);
    bk_tip_line(t, "Wild: a topaz pays for a stone of any colour");
    bk_tip_line(t, "Never taken from the tray: setting a card aside gives one");
    return;
  }
  bk_tip_title(t, "%s stones: %d in the tray", STONE[c], n);
  bk_tip_line(t, "Take three stones of different colours in one turn");
  if (n >= 4) bk_tip_line(t, "Four or more here: you may take two %s instead", STONE[c]);
  else bk_tip_line(t, "Fewer than four here: no taking two of this colour");
  const gm_ui *u = &VW->g->ui;
  int picked = 0;
  for (int i = 0; i < u->npick && u->mode == UI_BROWSE; i++) picked += u->pick[i] == c;
  if (picked && mover() >= 0) bk_tip_line(t, "%d in %s's pick now", picked, VW->seat_name(mover()));
}

static void say_card(int card, bk_tip_text *t) {
  const gm_state *st = state();
  const gm_card *cd = &gm_card_set[card];
  char b[96];
  t->kind = "card";
  bk_tip_title(t, "%s", cd->name);
  snprintf(b, sizeof b, "card %d", card);
  if (!bk_tip_rule_dropped(b)) { /* the rules check's control: this card's words left out */
    bk_tip_line(t, "%d point%s, and +1 %s for good", cd->points, cd->points == 1 ? "" : "s", STONE[cd->bonus]);
    stones_words(cd->cost, GM_NCOLORS, b, sizeof b);
    bk_tip_line(t, "Costs %s", b);
  }
  if (st->where[card] == GM_AT_RESERVED) {
    t->accent = seat_accent(st->owner[card]);
    bk_tip_line(t, "Set aside by %s", VW->seat_name(st->owner[card]));
  }
}

static void say_deck(int tier, bk_tip_text *t) {
  const gm_state *st = state();
  int n = gm_deck_left(st, tier);
  t->kind = "deck";
  bk_tip_title(t, "Tier %d deck: %d card%s left", tier + 1, n, n == 1 ? "" : "s");
  bk_tip_line(t, "Refills the tier %d market row when a card leaves it", tier + 1);
  bk_tip_line(t, "Set aside its top card unseen, with a topaz (three set aside at most)");
}

static void say_patron(int p, bk_tip_text *t) {
  const gm_state *st = state();
  const gm_patron *pt = &gm_patron_set[p];
  char b[96];
  t->kind = "patron";
  bk_tip_title(t, "%s: %d points", pt->name, pt->points);
  snprintf(b, sizeof b, "patron %d", p);
  bool drop = bk_tip_rule_dropped(b);
  stones_words(pt->need, GM_NCOLORS, b, sizeof b);
  if (!drop) bk_tip_line(t, "Needs cards giving %s", b);
  if (st->patron_open[p] == 2) {
    t->accent = seat_accent(st->patron_owner[p]);
    bk_tip_line(t, "Joined %s", VW->seat_name(st->patron_owner[p]));
  } else bk_tip_line(t, "Joins the first guild that has them");
}

static void say_row(int s, int kind, bk_tip_text *t) {
  t->kind = "row";
  t->accent = seat_accent(s);
  if (kind == 0) {
    bk_tip_title(t, "%s's cards", VW->seat_name(s));
    bk_tip_line(t, "The stone each fulfilled card adds, per colour: kept for good");
  } else if (kind == 1) {
    bk_tip_title(t, "%s's stones", VW->seat_name(s));
    bk_tip_line(t, "Loose stones held, per colour: spent when used");
  } else {
    bk_tip_title(t, "What %s can buy", VW->seat_name(s));
    bk_tip_line(t, "Stones and card bonuses together, per colour");
  }
}

static void say_column(int s, int c, bk_tip_text *t) {
  const gm_seat *p = &state()->s[s];
  t->kind = "column";
  t->accent = seat_accent(s);
  if (c == GM_WILD) {
    bk_tip_title(t, "%s's topaz: %d", VW->seat_name(s), p->tok[c]);
    bk_tip_line(t, "Each pays for a stone of any colour");
  } else {
    bk_tip_title(t, "%s's %s: %d to spend", VW->seat_name(s), STONE[c], p->bonus[c] + p->tok[c]);
    bk_tip_line(t, "%d loose stone%s, spent when used", p->tok[c], p->tok[c] == 1 ? "" : "s");
    bk_tip_line(t, "+%d from fulfilled cards: kept for good, never spent", p->bonus[c]);
  }
  if (VW->g->ui.mode == UI_HANDBACK && s == mover()) bk_tip_line(t, "Over ten stones: pick here to hand one back");
}

static void say_seat(int s, bk_tip_text *t) {
  const gm_state *st = state();
  const gm_seat *p = &st->s[s];
  const bk_seat *k = &VW->seats[s];
  t->kind = "seat";
  t->accent = seat_accent(s);
  bk_tip_title(t, "%s%s", VW->seat_name(s), mover() == s ? ", to play" : "");
  bk_tip_line(t, "%s", k->kind == BK_SEAT_CPU ? (k->level == 0 ? "Computer, Easy" : k->level == 1 ? "Computer, Normal" : "Computer, Hard") : "A person");
  bk_tip_line(t, "%d point%s: %d ends the game after that round", p->points, p->points == 1 ? "" : "s", GM_WIN_POINTS);
  bk_tip_line(t, "%d of %d stones held", gm_hand(p), GM_HAND_CAP);
  bk_tip_line(t, "%d card%s fulfilled, %d of %d set aside, %d patron%s", p->ncards, p->ncards == 1 ? "" : "s", p->nres, GM_MAX_RES, p->npatrons,
              p->npatrons == 1 ? "" : "s");
}

static void say_plaque(int i, bk_tip_text *t) {
  const char *w = i ? gm_alt_label(VW->g) : gm_ok_label(VW->g);
  t->kind = "plaque";
  if (!*w) { t->absent = true; return; }
  bk_tip_title(t, "%s", w);
  if (i) bk_tip_line(t, "Keep the chosen card on your mat for later and take a topaz");
  else if (!strcmp(w, "Take")) bk_tip_line(t, "Take the stones you picked from the tray");
  else if (!strcmp(w, "Fulfil")) bk_tip_line(t, "Pay for the chosen card: it scores and gives its bonus stone");
  else if (!strcmp(w, "Hand back")) bk_tip_line(t, "Return the chosen stones to the tray and end the turn");
  else if (!strcmp(w, "Welcome")) bk_tip_line(t, "The chosen patron joins you");
  else bk_tip_line(t, "Nothing else is possible: the turn passes");
  bk_move m = i ? BK_MOVE_NONE : gm_game_preview(VW->g);
  if (m != BK_MOVE_NONE) {
    char b[96];
    gm_label(state(), m, b, sizeof b, NULL);
    bk_tip_line(t, "Now: %s", b);
  }
}

/* a select target: g->active[thing] */
static void say_target(int tg, bk_tip_text *t) {
  const gm_state *st = state();
  if (tg < TG_CARD) say_stones(tg - TG_BANK, t);
  else if (tg < TG_DECK) {
    int c = st->market[(tg - TG_CARD) / GM_SLOTS][(tg - TG_CARD) % GM_SLOTS];
    if (c == GM_NONE) t->absent = true;
    else say_card(c, t);
  } else if (tg < TG_RES) say_deck(tg - TG_DECK, t);
  else if (tg < TG_HAND) {
    int r = tg - TG_RES;
    if (r >= st->s[st->seat].nres) t->absent = true;
    else say_card(st->s[st->seat].res[r], t);
  } else if (tg < TG_PATRON) say_column(st->seat, tg - TG_HAND, t);
  else if (tg < TG_OK) say_patron(tg - TG_PATRON, t);
  else say_plaque(tg == TG_ALT, t);
}

static bool describe(int thing, bk_tip_text *t, void *user) {
  (void)user;
  if (!VW || !VW->g->match) { t->absent = true; return false; }
  if (thing < BK_TIP_REGION) {
    if (thing >= VW->g->nactive) { t->absent = true; return false; }
    say_target(VW->g->active[thing], t);
    return !t->absent;
  }
  int r = thing - BK_TIP_REGION;
  if (r < R_CARD0) say_stones(r - R_BANK0, t);
  else if (r < R_DECK0) say_card(r - R_CARD0, t);
  else if (r < R_PATRON0) say_deck(r - R_DECK0, t);
  else if (r < R_COL0) say_patron(r - R_PATRON0, t);
  else if (r < R_SEAT0) say_column((r - R_COL0) / GM_NTOK, (r - R_COL0) % GM_NTOK, t);
  else if (r < R_PLAQUE0) say_seat(r - R_SEAT0, t);
  else if (r < R_ROW0) say_plaque(r - R_PLAQUE0, t);
  else say_row((r - R_ROW0) / 3, (r - R_ROW0) % 3, t);
  return !t->absent;
}

/* the rules in words (BK_TIP_RULES=1): every commission says its points, the stone it adds and its whole cost, and
 * every patron its points and the card bonuses it needs, from the card data the rules read (cards_data.h) */
static void rules_check(void) {
  bk_tip_rules_reset();
  char item[24], need[48];
  for (int c = 0; c < GM_NCARDS; c++) {
    bk_tip_text x;
    memset(&x, 0, sizeof x);
    say_card(c, &x);
    const gm_card *cd = &gm_card_set[c];
    snprintf(item, sizeof item, "card %d", c);
    snprintf(need, sizeof need, "%d point 1 %s", cd->points, STONE[cd->bonus]);
    bk_tip_rule_expect(&x, item, need);
    for (int k = 0; k < GM_NCOLORS; k++)
      if (cd->cost[k]) {
        snprintf(need, sizeof need, "costs %d %s", cd->cost[k], STONE[k]);
        bk_tip_rule_expect(&x, item, need);
      }
  }
  for (int p = 0; p < GM_NPATRONS; p++) {
    bk_tip_text x;
    memset(&x, 0, sizeof x);
    say_patron(p, &x);
    snprintf(item, sizeof item, "patron %d", p);
    snprintf(need, sizeof need, "%d points", gm_patron_set[p].points);
    bk_tip_rule_expect(&x, item, need);
    for (int k = 0; k < GM_NCOLORS; k++)
      if (gm_patron_set[p].need[k]) {
        snprintf(need, sizeof need, "needs %d %s", gm_patron_set[p].need[k], STONE[k]);
        bk_tip_rule_expect(&x, item, need);
      }
  }
}

void fc_tips_init(cw_font font) {
  TIP = bk_tip_new(&(bk_tip_desc){.describe = describe, .kinds = KINDS, .font = font, .radius = 40, .no_look = true});
}

/* the screen box of a flat thing on the table: centre p, half sizes hx (x) and hz (z) */
static cw_rect flat(t3_vec3 p, float hx, float hz) {
  float x0 = INFINITY, y0 = INFINITY, x1 = -INFINITY, y1 = -INFINITY;
  for (int k = 0; k < 4; k++) {
    cw_vec2 q = VW->screen((t3_vec3){p.x + (k & 1 ? hx : -hx), p.y, p.z + (k & 2 ? hz : -hz)});
    x0 = fminf(x0, q.x), y0 = fminf(y0, q.y), x1 = fmaxf(x1, q.x), y1 = fmaxf(y1, q.y);
  }
  return cw_rect_make(x0, y0, x1 - x0, y1 - y0);
}

void fc_tips_draw(const fc_tipview *v, float dt, bool covered) {
  if (!TIP) return;
  VW = v;
  if (covered || !v->g->match || gm_game_over(v->g)) { bk_tip_hide(TIP, dt); return; }
  const gm_state *st = state();
  cw_vec2 sz = cw_r2d_canvas_size();
  if (bk_tip_rules_on()) rules_check();
  /* the mats first (columns, name bars), then the things on them and on the table (the later wins under the pointer) */
  for (int s = 0; s < st->players; s++) {
    t3_vec3 m = gm_mat_pos(st->players, s);
    float mh = gm_mat_h(st->players, s), ms = gm_mat_scale(st->players, s);
    for (int c = 0; c < GM_NTOK; c++) {
      t3_vec3 h = gm_hand_pos(st->players, s, c);
      float z0 = m.z - mh * 0.5f + 0.05f * ms, z1 = m.z + mh * 0.5f - 0.02f * ms;
      bk_tip_region(TIP, R_COL0 + s * GM_NTOK + c, flat((t3_vec3){h.x, 0, (z0 + z1) * 0.5f}, 0.29f * ms, (z1 - z0) * 0.5f));
    }
    if (v->seat_bar[s].w > 0) bk_tip_region(TIP, R_SEAT0 + s, v->seat_bar[s]);
    for (int k = 0; k < 3; k++)
      if (v->row[s][k].w > 0) bk_tip_region(TIP, R_ROW0 + s * 3 + k, v->row[s][k]);
  }
  for (int c = 0; c < GM_NTOK; c++) {
    t3_vec3 p = gm_bank_pos(c);
    bk_tip_region(TIP, R_BANK0 + c, flat((t3_vec3){p.x + 0.12f, 0.1f, p.z}, 0.5f, 0.46f));
  }
  for (int tier = 0; tier < GM_TIERS; tier++)
    if (gm_deck_left(st, tier)) bk_tip_region(TIP, R_DECK0 + tier, flat(gm_card_pos(tier, -1), GM_CARD_W * 0.5f, GM_CARD_H * 0.5f));
  for (int p = 0; p < GM_NPATRONS; p++)
    if (st->patron_open[p]) bk_tip_region(TIP, R_PATRON0 + p, flat(v->patron_pos[p], 0.575f * v->patron_scale[p], 0.575f * v->patron_scale[p]));
  for (int c = 0; c < GM_NCARDS; c++)
    if (st->where[c] == GM_AT_MARKET || st->where[c] == GM_AT_RESERVED)
      bk_tip_region(TIP, R_CARD0 + c, flat(v->card_pos[c], GM_CARD_W * 0.5f * v->card_scale[c], GM_CARD_H * 0.5f * v->card_scale[c]));
  for (int i = 0; i < 2; i++)
    if (v->plaque_k[i] >= 0.3f && *(i ? gm_alt_label(v->g) : gm_ok_label(v->g)))
      bk_tip_region(TIP, R_PLAQUE0 + i, flat(gm_target_pos(v->g, i ? TG_ALT : TG_OK), 1.05f, 0.32f));
  int me = mover();
  bool person = me >= 0 && !v->g->cpu[me];
  if (v->info.w > 0) bk_tip_keepout(TIP, v->info);
  if (v->prompt.w > 0) bk_tip_keepout(TIP, v->prompt);
  if (person && v->seat_bar[me].w > 0) bk_tip_keepout(TIP, v->seat_bar[me]);
  if (person) { /* the person's own mat: their stones and cards */
    t3_vec3 m = gm_mat_pos(st->players, me);
    bk_tip_keepout(TIP, flat(m, GM_MAT_W * gm_mat_scale(st->players, me) * 0.5f, gm_mat_h(st->players, me) * 0.5f));
  }
  (void)sz;
  bk_tip_draw(TIP, v->g->sel, person ? me : -1, dt);
}
