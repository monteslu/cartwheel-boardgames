/* Lampline: the rules, pure and headless (no engine calls besides cw_rng / cw_hash).
 *
 * The rules in our words:
 *   Two to four rail companies lay train cars along routes between real cities. Every card is face up: the cards in
 *   each hand and every company's tickets lie open on the table, so anyone can see what anyone is aiming for.
 *   Cards: 12 of each of eight colours and 14 engines (wild, any colour). Five cards lie face up in the market; when
 *   three engines show at once, the five are discarded and five more laid out.
 *   Setup: each company gets 4 cards, its trains (30 to 45, by map) and 3 stations, and is offered one long ticket
 *   and three ordinary ones; it keeps at least two (a long ticket sent back leaves the game).
 *   A turn is one of:
 *     draw cards: two cards, each from the market or the deck (unseen until drawn). A face-up engine taken first is
 *       the whole draw; a face-up engine can never be the second card.
 *     claim a route: pay as many cards of one colour as the route has cars (a grey route takes any one colour;
 *       engines stand in for any card) and lay that many trains on it. A ferry needs the engines it shows among the
 *       cards. A tunnel turns three cards off the deck after you pay: each one of your colour or an engine asks one
 *       more such card; pay it or take your cards back (the turn is spent either way). A double route takes two
 *       companies only with four players, and never one company twice.
 *     draw tickets: three tickets are offered; keep at least one (the others go under the pile).
 *     build a station in a city no one has a station in: the first costs one card of a colour, the second two, the
 *       third three (engines stand in). At the end each station lends its owner one route of another company that
 *       touches its city, for the owner's tickets.
 *   Points: a route scores by its cars (1, 2, 4, 7, 10, 15; 21 for 8 cars). At the end a ticket whose two cities your
 *   trains join (with what your stations borrow) adds its value; one not joined takes it away. Each station not built
 *   adds 4. The longest unbroken line of trains adds 10 (shared on a tie).
 *   The end: when a company has 2 trains or fewer left after its turn, every company (that one too) has one last turn.
 *   Most points wins; on a tie, the most tickets joined, then the longest line.
 */
#ifndef LAMPLINE_RULES_H
#define LAMPLINE_RULES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "boardkit/bk_game.h"
#include "cartwheel/core.h"
#include "lampline_maps.h"

