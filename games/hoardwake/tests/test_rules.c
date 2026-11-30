/* Hoardwake rules tests: headless, seeded. Exit 0 = all pass. Each part has a control that must fail. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "boardkit/bk_game.h"
#include "rules.h"

static int fails = 0, controls = 0;
#define CONTROL(c, ...) do { if (c) { controls++; printf("CONTROL "); printf(__VA_ARGS__); printf(": caught\n"); } else { fails++; fprintf(stderr, "FAIL CONTROL not caught: "); fprintf(stderr, __VA_ARGS__); fputc(10, stderr); } } while (0)
#define CHECK(c, ...) do { if (!(c)) { fails++; fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } } while (0)
#define OK(...) do { printf("ok   "); printf(__VA_ARGS__); printf("\n"); } while (0)

static bk_game G;

static bool has_move(const hw_state *s, bk_move m) {
  bk_move mv[BK_MAX_MOVES];
  int n = hw_moves(s, mv, BK_MAX_MOVES, NULL);
  for (int i = 0; i < n; i++)
    if (mv[i] == m) return true;
  return false;
}
static int count_kind(const hw_state *s, int kind) {
  bk_move mv[BK_MAX_MOVES];
  int n = hw_moves(s, mv, BK_MAX_MOVES, NULL), c = 0;
  for (int i = 0; i < n; i++) c += bk_move_field(mv[i], 0) == kind;
  return c;
}
static bk_move mk(int k, int a, int b) { return bk_move_pack(k, a, b, 0, 0, 0, 0, 0); }

/* resolve chance with a seeded rng */
static void settle(hw_state *s, uint64_t seed) {
  cw_rng r;
  cw_rng_seed(&r, seed);
  bk_settle(&G, s, &r, NULL);
}
/* resolve the pending chance with one chosen outcome */
static bool force(hw_state *s, bk_move outcome) {
  bk_move out[BK_MAX_MOVES];
  uint32_t w[BK_MAX_MOVES];
  int n = hw_outcomes(s, out, w, BK_MAX_MOVES, NULL);
  for (int i = 0; i < n; i++)
    if (out[i] == outcome) { hw_apply(s, outcome, NULL); return true; }
  return false;
}

/* a 2-player game at the first player's turn, then a clean slate: no hand, nothing in play, empty pools */
static void fresh(hw_state *s, int players) {
  hw_game(&G, players);
  hw_init(s, players);
  settle(s, 77);
  for (int p = 0; p < players; p++)
    for (int z = 0; z < HW_NZONES; z++) memset(s->zone[p][z], 0, sizeof s->zone[p][z]);
  s->skill = s->sword = s->boot = s->rune = s->hush = s->trash_left = s->stopped = s->heroes = s->leaders = 0;
  for (int p = 0; p < players; p++) s->supply[p] = (uint8_t)(s->supply[p] + s->pile[p]), s->pile[p] = 0;
  s->phase = PH_ACT;
  s->cur = 0;
  memset(s->played, 0, sizeof s->played);
}
/* player 0 starts a turn holding exactly the cards listed (and a deck of `deck` Pilfers) */
static void hand_of(hw_state *s, const int *cards, int n, int deck) {
  memset(s->zone[0][Z_HAND], 0, sizeof s->zone[0][Z_HAND]);
  for (int i = 0; i < n; i++) s->zone[0][Z_HAND][cards[i]]++;
  s->zone[0][Z_DECK][C_PILFER] = (uint8_t)deck;
  hw_begin_turn(s, 0);
}

/* ── setup ───────────────────────────────────────────────────────────── */

static void test_setup(void) {
  for (int np = 2; np <= 4; np++) {
    hw_state s;
    hw_game(&G, np);
    hw_init(&s, np);
    CHECK(hw_turn(&s, NULL) == BK_CHANCE && s.phase == PH_REFILL, "the opening row is chance");
    settle(&s, 3);
    int row = 0;
    for (int i = 0; i < HW_ROW; i++) row += s.row[i] >= 0;
    CHECK(row == HW_ROW, "the row is full (%d)", row);
    CHECK(s.phase == PH_ACT && s.cur == 0 && s.first_turn_done, "player 1 to act (phase %d)", s.phase);
    for (int p = 0; p < np; p++) {
      CHECK(hw_owned(&s, p) == 10, "ten starting cards (%d)", hw_owned(&s, p));
      CHECK(s.room[p] == HW_OUTSIDE && s.status[p] == ST_IN && s.wounds[p] == 0, "every burglar outside the gate");
      if (p > 0) CHECK(hw_count(&s, p, Z_HAND) == HW_HAND, "the next hands lie open (%d)", hw_count(&s, p, Z_HAND));
    }
    CHECK(hw_count(&s, 0, Z_PLAY) == HW_HAND && hw_count(&s, 0, Z_HAND) == 0, "the first hand was played for the first player");
    CHECK(s.pile[0] >= 3 && s.pile[1] >= 2, "the early seats start with noise in the pile (%d %d)", s.pile[0], s.pile[1]);
    CHECK(hw_rage_value(&s) == (np == 2 ? 3 : 2), "the dragon's anger by player count (%d)", hw_rage_value(&s));
    CHECK(s.bag_dragon == HW_DRAGON_CUBES, "the dragon's own cubes in the bag");
  }
  hw_state a;
  hw_game(&G, 2);
  hw_init(&a, 2);
  settle(&a, 3);
  CONTROL(a.pile[1] < a.pile[0], "the second seat starts quieter than the first");
  OK("setup: 2 to 4 players, open next hands, opening noise, the dragon's anger");
}

