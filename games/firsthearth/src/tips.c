/* First Hearth tooltips (boardkit/bk_tip.h): every place, card, building, piece and panel in words, whatever the pad
 * cursor is on or the pointer rests on.
 *
 * The inventory (kinds):
 *   site      a place on the board (the five gathering places, the hearth, the garden, the tool bench): what sending
 *             kin there gives, the room, the supply left, whose kin are there, how many the village to move may send
 *   card      a lore card (on offer on the board, or held beside a mat): its cost, what it gives now and at the end,
 *             whose it is (its face, close up)
 *   building  a building (on top of a pile, or built on a mat): its cost in goods, its points, the pile, whose it is
 *   chip      a count chip (how many kin to send): the kin and what they bring on an average roll
 *   option    an option plate (use tools, take a card, build, feed): what it does
 *   seat      a village's panel along the top: whose, points, kin, food, field, tools, cards, buildings
 *   goods     a good's chip on a mat: how many, what it is worth
 *   kin       a mat's kin at home: kin in all, at home now, what they eat
 *   tools     a mat's tools: each one's strength, how tools work
 *   field     a mat's field track: its level, the food it gives
 *   round     the round line and the lore deck: the round, cards left, how the game ends
 * Face kinds: card (the card's own painted face from the atlas, big). */
#include "tips.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "boardkit/bk_tip.h"
#include "cartwheel/ui.h"
#include "layout.h"
#include "view.h"

fh_tipgeo FH_TIPGEO;

static const char *const KINDS[] = { "site", "card", "building", "chip", "option", "seat", "goods", "kin", "tools", "field", "round", NULL };
static const char *const FACES[] = { "card", NULL };
static const uint32_t SEAT_RGBA[TR_MAX_P] = { 0xe0603cffu, 0x5a9ae0ffu, 0x74c050ffu, 0xf0c450ffu }; /* view.c's */
static const char *const RES_NAME[TR_NRES] = { "food", "wood", "clay", "stone", "gold" };
static const char *const FXN[8] = { "food", "wood", "clay", "stone", "gold", "points", "field", "tool" };
static const char *const SITE_TITLE[8] = { "Hunting grounds", "Forest", "Clay bank", "Quarry", "River", "Hearth", "Garden", "Tool bench" };
static const char *const PER[4] = { "field level", "tool strength", "building", "kin" };

/* HUD regions (ids) */
enum {
  R_SITE0 = 0,
  R_CARD0 = R_SITE0 + TR_NSITES,     /* held cards, by card */
  R_HUT0 = R_CARD0 + TR_NCARDS,      /* built buildings, by building */
  R_SEAT0 = R_HUT0 + TR_NBUILD,      /* + seat */
  R_GOODS0 = R_SEAT0 + TR_MAX_P,     /* + seat * 5 + good */
  R_KIN0 = R_GOODS0 + TR_MAX_P * TR_NRES,
  R_TOOLS0 = R_KIN0 + TR_MAX_P,
  R_FIELD0 = R_TOOLS0 + TR_MAX_P,
  R_ROUND = R_FIELD0 + TR_MAX_P,
  R_DECK,
  R_COUNT,
};
_Static_assert(R_COUNT <= BK_TIP_REGIONS_MAX, "firsthearth: too many tooltip regions");

static bk_tip *TIP;
static const tg_game *G;
static cw_texture ATLAS; /* the card faces (textures/cards.png): 8 x 4 cells of 256, a card 184 x 256 in each */

static const tr_state *S(void) { return &G->shown; }
static int mover(void) { return G->over ? -1 : G->turn; }
static cw_color accent(int p) { return cw_hex(SEAT_RGBA[p]); }
static const char *who(int p) { return tg_seat_name(p); }

/* "Ochre 3, River 2" for the kin at a site */
static void kin_there(int site, bk_tip_text *t) {
  const tr_state *s = S();
  char b[96];
  size_t n = 0;
  b[0] = 0;
  for (int p = 0; p < G->players && n < sizeof b; p++)
    if (s->place[site][p] > 0) n += (size_t)snprintf(b + n, sizeof b - n, "%s%s %d", n ? ", " : "", who(p), s->place[site][p]);
  if (n) bk_tip_line(t, "Kin here: %s", b);
  else if (s->phase == TR_PH_PLACE) bk_tip_line(t, "No kin here yet");
}
static void mover_room(int site, bk_tip_text *t) {
  const tr_state *s = S();
  int me = mover();
  if (me < 0 || s->phase != TR_PH_PLACE) return;
  int mx = tr_site_max(s, me, site);
  if (mx > 0) bk_tip_line(t, "%s may send %s%d", who(me), mx > 1 ? "up to " : "", mx);
  else bk_tip_line(t, "Closed to %s now", who(me));
}

