/* Lampline tooltips (boardkit/bk_tip.h): every thing on the map, in the wing and on the HUD in words, whatever the
 * pad cursor is on or the pointer rests on.
 *
 * The inventory (kinds):
 *   route    a route between two cities: its cars, colour, tunnel or ferry, points, whose trains are on it, whether
 *            the company to move can claim it now
 *   city     a city on the map: whose station is there, the open tickets that touch it, a station's cost
 *   card     a card face up in the market or turned by a tunnel: its colour, what taking it does
 *   deck     the face-down deck: cards left, the discards, drawing unseen
 *   pile     the ticket pile: tickets left, drawing three
 *   stand    the station stand: the next station's cost, stations left, what a station lends
 *   plate    a choice plate in the wing (pay with a colour, back, the tunnel's pay or drop, send a ticket back, pass)
 *   ticket   a ticket (on offer in the wing, or on a company's panel): its cities, value, joined or not, whose
 *   seat     a company's panel: whose, points, cards, tickets
 *   trains   a company's trains and stations line: trains left, stations left and their worth
 *   hand     one colour in a company's open hand: how many, what it pays for
 *   round    the map and turn box: the map, the turn, the last round
 * No close-ups: a card's face is its colour and shape, which the words name, so the words are the whole tooltip. */
#include "tips.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "boardkit/bk_shell.h"
#include "boardkit/bk_tip.h"
#include "cartwheel/ui.h"
#include "layout.h"
#include "view.h"

ll_tipgeo LL_TIPGEO;

static const char *const KINDS[] = { "route", "city", "card", "deck", "pile", "stand", "plate", "ticket", "seat", "trains", "hand", "round", NULL };

/* HUD regions (ids) */
enum {
  R_ROUTE0 = 0,
  R_CITY0 = R_ROUTE0 + 96,
  R_MARKET0 = R_CITY0 + LL_MAX_CITY,
  R_DECK = R_MARKET0 + LL_MARKET,
  R_PILE,
  R_STAND,
  R_TOP,
  R_TUNNEL0,
  R_SEAT0 = R_TUNNEL0 + 3,                    /* + p */
  R_TRAINS0 = R_SEAT0 + LL_MAX_P,             /* + p */
  R_HAND0 = R_TRAINS0 + LL_MAX_P,             /* + p * 9 + colour */
  R_TICKET0 = R_HAND0 + LL_MAX_P * LL_NCOL,   /* + p * LL_TIP_TICKETS + line */
  R_COUNT = R_TICKET0 + LL_MAX_P * LL_TIP_TICKETS,
};
_Static_assert(R_COUNT <= BK_TIP_REGIONS_MAX, "lampline: too many tooltip regions");

static bk_tip *TIP;
static bool RULES_ONLY; /* the rules check is building words: only the thing's own rule lines */
static const tg_game *G; /* this frame's game (describe reads it) */

static const ll_state *S(void) { return &G->shown; }
static int mover(void) { return G->over ? -1 : S()->cur; }
static const char *colour_words(int c) { return c == LL_ENGINE ? "engine" : ll_colour_name(c); }
static const char *name_of(int p) {
  static char b[LL_MAX_P][40];
  if (tg_cpu(G, p)) snprintf(b[p], sizeof b[p], "CPU %d (%s)", p + 1, tg_level_name(G->level[p]));
  else snprintf(b[p], sizeof b[p], "Player %d", G->ctl[p] + 1);
  return b[p];
}
static cw_color accent(int p) { cw_color c = bk_seat_color(p); c.a = 1; return c; }
/* the plates are drawn on a person's turn (and in the self-playing cart's) */
static bool plates_drawn(void) { return !tg_busy(G) && !G->dirty && G->turn >= 0 && (!tg_cpu(G, G->turn) || G->fast); }
static bool target_live(int kind, int value) {
  for (int i = 0; i < G->ntargets; i++)
    if (G->target[i].kind == kind && G->target[i].value == value) return true;
  return false;
}
static void choose_line(bk_tip_text *t, int kind, int value) {
  for (int i = 0; i < G->ntargets; i++)
    if (G->target[i].kind == kind && G->target[i].value == value) {
      char b[200];
      view_target_words(G, &G->target[i], b, sizeof b);
      if (b[0]) bk_tip_line(t, "%s", b);
      return;
    }
}