#ifdef __cplusplus
extern "C" {
#endif

/* The map in use: one per match, set by ll_init (ll_use_map for a state made elsewhere). */
extern int ll_map_active;
void ll_use_map(int map);
#define LL_MAP (&LL_MAPS[ll_map_active])

#define LL_MAX_P 4
#define LL_NCOL 9 /* 0 the engine (wild), 1..8 the colours */
#define LL_ENGINE 0
#define LL_PER_COLOUR 12
#define LL_ENGINES 14
#define LL_MARKET 5
#define LL_STATIONS 3
#define LL_HAND_START 4
#define LL_LONG_BONUS 10
#define LL_STATION_PTS 4
#define LL_SLOT_EMPTY 0xff

enum { LL_PH_KEEP0, LL_PH_TURN, LL_PH_DRAW2, LL_PH_KEEP, LL_PH_TUNNEL, LL_PH_OVER, LL_PH_PAY };
enum { LL_PAY_CLAIM = 1, LL_PAY_STATION };
/* pending chance */
enum { LL_CH_NONE, LL_CH_DRAW, LL_CH_MARKET, LL_CH_OFFER, LL_CH_TUNNEL };
/* move kinds (field 0) */
enum {
  LL_M_TAKE = 1,  /* take market slot (field 1) */
  LL_M_DECK,      /* draw from the deck */
  LL_M_CLAIM,     /* claim route (field 1): the payment is the next decision */
  LL_M_TICKETS,   /* draw tickets */
  LL_M_KEEP,      /* keep offered ticket (field 1) */
  LL_M_RETURN,    /* send offered ticket (field 1) back */
  LL_M_STATION,   /* a station in city (field 1): the payment is the next decision */
  LL_M_TUNNEL_PAY, LL_M_TUNNEL_DROP,
  LL_M_PASS,      /* only when nothing else is legal */
  LL_M_PAY,       /* pay the claim or station with colour (field 1; 0 engines only) */
  LL_M_CANCEL,    /* back from the payment to the turn's choice */
  LL_M_CARD = 20, /* chance: a card of colour (field 1) */
  LL_M_TICKET,    /* chance: ticket (field 1) offered */
};
/* where a ticket is */
#define LL_TK_PILE 0
#define LL_TK_UNDER 1 /* sent back: drawn after the pile runs out */
#define LL_TK_OUT 2
#define LL_TK_HELD 0x10  /* + seat */
#define LL_TK_OFFER 0x20 /* + seat */
/* the last thing that happened, for the view (kind, a, b, c) */
enum { LL_EV_NONE, LL_EV_TAKE, LL_EV_DRAW, LL_EV_CLAIM, LL_EV_TUNNEL_FAIL, LL_EV_TICKETS, LL_EV_KEEP, LL_EV_STATION, LL_EV_WIPE, LL_EV_PASS };

typedef struct ll_state {
  int16_t players, map, phase, ch, cur, start_seat;
  int16_t moves_played, turns, last_round, final_left, result, wipes;
  int16_t kept_now, offer_left, draws; /* draws: cards taken this turn */
  int16_t pay_kind, pay_target;        /* a claim or station waiting for its payment */
  int16_t tun_route, tun_col, tun_paid_col, tun_paid_eng, tun_shown, tun_extra; /* a tunnel being claimed */
  int16_t ev[4];
  int16_t trains[LL_MAX_P], score[LL_MAX_P], stations_built[LL_MAX_P];
  int16_t fin_tickets[LL_MAX_P], fin_joined[LL_MAX_P], fin_line[LL_MAX_P], fin_bonus[LL_MAX_P], fin_stations[LL_MAX_P];
  int8_t station[LL_MAX_P][LL_STATIONS]; /* city, -1 none */
  int8_t borrow[LL_MAX_P][LL_STATIONS];  /* at the end: the route each station lends, -1 none */
  int8_t tun_card[3];                    /* the cards a tunnel turned */
  int8_t owner[LL_MAX_ROUTE];            /* -1 free */
  uint8_t hand[LL_MAX_P][LL_NCOL];
  uint8_t deck[LL_NCOL], disc[LL_NCOL], market[LL_MARKET];
  uint8_t tk[LL_MAX_TICKET];
  uint8_t pad[2];
} ll_state;

/* a fresh game: hands, the market and each company's opening tickets dealt from the seed (all face up) */
void ll_init(ll_state *s, int players, int map, uint64_t seed);

/* bk_game callbacks */
int ll_moves(const void *state, bk_move *out, int cap, void *user);
void ll_apply(void *state, bk_move m, void *user);
int ll_turn(const void *state, void *user);
bool ll_terminal(const void *state, void *user);
void ll_evaluate(const void *state, float score[BK_MAX_SEATS], void *user);
int ll_outcomes(const void *state, bk_move *out, uint32_t *weight, int cap, void *user);
void ll_label(const void *state, bk_move m, char *buf, size_t cap, void *user);

/* the rules for the match */
void ll_game(bk_game *g, int players);
/* the CPU's planner at a level (0 Easy, 1 Normal, 2 Hard): the same rules with the moves cut to sensible ones, a
 * draw of tickets or a tunnel's turn scored by an estimate instead of searched, and evaluate a company's outlook in
 * points (routes, tickets by the cheapest way to join them and the turns left, cards that serve those ways, stations
 * left); Hard also counts the best rival's outlook against its own (so it cuts a rival's way when that is cheap). */
void ll_search_game(bk_game *g, int players, int level);
void ll_cpu_options(int level, uint64_t seed, cw_search_options *o);
/* a company's outlook in points (what the planner maximises) */
float ll_outlook(const ll_state *s, int p);

/* queries for tests and the view */
int ll_route_points(int len);
int ll_hand_count(const ll_state *s, int p);
int ll_deck_count(const ll_state *s);
int ll_disc_count(const ll_state *s);
int ll_tickets_left(const ll_state *s); /* in the pile and under it */
bool ll_ticket_joined(const ll_state *s, int p, int t); /* joined by p's own trains (and stations' borrowings at the end) */
int ll_station_cost(const ll_state *s, int p); /* cards the next station takes, 0 none left */
int ll_station_at(const ll_state *s, int city); /* the seat with a station there, -1 */
bool ll_claim_pay(const ll_state *s, int p, int route, int colour, int *col_cards, int *engines); /* what a claim would take */
bool ll_station_pay(const ll_state *s, int p, int colour, int *col_cards, int *engines); /* what the next station would take */
bool ll_route_open(const ll_state *s, int p, int route); /* free and not shut by its twin for p */
int ll_longest_line(const ll_state *s, int p);
int ll_offered(const ll_state *s, int *t, int cap); /* the tickets on offer now, ascending */
int ll_min_keep(const ll_state *s);
uint64_t ll_hash(const ll_state *s);
const char *ll_colour_name(int c);
int ll_winner(const ll_state *s); /* at the end */

#ifdef __cplusplus
}
#endif
#endif