/* what taking a card does, from the card data the rules read (rules.c card_effect): goods from the supply, points,
 * field levels, tool steps */
static void fx_words(const tr_card_def *d, char *fx, size_t cap) {
  fx[0] = 0;
  for (int i = 0; i < 2; i++)
    if (d->fx[i][0] >= 0) {
      size_t n = strlen(fx);
      int k = d->fx[i][0], v = d->fx[i][1];
      if (k <= 4) snprintf(fx + n, cap - n, "%s+%d %s from the supply", n ? ", " : "", v, FXN[k]);
      else if (k == 5) snprintf(fx + n, cap - n, "%s+%d point%s", n ? ", " : "", v, v == 1 ? "" : "s");
      else if (k == 6) snprintf(fx + n, cap - n, "%sthe field +%d", n ? ", " : "", v);
      else snprintf(fx + n, cap - n, "%s+%d tool step%s (a new tool, or the weakest +1)", n ? ", " : "", v, v == 1 ? "" : "s");
    }
  if (!fx[0]) snprintf(fx, cap, "nothing");
}

static void face_card(int thing, cw_rect r, void *user);
static int FACE_OF[BK_TIP_REGION + BK_TIP_REGIONS_MAX]; /* the card a thing's close-up shows */

static void say_card(int thing, int c, int slot, bk_tip_text *t) {
  const tr_state *s = S();
  const tr_card_def *d = &tr_cards[c];
  char fx[64];
  t->kind = "card";
  t->face = face_card;
  t->face_aspect = 184.0f / 256.0f;
  FACE_OF[thing] = c;
  bk_tip_title(t, "%s", d->name);
  fx_words(d, fx, sizeof fx);
  if (slot >= 0) bk_tip_line(t, "Lore card: costs %d good%s of any kind (cheapest go first)", slot + 1, slot ? "s" : "");
  char item[24];
  snprintf(item, sizeof item, "card %d", c);
  bool drop = bk_tip_rule_dropped(item); /* the rules check's control: this card's rule words left out */
  if (!drop) bk_tip_line(t, "On taking it: %s", fx);
  int o = s->card_owner[c];
  if (drop) {
  } else if (d->mark >= 0) bk_tip_line(t, "At the end: the %s mark; each set of different marks scores its size squared", tr_mark_names[(int)d->mark]);
  else {
    bk_tip_line(t, "At the end: %d point%s per %s (%s)", d->mult, d->mult == 1 ? "" : "s", PER[(int)d->role], tr_role_names[(int)d->role]);
  }
  if (o >= 0) {
    t->accent = accent(o);
    bk_tip_line(t, "%s's card", who(o));
  } else if (slot >= 0) {
    kin_there(TR_S_CARD0 + slot, t);
    mover_room(TR_S_CARD0 + slot, t);
  }
}

static void say_building(int b, int pile, bk_tip_text *t) {
  const tr_state *s = S();
  const int8_t *c = tr_builds[b].cost;
  char cost[64];
  size_t n = 0;
  cost[0] = 0;
  for (int r = 0; r < 4; r++)
    if (c[r]) n += (size_t)snprintf(cost + n, sizeof cost - n, "%s%d %s", n ? ", " : "", c[r], RES_NAME[r + 1]);
  t->kind = "building";
  char item[24];
  snprintf(item, sizeof item, "building %d", b);
  bk_tip_title(t, "%s", tr_builds[b].name);
  if (!bk_tip_rule_dropped(item)) bk_tip_line(t, "Costs exactly %s; scores %d points", cost, tr_builds[b].points);
  int o = s->bld_owner[b];
  if (o >= 0) {
    t->accent = accent(o);
    bk_tip_line(t, "Built by %s", who(o));
    return;
  }
  if (pile < 0) return; /* (the rules check: the building alone) */
  bk_tip_line(t, "%d in this pile; the game ends after the round a pile runs out", s->bld_count[pile]);
  kin_there(TR_S_BLD0 + pile, t);
  mover_room(TR_S_BLD0 + pile, t);
}

