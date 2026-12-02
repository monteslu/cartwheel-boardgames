/* Tideholm CPU levels against each other over seeded games, as the game runs them (th_cpu_options, the search
 * seeded per decision from the state hash). A mixed table: Easy, Normal and Hard (and a second Normal at four) on
 * every seat in turn, so no level keeps the first seat.
 *
 *   tideholm_cpu_bench <games> [players] [first-seed]
 * prints each level's wins and seats (and on a sea map how often a foreign island is settled; TH_SEA_ROOM_OLD=1 the
 * room-to-grow walk before 2026-12-02); TH_TUNE_LEVEL / TH_TUNE_NODES / TH_TUNE_DEPTH try other settings. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "boardkit/bk_game.h"
#include "boardkit/bk_match.h"
#include "rules.h"

static int MAP = TH_MAP_WILD; /* TH_MAP=<key> (classic, outer, cross, saltwaste, scattered) for another map */
static void tune(int level, cw_search_options *o) {
  const char *lv = getenv("TH_TUNE_LEVEL");
  if (!lv || atoi(lv) != level) return;
  const char *v;
  if ((v = getenv("TH_TUNE_NODES"))) o->max_nodes = atoll(v);
  if ((v = getenv("TH_TUNE_DEPTH"))) o->max_depth = atoi(v);
  if ((v = getenv("TH_TUNE_MISTAKE"))) o->mistake = (float)atof(v);
}

/* the newcomer test seat as the game plays it (game.c start_value): seat 1 takes the rules' favourite with the nudge
 * toward kinds not made yet (a trade: the composer's suggestion, a bank trade first), Easy CPUs elsewhere */
static int newcomer_sim(int games, int players, uint64_t seed0) {
  bool ever[TH_MV_KINDS] = { 0 };
  for (int gi = 0; gi < games; gi++) {
    th_state s0;
    uint64_t seed = seed0 + (uint64_t)gi;
    th_setup(&s0, players, seed, MAP);
    const bk_game *g = &TH_RULES[players];
    bk_match *m = bk_match_new(g, &s0, seed);
    bk_match_set_legal(m, th_legal, NULL);
    bool done[TH_MV_KINDS] = { 0 };
    int decisions = 0;
    while (!bk_match_over(m)) {
      int seat = bk_match_turn(m);
      const th_state *s = bk_match_state(m);
      bk_move mv[BK_MAX_MOVES], pick = BK_MOVE_NONE;
      int n = bk_match_moves(m, mv, BK_MAX_MOVES);
      if (seat == 0) {
        float bv = -1e30f;
        for (int i = 0; i < n; i++) {
          int k = th_mv_kind(mv[i]);
          float v = th_move_value(s, mv[i]) + th_newcomer_bonus(s, 0, mv[i], done);
          (void)k;
          if (v > bv) bv = v, pick = mv[i];
        }
        done[th_mv_kind(pick)] = true;
        decisions++;
      } else {
        cw_search_options o;
        th_cpu_options(0, &o);
        o.seed = bk_seed_mix(seed ^ (uint64_t)seat, bk_match_hash(m));
        cw_search *se = cw_search_new(g, &o);
        if (!cw_search_run(se, s, &pick)) CW_FATAL("bench: search refused");
        cw_search_free(se);
      }
      if (!bk_match_play(m, pick)) CW_FATAL("bench: refused");
    }
    const th_state *st = bk_match_state(m);
    printf("seed %llu: newcomer %d pts vs", (unsigned long long)seed, th_points(st, 0));
    for (int i = 1; i < players; i++) printf(" %d", th_points(st, i));
    printf(" in %d turns (%d newcomer decisions), missing:", st->turns, decisions);
    int missing = 0;
    for (int k = 1; k < TH_MV_KINDS; k++) {
      ever[k] |= done[k];
      if (!done[k] && th_kind_in_play(st, k)) printf(" %d", k), missing++;
    }
    printf(" (%d); since the first game missing:", missing);
    for (int k = 1; k < TH_MV_KINDS; k++)
      if (!ever[k] && th_kind_in_play(st, k)) printf(" %d", k);
    printf("\n");
    bk_match_free(m);
  }
  return 0;
}