/* ── every card ──────────────────────────────────────────────────────── */

/* a card's play: the pools it gives, when played alone */
static void test_card_effects(void) {
  int tested = 0;
  for (int t = 0; t < HW_NCARDS; t++) {
    const hw_card *c = &HW_CARD[t];
    if (c->kind == K_MONSTER || c->kind == K_DEVICE) continue;
    hw_state s;
    fresh(&s, 2);
    s.wounds[0] = 3, s.supply[0] = (uint8_t)(s.supply[0] - 3);
    int pile0 = s.pile[0];
    int deck = 4;
    hand_of(&s, &t, 1, deck);
    int drawn = 0;
    while (s.phase == PH_DRAW) { CHECK(force(&s, mk(M_DRAW, C_PILFER, 0)), "%s: a draw of a Pilfer", c->name); drawn++; }
    CHECK(drawn == c->draw, "%s draws %d (drew %d)", c->name, c->draw, drawn);
    int want_skill = c->skill + drawn; /* each drawn Pilfer is played: 1 skill */
    CHECK(s.skill == want_skill, "%s: skill %d, want %d", c->name, s.skill, want_skill);
    CHECK(s.sword == c->sword, "%s: swords %d, want %d", c->name, s.sword, c->sword);
    CHECK(s.boot == c->boot, "%s: boots %d, want %d", c->name, s.boot, c->boot);
    CHECK(s.rune == c->rune, "%s: rune steps %d, want %d", c->name, s.rune, c->rune);
    CHECK(s.gold[0] == c->gold, "%s: gold %d, want %d", c->name, s.gold[0], c->gold);
    CHECK(s.wounds[0] == 3 - c->heal, "%s: wounds %d, want %d", c->name, s.wounds[0], 3 - c->heal);
    int want_pile = c->noise > 0 ? pile0 + c->noise : pile0;
    CHECK(s.pile[0] == want_pile, "%s: noise pile %d, want %d", c->name, s.pile[0], want_pile);
    if (c->noise < 0) CHECK(s.hush == -c->noise, "%s: hush %d, want %d", c->name, s.hush, -c->noise);
    if (c->trash) CHECK(s.phase == PH_TRASH && s.trash_left == c->trash, "%s: a removal is offered (phase %d)", c->name, s.phase);
    else CHECK(s.phase == PH_ACT, "%s: free to act (phase %d)", c->name, s.phase);
    CHECK(hw_card_pts(&s, 0) == c->pts, "%s: worth %d (counted %d)", c->name, c->pts, hw_card_pts(&s, 0));
    tested++;
  }
  /* the control: a card counted with another's numbers is seen */
  hw_state s;
  fresh(&s, 2);
  int t = C_BRAWLER;
  hand_of(&s, &t, 1, 0);
  CONTROL(s.sword != HW_CARD[C_TORCH].sword, "a Brawler read as a Torchbearer would be seen");
  OK("every card's play: %d cards give their skill, swords, boots, rune steps, gold, healing, noise, draws, removals and points", tested);
}

static void test_ringleader(void) {
  hw_state s;
  fresh(&s, 2);
  int cards[4] = { C_RINGLEADER, C_TORCH, C_SAGE, C_LOCKPICK };
  hand_of(&s, cards, 4, 2);
  while (s.phase == PH_DRAW) force(&s, mk(M_DRAW, C_PILFER, 0));
  /* Ringleader 1 + one per other hero (Torchbearer, Sage) = 3; Torchbearer 1, Sage 2 (+ a Pilfer drawn 1), Lockpick 2 */
  CHECK(s.skill == 3 + 1 + 2 + 1 + 2, "Ringleader with two heroes: skill %d, want 9", s.skill);
  hw_state c;
  fresh(&c, 2);
  int alone[1] = { C_RINGLEADER };
  hand_of(&c, alone, 1, 0);
  CHECK(c.skill == 1, "Ringleader alone: skill %d", c.skill);
  CONTROL(s.skill != c.skill + 3 + 2, "the heroes' bonus missing would be seen");
  OK("Ringleader: one more skill for each other hero played that turn, drawn ones too");
}