static void say_site(int thing, int site, bk_tip_text *t) {
  const tr_state *s = S();
  if (site >= TR_S_CARD0 && site <= TR_S_CARD3) {
    int c = s->card_slot[site - TR_S_CARD0];
    if (c < 0) { t->absent = true; return; }
    say_card(thing, c, site - TR_S_CARD0, t);
    return;
  }
  if (site >= TR_S_BLD0) {
    int b = s->bld_top[site - TR_S_BLD0];
    if (b < 0) { t->absent = true; return; }
    say_building(b, site - TR_S_BLD0, t);
    return;
  }
  t->kind = "site";
  bk_tip_title(t, "%s", SITE_TITLE[site]);
  if (site == TR_S_HUNT) {
    bk_tip_line(t, "Roll a die per kin: every 2 pips is 1 food");
    bk_tip_line(t, "Room for every village, and more kin may join your party");
  } else if (site <= TR_S_GOLD) {
    bk_tip_line(t, "Roll a die per kin: every %d pips is 1 %s", tr_value(site), RES_NAME[site]);
    bk_tip_line(t, "%d %s left in the supply; room for %d kin, one visit a round", s->supply[site], RES_NAME[site], TR_SITE_CAP);
    if (G->players < 4) bk_tip_line(t, "With %d villages, at most %d may use it", G->players, G->players - 1);
  } else if (site == TR_S_HUT) bk_tip_line(t, "Send exactly 2 kin: a new kin joins the village (up to %d)", TR_MAX_KIN);
  else if (site == TR_S_FIELD) bk_tip_line(t, "Send 1 kin: the field gives 1 more food every round (up to %d)", TR_MAX_FIELD);
  else bk_tip_line(t, "Send 1 kin: +1 strength on your weakest tool (3 tools, 4 strength each at most)");
  if (site >= TR_S_HUT && G->players < 4) bk_tip_line(t, "With fewer than four villages only two of hearth, garden and bench are used a round");
  kin_there(site, t);
  mover_room(site, t);
}

static void say_seat(int p, bk_tip_text *t) {
  const tr_state *s = S();
  const tr_player *pl = &s->p[p];
  t->kind = "seat";
  t->accent = accent(p);
  bool cpu = tg_seat_cpu(G, p);
  bk_tip_title(t, "%s%s", who(p), mover() == p ? ", to choose" : "");
  bk_tip_line(t, "%s", cpu ? (G->cpu_level[p] == 0 ? "Computer, Easy" : G->cpu_level[p] == 1 ? "Computer, Normal" : "Computer, Hard") : "A person");
  bk_tip_line(t, "%d point%s so far; the end adds goods, lore sets and kin roles", pl->score, pl->score == 1 ? "" : "s");
  bk_tip_line(t, "Kin %d, food %d, field %d, tools %d", pl->kin, pl->res[TR_FOOD], pl->field, tr_tool_total(pl));
  bk_tip_line(t, "%d lore card%s, %d building%s%s", pl->ncards, pl->ncards == 1 ? "" : "s", pl->nbuild, pl->nbuild == 1 ? "" : "s",
              pl->hungry ? ", went hungry" : "");
}

static void say_goods(int p, int r, bk_tip_text *t) {
  const tr_player *pl = &S()->p[p];
  t->kind = "goods";
  t->accent = accent(p);
  bk_tip_title(t, "%s's %s: %d", who(p), RES_NAME[r], pl->res[r]);
  if (r == TR_FOOD) {
    bk_tip_line(t, "Each kin eats 1 food a round (the field gives %d first)", pl->field);
    bk_tip_line(t, "Short of food: pay goods, or go hungry and lose %d points", TR_HUNGER);
  } else {
    bk_tip_line(t, "Pays for buildings and lore cards; the %s gives 1 for every %d pips", SITE_TITLE[r], tr_value(r));
    bk_tip_line(t, "Each good left scores 1 point at the end");
  }
}

static void say_kin(int p, bk_tip_text *t) {
  const tr_player *pl = &S()->p[p];
  t->kind = "kin";
  t->accent = accent(p);
  bk_tip_title(t, "%s's kin: %d", who(p), pl->kin);
  bk_tip_line(t, "%d at home, ready to send out", pl->avail);
  bk_tip_line(t, "Each eats 1 food a round; the hearth adds one (up to %d)", TR_MAX_KIN);
}