static void say_route(int r, bk_tip_text *t) {
  const ll_state *s = S();
  const ll_route *x = &LL_MAP->route[r];
  t->kind = "route";
  bk_tip_title(t, "%s to %s", LL_MAP->city[x->a].name, LL_MAP->city[x->b].name);
  char item[24];
  snprintf(item, sizeof item, "route %d", r);
  if (!bk_tip_rule_dropped(item)) { /* the rules check's control: this route's words left out */
    bk_tip_line(t, "%d car%s, %s: %d point%s", x->len, x->len > 1 ? "s" : "", x->colour ? ll_colour_name(x->colour) : "grey (any one colour)", ll_route_points(x->len),
                ll_route_points(x->len) == 1 ? "" : "s");
    if (x->kind == LL_ROUTE_TUNNEL) bk_tip_line(t, "A tunnel: three cards turn after paying, each match asks one more");
    if (x->kind == LL_ROUTE_FERRY || x->engines) bk_tip_line(t, "A ferry: %d engine%s among the cards", x->engines, x->engines == 1 ? "" : "s");
  }
  if (RULES_ONLY) return; /* the rules check reads the route's own words, not the turn's (which also name its cars) */
  if (s->owner[r] >= 0) {
    t->accent = accent(s->owner[r]);
    bk_tip_line(t, "%s's trains are on it", name_of(s->owner[r]));
  } else {
    if (x->twin >= 0) bk_tip_line(t, "A double: the second track opens only with four companies, never to the same one");
    int me = mover();
    if (me >= 0 && target_live(TG_ROUTE, r)) choose_line(t, TG_ROUTE, r);
    else if (me >= 0) bk_tip_line(t, "%s cannot claim it now", name_of(me));
  }
}

static void say_city(int c, bk_tip_text *t) {
  const ll_state *s = S();
  t->kind = "city";
  bk_tip_title(t, "%s", LL_MAP->city[c].name);
  int st = ll_station_at(s, c);
  if (st >= 0) {
    t->accent = accent(st);
    bk_tip_line(t, "%s's station: lends one rival route here at the end", name_of(st));
  } else bk_tip_line(t, "No station yet");
  int routes = 0, free = 0;
  for (int r = 0; r < LL_MAP->nroute; r++)
    if (LL_MAP->route[r].a == c || LL_MAP->route[r].b == c) routes++, free += s->owner[r] < 0;
  bk_tip_line(t, "%d route%s meet here, %d still free", routes, routes == 1 ? "" : "s", free);
  int n = 0;
  for (int k = 0; k < LL_MAP->nticket && n < 3; k++) {
    const ll_ticket *T = &LL_MAP->ticket[k];
    if ((T->a != c && T->b != c) || (s->tk[k] & 0xf0) != LL_TK_HELD) continue;
    int p = s->tk[k] & 0x0f;
    bk_tip_line(t, "%s's ticket to %s, %d points", name_of(p), LL_MAP->city[T->a == c ? T->b : T->a].name, T->value);
    n++;
  }
  if (target_live(TG_CITY, c)) choose_line(t, TG_CITY, c);
}

static void say_card(int colour, bool tunnel, bk_tip_text *t) {
  t->kind = "card";
  if (tunnel) {
    const ll_state *s = S();
    bool match = colour == LL_ENGINE || (s->tun_col && colour == s->tun_col);
    bk_tip_title(t, "Turned for the tunnel: %s", colour_words(colour));
    bk_tip_line(t, "%s", match ? "A match: the tunnel asks one more card" : "No match: it asks nothing");
    return;
  }
  if (colour == LL_ENGINE) bk_tip_title(t, "Engine card in the market");
  else bk_tip_title(t, "%s card in the market", ll_colour_name(colour));
  if (colour == LL_ENGINE) {
    bk_tip_line(t, "Wild: stands in for any colour, and a ferry needs them");
    bk_tip_line(t, "Taken face up it is the whole draw; never the second card");
  } else bk_tip_line(t, "Pays for %s routes, grey routes and stations", ll_colour_name(colour));
}

static void say_deck(bk_tip_text *t) {
  const ll_state *s = S();
  t->kind = "deck";
  bk_tip_title(t, "Deck: %d card%s", ll_deck_count(s), ll_deck_count(s) == 1 ? "" : "s");
  bk_tip_line(t, "Draw its top card unseen (two cards a turn in all)");
  bk_tip_line(t, "%d in the discards: shuffled back when the deck runs out", ll_disc_count(s));
}

