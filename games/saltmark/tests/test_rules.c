/* Saltmark rules tests: headless, seeded. Exit 0 = all pass. Each check family has a control that must fail.
 *
 *   saltmark_test_rules [games-per-count]   */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "boardkit/bk_game.h"
#include "boardkit/bk_match.h"
#include "rules.h"

static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { fails++; fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } } while (0)
#define CONTROL(c, ...) do { if (c) { printf("CONTROL "); printf(__VA_ARGS__); printf(": caught\n"); } else { fails++; fprintf(stderr, "FAIL CONTROL not caught: "); fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } } while (0)

/* what must hold in every state; NULL when it does */
static const char *invariant_error(const sm_state *s) {
  for (int i = 0; i < s->players; i++) {
    const sm_player *p = &s->p[i];
    if (p->supply < 0 || p->reserve < 0) return "negative supply or reserve";
    int hand = (s->phase == SM_PH_DROP && i == s->cur) + (s->phase == SM_PH_BUMP && i == s->bumped ? s->bump_n : 0);
    if (p->supply + p->reserve + sm_traders_on_board(s, i) + sm_offices(s, i) + hand != SM_TRADERS) return "traders not conserved";
    for (int a = 0; a < SM_ABILITIES; a++)
      if (p->ab[a] < 0 || p->ab[a] >= sm_ab_levels(a)) return "an ability out of range";
    if (p->points < 0) return "negative points";
  }
  for (int k = 0; k < SM_NPOST; k++)
    if (s->post[k] >= s->players) return "a post held by no seat";
  for (int t = 0; t < SM_NTOWN; t++) {
    bool gap = false;
    for (int k = 0; k < SM_TOWNS[t].nslot; k++) {
      int o = s->slot[SM_TOWNS[t].slot0 + k];
      if (o >= s->players) return "an office held by no seat";
      if (o < 0) gap = true;
      else if (gap) return "an office square filled past an empty one";
    }
  }
  if (s->phase != SM_PH_OVER) {
    if (s->acts < 1 || s->acts > 5) return "actions out of range";
    if (s->phase == SM_PH_DROP && (s->lifted < 0 || s->post[s->lifted] >= 0)) return "a pick-up with no trader in hand";
    if (s->phase == SM_PH_BUMP && (s->bumped < 0 || s->bump_n < 1)) return "a push with nothing to set down";
  }
  return NULL;
}

/* one game: every move from the full list, picked at random (policy: by the heuristic half the time) */
static bool play_random(int players, uint64_t seed, bool policy, uint64_t *hash_out, int *winner, const char **err) {
  sm_state s;
  sm_setup(&s, players);
  const bk_game *g = &SM_RULES[players];
  cw_rng rng;
  cw_rng_seed(&rng, seed);
  bk_move mv[BK_MAX_MOVES];
  for (int step = 0; step < 20000; step++) {
    if (s.phase == SM_PH_OVER) break;
    int n = g->moves(&s, mv, BK_MAX_MOVES, NULL);
    if (n <= 0) { *err = "no moves at a live state"; return false; }
    int pick = cw_rng_int(&rng, 0, n - 1);
    if (policy && cw_rng_int(&rng, 0, 1)) {
      float bv = -1e30f;
      for (int i = 0; i < n; i++) { float v = sm_move_value(&s, mv[i]) + cw_rng_float(&rng); if (v > bv) bv = v, pick = i; }
    } else if (sm_mv_kind(mv[pick]) == SM_MV_END && n > 1 && cw_rng_int(&rng, 0, 9)) pick = 1 + cw_rng_int(&rng, 0, n - 2); /* rarely give turns away */
    g->apply(&s, mv[pick], NULL);
    const char *e = invariant_error(&s);
    if (e) { *err = e; return false; }
  }
  if (s.phase != SM_PH_OVER) { *err = "the game did not end"; return false; }
  *winner = sm_winner(&s);
  *hash_out = sm_hash(&s);
  if (*winner < 0 || *winner >= players) { *err = "no legal winner"; return false; }
  return true;
}

static sm_state fresh(int players) { sm_state s; sm_setup(&s, players); return s; }
static bool legal(const sm_state *s, bk_move m) { return bk_is_legal(&SM_RULES[s->players], s, m); }
static void play(sm_state *s, bk_move m) {
  if (!legal(s, m)) { char b[96]; sm_move_label(s, m, b, sizeof b, NULL); fprintf(stderr, "FAIL scripted move not legal: %s\n", b); exit(1); }
  SM_RULES[s->players].apply(s, m, NULL);
}

