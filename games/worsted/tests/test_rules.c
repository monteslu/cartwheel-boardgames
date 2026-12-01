/* Worsted rules tests: headless, seeded. Exit 0 = all pass. Each check family has a control that must fail.
 *
 *   worsted_test_rules [games-per-count]
 *   worsted_test_rules --log <players> <levelA> <levelB> <seed>   one CPU game, move by move (for tuning by eye)
 *   worsted_test_rules --first <players> <seed> ...               who moves first in a match of each seed */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "boardkit/bk_game.h"
#include "boardkit/bk_match.h"
#include "rules.h"

static int fails = 0;
static int seen_bonus = 0, seen_debt = 0, seen_era_only_off = 0; /* seats at a game's end with market points, with points lost to debt, and whose four era columns alone miss their points */
static void tally_end(const wo_state *s) {
  for (int i = 0; i < s->players; i++) {
    int parts[WO_SC_N];
    int vp = wo_score_parts(s, i, parts);
    seen_bonus += parts[WO_SC_BONUS] != 0, seen_debt += parts[WO_SC_DEBT] != 0;
    seen_era_only_off += parts[WO_SC_CANAL_LINKS] + parts[WO_SC_CANAL_TILES] + parts[WO_SC_RAIL_LINKS] + parts[WO_SC_RAIL_TILES] != vp;
  }
}
#define CHECK(c, ...) do { if (!(c)) { fails++; fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } } while (0)
#define CONTROL(c, ...) do { if (c) { printf("CONTROL "); printf(__VA_ARGS__); printf(": caught\n"); } else { fails++; fprintf(stderr, "FAIL CONTROL not caught: "); fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } } while (0)

static int place(const char *name) {
  for (int p = 0; p < WO_NPLACE; p++)
    if (strcmp(WO_PLACES[p].name, name) == 0) return p;
  CW_FATAL("test: no place %s", name);
  return -1;
}
/* the first space at a place that takes ind (alone when `alone`) */
static int space(const char *name, int ind, bool alone) {
  int p = place(name);
  for (int j = 0; j < WO_PLACES[p].nslot; j++) {
    int k = WO_PLACES[p].slot0 + j;
    if (alone ? WO_SLOT_MASK[k] == (1 << ind) : (WO_SLOT_MASK[k] & (1 << ind)) != 0) return k;
  }
  CW_FATAL("test: %s has no space for %d", name, ind);
  return -1;
}
static int line(const char *a, const char *b) {
  int pa = place(a), pb = place(b);
  for (int l = 0; l < WO_NLINE; l++)
    if ((WO_LINES[l].a == pa && WO_LINES[l].b == pb) || (WO_LINES[l].a == pb && WO_LINES[l].b == pa)) return l;
  CW_FATAL("test: no line %s-%s", a, b);
  return -1;
}

/* what must hold in every state; NULL when it does */
static const char *invariant_error(const wo_state *s) {
  int cards = wo_deck_count(s);
  for (int i = 0; i < s->players; i++) {
    const wo_player *p = &s->p[i];
    if (p->money < 0) return "negative money";
    if (p->inc < 0 || p->inc > 99) return "income off the track";
    if (wo_hand_count(s, i) > WO_HAND) return "a hand over eight";
    for (int c = 0; c < WO_NCARD; c++) if (p->hand[c] < 0) return "a negative card count";
    for (int d = 0; d < WO_NIND; d++)
      for (int l = 0; l < WO_MAX_LVL; l++)
        if (p->tiles[d][l] < 0 || p->tiles[d][l] > (l < WO_LEVELS[d] ? WO_TILES[d][l].count : 0)) return "a tile count out of range";
    int parts[WO_SC_N], sum = 0;
    int vp = wo_score_parts(s, i, parts);
    for (int c = 0; c < WO_SC_N; c++) sum += parts[c];
    if (sum != vp) return "the final count's columns do not add up to the points";
    if (parts[WO_SC_BONUS] < 0 || parts[WO_SC_DEBT] > 0) return "a bonus below zero or a debt above zero";
    cards += wo_hand_count(s, i);
  }
  (void)cards;
  for (int c = 0; c < WO_NCARD; c++) if (s->deck[c] < 0) return "a negative deck count";
  if (s->wild[0] < 0 || s->wild[1] < 0 || s->wild[0] > WO_WILDS || s->wild[1] > WO_WILDS) return "wild cards out of range";
  if (s->coal_mkt < 0 || s->coal_mkt > WO_COAL_SPACES || s->iron_mkt < 0 || s->iron_mkt > WO_IRON_SPACES) return "a market out of range";
  for (int k = 0; k < WO_NSLOT; k++) {
    int o = s->slot_owner[k];
    if (o < 0) { if (s->slot_res[k] || s->slot_flip[k]) return "an empty space with cubes or a flip"; continue; }
    if (o >= s->players) return "a tile owned by no seat";
    int d = s->slot_ind[k];
    if (d < 0 || d >= WO_NIND || !(WO_SLOT_MASK[k] & (1 << d))) return "a tile on a space that does not take it";
    if (s->slot_lvl[k] < 0 || s->slot_lvl[k] >= WO_LEVELS[d]) return "a tile level out of range";
    if (s->slot_res[k] < 0) return "negative cubes";
    if ((d == WO_COAL || d == WO_IRON || d == WO_BREW) && s->slot_flip[k] != (s->slot_res[k] == 0)) return "a resource tile flipped with cubes, or empty and unflipped";
    if (s->era == 1 && s->slot_lvl[k] == 0 && !WO_TILES[d][0].rail) return "a canal-only level 1 tile in the railway era";
  }
  if (s->era == 0)
    for (int p = 0; p < WO_NBUILD; p++)
      for (int i = 0; i < s->players; i++) {
        int n = 0;
        for (int j = 0; j < WO_PLACES[p].nslot; j++) n += s->slot_owner[WO_PLACES[p].slot0 + j] == i;
        if (n > 1) return "two tiles of one seat in a town in the canal era";
      }
  for (int l = 0; l < WO_NLINE; l++)
    if (s->link[l] >= 0 && (s->link[l] >= s->players || (s->era == 0 ? !WO_LINES[l].canal : !WO_LINES[l].rail))) return "a link on a line this era cannot hold";
  return NULL;
}