static void say_tools(int p, bk_tip_text *t) {
  const tr_player *pl = &S()->p[p];
  char b[48] = "";
  size_t n = 0;
  for (int i = 0; i < pl->ntools; i++) n += (size_t)snprintf(b + n, sizeof b - n, "%s%d%s", i ? ", " : "", pl->tools[i], pl->tool_used & (1 << i) ? " (used)" : "");
  t->kind = "tools";
  t->accent = accent(p);
  bk_tip_title(t, "%s's tools: %d strength in all", who(p), tr_tool_total(pl));
  bk_tip_line(t, pl->ntools ? "Tools: %s" : "No tools yet%s", b);
  bk_tip_line(t, "Each adds its strength to one roll a round");
  bk_tip_line(t, "The tool bench adds 1 to the weakest (3 tools, 4 strength each at most)");
}

static void say_field(int p, bk_tip_text *t) {
  const tr_player *pl = &S()->p[p];
  t->kind = "field";
  t->accent = accent(p);
  bk_tip_title(t, "%s's field: level %d of %d", who(p), pl->field, TR_MAX_FIELD);
  bk_tip_line(t, "Gives %d food at every round's feeding", pl->field);
  bk_tip_line(t, "The garden raises it by 1");
}

static void say_round(bool deck, bk_tip_text *t) {
  const tr_state *s = S();
  int left = 0;
  for (int c = 0; c < TR_NCARDS; c++) left += s->card_left[c];
  t->kind = "round";
  if (deck) bk_tip_title(t, "Lore deck: %d card%s", left, left == 1 ? "" : "s");
  else bk_tip_title(t, "Round %d", s->round);
  bk_tip_line(t, "Each round the cheapest card on offer goes to the fire and new ones fill in");
  bk_tip_line(t, "The game ends after the round a building pile empties or the cards cannot be refilled (round %d at the latest)", TR_MAX_ROUNDS);
  if (!deck) bk_tip_line(t, "%d lore card%s left in the deck", left, left == 1 ? "" : "s");
}

static void say_target(int thing, const tg_target *x, bk_tip_text *t) {
  const tr_state *s = S();
  if (x->kind == TG_T_SITE) { say_site(thing, x->site, t); return; }
  if (G->over || tg_busy(G) || G->turn < 0 || G->dirty) { t->absent = true; return; } /* chips and plates are not drawn */
  if (x->kind == TG_T_COUNT) {
    int site = x->site, k = x->value;
    t->kind = "chip";
    bk_tip_title(t, "Send %d kin to the %s", k, tr_site_name(site));
    if (site <= TR_S_GOLD) bk_tip_line(t, "About %.1f %s on an average roll (3.5 pips a die)", k * 3.5f / (float)tr_value(site), RES_NAME[site]);
    bk_tip_line(t, "%d kin at home now", s->p[G->turn].avail);
    return;
  }
  char lab[64], b[200];
  view_option_words(s, x->move, lab, sizeof lab);
  t->kind = "option";
  bk_tip_title(t, "%s", lab);
  int kind = bk_move_field(x->move, 0);
  if (kind == TR_M_TOOLS) bk_tip_line(t, "Tools add their strength to this roll; each tool once a round");
  else if (kind == TR_M_BUY && s->step >= TR_S_CARD0 && s->step <= TR_S_CARD3 && s->card_slot[s->step - TR_S_CARD0] >= 0) {
    const tr_card_def *d = &tr_cards[s->card_slot[s->step - TR_S_CARD0]];
    fx_words(d, b, sizeof b);
    bk_tip_line(t, "%s: gives %s", d->name, b);
  } else if (kind == TR_M_BUY && s->step >= TR_S_BLD0 && s->bld_top[s->step - TR_S_BLD0] >= 0)
    bk_tip_line(t, "%s: %d points", tr_builds[s->bld_top[s->step - TR_S_BLD0]].name, tr_builds[s->bld_top[s->step - TR_S_BLD0]].points);
  else if (kind == TR_M_FEED) bk_tip_line(t, "Food %d for %d kin", s->p[G->turn].res[TR_FOOD], s->p[G->turn].kin);
}

static bool describe(int thing, bk_tip_text *t, void *user) {
  (void)user;
  if (!G || !G->match) { t->absent = true; return false; }
  if (thing < BK_TIP_REGION) {
    if (thing >= G->ntargets) { t->absent = true; return false; }
    say_target(thing, &G->target[thing], t);
    return !t->absent;
  }
  int r = thing - BK_TIP_REGION;
  const tr_state *s = S();
  if (r < R_CARD0) say_site(thing, r - R_SITE0, t);
  else if (r < R_HUT0) say_card(thing, r - R_CARD0, -1, t);
  else if (r < R_SEAT0) say_building(r - R_HUT0, -1, t);
  else if (r < R_GOODS0) say_seat(r - R_SEAT0, t);
  else if (r < R_KIN0) say_goods((r - R_GOODS0) / TR_NRES, (r - R_GOODS0) % TR_NRES, t);
  else if (r < R_TOOLS0) say_kin(r - R_KIN0, t);
  else if (r < R_FIELD0) say_tools(r - R_TOOLS0, t);
  else if (r < R_ROUND) say_field(r - R_FIELD0, t);
  else say_round(r == R_DECK, t);
  (void)s;
  return !t->absent;
}