static void say_pile(bk_tip_text *t) {
  t->kind = "pile";
  bk_tip_title(t, "Tickets: %d left", ll_tickets_left(S()));
  bk_tip_line(t, "Draw three and keep at least one");
  bk_tip_line(t, "Joined by the end: add its points; not joined: lose them");
}

static void say_stand(bk_tip_text *t) {
  const ll_state *s = S();
  int me = mover();
  t->kind = "stand";
  bk_tip_title(t, "Station stand");
  bk_tip_line(t, "A station costs 1, then 2, then 3 cards of one colour");
  bk_tip_line(t, "At the end it lends one rival route at its city, for your tickets");
  bk_tip_line(t, "Each station not built scores %d", LL_STATION_PTS);
  if (me >= 0) {
    int cost = ll_station_cost(s, me);
    if (cost) bk_tip_line(t, "%s: %d left, the next costs %d card%s", name_of(me), LL_STATIONS - s->stations_built[me], cost, cost > 1 ? "s" : "");
    else bk_tip_line(t, "%s has none left", name_of(me));
  }
}

static void say_ticket(int p, int k, bk_tip_text *t) {
  const ll_state *s = S();
  const ll_ticket *T = &LL_MAP->ticket[k];
  t->kind = "ticket";
  bk_tip_title(t, "Ticket %s to %s", LL_MAP->city[T->a].name, LL_MAP->city[T->b].name);
  bk_tip_line(t, "%d points%s: added if joined by the end, taken away if not", T->value, T->is_long ? ", a long ticket" : "");
  if (p >= 0) {
    t->accent = accent(p);
    bk_tip_line(t, "%s's ticket: %s", name_of(p), ll_ticket_joined(s, p, k) ? "joined now" : "not joined yet");
  } else bk_tip_line(t, "On offer: keep it, or send it back%s", T->is_long && s->phase == LL_PH_KEEP0 ? " (a long ticket sent back leaves the game)" : " under the pile");
}

static void say_more(int p, bk_tip_text *t) {
  const ll_state *s = S();
  int n = 0, shown = 0;
  for (int i = 0; i < LL_TIPGEO.nticket[p]; i++) shown += LL_TIPGEO.ticket_id[p][i] >= 0;
  t->kind = "ticket";
  t->accent = accent(p);
  for (int k = 0; k < LL_MAP->nticket; k++)
    if (s->tk[k] == LL_TK_HELD + p && n++ >= shown && t->nlines < BK_TIP_LINES - 1) {
      const ll_ticket *T = &LL_MAP->ticket[k];
      bk_tip_line(t, "%s to %s, %d points, %s", LL_MAP->city[T->a].name, LL_MAP->city[T->b].name, T->value, ll_ticket_joined(s, p, k) ? "joined" : "not joined");
    }
  bk_tip_title(t, "%s's other tickets: %d", name_of(p), n - shown);
}

static void say_seat(int p, bk_tip_text *t) {
  const ll_state *s = S();
  int held = 0, joined = 0;
  for (int k = 0; k < LL_MAP->nticket; k++)
    if (s->tk[k] == LL_TK_HELD + p) held++, joined += ll_ticket_joined(s, p, k);
  t->kind = "seat";
  t->accent = accent(p);
  bk_tip_title(t, "%s%s", name_of(p), mover() == p ? ", to move" : "");
  bk_tip_line(t, "%s", tg_cpu(G, p) ? "Computer company" : "A person");
  bk_tip_line(t, "%d point%s from routes so far", s->score[p], s->score[p] == 1 ? "" : "s");
  bk_tip_line(t, "%d card%s in the open hand", ll_hand_count(s, p), ll_hand_count(s, p) == 1 ? "" : "s");
  bk_tip_line(t, "%d ticket%s, %d joined", held, held == 1 ? "" : "s", joined);
}