/* a match state ready to play: the opening chance resolved with a fixed rng */
static wo_state ready(int players, uint64_t seed) {
  wo_state s;
  wo_setup(&s, players);
  cw_rng r;
  cw_rng_seed(&r, seed);
  bk_settle(&WO_RULES[players], &s, &r, NULL);
  return s;
}
static bool legal(const wo_state *s, bk_move m) { return bk_is_legal(&WO_RULES[s->players], s, m); }
static void play(wo_state *s, bk_move m) {
  if (!legal(s, m)) {
    char b[96];
    wo_move_label(s, m, b, sizeof b, NULL);
    fprintf(stderr, "FAIL scripted move not legal: %s (phase %d)\n", b, s->phase);
    exit(1);
  }
  WO_RULES[s->players].apply(s, m, NULL);
}
/* give the seat to move exactly these cards */
static void hand(wo_state *s, int seat, const int *cards, int n) {
  memset(s->p[seat].hand, 0, sizeof s->p[seat].hand);
  for (int i = 0; i < n; i++) s->p[seat].hand[cards[i]]++;
}

/* one game: random legal moves (half the time the best by the heuristic); chance by the rng */
static bool play_random(int players, uint64_t seed, bool policy, uint64_t *hash_out, int *winner, int *rounds, const char **err) {
  wo_state s = ready(players, seed);
  const bk_game *g = &WO_RULES[players];
  cw_rng rng;
  cw_rng_seed(&rng, seed * 7 + 1);
  bk_move mv[BK_MAX_MOVES];
  int era_rounds[2] = { 0, 0 };
  for (int step = 0; step < 20000; step++) {
    if (s.phase == WO_PH_OVER) break;
    if (g->turn(&s, NULL) == BK_CHANCE) { bk_settle(g, &s, &rng, NULL); continue; }
    int n = g->moves(&s, mv, BK_MAX_MOVES, NULL);
    if (n <= 0) { *err = "no moves at a live state"; return false; }
    int pick = cw_rng_int(&rng, 0, n - 1);
    /* random play passes and loans too often to see a whole game's machinery: prefer building, linking, selling */
    if (policy || cw_rng_int(&rng, 0, 2)) {
      float bv = -1e30f;
      for (int i = 0; i < n; i++) {
        float v = wo_move_value(&s, mv[i]) + 3.0f * cw_rng_float(&rng);
        if (v > bv) bv = v, pick = i;
      }
    }
    era_rounds[s.era] = s.round;
    g->apply(&s, mv[pick], NULL);
    const char *e = invariant_error(&s);
    if (e) { *err = e; return false; }
  }
  if (s.phase != WO_PH_OVER) { *err = "the game did not end"; return false; }
  tally_end(&s);
  *winner = wo_winner(&s);
  *hash_out = wo_hash(&s);
  rounds[0] = era_rounds[0], rounds[1] = era_rounds[1];
  if (*winner < 0 || *winner >= players) { *err = "no legal winner"; return false; }
  return true;
}