static void face_card(int thing, cw_rect r, void *user) {
  (void)user;
  int c = FACE_OF[thing];
  float u0 = ((float)(c % 8) * 256.0f + 36.0f) / 2048.0f, u1 = u0 + 184.0f / 2048.0f;
  float v0 = (float)(c / 8) * 256.0f / 1024.0f, v1 = v0 + 256.0f / 1024.0f;
  cw_vec2 pos[4] = { { r.x, r.y }, { r.x + r.w, r.y }, { r.x + r.w, r.y + r.h }, { r.x, r.y + r.h } };
  cw_vec2 uv[4] = { { u0, v0 }, { u1, v0 }, { u1, v1 }, { u0, v1 } };
  cw_r2d_quad(ATLAS, pos, uv, cw_rgba(1, 1, 1, 1));
}

/* the rules in words (BK_TIP_RULES=1): every lore card says each effect of taking it and its end scoring, and every
 * building its cost and points, from the data the rules read (firsthearth_data.h) */
static const char *const FX_KEY[8] = { "food", "wood", "clay", "stone", "gold", "point", "field", "tool" };
static void rules_check(void) {
  bk_tip_rules_reset();
  char item[24], need[48];
  for (int c = 0; c < TR_NCARDS; c++) {
    bk_tip_text x;
    memset(&x, 0, sizeof x);
    say_card(BK_TIP_REGION + R_CARD0 + c, c, -1, &x);
    const tr_card_def *d = &tr_cards[c];
    snprintf(item, sizeof item, "card %d", c);
    for (int i = 0; i < 2; i++)
      if (d->fx[i][0] >= 0) {
        snprintf(need, sizeof need, "%d %s", d->fx[i][1], FX_KEY[(int)d->fx[i][0]]);
        bk_tip_rule_expect(&x, item, need);
      }
    if (d->mark >= 0) snprintf(need, sizeof need, "end %s mark", tr_mark_names[(int)d->mark]);
    else snprintf(need, sizeof need, "end %d point %s", d->mult, PER[(int)d->role]);
    bk_tip_rule_expect(&x, item, need);
  }
  for (int bl = 0; bl < TR_NBUILD; bl++) {
    bk_tip_text x;
    memset(&x, 0, sizeof x);
    say_building(bl, -1, &x);
    snprintf(item, sizeof item, "building %d", bl);
    for (int r = 0; r < 4; r++)
      if (tr_builds[bl].cost[r]) {
        snprintf(need, sizeof need, "costs %d %s", tr_builds[bl].cost[r], RES_NAME[r + 1]);
        bk_tip_rule_expect(&x, item, need);
      }
    snprintf(need, sizeof need, "%d points", tr_builds[bl].points);
    bk_tip_rule_expect(&x, item, need);
  }
}

void fh_tips_init(void) {
  ATLAS = cw_texture_load("textures/cards.png", NULL);
  if (!cw_texture_valid(ATLAS)) CW_FATAL("firsthearth: textures/cards.png did not load for the close-ups");
  TIP = bk_tip_new(&(bk_tip_desc){ .describe = describe, .kinds = KINDS, .face_kinds = FACES, .radius = 40 });
}

/* a flat box on the table about c: half sizes hx (x) and hz (z) */
static cw_rect flat(t3_vec3 c, float hx, float hz) {
  float x0 = INFINITY, y0 = INFINITY, x1 = -INFINITY, y1 = -INFINITY;
  for (int k = 0; k < 4; k++) {
    cw_vec2 q = view_to_screen((t3_vec3){ c.x + (k & 1 ? hx : -hx), c.y, c.z + (k & 2 ? hz : -hz) });
    x0 = fminf(x0, q.x), y0 = fminf(y0, q.y), x1 = fmaxf(x1, q.x), y1 = fmaxf(y1, q.y);
  }
  return (cw_rect){ x0, y0, x1 - x0, y1 - y0 };
}
/* a node's place and scale (false: hidden) */
static bool placed(cw_node n, t3_vec3 *p, float *sc) {
  cw_value v;
  if (!cw_node_valid(n) || !cw_node_get_prop(n, "visible", &v) || !v.b) return false;
  *p = cw_node3d_position(n);
  *sc = cw_node_get_prop(n, "scale", &v) ? v.v[0] : 1;
  return true;
}
static cw_rect span(t3_vec3 a, t3_vec3 b, float hx, float hz) {
  cw_rect r0 = flat(a, hx, hz), r1 = flat(b, hx, hz);
  float x0 = fminf(r0.x, r1.x), y0 = fminf(r0.y, r1.y), x1 = fmaxf(r0.x + r0.w, r1.x + r1.w), y1 = fmaxf(r0.y + r0.h, r1.y + r1.h);
  return (cw_rect){ x0, y0, x1 - x0, y1 - y0 };
}