static void say_trains(int p, bk_tip_text *t) {
  const ll_state *s = S();
  int left = LL_STATIONS - s->stations_built[p];
  t->kind = "trains";
  t->accent = accent(p);
  bk_tip_title(t, "%s: %d trains, %d station%s", name_of(p), s->trains[p], left, left == 1 ? "" : "s");
  bk_tip_line(t, "A company with 2 trains or fewer starts everyone's last turn");
  bk_tip_line(t, "Each station not built scores %d at the end", LL_STATION_PTS);
  int cost = ll_station_cost(s, p);
  if (cost) bk_tip_line(t, "The next station costs %d card%s of one colour", cost, cost > 1 ? "s" : "");
}

static void say_hand(int p, int c, bk_tip_text *t) {
  int n = S()->hand[p][c];
  t->kind = "hand";
  t->accent = accent(p);
  bk_tip_title(t, "%s's %s cards: %d", name_of(p), colour_words(c), n);
  if (c == LL_ENGINE) bk_tip_line(t, "Wild: stand in for any colour; a ferry needs them");
  else bk_tip_line(t, "Pay for %s routes, grey routes and stations", ll_colour_name(c));
}

static void say_round(bk_tip_text *t) {
  const ll_state *s = S();
  t->kind = "round";
  bk_tip_title(t, "%s, turn %d", LL_MAP->title, s->turns / (s->players ? s->players : 1) + 1);
  bk_tip_line(t, "%d cities and %d routes", LL_MAP->ncity, LL_MAP->nroute);
  if (s->last_round) bk_tip_line(t, "The last round: every company has one more turn");
  else bk_tip_line(t, "The last round starts when a company has 2 trains or fewer");
}

static void say_target(const tg_target *x, bk_tip_text *t) {
  const ll_state *s = S();
  switch (x->kind) {
  case TG_ROUTE: say_route(x->value, t); return;
  case TG_CITY: say_city(x->value, t); return;
  case TG_MARKET:
    if (s->market[x->value] == LL_SLOT_EMPTY) { t->absent = true; return; }
    say_card(s->market[x->value], false, t);
    choose_line(t, TG_MARKET, x->value);
    return;
  case TG_DECK: say_deck(t); return;
  case TG_TICKETS: say_pile(t); return;
  case TG_STAND: say_stand(t); return;
  case TG_KEEP: say_ticket(-1, x->value, t); return;
  case TG_SETUP: case TG_NONE: t->absent = true; return;
  default: break;
  }
  /* the wing's plates: pay, back, the tunnel's choice, send back, pass */
  if (!plates_drawn() || (x->kind == TG_BACK && G->mode == UI_STATION)) {
    if (x->kind == TG_BACK && G->mode == UI_STATION) say_stand(t); /* back sits on the stand */
    else t->absent = true;
    return;
  }
  char lab[64], b[200];
  tg_target_label(G, x, lab, sizeof lab);
  view_target_words(G, x, b, sizeof b);
  t->kind = "plate";
  bk_tip_title(t, "%s", lab);
  if (b[0]) bk_tip_line(t, "%s", b);
  if (x->kind == TG_PAY && mover() >= 0) {
    bk_tip_line(t, "%s holds %d %s card%s", name_of(mover()), s->hand[mover()][x->value], colour_words(x->value), s->hand[mover()][x->value] == 1 ? "" : "s");
  }
  if (x->kind == TG_RETURN) {
    const ll_ticket *T = &LL_MAP->ticket[x->value];
    bk_tip_line(t, "%s to %s, %d points", LL_MAP->city[T->a].name, LL_MAP->city[T->b].name, T->value);
  }
  /* the plate as drawn (hud_plates): its box */
  cw_vec2 p = view_to_screen(x->at), sz = cw_r2d_canvas_size();
  float u = sz.y / 720.0f, fs = 17 * u;
  float w = fmaxf(170 * u, cw_font_measure(cw_ui_font_sans(), lab, &(cw_text_style){ .size = fs }).width + (x->kind == TG_PAY ? 64 : 30) * u), h = 36 * u;
  float bx = p.x - w * 0.5f;
  if (bx + w > sz.x - 6 * u) bx = sz.x - 6 * u - w;
  t->bounds = (cw_rect){ bx, p.y - h * 0.5f, w, h };
}