int main(int argc, char **argv) {
  const char *mv = getenv("TH_MAP");
  for (int m = 0; mv && m < TH_MAPS; m++)
    if (!strcmp(mv, TH_MAP_DEFS[m].key)) MAP = m;
  if (getenv("TH_SEA_ROOM_OLD")) th_sea_room_setup_rule = true; /* the walk before 2026-12-02 */
  if (argc > 1 && !strcmp(argv[1], "newcomer"))
    return newcomer_sim(argc > 2 ? atoi(argv[2]) : 6, argc > 3 ? atoi(argv[3]) : 3, argc > 4 ? strtoull(argv[4], NULL, 10) : 24);
  int games = argc > 1 ? atoi(argv[1]) : 12, players = argc > 2 ? atoi(argv[2]) : 3;
  uint64_t seed0 = argc > 3 ? strtoull(argv[3], NULL, 10) : 9000;
  static const int LV[4] = { 0, 1, 2, 1 };
  int wins[3] = { 0 }, seats[3] = { 0 };
  double pts[3] = { 0 }, turns = 0, offers = 0, accepted = 0, ships = 0, sails = 0, pirates = 0, bonus = 0;
  int settlers[3] = { 0 }, games_settled = 0; /* seats (by level) with a hamlet on an island foreign to them; games with one */
  int tmin = 1 << 30, tmax = 0;
  clock_t t0 = clock();
  int64_t decisions = 0;
  for (int gi = 0; gi < games; gi++) {
    int lv[4];
    for (int i = 0; i < players; i++) lv[i] = LV[(i + gi) % players];
    th_state s0;
    uint64_t seed = seed0 + (uint64_t)gi;
    th_setup(&s0, players, seed, MAP);
    const bk_game *g = &TH_RULES[players];
    bk_match *m = bk_match_new(g, &s0, seed);
    bk_match_set_legal(m, th_legal, NULL);
    while (!bk_match_over(m)) {
      const th_state *s = bk_match_state(m);
      int seat = bk_match_turn(m);
      cw_search_options o;
      th_cpu_options(lv[seat], &o);
      tune(lv[seat], &o);
      o.seed = bk_seed_mix(0x7ab1eu ^ (uint64_t)seat ^ (uint64_t)gi << 8, bk_match_hash(m));
      cw_search *se = cw_search_new(g, &o);
      bk_move mv;
      if (!cw_search_run(se, s, &mv)) CW_FATAL("bench: search refused");
      cw_search_free(se);
      if (th_mv_kind(mv) == TH_MV_OFFER) offers++;
      if (th_mv_kind(mv) == TH_MV_ACCEPT) accepted++;
      ships += th_mv_kind(mv) == TH_MV_SHIP, sails += th_mv_kind(mv) == TH_MV_SAIL, pirates += th_mv_kind(mv) == TH_MV_PIRATE;
      decisions++;
      if (!bk_match_play(m, mv)) CW_FATAL("bench: refused");
    }
    const th_state *st = bk_match_state(m);
    int w = st->winner;
    wins[lv[w]]++;
    turns += st->turns;
    if (st->turns < tmin) tmin = st->turns;
    if (st->turns > tmax) tmax = st->turns;
    bool any = false;
    for (int i = 0; i < players; i++) {
      bonus += st->p[i].bonus;
      if (st->p[i].isles) settlers[lv[i]]++, any = true;
    }
    games_settled += any;
    if (st->phase != TH_PH_OVER || th_points(st, w) < th_win(st)) CW_FATAL("bench: game %d ended without a legal winner", gi);
    for (int i = 0; i < players; i++) seats[lv[i]]++, pts[lv[i]] += th_points(st, i);
    fprintf(stderr, "game %d: winner seat %d (level %d) after %d turns;", gi, w, lv[w], st->turns);
    for (int i = 0; i < players; i++)
      fprintf(stderr, " [L%d %dpts h%d t%d ships %d paths %d bonus %d]", lv[i], th_points(st, i), TH_HAMLETS - st->p[i].hamlets_left, TH_TOWNS - st->p[i].towns_left,
              (th_sea_map(st) ? TH_SHIPS : 0) - st->p[i].ships_left, TH_PATHS - st->p[i].paths_left, st->p[i].bonus);
    fprintf(stderr, "\n");
    bk_match_free(m);
  }
  double secs = (double)(clock() - t0) / CLOCKS_PER_SEC;
  static const char *const NAME[3] = { "Easy", "Normal", "Hard" };
  printf("%s, %d games, %d players: ", TH_MAP_DEFS[MAP].name, games, players);
  for (int l = 0; l < 3; l++)
    printf("%s %d wins of %d seats (%.1f pts)%s", NAME[l], wins[l], seats[l], seats[l] ? pts[l] / seats[l] : 0, l < 2 ? ", " : "");
  printf("; %.1f turns a game (%d to %d; a turn is one seat's), %.1f offers and %.1f accepted a game, %.1f ships built, %.1f sails, %.1f pirate moves and %.1f island bonus points a game, %.2f ms a decision\n",
         turns / games, tmin, tmax, offers / games, accepted / games, ships / games, sails / games, pirates / games, bonus / games,
         1000.0 * secs / (double)(decisions ? decisions : 1));
  if (TH_MAP_DEFS[MAP].sea)
    printf("ISLES %s: a foreign island settled in %d of %d games; seats that settled one: Easy %d of %d, Normal %d of %d, Hard %d of %d\n",
           TH_MAP_DEFS[MAP].name, games_settled, games, settlers[0], seats[0], settlers[1], seats[1], settlers[2], seats[2]);
  return 0;
}