static int log_game(int players, int l0, int l1, uint64_t seed) {
  wo_state s0;
  wo_setup(&s0, players);
  bk_match *m = bk_match_new(&WO_RULES[players], &s0, seed);
  while (!bk_match_over(m)) {
    const wo_state *s = bk_match_state(m);
    int seat = bk_match_turn(m), lv = seat == 0 ? l0 : l1;
    cw_search_options o;
    wo_cpu_options(lv, players, &o);
    o.seed = bk_seed_mix(seed, bk_match_hash(m));
    cw_search *se = cw_search_new(wo_cpu_rules(lv, players), &o);
    bk_move mv;
    cw_search_run(se, s, &mv);
    cw_search_free(se);
    char b[96];
    wo_move_label(s, mv, b, sizeof b, NULL);
    printf("era %d round %d seat %d (L%d) money %d income %d points %d: %s  (value %.1f)\n", s->era, s->round, seat, lv, s->p[seat].money,
           wo_income_level(s->p[seat].inc), s->p[seat].vp, b, wo_eval_seat(s, seat));
    bk_match_play(m, mv);
  }
  const wo_state *s = bk_match_state(m);
  for (int p = 0; p < players; p++) {
    int v[WO_SC_N];
    int vp = wo_score_parts(s, p, v);
    printf("seat %d: %d points (canal: links %d, tiles %d; railway: links %d, tiles %d; market bonus %d; debt %d)\n", p, vp,
           v[WO_SC_CANAL_LINKS], v[WO_SC_CANAL_TILES], v[WO_SC_RAIL_LINKS], v[WO_SC_RAIL_TILES], v[WO_SC_BONUS], v[WO_SC_DEBT]);
  }
  bk_match_free(m);
  return 0;
}