static bool describe(int thing, bk_tip_text *t, void *user) {
  (void)user;
  if (!G || !G->match || G->mode == UI_SETUP) { t->absent = true; return false; }
  if (thing < BK_TIP_REGION) {
    if (thing >= G->ntargets) { t->absent = true; return false; }
    const tg_target *x = &G->target[thing];
    say_target(x, t);
    if (x->kind == TG_KEEP && !t->absent) {
      cw_vec2 p = view_to_screen(x->at);
      float u = cw_r2d_canvas_size().y / 720.0f;
      t->bounds = (cw_rect){ p.x - 125 * u, p.y - 29 * u, 250 * u, 58 * u };
    }
    return !t->absent;
  }
  int r = thing - BK_TIP_REGION;
  const ll_state *s = S();
  if (r < R_CITY0) say_route(r - R_ROUTE0, t);
  else if (r < R_MARKET0) say_city(r - R_CITY0, t);
  else if (r < R_DECK) {
    int k = r - R_MARKET0;
    if (s->market[k] == LL_SLOT_EMPTY) { t->absent = true; return false; }
    say_card(s->market[k], false, t);
    choose_line(t, TG_MARKET, k);
  } else if (r == R_DECK) say_deck(t), choose_line(t, TG_DECK, 0);
  else if (r == R_PILE) say_pile(t), choose_line(t, TG_TICKETS, 0);
  else if (r == R_STAND) say_stand(t);
  else if (r == R_TOP) say_round(t);
  else if (r < R_SEAT0) say_card(s->tun_card[r - R_TUNNEL0], true, t);
  else if (r < R_TRAINS0) say_seat(r - R_SEAT0, t);
  else if (r < R_HAND0) say_trains(r - R_TRAINS0, t);
  else if (r < R_TICKET0) say_hand((r - R_HAND0) / LL_NCOL, (r - R_HAND0) % LL_NCOL, t);
  else {
    int p = (r - R_TICKET0) / LL_TIP_TICKETS, i = (r - R_TICKET0) % LL_TIP_TICKETS;
    if (LL_TIPGEO.ticket_id[p][i] < 0) say_more(p, t);
    else say_ticket(p, LL_TIPGEO.ticket_id[p][i], t);
  }
  return !t->absent;
}

/* the rules in words (BK_TIP_RULES=1): every route on the map says its cars, colour, points and whether it is a
 * tunnel or a ferry with its engines; the engine card says it is wild and the whole draw; every ticket its points;
 * all from the map and card data the rules read (lampline_maps.h, rules.c) */
static void rules_check(void) {
  bk_tip_rules_reset();
  RULES_ONLY = true;
  char item[24], need[64];
  for (int r = 0; r < LL_MAP->nroute; r++) {
    const ll_route *x = &LL_MAP->route[r];
    bk_tip_text t;
    memset(&t, 0, sizeof t);
    say_route(r, &t);
    snprintf(item, sizeof item, "route %d", r);
    snprintf(need, sizeof need, "%d car %d point %s", x->len, ll_route_points(x->len), x->colour ? ll_colour_name(x->colour) : "grey");
    bk_tip_rule_expect(&t, item, need);
    if (x->kind == LL_ROUTE_TUNNEL) bk_tip_rule_expect(&t, item, "tunnel three cards turn");
    if (x->kind == LL_ROUTE_FERRY || x->engines) {
      snprintf(need, sizeof need, "ferry %d engine", x->engines);
      bk_tip_rule_expect(&t, item, need);
    }
  }
  bk_tip_text t;
  memset(&t, 0, sizeof t);
  say_card(LL_ENGINE, false, &t);
  bk_tip_rule_expect(&t, "engine", "wild any colour");
  bk_tip_rule_expect(&t, "engine", "whole draw");
  for (int k = 0; k < LL_MAP->nticket; k++) {
    memset(&t, 0, sizeof t);
    say_ticket(-1, k, &t);
    snprintf(item, sizeof item, "ticket %d", k);
    snprintf(need, sizeof need, "%d points joined", LL_MAP->ticket[k].value);
    bk_tip_rule_expect(&t, item, need);
  }
  RULES_ONLY = false;
}

void ll_tips_init(void) { TIP = bk_tip_new(&(bk_tip_desc){ .describe = describe, .kinds = KINDS, .radius = 40, .no_look = true }); }