static void test_devices(void) {
  /* each device: paid with skill, its effect now, the card gone from the row */
  hw_state s;
  fresh(&s, 3);
  s.row[0] = C_GONG, s.row[1] = C_RUNEDOOR, s.row[2] = C_POOL, s.row[3] = C_FONT;
  s.skill = 20;
  s.wounds[0] = 4;
  s.zone[0][Z_DECK][C_TIPTOE] = 2;
  int p1 = s.pile[1], p2 = s.pile[2];
  CHECK(has_move(&s, mk(M_DEVICE, 0, 0)), "the gong offered");
  hw_apply(&s, mk(M_DEVICE, 0, 0), NULL);
  CHECK(s.pile[1] == p1 + 2 && s.pile[2] == p2 + 2 && s.pile[0] == 0, "Alarm Gong: every rival makes 2 noise (%d %d, mine %d)", s.pile[1], s.pile[2], s.pile[0]);
  CHECK(s.skill == 18 && s.row[0] < 0, "the gong paid and gone");
  hw_apply(&s, mk(M_DEVICE, 1, 0), NULL);
  CHECK(s.rune == 1, "Rune Door: a rune step (%d)", s.rune);
  hw_apply(&s, mk(M_DEVICE, 2, 0), NULL);
  CHECK(s.phase == PH_DRAW && s.draw_left == 2, "Scrying Pool: two draws");
  force(&s, mk(M_DRAW, C_TIPTOE, 0)), force(&s, mk(M_DRAW, C_TIPTOE, 0));
  CHECK(s.boot == 2 && s.phase == PH_ACT, "the drawn cards are played at once (boots %d)", s.boot);
  hw_apply(&s, mk(M_DEVICE, 3, 0), NULL);
  CHECK(s.wounds[0] == 2, "Healing Font heals 2 (%d)", s.wounds[0]);
  CHECK(hw_owned(&s, 0) == 2, "devices never join the deck (%d)", hw_owned(&s, 0));
  hw_state c;
  fresh(&c, 2);
  c.row[0] = C_FONT, c.skill = 2;
  CONTROL(!has_move(&c, mk(M_DEVICE, 0, 0)), "a device beyond the skill in hand is refused");
  OK("devices: Alarm Gong, Rune Door, Scrying Pool, Healing Font");
}

static void test_monsters(void) {
  for (int t = C_BAT; t <= C_WRAITH; t++) {
    const hw_card *c = &HW_CARD[t];
    hw_state s;
    fresh(&s, 2);
    s.row[0] = (int8_t)t, s.sword = c->cost, s.wounds[0] = 2;
    s.zone[0][Z_DECK][C_PILFER] = 3;
    CHECK(has_move(&s, mk(M_FIGHT, 0, 0)), "%s can be fought with %d swords", c->name, c->cost);
    s.sword = (int16_t)(c->cost - 1);
    CHECK(!has_move(&s, mk(M_FIGHT, 0, 0)), "%s needs %d swords", c->name, c->cost);
    s.sword = c->cost;
    hw_apply(&s, mk(M_FIGHT, 0, 0), NULL);
    while (s.phase == PH_DRAW) force(&s, mk(M_DRAW, C_PILFER, 0));
    CHECK(s.sword == 0 && s.row[0] < 0, "%s: swords spent, gone from the row", c->name);
    CHECK(s.gold[0] == c->gold, "%s: %d gold (got %d)", c->name, c->gold, s.gold[0]);
    CHECK(s.wounds[0] == 2 - c->heal, "%s: heals %d", c->name, c->heal);
    CHECK(s.skill == c->draw, "%s: draws %d (played skill %d)", c->name, c->draw, s.skill);
    CHECK(hw_owned(&s, 0) == 3, "%s never joins the deck", c->name);
  }
  hw_state s;
  fresh(&s, 2);
  s.sword = 2;
  CHECK(has_move(&s, mk(M_RAT, 0, 0)), "the Cave Rat is always there");
  hw_apply(&s, mk(M_RAT, 0, 0), NULL);
  CHECK(s.gold[0] == 1 && has_move(&s, mk(M_END, 0, 0)), "the rat: 1 gold");
  s.sword = 2;
  CHECK(has_move(&s, mk(M_RAT, 0, 0)), "the rat again, the same turn");
  s.sword = 1;
  CONTROL(!has_move(&s, mk(M_RAT, 0, 0)), "one sword cannot beat the rat");
  OK("monsters: each one's sword cost and reward (gold, healing, draws); the Cave Rat");
}