int main(int argc, char **argv) {
  if (argc > 1 && strcmp(argv[1], "--first") == 0) { /* who moves first in a match of this seed (a gate picks its seed by it) */
    int players = argc > 2 ? atoi(argv[2]) : 2;
    for (int i = 3; i < argc; i++) {
      wo_state s0;
      wo_setup(&s0, players);
      bk_match *m = bk_match_new(&WO_RULES[players], &s0, strtoull(argv[i], NULL, 10));
      printf("seed %s: seat %d first\n", argv[i], bk_match_turn(m));
      bk_match_free(m);
    }
    return 0;
  }
  if (argc > 1 && strcmp(argv[1], "--log") == 0)
    return log_game(argc > 2 ? atoi(argv[2]) : 2, argc > 3 ? atoi(argv[3]) : 1, argc > 4 ? atoi(argv[4]) : 1, argc > 5 ? strtoull(argv[5], NULL, 10) : 1);
  int games = argc > 1 ? atoi(argv[1]) : 12;

  /* 1. setup: money, income, hands, deck, markets, market tiles */
  for (int players = 2; players <= 4; players++) {
    wo_state s = ready(players, 3);
    static const int DECK[5] = { 0, 0, 40, 54, 64 };
    CHECK(invariant_error(&s) == NULL, "setup invariant: %s", invariant_error(&s));
    CHECK(s.phase == WO_PH_ACT && s.era == 0 && s.round == 1 && s.acts == 1, "the first turn: one action");
    int in_hands = 0;
    for (int p = 0; p < players; p++) {
      CHECK(s.p[p].money == 17 && wo_income_level(s.p[p].inc) == 0 && wo_hand_count(&s, p) == 8, "seat %d starts with 17, income 0, 8 cards", p);
      in_hands += wo_hand_count(&s, p);
    }
    CHECK(wo_deck_count(&s) + in_hands + players == DECK[players], "%d players: the deck holds %d cards (one each face down)", players, DECK[players]);
    CHECK(s.coal_mkt == 13 && s.iron_mkt == 8, "the markets start with 13 coal and 8 iron");
    int tiles = 0, blanks = 0, barrels = 0;
    for (int m = 0; m < WO_NMSLOT; m++) tiles += s.mtile[m] >= 0, blanks += s.mtile[m] == WO_MT_BLANK, barrels += s.mbeer[m];
    static const int TILES[5] = { 0, 0, 5, 7, 9 };
    CHECK(tiles == TILES[players] && blanks == 2 && barrels == tiles - 2, "%d players: %d market tiles, two blank, a barrel by each other", players, TILES[players]);
    bool order = true;
    for (int i = 0; i < players; i++)
      for (int j = i + 1; j < players; j++) order = order && s.order[i] != s.order[j];
    CHECK(order && s.cur == s.order[0], "the turn order holds every seat once");
    if (players == 4) {
      wo_state c = s;
      c.p[2].tiles[WO_MILL][0] = 9;
      CONTROL(invariant_error(&c) != NULL, "an extra tile on a player's board breaks the invariant");
    }
  }
  printf("ok   setup at 2, 3 and 4 players\n");

  /* 2. the income track and loans */
  {
    CHECK(wo_income_level(0) == -10 && wo_income_level(10) == 0 && wo_income_level(11) == 1 && wo_income_level(12) == 1 &&
          wo_income_level(30) == 10 && wo_income_level(31) == 11 && wo_income_level(60) == 20 && wo_income_level(99) == 30, "the income track's levels");
    CHECK(wo_level_top(-3) == 7 && wo_level_top(1) == 12 && wo_level_top(11) == 33, "the top step of a level");
    wo_state s = ready(2, 3);
    int seat = s.cur, cards[1] = { WO_C_COAL };
    hand(&s, seat, cards, 1);
    play(&s, wo_mv(WO_MV_LOAN, 0, 0));
    play(&s, wo_mv(WO_MV_CARD, WO_C_COAL, 0));
    CHECK(s.p[seat].money == 47 && wo_income_level(s.p[seat].inc) == -3 && s.p[seat].inc == 7, "a loan: 30 more, income down three levels to the top of -3");
    wo_state c = ready(2, 3);
    c.p[c.cur].inc = 2; /* level -8 */
    bk_move mv[BK_MAX_MOVES];
    int n = WO_RULES[2].moves(&c, mv, BK_MAX_MOVES, NULL);
    bool loan = false;
    for (int i = 0; i < n; i++) loan |= wo_mv_kind(mv[i]) == WO_MV_LOAN;
    CONTROL(!loan, "no loan that would take income below -10");
    printf("ok   income track and loans\n");
  }

  /* 3. building: cards, coal from the market through a line, iron, the canal era's one tile per town */
  {
    wo_state s = ready(2, 3);
    int seat = s.cur, leeds = place("Leeds");
    int pot = space("Leeds", WO_POTTERY, true);
    /* a pottery 1 at Leeds with the Leeds card: 17 and an iron from the market (8 cubes: price 2) */
    int cards[2] = { leeds, WO_C_BREW };
    hand(&s, seat, cards, 2);
    s.p[seat].money = 40;
    CHECK(legal(&s, wo_mv(WO_MV_BUILD, pot, WO_POTTERY)), "a town card builds in its town");
    play(&s, wo_mv(WO_MV_BUILD, pot, WO_POTTERY));
    CHECK(s.phase == WO_PH_CARD && !legal(&s, wo_mv(WO_MV_CARD, WO_C_BREW, 0)) && legal(&s, wo_mv(WO_MV_CARD, leeds, 0)), "only a card that allows the build pays for it");
    play(&s, wo_mv(WO_MV_CARD, leeds, 0));
    CHECK(s.p[seat].money == 40 - 17 - 2 && s.iron_mkt == 7, "pottery 1: 17 and an iron bought at 2 (paid %d)", 40 - s.p[seat].money);
    CHECK(s.slot_owner[pot] == seat && s.slot_lvl[pot] == 0 && !s.slot_flip[pot], "the tile stands on the space");
    printf("ok   build with a town card, iron from the market\n");
    /* money short */
    wo_state u = ready(2, 3);
    u.p[u.cur].money = 18; /* the pottery and an iron at 2 make 19 */
    hand(&u, u.cur, cards, 2);
    CONTROL(!legal(&u, wo_mv(WO_MV_BUILD, pot, WO_POTTERY)), "a build the seat cannot pay for is refused");
    /* coal: a works 1 (8 and a coal) needs a line to a market when no colliery is joined */
    wo_state v = ready(2, 3);
    seat = v.cur;
    int works = space("Leeds", WO_WORKS, true);
    int c2[2] = { leeds, leeds };
    hand(&v, seat, c2, 2);
    CHECK(!legal(&v, wo_mv(WO_MV_BUILD, works, WO_WORKS)), "no coal: Leeds joins no market and no colliery yet");
    v.link[line("Leeds", "Castleford")] = 1, v.link[line("Castleford", "Goole")] = 1; /* a rival's canals to Goole */
    CHECK(legal(&v, wo_mv(WO_MV_BUILD, works, WO_WORKS)), "coal bought through the rival's canals to a market");
    int before = v.p[seat].money;
    play(&v, wo_mv(WO_MV_BUILD, works, WO_WORKS));
    CHECK(before - v.p[seat].money == 8 + 1 && v.coal_mkt == 12, "works 1: 8 and a coal at 1 (paid %d)", before - v.p[seat].money);
    play(&v, wo_mv(WO_MV_CARD, leeds, 0));
    /* the canal era: one tile per town per seat */
    v.cur = seat, v.phase = WO_PH_ACT, v.acts = 1;
    hand(&v, seat, c2, 2);
    CONTROL(!legal(&v, wo_mv(WO_MV_BUILD, pot, WO_POTTERY)), "a second tile in Leeds in the canal era is refused");
    printf("ok   coal through a line, one tile a town in the canal era\n");
  }

  /* 4. ironworks sell to their market; a flip raises income */
  {
    int iw = space("Rotherham", WO_IRON, true);
    int cards[2] = { place("Rotherham"), WO_C_IRON };
    wo_state t = ready(2, 4);
    int seat = t.cur;
    hand(&t, seat, cards, 2);
    t.iron_mkt = 6; /* four spaces free: all four cubes sell */
    t.link[line("Rotherham", "Swinton")] = 1, t.link[line("Swinton", "Doncaster")] = 1, t.link[line("Doncaster", "Goole")] = 1;
    int inc0 = t.p[seat].inc, mon0 = t.p[seat].money;
    play(&t, wo_mv(WO_MV_BUILD, iw, WO_IRON));
    CHECK(t.slot_res[iw] == 0 && t.slot_flip[iw] && t.iron_mkt == 10, "all four iron sold to the market, the works flips");
    CHECK(t.p[seat].money == mon0 - 5 - 1 + 2 + 2 + 1 + 1, "ironworks 1: 5 and a coal at 1, the iron sold into the dearest free spaces at 2, 2, 1, 1 (money %d from %d)", t.p[seat].money, mon0);
    CHECK(t.p[seat].inc == inc0 + 3, "a flip raises income by the tile's steps");
    wo_state c = ready(2, 4);
    hand(&c, c.cur, cards, 2);
    CONTROL(!legal(&c, wo_mv(WO_MV_BUILD, iw, WO_IRON)), "an ironworks with no coal joined and no line to a market is refused");
    printf("ok   ironworks to the market, flip and income\n");
  }

  /* 5. selling: a mill joined to a market that buys it, beer, the market's barrel and bonus */
  {
    wo_state s = ready(2, 5);
    int seat = s.cur;
    int mill = space("Todmorden", WO_MILL, true);
    s.slot_owner[mill] = (int8_t)seat, s.slot_ind[mill] = WO_MILL, s.slot_lvl[mill] = 0;
    s.p[seat].tiles[WO_MILL][0]--;
    int man = place("Manchester"), ms = WO_PLACES[man].slot0;
    s.mtile[ms] = WO_MT_MILL, s.mbeer[ms] = 1;
    for (int m = 0; m < WO_NMSLOT; m++) if (m != ms && WO_MSLOT_PLACE[m] == man) s.mtile[m] = WO_MT_BLANK, s.mbeer[m] = 0;
    int cards[2] = { WO_C_COAL, WO_C_COAL };
    hand(&s, seat, cards, 2);
    CHECK(!legal(&s, wo_mv(WO_MV_SELL, mill, 0)), "a mill joined to no market cannot sell");
    s.link[line("Todmorden", "Manchester")] = seat;
    CHECK(legal(&s, wo_mv(WO_MV_SELL, mill, 0)), "joined to a market that buys mills, with its barrel, it sells");
    int inc0 = s.p[seat].inc;
    play(&s, wo_mv(WO_MV_SELL, mill, 0));
    CHECK(s.phase == WO_PH_SELLM && legal(&s, wo_mv(WO_MV_MARKET, ms, 0)), "the seller names the market: Manchester's space with the barrel");
    play(&s, wo_mv(WO_MV_MARKET, ms, 0));
    CHECK(s.slot_flip[mill] && s.mbeer[ms] == 0 && s.p[seat].inc == inc0 + 5, "the mill flips, the barrel is drunk, income up 5 steps");
    play(&s, wo_mv(WO_MV_CARD, WO_C_COAL, 0));
    CHECK(s.phase == WO_PH_BONUS, "Manchester's barrel gives a free develop");
    int lv = wo_lowest_level(&s, seat, WO_WORKS);
    play(&s, wo_mv(WO_MV_FREEDEV, WO_WORKS, 0));
    CHECK(wo_lowest_level(&s, seat, WO_WORKS) == lv + 1, "the free develop takes a works tile off");
    printf("ok   sell, the market's barrel and its bonus\n");
    wo_state c = s;
    c.mbeer[ms] = 0;
    CONTROL(c.slot_flip[mill], "(control) a sold mill stays flipped");
    /* no beer anywhere: a mill needing one cannot sell */
    wo_state d = ready(2, 5);
    seat = d.cur;
    d.slot_owner[mill] = (int8_t)seat, d.slot_ind[mill] = WO_MILL, d.slot_lvl[mill] = 0;
    d.mtile[ms] = WO_MT_MILL, d.mbeer[ms] = 0;
    d.link[line("Todmorden", "Manchester")] = seat;
    hand(&d, seat, cards, 2);
    CONTROL(!legal(&d, wo_mv(WO_MV_SELL, mill, 0)), "a sale with no beer to drink is refused");
  }

  /* 6. the railway era: a second railway needs a barrel from a brewery; coal per railway */
  {
    wo_state s = ready(2, 6);
    int seat = s.cur;
    s.era = 1, s.acts = 2;
    memset(s.link, -1, sizeof s.link);
    int cards[2] = { WO_C_COAL, WO_C_COAL };
    hand(&s, seat, cards, 2);
    s.p[seat].money = 50;
    int l1 = line("Leeds", "Castleford"), l2 = line("Castleford", "Goole");
    s.link[line("Leeds", "Selby")] = seat, s.link[line("Selby", "Goole")] = seat; /* a presence, and a way to a market for coal */
    CHECK(legal(&s, wo_mv(WO_MV_LINK, l1, 0)), "a railway next to the network");
    play(&s, wo_mv(WO_MV_LINK, l1, 0));
    play(&s, wo_mv(WO_MV_CARD, WO_C_COAL, 0));
    CHECK(s.phase != WO_PH_NET2 || !legal(&s, wo_mv(WO_MV_LINK, l2, 0)), "no brewery anywhere: no second railway");
    wo_state t = ready(2, 6);
    seat = t.cur;
    t.era = 1, t.acts = 2;
    memset(t.link, -1, sizeof t.link);
    hand(&t, seat, cards, 2);
    t.p[seat].money = 50;
    t.link[line("Leeds", "Selby")] = seat, t.link[line("Selby", "Goole")] = seat;
    int br = space("Tadcaster", WO_BREW, true);
    t.slot_owner[br] = (int8_t)seat, t.slot_ind[br] = WO_BREW, t.slot_lvl[br] = 1, t.slot_res[br] = 2;
    int m0 = t.p[seat].money;
    play(&t, wo_mv(WO_MV_LINK, l1, 0));
    play(&t, wo_mv(WO_MV_CARD, WO_C_COAL, 0));
    CHECK(t.phase == WO_PH_NET2 && legal(&t, wo_mv(WO_MV_LINK, l2, 0)), "with a barrel of its own, a second railway");
    play(&t, wo_mv(WO_MV_LINK, l2, 0));
    CHECK(t.slot_res[br] == 1 && m0 - t.p[seat].money == 15 + 1 + 2, "two railways: 15, a coal each at 1 and 2 (paid %d), one barrel", m0 - t.p[seat].money);
    CONTROL(s.link[l2] < 0, "without beer the second railway was never laid");
    printf("ok   railways: coal each, a second one with a barrel\n");
  }

  /* 7. the era's end: links score their ends, flipped tiles score; canals and level 1 tiles go */
  {
    wo_state s = ready(2, 7);
    int seat = s.cur, other = 1 - seat;
    int mill = space("Todmorden", WO_MILL, true);
    s.slot_owner[mill] = (int8_t)seat, s.slot_ind[mill] = WO_MILL, s.slot_lvl[mill] = 1, s.slot_flip[mill] = 1; /* mill 2: 5 points, link 2 */
    int col = space("Halifax", WO_COAL, true);
    s.slot_owner[col] = (int8_t)other, s.slot_ind[col] = WO_COAL, s.slot_lvl[col] = 0, s.slot_flip[col] = 1; /* colliery 1: 1 point, link 2 */
    s.link[line("Todmorden", "Manchester")] = seat; /* 2 (mill) + 2 (market) */
    s.link[line("Halifax", "Todmorden")] = other;   /* 2 + 2 */
    CHECK(wo_link_score(&s, seat) == 4 && wo_link_score(&s, other) == 4, "links score the link value at both ends");
    /* end the era: empty every hand and the deck, and finish the round */
    memset(s.deck, 0, sizeof s.deck);
    for (int p = 0; p < 2; p++) memset(s.p[p].hand, 0, sizeof s.p[p].hand);
    s.p[seat].hand[WO_C_COAL] = 1;
    s.turn_i = 1, s.cur = s.order[1], seat = s.cur; /* the last turn of the round */
    s.p[seat].hand[WO_C_COAL] = 1;
    s.p[1 - seat].hand[WO_C_COAL] = 0;
    s.acts = 1;
    int vp0 = s.p[0].vp, vp1 = s.p[1].vp;
    int mill_owner = s.slot_owner[mill];
    play(&s, wo_mv(WO_MV_PASS, 0, 0));
    play(&s, wo_mv(WO_MV_CARD, WO_C_COAL, 0));
    CHECK(s.era == 1, "the era ends when every card is spent");
    CHECK(s.p[mill_owner].vp - (mill_owner ? vp1 : vp0) == 4 + 5 && s.p[1 - mill_owner].vp - (mill_owner ? vp0 : vp1) == 4 + 1, "canal scoring: links and flipped tiles");
    bool canals = false;
    for (int l = 0; l < WO_NLINE; l++) canals |= s.link[l] >= 0;
    CHECK(!canals && s.slot_owner[col] < 0 && s.slot_owner[mill] == mill_owner, "canals and level 1 tiles go, a level 2 tile stays");
    CHECK(s.phase == WO_PH_SETUP && wo_turn(&s) == BK_CHANCE, "new hands are dealt");
    cw_rng r;
    cw_rng_seed(&r, 1);
    bk_settle(&WO_RULES[2], &s, &r, NULL);
    CHECK(s.phase == WO_PH_ACT && s.acts == 2 && wo_hand_count(&s, 0) == 8 && wo_hand_count(&s, 1) == 8, "the railway era starts: eight cards, two actions");
    CHECK(invariant_error(&s) == NULL, "after the era change: %s", invariant_error(&s));
    wo_state c = s;
    c.slot_owner[col] = 0, c.slot_ind[col] = WO_COAL, c.slot_lvl[col] = 0, c.slot_flip[col] = 1;
    CONTROL(invariant_error(&c) != NULL, "a level 1 tile left into the railway era breaks the invariant");
    printf("ok   era scoring and the change of era\n");
  }

  /* 8. overbuilding: your own lower tile; a rival's colliery only with no coal left */
  {
    wo_state s = ready(2, 8);
    int seat = s.cur, other = 1 - seat;
    int col = space("Halifax", WO_COAL, true);
    s.slot_owner[col] = (int8_t)other, s.slot_ind[col] = WO_COAL, s.slot_lvl[col] = 0, s.slot_flip[col] = 1;
    s.p[seat].tiles[WO_COAL][0] = 0; /* developed: the next is colliery 2 */
    int cards[1] = { place("Halifax") };
    hand(&s, seat, cards, 1);
    CHECK(!legal(&s, wo_mv(WO_MV_BUILD, col, WO_COAL)), "a rival's colliery while the market still holds coal: refused");
    s.coal_mkt = 0;
    CHECK(legal(&s, wo_mv(WO_MV_BUILD, col, WO_COAL)), "with no coal anywhere a rival's colliery may be replaced");
    play(&s, wo_mv(WO_MV_BUILD, col, WO_COAL));
    CHECK(s.slot_owner[col] == seat && s.slot_lvl[col] == 1, "the new colliery stands there");
    wo_state c = ready(2, 8);
    int mill = space("Todmorden", WO_MILL, true);
    c.slot_owner[mill] = (int8_t)(1 - c.cur), c.slot_ind[mill] = WO_MILL, c.slot_lvl[mill] = 0;
    c.p[c.cur].tiles[WO_MILL][0] = 0;
    int c2[1] = { place("Todmorden") };
    hand(&c, c.cur, c2, 1);
    c.p[c.cur].money = 40;
    CONTROL(!legal(&c, wo_mv(WO_MV_BUILD, mill, WO_MILL)), "a rival's mill can never be replaced");
    printf("ok   overbuilding\n");
  }

  /* 9. scouting: three cards for a wild town and a wild industry; never with a wild in hand */
  {
    wo_state s = ready(3, 9);
    int seat = s.cur;
    int cards[4] = { WO_C_COAL, WO_C_IRON, WO_C_BREW, place("Leeds") };
    hand(&s, seat, cards, 4);
    play(&s, wo_mv(WO_MV_SCOUT, 0, 0));
    play(&s, wo_mv(WO_MV_CARD, WO_C_COAL, 0));
    play(&s, wo_mv(WO_MV_CARD, WO_C_IRON, 0));
    CHECK(s.phase == WO_PH_CARD, "a scout takes three cards");
    play(&s, wo_mv(WO_MV_CARD, WO_C_BREW, 0));
    CHECK(s.p[seat].hand[WO_C_WILDLOC] == 1 && s.p[seat].hand[WO_C_WILDIND] == 1 && wo_hand_count(&s, seat) == 3, "and gives the two wilds");
    wo_state c = ready(3, 9);
    int c2[4] = { WO_C_COAL, WO_C_IRON, WO_C_WILDIND, place("Leeds") };
    hand(&c, c.cur, c2, 4);
    CONTROL(!legal(&c, wo_mv(WO_MV_SCOUT, 0, 0)), "no scouting with a wild card in hand");
    printf("ok   scouting\n");
  }

  /* 10. whole games, random and by the heuristic, at 2..4 players: rounds per era, a legal winner, determinism */
  for (int players = 2; players <= 4; players++) {
    int ok = 0;
    for (int gi = 0; gi < games; gi++) {
      uint64_t h1, h2;
      int w1, w2, r1[2], r2[2];
      const char *err = NULL;
      bool good = play_random(players, 100 + gi, gi % 2, &h1, &w1, r1, &err);
      CHECK(good, "%d players game %d: %s", players, gi, err ? err : "?");
      if (!good) continue;
      CHECK(r1[0] == wo_rounds_for(players) && r1[1] == wo_rounds_for(players), "%d players: %d rounds each era (got %d, %d)", players, wo_rounds_for(players), r1[0], r1[1]);
      good = play_random(players, 100 + gi, gi % 2, &h2, &w2, r2, &err);
      CHECK(good && h1 == h2 && w1 == w2, "%d players game %d: not deterministic", players, gi);
      ok += good;
    }
    printf("ok   %d games at %d players: %d rounds an era, a legal winner, deterministic\n", ok, players, wo_rounds_for(players));
  }
  {
    uint64_t ha, hb;
    int wa, wb, ra[2], rb[2];
    const char *err = NULL;
    play_random(3, 7, true, &ha, &wa, ra, &err);
    play_random(3, 8, true, &hb, &wb, rb, &err);
    CONTROL(ha != hb, "two seeds give two different games");
  }

  /* 11. CPU games through the engine's search at every count and level, through the match */
  for (int players = 2; players <= 4; players++)
    for (int level = 0; level <= 2; level++) {
      wo_state s0;
      wo_setup(&s0, players);
      bk_match *m = bk_match_new(&WO_RULES[players], &s0, 9 + players * 3 + level);
      int steps = 0;
      while (!bk_match_over(m) && steps < 4000) {
        cw_search_options o;
        wo_cpu_options(level, players, &o);
        o.seed = bk_seed_mix(77, bk_match_hash(m));
        cw_search *se = cw_search_new(wo_cpu_rules(level, players), &o);
        bk_move mv;
        if (!cw_search_run(se, bk_match_state(m), &mv)) CW_FATAL("search refused");
        cw_search_free(se);
        CHECK(bk_match_play(m, mv), "%d players: the CPU's move was refused by the full rules", players);
        const char *e = invariant_error(bk_match_state(m));
        CHECK(e == NULL, "%d players CPU game: %s", players, e);
        if (e) break;
        steps++;
      }
      const wo_state *st = bk_match_state(m);
      tally_end(st);
      for (int i = 0; i < players; i++) {
        int parts[WO_SC_N], sum = 0;
        int vp = wo_score_parts(st, i, parts);
        for (int c = 0; c < WO_SC_N; c++) sum += parts[c];
        CHECK(sum == vp, "%d players level %d CPU game: seat %d's final count columns add up to %d, its points are %d", players, level, i, sum, vp);
      }
      int w = wo_winner(st);
      CHECK(bk_match_over(m) && w >= 0 && w < players, "%d players CPU game ends with a winner", players);
      printf("ok   CPU level %d game at %d players: %d decisions, winner seat %d (", level, players, steps, w);
      for (int i = 0; i < players; i++) printf("%s%d", i ? " " : "", st->p[i].vp);
      printf(" points)\n");
      bk_match_free(m);
    }

  /* 12. debt: money a seat cannot pay at a round's end, with no tiles to sell, costs a point each (never below none),
   * and the final count shows those points as their own column, so the columns add up to the total */
  for (int clamp = 0; clamp <= 1; clamp++) {
    wo_state s = ready(2, 12);
    int last = s.order[1], debtor = s.order[0];
    s.turn_i = 1, s.cur = last, s.acts = 1;
    int cards[2] = { WO_C_COAL, WO_C_IRON };
    hand(&s, last, cards, 2);
    s.era_link[0][debtor] = 4, s.era_vp[0][debtor] = clamp ? 4 : 12, s.p[debtor].vp = (int16_t)s.era_vp[0][debtor];
    s.p[debtor].money = 3, s.p[debtor].inc = 0; /* income level -10: 3 - 10 = 7 short */
    CHECK(wo_income_level(s.p[debtor].inc) == -10, "income step 0 is level -10");
    CHECK(invariant_error(&s) == NULL, "debt set up: %s", invariant_error(&s));
    play(&s, wo_mv(WO_MV_PASS, 0, 0));
    play(&s, wo_mv(WO_MV_CARD, WO_C_COAL, 0));
    cw_rng r;
    cw_rng_seed(&r, 12);
    bk_settle(&WO_RULES[2], &s, &r, NULL); /* the last seat draws back up; then the round ends */
    int want = clamp ? 0 : 5, lost = clamp ? 4 : 7;
    int parts[WO_SC_N], sum = 0;
    int vp = wo_score_parts(&s, debtor, parts);
    for (int c = 0; c < WO_SC_N; c++) sum += parts[c];
    CHECK(s.round == 2 && s.p[debtor].money == 0 && vp == want, "7 short with no tiles: %d points left (got %d, money %d, round %d)", want, vp, s.p[debtor].money, s.round);
    CHECK(parts[WO_SC_DEBT] == -lost && sum == vp, "the debt column shows %d and the columns add up (debt %d, sum %d, points %d)", -lost, parts[WO_SC_DEBT], sum, vp);
    CHECK(invariant_error(&s) == NULL, "after the debt: %s", invariant_error(&s));
    CONTROL(parts[WO_SC_CANAL_LINKS] + parts[WO_SC_CANAL_TILES] + parts[WO_SC_RAIL_LINKS] + parts[WO_SC_RAIL_TILES] != vp, "(%s) the four era columns alone do not add up to the points after a debt", clamp ? "points run out" : "some points left");
  }
  printf("ok   debt costs points, shown as its own column\n");
  /* every game above ends with columns that add up for every seat (the invariant, after every move); they must have
   * met market points and debts, or the check proved nothing */
  CHECK(seen_bonus > 0 && seen_debt > 0, "the whole games met market points (%d seats) and debts (%d seats)", seen_bonus, seen_debt);
  CONTROL(seen_era_only_off > 0, "in %d seats at a game's end the four era columns alone miss the points (market points %d, debts %d)", seen_era_only_off, seen_bonus, seen_debt);

  if (fails) { fprintf(stderr, "%d failures\n", fails); return 1; }
  printf("all worsted rules tests pass\n");
  return 0;
}