/* a flat box on the table about c: half sizes hx (x) and hz (z) */
static cw_rect flat(t3_vec3 c, float hx, float hz) {
  float x0 = INFINITY, y0 = INFINITY, x1 = -INFINITY, y1 = -INFINITY;
  for (int k = 0; k < 4; k++) {
    cw_vec2 q = view_to_screen((t3_vec3){ c.x + (k & 1 ? hx : -hx), c.y, c.z + (k & 2 ? hz : -hz) });
    x0 = fminf(x0, q.x), y0 = fminf(y0, q.y), x1 = fmaxf(x1, q.x), y1 = fmaxf(y1, q.y);
  }
  return (cw_rect){ x0, y0, x1 - x0, y1 - y0 };
}
static cw_rect around(t3_vec3 c, float half) {
  cw_vec2 p = view_to_screen(c);
  return (cw_rect){ p.x - half, p.y - half, 2 * half, 2 * half };
}

void ll_tips_draw(const tg_game *g, float dt, bool covered) {
  if (!TIP) return;
  G = g;
  if (covered || !g->match || g->over || g->mode == UI_SETUP) { bk_tip_hide(TIP, dt); return; }
  const ll_state *s = S();
  float u = cw_r2d_canvas_size().y / 720.0f;
  if (bk_tip_rules_on()) rules_check();
  /* the map: routes, then cities with their names (a city wins over a route end under the pointer) */
  for (int r = 0; r < LL_MAP->nroute && r < 96; r++) bk_tip_region(TIP, R_ROUTE0 + r, around(ly_route_mid(r), 12 * u));
  for (int c = 0; c < LL_MAP->ncity; c++) {
    cw_vec2 p = view_to_screen(ly_city(c));
    float w = cw_font_measure(cw_ui_font_sans(), LL_MAP->city[c].name, &(cw_text_style){ .size = 15 * u }).width;
    w = fmaxf(w, 22 * u);
    bk_tip_region(TIP, R_CITY0 + c, (cw_rect){ p.x - w * 0.5f, p.y - 11 * u, w, 36 * u });
  }
  /* the wing */
  for (int k = 0; k < LL_MARKET; k++)
    if (s->market[k] != LL_SLOT_EMPTY) bk_tip_region(TIP, R_MARKET0 + k, flat(ly_market(k), LY_CARD_W * 0.5f, LY_CARD_H * 0.5f));
  bk_tip_region(TIP, R_DECK, flat((t3_vec3){ ly_deck().x, 0.4f, ly_deck().z }, LY_CARD_W * 0.5f, LY_CARD_H * 0.5f));
  bk_tip_region(TIP, R_PILE, flat((t3_vec3){ ly_tickets().x, 0.3f, ly_tickets().z }, LY_CARD_W * 0.5f, LY_CARD_H * 0.5f));
  bk_tip_region(TIP, R_STAND, flat((t3_vec3){ ly_station_stand().x, 0.1f, ly_station_stand().z }, LY_CARD_W * 0.5f, 0.6f));
  /* the HUD */
  if (LL_TIPGEO.top.w > 0) bk_tip_region(TIP, R_TOP, LL_TIPGEO.top);
  for (int k = 0; k < LL_TIPGEO.ntunnel && k < 3; k++) bk_tip_region(TIP, R_TUNNEL0 + k, LL_TIPGEO.tunnel[k]);
  for (int p = 0; p < s->players; p++) {
    if (LL_TIPGEO.seat[p].w <= 0) continue;
    bk_tip_region(TIP, R_SEAT0 + p, LL_TIPGEO.seat[p]);
    bk_tip_region(TIP, R_TRAINS0 + p, LL_TIPGEO.pieces[p]);
    for (int c = 0; c < LL_NCOL; c++) bk_tip_region(TIP, R_HAND0 + p * LL_NCOL + c, LL_TIPGEO.hand[p][c]);
    for (int i = 0; i < LL_TIPGEO.nticket[p] && i < LL_TIP_TICKETS; i++) bk_tip_region(TIP, R_TICKET0 + p * LL_TIP_TICKETS + i, LL_TIPGEO.ticket[p][i]);
  }
  int me = mover();
  bool person = me >= 0 && g->turn >= 0 && !tg_cpu(g, g->turn);
  if (LL_TIPGEO.choice.w > 0) bk_tip_keepout(TIP, LL_TIPGEO.choice);
  if (person && LL_TIPGEO.seat[me].w > 0) bk_tip_keepout(TIP, LL_TIPGEO.seat[me]);
  bk_tip_draw(TIP, g->sel, person ? tg_input_seat(g) : -1, dt);
}