static void test_buying(void) {
  hw_state s;
  fresh(&s, 2);
  for (int i = 0; i < HW_ROW; i++) s.row[i] = -1;
  s.row[0] = C_SAGE, s.row[1] = C_SAGE, s.row[2] = C_IDOL;
  s.skill = 11;
  CHECK(count_kind(&s, M_BUY) == 2, "two Sages show one buy, the Idol another (%d)", count_kind(&s, M_BUY));
  hw_apply(&s, mk(M_BUY, 0, 0), NULL);
  CHECK(s.zone[0][Z_DISC][C_SAGE] == 1 && s.skill == 6 && s.row[0] < 0 && s.row[1] == C_SAGE, "the Sage to the discards, skill spent");
  hw_apply(&s, mk(M_BUY, 2, 0), NULL);
  CHECK(s.pile[0] == 2 && s.skill == 0, "the Gilded Idol makes 2 noise when bought (%d)", s.pile[0]);
  s.skill = 10;
  int st = s.stock[0];
  hw_apply(&s, mk(M_RESERVE, C_SELLSWORD, 0), NULL);
  hw_apply(&s, mk(M_RESERVE, C_PATHFINDER, 0), NULL);
  CHECK(s.stock[0] == st - 1 && s.zone[0][Z_DISC][C_SELLSWORD] == 1 && s.zone[0][Z_DISC][C_PATHFINDER] == 1 && s.skill == 5, "the reserve sells");
  CONTROL(!has_move(&s, mk(M_RESERVE, C_LEDGER, 0)), "5 skill cannot buy a 7");
  s.skill = 7;
  hw_apply(&s, mk(M_RESERVE, C_LEDGER, 0), NULL);
  CHECK(hw_card_pts(&s, 0) == 7 + 4, "the Old Ledger is worth 7 (card points %d)", hw_card_pts(&s, 0));
  OK("buying: the row, the reserve, as many as the skill allows, the noise of the Idol");
}

/* ── the warren ──────────────────────────────────────────────────────── */

static int edge_of(int a, int b) {
  for (int e = 0; e < HW_NEDGES; e++)
    if ((HW_EDGE[e].a == a && HW_EDGE[e].b == b) || (HW_EDGE[e].a == b && HW_EDGE[e].b == a)) return e;
  return -1;
}

static void test_tunnels(void) {
  hw_state s;
  fresh(&s, 2);
  /* every tunnel joins two rooms, both ways reachable from the outside */
  for (int r = 0; r < HW_ROOMS; r++) CHECK(hw_room_distance(HW_OUTSIDE, r, true) < 60 && hw_exit_cost(r, true) < 60, "room %d reachable and leavable", r);
  int e = edge_of(HW_OUTSIDE, 0);
  CHECK(!has_move(&s, mk(M_GO, e, 0)), "no boots, no walking");
  s.boot = 1;
  CHECK(has_move(&s, mk(M_GO, e, 0)), "a boot walks into the Gate Hall");
  hw_apply(&s, mk(M_GO, e, 0), NULL);
  CHECK(s.room[0] == 0 && s.boot == 0, "in the Gate Hall");
  /* a two-boot tunnel */
  s.room[0] = 2;
  int e23 = edge_of(2, 3);
  s.boot = 1;
  CHECK(!has_move(&s, mk(M_GO, e23, 3)), "one boot is not two");
  s.boot = 2;
  CHECK(has_move(&s, mk(M_GO, e23, 3)), "two boots cross");
  /* fangs: a sword each, else a wound each */
  s.room[0] = 14, s.boot = 1, s.sword = 1;
  int e1419 = edge_of(14, 19);
  int sup = s.supply[0];
  hw_apply(&s, mk(M_GO, e1419, 19), NULL);
  CHECK(s.wounds[0] == 1 && s.sword == 0 && s.supply[0] == sup - 1, "two fangs, one sword: one wound (%d)", s.wounds[0]);
  CHECK(s.stopped, "the Glimmer Cave is a crystal cave: walking stops");
  s.boot = 3;
  CHECK(count_kind(&s, M_GO) == 0, "no walking out of a crystal cave");
  s.rune = 1;
  CHECK(count_kind(&s, M_RUNE) > 0, "a rune step still leaves it");
  /* locks */
  hw_state l;
  fresh(&l, 2);
  l.room[0] = 9, l.boot = 3;
  int e910 = edge_of(9, 10);
  CHECK(!has_move(&l, mk(M_GO, e910, 10)), "a locked tunnel needs a key");
  l.keys[0] = 1;
  CHECK(has_move(&l, mk(M_GO, e910, 10)), "with a key it opens");
  /* one way */
  l.room[0] = 13, l.boot = 3;
  int e813 = edge_of(8, 13);
  CHECK(!has_move(&l, mk(M_GO, e813, 8)) && !has_move(&l, mk(M_RUNE, e813, 8)), "the one-way tunnel cannot be walked back");
  l.room[0] = 8, l.stopped = 0;
  CHECK(has_move(&l, mk(M_GO, e813, 13)), "it goes down");
  /* rune step past fangs and footprints, but not a lock */
  hw_state r;
  fresh(&r, 2);
  r.room[0] = 22, r.rune = 1;
  int e2226 = edge_of(22, 26), e2223 = edge_of(22, 23);
  CHECK(has_move(&r, mk(M_RUNE, e2226, 26)), "a rune step past two boots and two fangs");
  r.boot = 1;
  CHECK(has_move(&r, mk(M_GO, e2223, 23)) == (r.sword >= 1), "a walk costs no wound when the swords pay");
  r.sword = 0;
  CHECK(has_move(&r, mk(M_RUNE, e2223, 23)) && !has_move(&r, mk(M_GO, e2223, 23)), "with a wound ahead and a rune step, the step is offered");
  hw_apply(&r, mk(M_RUNE, e2226, 26), NULL);
  CHECK(r.room[0] == 26 && r.wounds[0] == 0 && r.rune == 0, "the rune step: no wound");
  int e2326 = edge_of(23, 26);
  r.rune = 1;
  CHECK(!has_move(&r, mk(M_RUNE, e2326, 23)), "a rune step does not open a lock");
  CONTROL(!has_move(&l, mk(M_GO, e813, 8)), "walking up a one-way tunnel is refused");
  OK("tunnels: boots, two-boot tunnels, fangs and swords, locks and keys, one way, crystal caves, rune steps");
}

