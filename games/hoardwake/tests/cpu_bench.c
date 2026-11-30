/* Hoardwake CPU bench: CPUs of given levels play seeded games, the seats turned each game so no level keeps the first
 * seat; prints each level's wins, average points, escapes and knockouts, and the search time per decision.
 *
 *   hoardwake_cpu_bench <games> <levels, e.g. 0,2 or 1,1,2> [first seed (1000)]
 *
 * A level is 0 Easy, 1 Normal, 2 Hard, or r for a seat that plays at random (a control: it must lose). The search
 * runs on node budgets only, so a run is the same on every host. Exit 1 when a game breaks.
 * HW_TUNE=n0,m0,n1,m1,n2,m2 sets each level's nodes and mistake; HW_BENCH_MOVES=1 prints every move. */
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
  if (argc < 3) { fprintf(stderr, "usage: hoardwake_cpu_bench <games> <levels> [seed]\n"); return 2; }
  int games = atoi(argv[1]);
  int lv[4], n = 0;
  for (const char *p = argv[2]; *p && n < 4; p++) {
    if (*p == ',') continue;
    lv[n++] = *p == 'r' ? -1 : *p - '0';
  }
  uint64_t seed0 = argc > 3 ? strtoull(argv[3], NULL, 10) : 1000;
  if (n < 2) { fprintf(stderr, "two levels at least\n"); return 2; }
  if (getenv("HW_TUNE")) sscanf(getenv("HW_TUNE"), "%f,%f,%f,%f,%f,%f", &hw_tune[0], &hw_tune[1], &hw_tune[2], &hw_tune[3], &hw_tune[4], &hw_tune[5]);
  bk_game g, plan[3];
  hw_game(&g, n);
  for (int l = 0; l < 3; l++) hw_search_game(&plan[l], n, l);
  int wins[4] = { 0 }, seat_wins[4] = { 0 }, turns = 0, decisions = 0, pts[4] = { 0 }, esc[4] = { 0 }, ko[4] = { 0 }, deep[4] = { 0 };
  double think = 0;
  for (int k = 0; k < games; k++) {
    int seat_lv[4];
    for (int i = 0; i < n; i++) seat_lv[i] = lv[(i + k) % n];
    hw_state s;
    hw_init(&s, n);
    cw_rng chance, rnd;
    cw_rng_seed(&chance, bk_seed_mix(seed0 + (uint64_t)k, 0x5eed));
    cw_rng_seed(&rnd, bk_seed_mix(seed0 + (uint64_t)k, 0x7a7d));
    int guard = 0;
    while (!hw_terminal(&s, NULL)) {
      if (++guard > 40000) { fprintf(stderr, "game %d does not end\n", k); return 1; }
      if (hw_turn(&s, NULL) == BK_CHANCE) {
        bk_move last;
        bk_settle(&g, &s, &chance, &last);
        continue;
      }
      int who = hw_turn(&s, NULL);
      bk_move mv[BK_MAX_MOVES];
      int nm = hw_moves(&s, mv, BK_MAX_MOVES, NULL);
      if (nm <= 0) { fprintf(stderr, "game %d: no moves at phase %d\n", k, s.phase); return 1; }
      bk_move m;
      if (seat_lv[who] < 0) m = mv[cw_rng_int(&rnd, 0, nm - 1)];
      else {
        cw_search_options o;
        hw_cpu_options(seat_lv[who], bk_seed_mix(seed0 + (uint64_t)k, (uint64_t)decisions), &o);
        cw_search *sr = cw_search_new(&plan[seat_lv[who]], &o);
        double t0 = now_ms();
        if (!sr || !cw_search_run(sr, &s, &m)) { fprintf(stderr, "game %d: no search answer\n", k); return 1; }
        think += now_ms() - t0;
        cw_search_free(sr);
        decisions++;
      }
      if (!bk_is_legal(&g, &s, m)) { fprintf(stderr, "game %d: an illegal move\n", k); return 1; }
      if (getenv("HW_BENCH_MOVES")) {
        char lab[96];
        hw_label(&s, m, lab, sizeof lab, NULL);
        printf("t%d p%d room %d wounds %d sk %d sw %d bo %d: %s\n", s.turns, who, s.room[who], s.wounds[who], s.skill, s.sword, s.boot, lab);
      }
      hw_apply(&s, m, NULL);
    }
    if (s.winner < 0 || s.winner >= n) { fprintf(stderr, "game %d: no winner\n", k); return 1; }
    turns += s.turns;
    seat_wins[s.winner]++;
    wins[(s.winner + k) % n]++;
    for (int i = 0; i < n; i++) {
      int slot = (i + k) % n;
      pts[slot] += hw_score(&s, i);
      esc[slot] += s.status[i] == ST_ESCAPED;
      ko[slot] += s.status[i] == ST_OUT;
      deep[slot] += s.status[i] == ST_OUT && s.ko_deep[i];
    }
    if (getenv("HW_BENCH_TRACE")) {
      printf("game %d: winner seat %d (level %d), %d turns:", k, s.winner, seat_lv[s.winner], s.turns);
      for (int i = 0; i < n; i++) printf(" [%d pts, %s, %d wounds]", hw_score(&s, i), s.status[i] == ST_ESCAPED ? "out" : s.ko_deep[i] ? "lost deep" : "rescued", s.wounds[i]);
      printf("\n");
    }
  }
  printf("%d games, %d seats:", games, n);
  for (int i = 0; i < n; i++)
    printf(" slot %d level %c won %d (%.1f pts, %d escaped, %d out, %d lost deep);", i, lv[i] < 0 ? 'r' : '0' + lv[i], wins[i], (double)pts[i] / games, esc[i], ko[i], deep[i]);
  printf(" by seat");
  for (int i = 0; i < n; i++) printf(" %d", seat_wins[i]);
  printf("; %.1f turns avg; %.1f ms a decision\n", (double)turns / games, decisions ? think / decisions : 0);
  return 0;
}
