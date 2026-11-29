/* Cinder Run CPU bench: seeded CPU-against-CPU games between levels, the seats rotated every game so the first
 * seat's edge cancels out.
 *
 *   cinderrun_cpu_bench <games> <level seat 0> <level seat 1> [<level> <level>]   (0 Easy, 1 Normal, 2 Hard, 9 random)
 * LV<level>="depth,nodes,mistake" overrides a level; SEED=<n> the first game's seed.
 * Prints wins per level (a draw counts half to each tied level), rounds a game, points a game and the search time a
 * decision. Exit 1 when a game breaks (no legal winner, an illegal move). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "rules.h"

static double now_ms(void) {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return t.tv_sec * 1e3 + t.tv_nsec / 1e6;
}

int main(int argc, char **argv) {
  if (argc < 4) { fprintf(stderr, "usage: cinderrun_cpu_bench <games> <level> <level> [<level> <level>]\n"); return 2; }
  int games = atoi(argv[1]), players = argc - 2;
  if (players > 4) { fprintf(stderr, "at most 4 seats\n"); return 2; }
  int lv[4];
  for (int i = 0; i < players; i++) lv[i] = atoi(argv[2 + i]);
  uint64_t seed0 = getenv("SEED") ? strtoull(getenv("SEED"), NULL, 10) : 1000;
  const bk_game *g = cr_rules(players);
  double wins[10] = { 0 };
  int seats[10] = { 0 }, rounds = 0, decisions = 0, homes = 0, wrecks = 0, lost = 0, standing = 0;
  long points[10] = { 0 };
  double think = 0;
  long bumps[8] = { 0 }, dmg_self = 0, dmg_hit = 0, shots = 0, vents = 0;
  for (int k = 0; k < games; k++) {
    cr_state s;
    cr_setup(&s, players);
    cw_rng rng;
    cw_rng_seed(&rng, seed0 * 31 + (uint64_t)k);
    int seat_level[4];
    for (int i = 0; i < players; i++) seat_level[i] = lv[(i + k) % players], seats[seat_level[i]]++;
    while (!cr_over(&s)) {
      if (cr_turn(&s) == BK_CHANCE) { bk_settle(g, &s, &rng, NULL); continue; }
      int seat = cr_turn(&s);
      bk_move m = BK_MOVE_NONE;
      double t0 = now_ms();
      if (seat_level[seat] == 9) {
        bk_move mv[BK_MAX_MOVES];
        int n = g->moves(&s, mv, BK_MAX_MOVES, g->user);
        m = mv[cw_rng_u32(&rng) % (uint32_t)n];
      } else {
        cw_search_options o;
        cr_cpu_options(seat_level[seat], bk_seed_mix(seed0 + (uint64_t)k, cr_hash(&s)), &o);
        char key[8];
        snprintf(key, sizeof key, "LV%d", seat_level[seat]);
        if (getenv(key)) {
          char buf[64];
          snprintf(buf, sizeof buf, "%s", getenv(key));
          char *a = strtok(buf, ","), *b = strtok(NULL, ","), *c = strtok(NULL, ",");
          if (a && *a) o.max_depth = atoi(a);
          if (b && *b) o.max_nodes = atoll(b);
          if (c && *c) o.mistake = (float)atof(c);
        }
        cw_search *se = cw_search_new(g, &o);
        if (!cw_search_run(se, &s, &m)) { fprintf(stderr, "game %d: no move\n", k); return 1; }
        cw_search_free(se);
      }
      think += now_ms() - t0;
      decisions++;
      if (!bk_is_legal(g, &s, m)) { fprintf(stderr, "game %d: an illegal move\n", k); return 1; }
      int was = s.phase, ev = s.events;
      g->apply(&s, m, g->user);
      if (was == CR_P_PATH) bumps[s.drive.bump]++, dmg_self += s.drive.self_damage, dmg_hit += s.drive.hit_damage, vents += s.drive.event[s.drive.n - 1] == CR_E_VENT;
      if (was == CR_P_ATTACK && s.phase == CR_P_DAMAGE) shots++;
      (void)ev;
    }
    int w = cr_winner(&s);
    if (w < 0 || (w != CR_DRAW && w >= players)) { fprintf(stderr, "game %d: no legal winner (%d)\n", k, w); return 1; }
    if (w == CR_DRAW) {
      int best = -1000, n = 0;
      for (int t = 0; t < players; t++) best = s.points[t] > best ? s.points[t] : best;
      for (int t = 0; t < players; t++) n += s.points[t] == best;
      for (int t = 0; t < players; t++)
        if (s.points[t] == best) wins[seat_level[t]] += 1.0 / n;
    } else wins[seat_level[w]] += 1;
    for (int t = 0; t < players; t++) points[seat_level[t]] += s.points[t];
    for (int c = 0; c < players * CR_CARS_PER; c++) homes += s.car[c].state == CR_HOME, wrecks += s.car[c].state == CR_WRECKED, lost += s.car[c].state == CR_LOST;
    standing += s.last_standing >= 0;
    rounds += s.round;
  }
  printf("%d games, %d seats:", games, players);
  for (int l = 0; l < 10; l++)
    if (seats[l]) printf("  level %d: %.1f wins of %d seats (%.0f%%), %.1f points a seat", l, wins[l], seats[l], 100.0 * wins[l] / games, (double)points[l] / seats[l]);
  printf("\n  %.1f rounds a game; cars home %.1f, wrecked %.1f, lost %.1f a game; last crew standing in %d; %.2f ms a decision\n",
         (double)rounds / games, (double)homes / games, (double)wrecks / games, (double)lost / games, standing, think / decisions);
  printf("  bumps a game: ram %.1f swipe %.1f pinned %.1f shoved off %.1f crash %.1f edge %.1f stuck %.1f; damage self %.1f hit %.1f; shots %.1f\n", (double)bumps[1] / games, (double)bumps[2] / games, (double)bumps[3] / games, (double)bumps[4] / games, (double)bumps[5] / games, (double)bumps[6] / games, (double)bumps[7] / games, (double)dmg_self / games, (double)dmg_hit / games, (double)shots / games);
  (void)vents;
  return 0;
}