static void test_treasure_and_escape(void) {
  hw_state s;
  fresh(&s, 2);
  s.room[0] = 3;
  int rage = s.rage;
  CHECK(has_move(&s, mk(M_TAKE, 3, 0)), "take the treasure in the room");
  hw_apply(&s, mk(M_TAKE, 3, 0), NULL);
  CHECK(s.carry[0][0] == 3 && !s.treasure[3] && s.rage == rage + 1, "carried; the dragon angrier");
  s.room[0] = 9;
  CHECK(!has_move(&s, mk(M_TAKE, 9, 0)), "one treasure without a satchel");
  s.satchels[0] = 1;
  CHECK(has_move(&s, mk(M_TAKE, 9, 0)), "a satchel carries a second");
  /* leaving */
  hw_state o;
  fresh(&o, 3);
  o.room[0] = 0, o.boot = 1;
  int e = edge_of(HW_OUTSIDE, 0);
  CHECK(!has_move(&o, mk(M_GO, e, HW_OUTSIDE)), "no leaving without a treasure");
  o.carry[0][0] = 3;
  hw_apply(&o, mk(M_GO, e, HW_OUTSIDE), NULL);
  CHECK(o.status[0] == ST_ESCAPED && o.cd_holder == 0 && o.cur == 1, "out: safe, the countdown holder, the turn passes");
  settle(&o, 9);
  CHECK(o.cur == 1 && o.phase == PH_ACT, "the next burglar plays");
  CHECK(hw_score(&o, 0) == 5 + HW_ESCAPE_BONUS + o.gold[0], "the treasure and the escape bonus (%d)", hw_score(&o, 0));
  CONTROL(hw_score(&o, 0) != 5 + o.gold[0], "an escape without its bonus would be seen");
  OK("treasures: take, the dragon's anger, satchels; escaping with the bonus starts the countdown");
}

static void test_countdown(void) {
  hw_state s;
  fresh(&s, 2);
  s.status[1] = ST_ESCAPED, s.room[1] = HW_OUTSIDE, s.cd_holder = 1;
  s.room[0] = 22;
  for (int tick = 1; tick <= 4; tick++) {
    s.zone[0][Z_HAND][C_PILFER] = 0;
    hw_apply(&s, mk(M_END, 0, 0), NULL);
    /* fill the row, then the draws, then the holder's tick: a wake of rage + danger + tick cubes */
    int guard = 0;
    while (hw_turn(&s, NULL) == BK_CHANCE && s.phase != PH_WAKE && guard++ < 50) settle(&s, 100 + tick), guard += 0;
    if (tick < 4) {
      CHECK(s.cd_step == tick || s.phase == PH_OVER, "the countdown ticks (%d)", s.cd_step);
      if (s.phase == PH_WAKE) CHECK(s.wake_left == hw_wake_size(&s, tick), "tick %d wakes the dragon with %d more", tick, tick);
      /* the dragon draws only its own cubes here */
      for (int p = 0; p < 2; p++) s.bag[p] = 0;
      settle(&s, 5);
      CHECK(s.phase == PH_ACT && s.cur == 0, "back to the burglar inside (phase %d)", s.phase);
    }
  }
  CHECK(s.phase == PH_OVER && s.status[0] == ST_OUT && s.ko_deep[0], "the fourth tick knocks out who is inside, deep");
  CHECK(hw_score(&s, 0) == 0 && s.winner == 1, "lost in the depths scores nothing; the escaped burglar wins");
  CONTROL(s.cd_step == 4, "a countdown stopping early would be seen");
  OK("the countdown: ticks one to three wake the dragon with more cubes, tick four ends it");
}