void fh_tips_draw(const tg_game *g, float dt, bool covered) {
  if (!TIP) return;
  G = g;
  if (covered || !g->match || g->over) { bk_tip_hide(TIP, dt); return; }
  const tr_state *s = S();
  if (bk_tip_rules_on()) rules_check();
  int n = g->players;
  /* the board's places, the deck */
  for (int site = 0; site < TR_NSITES; site++) {
    bool card = site >= TR_S_CARD0 && site <= TR_S_CARD3, bld = site >= TR_S_BLD0;
    if ((card && s->card_slot[site - TR_S_CARD0] < 0) || (bld && s->bld_top[site - TR_S_BLD0] < 0)) continue;
    float sh = card ? 1 : 0.92f; /* a card's spot is the card */
    bk_tip_region(TIP, R_SITE0 + site, flat(ly_site(site), LY_SITE[site][2] * sh, LY_SITE[site][3] * sh));
  }
  bk_tip_region(TIP, R_DECK, flat((t3_vec3){ -10.4f, 0.3f, 2.85f }, LY_CARD_W * 0.5f, LY_CARD_D * 0.5f));
  /* the mats: kin at home, tools, field, then the built huts and held cards over them */
  for (int p = 0; p < n; p++) {
    bk_tip_region(TIP, R_KIN0 + p, span(ly_kin_home(p, 0, n), ly_kin_home(p, TR_MAX_KIN - 1, n), 0.2f, 0.22f));
    bk_tip_region(TIP, R_TOOLS0 + p, span(ly_tool(p, 0, n), ly_tool(p, 2, n), 0.22f, 0.22f));
    bk_tip_region(TIP, R_FIELD0 + p, span(ly_field(p, 0, n), ly_field(p, TR_MAX_FIELD, n), 0.18f, 0.18f));
  }
  for (int b = 0; b < TR_NBUILD; b++) {
    t3_vec3 at;
    float sc;
    if (s->bld_owner[b] >= 0 && placed(view_hut_node(b), &at, &sc)) bk_tip_region(TIP, R_HUT0 + b, flat(at, 0.2f * sc + 0.04f, 0.2f * sc + 0.04f));
  }
  for (int c = 0; c < TR_NCARDS; c++) {
    t3_vec3 at;
    float sc;
    if (s->card_owner[c] >= 0 && placed(view_card_node(c), &at, &sc)) bk_tip_region(TIP, R_CARD0 + c, flat(at, LY_CARD_W * 0.5f * sc, LY_CARD_D * 0.5f * sc));
  }
  /* the HUD */
  for (int p = 0; p < n; p++) {
    if (FH_TIPGEO.seat[p].w > 0) bk_tip_region(TIP, R_SEAT0 + p, FH_TIPGEO.seat[p]);
    for (int r = 0; r < TR_NRES; r++)
      if (FH_TIPGEO.goods[p][r].w > 0) bk_tip_region(TIP, R_GOODS0 + p * TR_NRES + r, FH_TIPGEO.goods[p][r]);
  }
  if (FH_TIPGEO.round.w > 0) bk_tip_region(TIP, R_ROUND, FH_TIPGEO.round);
  int me = mover();
  bool person = me >= 0 && !tg_seat_cpu(g, me);
  if (FH_TIPGEO.info.w > 0) bk_tip_keepout(TIP, FH_TIPGEO.info);
  if (FH_TIPGEO.prompt.w > 0) bk_tip_keepout(TIP, FH_TIPGEO.prompt);
  if (person && FH_TIPGEO.seat[me].w > 0) bk_tip_keepout(TIP, FH_TIPGEO.seat[me]);
  bk_tip_draw(TIP, g->sel, person ? me : -1, dt);
}