int main(int argc, char **argv) {
  int games = argc > 1 ? atoi(argv[1]) : 20;

  /* 1. setup */
  {
    sm_state s = fresh(4);
    CHECK(invariant_error(&s) == NULL, "setup invariant: %s", invariant_error(&s));
    CHECK(s.p[0].supply == 5 && s.p[3].supply == 8, "starting supplies 5..8");
    CHECK(sm_actions(&s, 0) == 2 && s.acts == 2, "two actions at first");
    printf("ok   setup\n");
    s.p[1].reserve++;
    CONTROL(invariant_error(&s) != NULL, "an extra trader breaks the count");
  }

  /* 2. place, claim, reward, control and points */
  {
    sm_state s = fresh(2);
    /* London - King's Lynn (route 1, two posts): seat 0 places both (one turn), seat 1 passes, seat 0 claims */
    int r = 1, p0 = SM_ROUTES[r].post0;
    play(&s, sm_mv(SM_MV_PLACE, p0));
    play(&s, sm_mv(SM_MV_PLACE, p0 + 1));
    CHECK(s.cur == 1, "two actions end the turn");
    play(&s, sm_mv(SM_MV_END, 0));
    CHECK(sm_route_claimable(&s, r, 0), "a route held whole can be claimed");
    play(&s, sm_mv(SM_MV_CLAIM, r));
    CHECK(s.phase == SM_PH_REWARD, "a claim asks for the reward");
    int town = SM_ROUTES[r].a;
    bk_move office = sm_mv(SM_MV_OFFICE, town);
    CHECK(legal(&s, office), "an office of rank 1 can be opened at rank 1");
    play(&s, office);
    CHECK(sm_town_controller(&s, town) == 0, "the new office controls the town");
    CHECK(s.p[0].points == 1, "the controlled end town scores 1 (got %d)", s.p[0].points);
    CHECK(s.post[p0] < 0 && s.post[p0 + 1] < 0, "the route empties");
    CHECK(s.p[0].reserve == SM_TRADERS - 5 + 1, "the other trader goes home");
    CHECK(invariant_error(&s) == NULL, "after a claim: %s", invariant_error(&s));
    printf("ok   place, claim, office, control\n");
    /* London's second square needs rank 2: not open to rank 1 */
    sm_state t = s;
    t.cur = 0, t.phase = SM_PH_REWARD, t.claim = 0; /* London - Bruges */
    bool rank_blocks = !legal(&t, sm_mv(SM_MV_OFFICE, SM_ROUTES[0].a));
    CHECK(rank_blocks, "a rank 2 square is closed to rank 1");
    t.p[0].ab[SM_AB_RANK] = 1;
    CONTROL(legal(&t, sm_mv(SM_MV_OFFICE, SM_ROUTES[0].a)), "rank 2 opens the square the rank check closed");
    /* a learnt ability */
    sm_state u = fresh(2);
    int rb = 4; /* Bruges - Cologne: both teach */
    for (int k = 0; k < SM_ROUTES[rb].npost; k++) u.post[SM_ROUTES[rb].post0 + k] = 0, u.p[0].supply--;
    play(&u, sm_mv(SM_MV_CLAIM, rb));
    play(&u, sm_mv(SM_MV_LEARN, SM_ROUTES[rb].a));
    CHECK(u.p[0].ab[SM_TOWNS[SM_ROUTES[rb].a].ability] == 1, "learning raises the ability");
    CHECK(invariant_error(&u) == NULL, "after learning: %s", invariant_error(&u));
    printf("ok   rank and abilities\n");
  }

  /* 3. a push: the pusher pays one more, the pushed player sets two traders next door */
  {
    sm_state s = fresh(2);
    int r = 9; /* Bremen - Lübeck */
    int post = SM_ROUTES[r].post0;
    play(&s, sm_mv(SM_MV_PLACE, post));
    play(&s, sm_mv(SM_MV_END, 0));
    int sup1 = s.p[1].supply, res1 = s.p[1].reserve, res0 = s.p[0].reserve, board0 = sm_traders_on_board(&s, 0);
    play(&s, sm_mv(SM_MV_PUSH, post));
    CHECK(s.p[1].supply == sup1 - 2 && s.p[1].reserve == res1 + 1, "a push costs two from the supply, one goes home");
    CHECK(s.phase == SM_PH_BUMP && sm_turn(&s) == 0 && s.bump_n == 2, "the pushed seat sets two traders");
    CHECK(s.p[0].reserve == res0 - 1, "the compensation comes from the reserve");
    bk_move mv[BK_MAX_MOVES];
    int n = SM_RULES[2].moves(&s, mv, BK_MAX_MOVES, NULL);
    bool all_next = n > 0;
    for (int i = 0; i < n; i++) {
      int q = SM_POST_ROUTE[sm_mv_a(mv[i])];
      const sm_route_def *a = &SM_ROUTES[q], *b = &SM_ROUTES[r];
      all_next = all_next && q != r && (a->a == b->a || a->a == b->b || a->b == b->a || a->b == b->b);
    }
    CHECK(all_next, "the pushed traders go to routes next to it");
    play(&s, mv[0]);
    n = SM_RULES[2].moves(&s, mv, BK_MAX_MOVES, NULL);
    play(&s, mv[0]);
    CHECK(sm_traders_on_board(&s, 0) == board0 + 1, "the pushed seat ends one trader up on the board");
    CHECK(sm_turn(&s) == 1 && s.acts == 1, "the pusher goes on with one action left");
    CHECK(invariant_error(&s) == NULL, "after a push: %s", invariant_error(&s));
    printf("ok   push and compensation\n");
    sm_state c = s;
    c.post[SM_ROUTES[0].post0] = 1; /* a trader from nowhere */
    CONTROL(invariant_error(&c) != NULL, "a trader appearing on a post breaks the count");
  }

  /* 4. moving */
  {
    sm_state s = fresh(2);
    int a = SM_ROUTES[0].post0, b = SM_ROUTES[2].post0;
    play(&s, sm_mv(SM_MV_PLACE, a));
    play(&s, sm_mv(SM_MV_LIFT, a));
    CHECK(s.phase == SM_PH_DROP, "a pick-up asks where");
    CHECK(!legal(&s, sm_mv(SM_MV_DROP, a)), "not back where it was");
    play(&s, sm_mv(SM_MV_DROP, b));
    CHECK(s.post[b] == 0 && s.post[a] < 0, "the trader moved");
    CHECK(s.phase == SM_PH_MOVEON, "another may move");
    play(&s, sm_mv(SM_MV_STOP, 0));
    CHECK(s.cur == 1, "the move was the second action");
    printf("ok   moving\n");
  }

  /* 5. whole games, random and by policy, at 2..4 players; determinism */
  {
    for (int players = 2; players <= 4; players++) {
      int ok = 0;
      for (int gi = 0; gi < games; gi++) {
        uint64_t h1, h2;
        int w1, w2;
        const char *err = NULL;
        bool good = play_random(players, 100 + gi, gi % 2, &h1, &w1, &err);
        CHECK(good, "%d players game %d: %s", players, gi, err ? err : "?");
        if (!good) continue;
        good = play_random(players, 100 + gi, gi % 2, &h2, &w2, &err);
        CHECK(good && h1 == h2 && w1 == w2, "%d players game %d: not deterministic", players, gi);
        ok += good;
      }
      printf("ok   %d random and policy games at %d players end with a legal winner, deterministic\n", ok, players);
    }
    uint64_t ha, hb;
    int wa, wb;
    const char *err = NULL;
    play_random(3, 7, true, &ha, &wa, &err);
    play_random(3, 8, true, &hb, &wb, &err);
    CONTROL(ha != hb, "two seeds give two different games");
  }

  /* 6. CPU games through the engine's search at every count (Easy, fast budget), through the match */
  {
    for (int players = 2; players <= 4; players++) {
      sm_state s0;
      sm_setup(&s0, players);
      const bk_game *g = &SM_CPU_RULES[players];
      bk_match *m = bk_match_new(&SM_RULES[players], &s0, 9 + players);
      int steps = 0;
      while (!bk_match_over(m) && steps < 4000) {
        cw_search_options o;
        sm_cpu_options(0, &o);
        o.max_nodes = 3000;
        o.seed = bk_seed_mix(77, bk_match_hash(m));
        cw_search *se = cw_search_new(g, &o);
        bk_move mv;
        if (!cw_search_run(se, bk_match_state(m), &mv)) CW_FATAL("search refused");
        cw_search_free(se);
        CHECK(bk_match_play(m, mv), "%d players: the CPU's move was refused by the full rules", players);
        const char *e = invariant_error(bk_match_state(m));
        CHECK(e == NULL, "%d players CPU game: %s", players, e);
        steps++;
      }
      const sm_state *st = bk_match_state(m);
      int w = sm_winner(st);
      CHECK(bk_match_over(m) && w >= 0 && w < players, "%d players CPU game ends with a winner", players);
      printf("ok   CPU game at %d players: %d decisions, round %d, winner seat %d with %d (", players, steps, st->round, w, sm_final_score(st, w));
      for (int i = 0; i < players; i++) printf("%s%d", i ? " " : "", sm_final_score(st, i));
      printf(")\n");
      bk_match_free(m);
    }
  }

  /* 7. the end: 20 points ends the game at the round's end, not before */
  {
    sm_state s = fresh(3);
    s.p[1].points = SM_WIN_POINTS;
    play(&s, sm_mv(SM_MV_END, 0));
    CHECK(s.phase != SM_PH_OVER, "the round plays out");
    play(&s, sm_mv(SM_MV_END, 0));
    play(&s, sm_mv(SM_MV_END, 0));
    CHECK(s.phase == SM_PH_OVER, "the game ends after the round");
    sm_state c = fresh(3);
    play(&c, sm_mv(SM_MV_END, 0)), play(&c, sm_mv(SM_MV_END, 0)), play(&c, sm_mv(SM_MV_END, 0));
    CONTROL(c.phase != SM_PH_OVER, "without 20 points the round does not end the game");
    printf("ok   the end\n");
  }

  if (fails) { fprintf(stderr, "%d failures\n", fails); return 1; }
  printf("all saltmark rules tests pass\n");
  return 0;
}