static void test_dragon(void) {
  hw_state s;
  fresh(&s, 2);
  s.pile[0] = 4, s.pile[1] = 2;
  s.supply[0] = (uint8_t)(s.supply[0] - 4), s.supply[1] = (uint8_t)(s.supply[1] - 2);
  s.row[0] = C_IMP, s.row[1] = C_WRAITH;
  CHECK(hw_danger(&s) == 2 && hw_wake_size(&s, 0) == hw_rage_value(&s) + 2, "two danger cards: two more cubes");
  for (int i = 2; i < HW_ROW; i++) s.row[i] = C_TORCH;
  s.row[5] = -1;
  s.warren[C_TROLL] = 1;
  hw_apply(&s, mk(M_END, 0, 0), NULL);
  CHECK(s.phase == PH_REFILL, "the end fills the row");
  CHECK(force(&s, mk(M_REVEAL, 5, C_TROLL)), "the Mire Troll comes up");
  CHECK(s.phase == PH_WAKE && s.bag[0] == 4 && s.bag[1] == 2 && s.pile[0] == 0, "its mark wakes the dragon: the pile goes into the bag");
  int left = s.wake_left;
  CHECK(force(&s, mk(M_CUBE, 0, 0)), "a cube of mine");
  CHECK(s.wounds[0] == 1 && s.bag[0] == 3 && s.wake_left == left - 1, "my cube drawn: a wound");
  CHECK(force(&s, mk(M_CUBE, HW_MAX_P, 0)), "a black cube");
  CHECK(s.bag_dragon == HW_DRAGON_CUBES - 1 && s.wounds[0] == 1, "the dragon's own cube: nothing");
  /* ten wounds: out; above the deep line, rescued with the points */
  hw_state k;
  fresh(&k, 2);
  k.room[0] = 3, k.carry[0][0] = 9, k.gold[0] = 4, k.wounds[0] = 9, k.bag[0] = 3, k.bag_dragon = 0;
  k.phase = PH_WAKE, k.wake_left = 1, k.wake_then = 0;
  CHECK(force(&k, mk(M_CUBE, 0, 0)), "the tenth wound");
  CHECK(k.status[0] == ST_OUT && !k.ko_deep[0] && k.cd_holder == 0, "knocked out above: rescued, the countdown starts");
  CHECK(hw_score(&k, 0) == 4 + 7, "rescued: the points without the escape bonus (%d)", hw_score(&k, 0));
  /* hush */
  hw_state h;
  fresh(&h, 2);
  h.pile[0] = 1, h.supply[0]--;
  int cards[2] = { C_HUSHFOOT, C_CLATTER };
  hand_of(&h, cards, 2, 0);
  CHECK(h.pile[0] == 0 && h.hush == 0, "Hushfoot takes back 1 cube and cancels the Clatter's 1 (pile %d, hush %d)", h.pile[0], h.hush);
  CONTROL(h.pile[0] != 2, "noise counted without the hush would be seen");
  OK("the dragon: marks wake it, danger adds cubes, the pile goes in the bag, wounds, knockouts, hush");
}

static void test_caches_and_shops(void) {
  hw_state s;
  fresh(&s, 2);
  s.room[0] = 0, s.boot = 1;
  int e = edge_of(0, 1);
  hw_apply(&s, mk(M_GO, e, 1), NULL);
  CHECK(s.phase == PH_SECRET && hw_turn(&s, NULL) == BK_CHANCE, "the Guard Post's cache opens");
  CHECK(!force(&s, mk(M_SECRET, S_COFFER, 0)), "a small cache never holds a big token");
  CHECK(force(&s, mk(M_SECRET, S_PURSE, 0)), "a purse");
  CHECK(s.gold[0] == 2 && !s.cache[1] && s.phase == PH_ACT, "2 gold, the cache empty");
  for (int k = 0; k < HW_NSECRETS; k++) {
    hw_state c;
    fresh(&c, 2);
    int room = k >= HW_FIRST_MAJOR ? 17 : 1;
    c.wounds[0] = 4;
    c.phase = PH_SECRET, c.secret_room = (int16_t)room;
    CHECK(force(&c, mk(M_SECRET, k, 0)), "%s", HW_SECRET[k].name);
    const hw_secret *x = &HW_SECRET[k];
    CHECK(c.gold[0] == x->gold && c.wounds[0] == 4 - x->heal && c.skill == x->skill && c.boot == x->boot && c.cache_pts[0] == x->pts, "%s: its effect", x->name);
  }
  hw_state m;
  fresh(&m, 2);
  m.room[0] = 4, m.gold[0] = 21;
  CHECK(has_move(&m, mk(M_SHOP, G_KEY, 0)) && has_move(&m, mk(M_SHOP, G_SATCHEL, 0)) && has_move(&m, mk(M_SHOP, G_CROWN, 0)), "the shop sells three goods");
  hw_apply(&m, mk(M_SHOP, G_CROWN, 0), NULL);
  hw_apply(&m, mk(M_SHOP, G_CROWN, 0), NULL);
  hw_apply(&m, mk(M_SHOP, G_KEY, 0), NULL);
  CHECK(m.crown_pts[0] == 19 && m.keys[0] == 1 && m.gold[0] == 0, "crowns 10 then 9, a key (%d)", m.crown_pts[0]);
  CHECK(!has_move(&m, mk(M_SHOP, G_SATCHEL, 0)), "no gold, no goods");
  m.gold[0] = 7;
  CONTROL(!has_move(&m, mk(M_SHOP, G_KEY, 0)), "a second key is not sold");
  OK("caches: each token's effect, small and big pools; shops: keys, satchels, crowns 10, 9, 8");
}

static void test_trash(void) {
  hw_state s;
  fresh(&s, 2);
  s.zone[0][Z_DISC][C_CLATTER] = 2;
  int t = C_CLEANSER;
  hand_of(&s, &t, 1, 0);
  CHECK(s.phase == PH_TRASH && has_move(&s, mk(M_TRASH, C_CLATTER, 0)) && has_move(&s, mk(M_TRASH_DONE, 0, 0)), "a removal: a card or none");
  int owned = hw_owned(&s, 0);
  hw_apply(&s, mk(M_TRASH, C_CLATTER, 0), NULL);
  CHECK(hw_owned(&s, 0) == owned - 1 && s.phase == PH_ACT, "a Clatter gone for good");
  hw_state d;
  fresh(&d, 2);
  d.zone[0][Z_DISC][C_CLATTER] = 2;
  hand_of(&d, &t, 1, 0);
  hw_apply(&d, mk(M_TRASH_DONE, 0, 0), NULL);
  CONTROL(hw_owned(&d, 0) == owned, "removing nothing keeps the deck");
  OK("removals: from the played cards and the discards, or none");
}

/* ── whole games ─────────────────────────────────────────────────────── */

static const char *invariant_error(const hw_state *s) {
  for (int p = 0; p < s->players; p++) {
    for (int z = 0; z < HW_NZONES; z++)
      for (int t = 0; t < HW_NCARDS; t++)
        if (s->zone[p][z][t] > 60) return "a card count wrapped";
    if (s->wounds[p] > HW_HEALTH) return "more wounds than health";
    if (s->status[p] == ST_IN && s->wounds[p] >= HW_HEALTH) return "inside with ten wounds";
    if (s->room[p] > HW_OUTSIDE) return "a burglar off the board";
    if (s->status[p] == ST_ESCAPED && (s->room[p] != HW_OUTSIDE || !hw_carried(s, p))) return "escaped without a treasure";
    if (s->supply[p] + s->pile[p] + s->bag[p] + s->wounds[p] != HW_CUBES) return "a burglar's cubes do not add up to thirty";
    if (s->zone[p][Z_DECK][C_RAT] || s->zone[p][Z_DISC][C_RAT]) return "a rat in a deck";
  }
  if (s->phase == PH_ACT && (s->skill < 0 || s->sword < 0 || s->boot < 0 || s->rune < 0)) return "a pool below zero";
  if (s->phase == PH_ACT && s->status[s->cur] != ST_IN) return "a burglar who is out has a turn";
  return NULL;
}

typedef struct result { int winner, turns; uint64_t hash; bool ok; const char *why; } result;
static int cpu_level_of[4];

static result play(int players, uint64_t seed, bool cpu) {
  hw_game(&G, players);
  bk_game plan[3];
  for (int l = 0; l < 3; l++) hw_search_game(&plan[l], players, l);
  hw_state s;
  hw_init(&s, players);
  cw_rng rng, chance;
  cw_rng_seed(&rng, seed * 31 + 7);
  cw_rng_seed(&chance, bk_seed_mix(seed, 0xc4a));
  result res = { .ok = true, .winner = -1 };
  int guard = 0, decisions = 0;
  while (!hw_terminal(&s, NULL)) {
    if (++guard > 40000) { res.ok = false, res.why = "the game does not end"; break; }
    const char *e = invariant_error(&s);
    if (e) { res.ok = false, res.why = e; break; }
    if (hw_turn(&s, NULL) == BK_CHANCE) { bk_settle(&G, &s, &chance, NULL); continue; }
    bk_move mv[BK_MAX_MOVES];
    int n = hw_moves(&s, mv, BK_MAX_MOVES, NULL);
    if (n <= 0) { res.ok = false, res.why = "no moves"; break; }
    bk_move m;
    int who = hw_turn(&s, NULL);
    if (cpu && cpu_level_of[who] >= 0) {
      cw_search_options o;
      hw_cpu_options(cpu_level_of[who], bk_seed_mix(seed, (uint64_t)decisions++), &o);
      cw_search *sr = cw_search_new(&plan[cpu_level_of[who]], &o);
      if (!cw_search_run(sr, &s, &m)) m = BK_MOVE_NONE;
      cw_search_free(sr);
      if (!bk_is_legal(&G, &s, m)) { res.ok = false, res.why = "the CPU chose an illegal move"; break; }
    } else m = mv[cw_rng_int(&rng, 0, n - 1)];
    hw_apply(&s, m, NULL);
  }
  if (res.ok) {
    res.winner = s.winner;
    if (s.winner < 0 || s.winner >= players) res.ok = false, res.why = "no legal winner";
    for (int p = 0; p < players && res.ok; p++)
      if (s.status[p] == ST_IN) res.ok = false, res.why = "the game ended with someone inside";
    for (int p = 0; p < players && res.ok; p++)
      if (hw_score(&s, p) > hw_score(&s, s.winner)) res.ok = false, res.why = "the winner does not have the most points";
  }
  res.turns = s.turns;
  res.hash = hw_hash(&s);
  return res;
}

static void test_random_games(void) {
  int games = 0;
  for (int players = 2; players <= 4; players++)
    for (uint64_t seed = 1; seed <= 40; seed++) {
      result r = play(players, seed, false);
      CHECK(r.ok, "random game %d players seed %llu: %s", players, (unsigned long long)seed, r.why ? r.why : "");
      games++;
    }
  result a = play(3, 5, false), b = play(3, 5, false), c = play(3, 6, false);
  CHECK(a.hash == b.hash, "the same seed plays the same game");
  CONTROL(a.hash != c.hash, "another seed plays another game");
  /* the invariant check itself: a broken state is seen */
  hw_state s;
  fresh(&s, 2);
  s.wounds[0] = HW_HEALTH;
  CONTROL(invariant_error(&s) != NULL, "a burglar inside with ten wounds is seen");
  OK("%d random games at 2, 3 and 4 players end with a legal winner, every state sound; deterministic", games);
}

static void test_cpu_games(void) {
  for (int players = 2; players <= 4; players++)
    for (uint64_t seed = 1; seed <= 3; seed++) {
      for (int p = 0; p < 4; p++) cpu_level_of[p] = (int)((p + seed) % 3);
      result r = play(players, 100 + seed, true);
      CHECK(r.ok, "CPU game %d players seed %llu: %s", players, (unsigned long long)seed, r.why ? r.why : "");
    }
  int rnd = 0;
  for (uint64_t seed = 1; seed <= 6; seed++) {
    cpu_level_of[0] = 1, cpu_level_of[1] = -1;
    result r = play(2, 300 + seed, true);
    CHECK(r.ok, "CPU against random, seed %llu: %s", (unsigned long long)seed, r.why ? r.why : "");
    rnd += r.winner == 1;
  }
  CONTROL(rnd == 0, "a random burglar beating the Normal CPU would be seen");
  OK("CPU games at 2, 3 and 4 players (mixed levels) end with a legal winner; Normal beats random play 6 of 6");
}

int main(void) {
  test_setup();
  test_card_effects();
  test_ringleader();
  test_devices();
  test_monsters();
  test_buying();
  test_tunnels();
  test_treasure_and_escape();
  test_countdown();
  test_dragon();
  test_caches_and_shops();
  test_trash();
  test_random_games();
  test_cpu_games();
  printf("%d controls caught, %d failures\n", controls, fails);
  return fails ? 1 : 0;
}
