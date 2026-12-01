/* Ochre Row tooltips (bk_tip.h), included by main.c (the view's state is main.c's own): whatever the pad cursor is on or
 * the pointer rests on, in words beside it, with a card's face big above the words, and the held look closer.
 *
 * The inventory (TIP_KINDS):
 *   trade card       a trade card anywhere on the table (the row, the mover's rail and played pile, every mat): what it
 *                    does, whose, where, what taking it costs and the cubes lying on it (close-up: its face)
 *   commission       a commission in the row or claimed on a mat: points, cost, its coin, what the mover still needs
 *                    (close-up: its face)
 *   trade deck       the face-down trade deck: cards left
 *   commission deck  the face-down commission deck: commissions left
 *   coins            the gold and silver coins over the first commissions: how many, who earns them
 *   bowl             a supply bowl of one pigment: its grade and what a cube scores at the end
 *   chest            a compartment of a trader's chest: whose, how many cubes of that pigment, the limit of ten
 *   played pile      the mover's played pile: how many cards, resting
 *   plaque           the plaque the staged move ends with (Pass, Refine, Swap, Once more, Once fewer, Take card)
 *   seat             a trader's mat name strip: who, points, commissions toward the goal, coins, cubes, cards
 * Things: the cursor's targets (every one is live: the cursor stands only on what can be chosen), and a HUD region per
 * table thing (projected each frame) so the pointer reaches every card, commission, deck, bowl and chest; a target and
 * the region at its spot give the same words. */

static const char *const TIP_KINDS[] = {"trade card", "commission", "trade deck", "commission deck", "coins", "bowl", "chest", "played pile", "plaque", "seat", NULL};
static const char *const TIP_FACES[] = {"trade card", "commission", NULL};
enum {
  R_CARD0 = 0,
  R_COMM0 = R_CARD0 + OR_CARDS,
  R_TDECK = R_COMM0 + OR_COMMS,
  R_CDECK,
  R_COINS,
  R_BOWL0,
  R_CHEST0 = R_BOWL0 + OR_GOODS,
  R_SEAT0 = R_CHEST0 + BK_MAX_SEATS * OR_GOODS,
  R_PLAYED = R_SEAT0 + BK_MAX_SEATS,
  R_COUNT
};
static bk_tip *TIP;

static const char *trader(int s) {
  static const char *const NAMES[BK_MAX_SEATS] = {"Amber", "Indigo", "Verdant", "Saffron"};
  return NAMES[s];
}
/* "2 ochre, 1 lapis" */
static void cubes_words(const uint8_t *n, char *b, size_t cap) {
  b[0] = 0;
  for (int g = 0, k = 0; g < OR_GOODS; g++)
    if (n[g]) {
      size_t L = strlen(b);
      snprintf(b + L, cap - L, "%s%d %s", k++ ? ", " : "", n[g], PIGMENT[g]);
    }
  if (!b[0]) snprintf(b, cap, "nothing");
}
static int mover(void) { return or_game_over(&V.g) ? -1 : or_game_state(&V.g)->seat; }

static void trade_words(const or_state *st, int c, bk_tip_text *t) {
  const or_trade *tr = or_trade_of(c);
  char a[96], b[96];
  t->kind = "trade card";
  const char *drop = cw_test_env("OCHREROW_TEST_RULE_WORDS"); /* drop: the first card's rule left out (the check's control) */
  if (drop && !strcmp(drop, "drop") && c == 0) bk_tip_title(t, "Trade card");
  else if (tr->kind == OR_GATHER) {
    cubes_words(tr->out, a, sizeof a);
    bk_tip_title(t, "Gather card");
    bk_tip_line(t, "Played: add %s to your chest", a);
  } else if (tr->kind == OR_REFINE) {
    bk_tip_title(t, "Refine card, %d step%s", tr->steps, tr->steps == 1 ? "" : "s");
    bk_tip_line(t, "Played: raise up to %d cubes one grade each (one cube may rise more than once)", tr->steps);
  } else {
    cubes_words(tr->in, a, sizeof a), cubes_words(tr->out, b, sizeof b);
    bk_tip_title(t, "Swap card");
    bk_tip_line(t, "Played: pay %s for %s, as many times as you can pay", a, b);
  }
  if (c < OR_STARTERS) bk_tip_line(t, "A starting card");
  int w = st->where[c];
  if (w == OR_AT_ROW) {
    int slot = 0;
    while (slot < OR_ROW && st->row[slot] != c) slot++;
    if (slot == 0) bk_tip_line(t, "First in the row: free to take");
    else bk_tip_line(t, "Taking it: leave a cube on each of the %d card%s before it", slot, slot == 1 ? "" : "s");
    if (slot < OR_ROW) {
      const uint8_t *on = st->row_goods[slot];
      if (on[0] + on[1] + on[2] + on[3]) cubes_words(on, a, sizeof a), bk_tip_line(t, "Lying on it, and taken with it: %s", a);
    }
  } else if (w == OR_AT_HAND || w == OR_AT_PLAYED) {
    t->accent = bk_seat_color(st->owner[c]);
    bk_tip_line(t, "%s's, %s", trader(st->owner[c]), w == OR_AT_HAND ? "in hand: can be played" : "played: back to hand when resting");
  }
  bk_tip_card(t, trade_face(c));
}
static void comm_words(const or_state *st, int k, bk_tip_text *t) {
  const or_comm *c = or_comm_of(k);
  char a[96];
  cubes_words(c->cost, a, sizeof a);
  t->kind = "commission";
  bk_tip_title(t, "Commission, %d points", c->points);
  if (st->cwhere[k] == OR_COMM_CLAIMED) {
    t->accent = bk_seat_color(st->cowner[k]);
    bk_tip_line(t, "Claimed by %s", trader(st->cowner[k]));
    bk_tip_line(t, "It cost %s", a);
  } else {
    bk_tip_line(t, "Claim it by paying %s", a);
    int slot = 0;
    while (slot < OR_CROW && st->crow[slot] != k) slot++;
    int coin = slot < OR_CROW ? or_coin_at(st, slot) : 0;
    if (coin) bk_tip_line(t, "Comes with a %s coin (%d point%s)", coin == 2 ? "gold" : "silver", coin == 2 ? 3 : 1, coin == 2 ? "s" : "");
    int m = mover();
    if (m >= 0) {
      const or_seat *me = &st->s[m];
      if (or_can_pay(me, c->cost, 1)) bk_tip_line(t, "%s can pay for it now", trader(m));
      else {
        uint8_t miss[OR_GOODS];
        for (int g = 0; g < OR_GOODS; g++) miss[g] = (uint8_t)(c->cost[g] > me->goods[g] ? c->cost[g] - me->goods[g] : 0);
        cubes_words(miss, a, sizeof a);
        bk_tip_line(t, "%s still needs %s", trader(m), a);
      }
    }
  }
  bk_tip_card(t, FACE_COMM + k);
}
static void chest_words(const or_state *st, int s, int g, bk_tip_text *t) {
  t->kind = "chest";
  t->accent = bk_seat_color(s);
  int n = st->s[s].goods[g];
  bk_tip_title(t, "%s's %s", trader(s), PIGMENT[g]);
  bk_tip_line(t, "%d cube%s of %s (grade %d of 4)", n, n == 1 ? "" : "s", PIGMENT[g], g + 1);
  bk_tip_line(t, "%d cubes in the chest; ten at most at the end of a turn", or_chest(&st->s[s]));
  if (g) bk_tip_line(t, "Each scores a point at the end");
}
static void seat_words(const or_state *st, int s, bk_tip_text *t) {
  const or_seat *p = &st->s[s];
  t->kind = "seat";
  t->accent = bk_seat_color(s);
  bk_tip_title(t, "%s%s", seat_name(s), mover() == s ? ", to play" : "");
  bk_tip_line(t, "%d points now", or_score(st, s));
  bk_tip_line(t, "%d of %d commissions toward the end (%d points)", p->ncomm, st->goal, p->comm_points);
  bk_tip_line(t, "%d gold and %d silver coin%s", p->gold, p->silver, p->silver == 1 ? "" : "s");
  uint8_t list[OR_CARDS];
  int nh = or_cards_at(st, s, OR_AT_HAND, list), np = or_cards_at(st, s, OR_AT_PLAYED, list);
  bk_tip_line(t, "%d cubes in the chest; %d cards in hand, %d played", or_chest(p), nh, np);
}
static void played_words(const or_state *st, int s, bk_tip_text *t) {
  uint8_t list[OR_CARDS];
  int n = or_cards_at(st, s, OR_AT_PLAYED, list);
  t->kind = "played pile";
  t->accent = bk_seat_color(s);
  bk_tip_title(t, "%s's played pile", trader(s));
  bk_tip_line(t, "%d card%s played", n, n == 1 ? "" : "s");
  bk_tip_line(t, "Rest: every played card goes back to the hand (a whole turn)");
}
static void plaque_words(int i, bk_tip_text *t) {
  const char *w = or_plaque_label(&V.g, i);
  t->kind = "plaque";
  bk_tip_title(t, "%s", w);
  if (!strcmp(w, "Pass")) bk_tip_line(t, "Nothing else can be done: pass the turn");
  else if (!strcmp(w, "Refine")) bk_tip_line(t, "Finish the refine with the cubes raised so far");
  else if (!strncmp(w, "Swap", 4)) bk_tip_line(t, "Finish the swap: %s", w);
  else if (!strcmp(w, "Once more")) bk_tip_line(t, "Swap one more time (if you can pay)");
  else if (!strcmp(w, "Once fewer")) bk_tip_line(t, "Swap one time fewer");
  else if (!strcmp(w, "Take card")) bk_tip_line(t, "Take the card, leaving the cubes picked on the cards before it");
}

static bool describe(int thing, bk_tip_text *t, void *user) {
  (void)user;
  if (!V.g.match) return false;
  const or_state *st = or_game_state(&V.g);
  if (thing >= BK_TIP_REGION) {
    int id = thing - BK_TIP_REGION;
    if (id < R_COMM0) trade_words(st, id - R_CARD0, t);
    else if (id < R_TDECK) comm_words(st, id - R_COMM0, t);
    else if (id == R_TDECK) {
      t->kind = "trade deck";
      bk_tip_title(t, "Trade deck");
      bk_tip_line(t, "%d card%s left, face down", st->tdeck_n, st->tdeck_n == 1 ? "" : "s");
      bk_tip_line(t, "It refills the row of six as cards are taken");
    } else if (id == R_CDECK) {
      t->kind = "commission deck";
      bk_tip_title(t, "Commission deck");
      bk_tip_line(t, "%d commission%s left, face down", st->cdeck_n, st->cdeck_n == 1 ? "" : "s");
      bk_tip_line(t, "It refills the row of five as commissions are claimed");
    } else if (id == R_COINS) {
      t->kind = "coins";
      bk_tip_title(t, "Coins");
      bk_tip_line(t, "%d gold (3 points each), %d silver (1 point each)", st->gold, st->silver);
      bk_tip_line(t, "Gold goes with the first commission, silver with the second");
      bk_tip_line(t, "When the gold runs out the silver moves to the first");
    } else if (id < R_CHEST0) {
      int g = id - R_BOWL0;
      t->kind = "bowl";
      bk_tip_title(t, "%s, grade %d", PIGMENT_CAP[g], g + 1);
      bk_tip_line(t, "The supply of %s", PIGMENT[g]);
      bk_tip_line(t, g ? "A cube left at the end scores a point" : "The cheapest pigment: scores nothing at the end");
    } else if (id < R_SEAT0) chest_words(st, (id - R_CHEST0) / OR_GOODS, (id - R_CHEST0) % OR_GOODS, t);
    else if (id < R_PLAYED) seat_words(st, id - R_SEAT0, t);
    else if (id == R_PLAYED) played_words(st, st->seat, t);
    else return false;
    return true;
  }
  if (thing < 0 || thing >= V.g.nactive) return t->absent = true, false;
  int tg = V.g.active[thing];
  if (tg < TG_ROW) {
    int k = st->crow[tg - TG_COMM];
    if (k == OR_NONE) return t->absent = true, false;
    comm_words(st, k, t);
  } else if (tg < TG_HAND) {
    int c = st->row[tg - TG_ROW];
    if (c == OR_NONE) return t->absent = true, false;
    trade_words(st, c, t);
  } else if (tg < TG_GOOD) {
    int c = or_hand_card(&V.g, tg);
    if (c < 0) return t->absent = true, false;
    trade_words(st, c, t);
  } else if (tg < TG_REST) chest_words(st, st->seat, tg - TG_GOOD, t);
  else if (tg == TG_REST) played_words(st, st->seat, t);
  else plaque_words(tg - TG_OK, t);
  return true;
}

/* the rule words check (or.rule_words_missing): every trade card says its rule in words with the cubes and steps the
 * rules read (or_trade_of), and every commission its points and its cost (or_comm_of). Counts the cards that do not. */
static int32_t rule_missing = -1;
static bool tip_has(const bk_tip_text *t, const char *needle) {
  if (strstr(t->title, needle)) return true;
  for (int i = 0; i < t->nlines; i++)
    if (strstr(t->lines[i], needle)) return true;
  return false;
}
static int rule_words_check(const or_state *st) {
  int miss = 0;
  char a[96], b[96], w[200];
  for (int c = 0; c < OR_CARDS; c++) {
    const or_trade *tr = or_trade_of(c);
    bk_tip_text t;
    memset(&t, 0, sizeof t);
    trade_words(st, c, &t);
    if (tr->kind == OR_GATHER) cubes_words(tr->out, a, sizeof a), snprintf(w, sizeof w, "add %s", a);
    else if (tr->kind == OR_REFINE) snprintf(w, sizeof w, "raise up to %d cubes", tr->steps);
    else cubes_words(tr->in, a, sizeof a), cubes_words(tr->out, b, sizeof b), snprintf(w, sizeof w, "pay %s for %s", a, b);
    miss += !tip_has(&t, w);
  }
  for (int k = 0; k < OR_COMMS; k++) {
    const or_comm *cm = or_comm_of(k);
    bk_tip_text t;
    memset(&t, 0, sizeof t);
    comm_words(st, k, &t);
    cubes_words(cm->cost, a, sizeof a);
    snprintf(w, sizeof w, "%d points", cm->points);
    miss += !tip_has(&t, w) || !tip_has(&t, a);
  }
  return miss;
}

static void tips_init(void) {
  TIP = bk_tip_new(&(bk_tip_desc){.describe = describe, .kinds = TIP_KINDS, .face_kinds = TIP_FACES});
  cw_debug_i32("or.rule_words_missing", &rule_missing);
}

/* a flat table rectangle (centre, half sizes along x and z) on the canvas */
static cw_rect proj(t3_vec3 c, float hx, float hz) {
  float minx = 1e9f, miny = 1e9f, maxx = -1e9f, maxy = -1e9f;
  for (int i = 0; i < 4; i++) {
    cw_vec2 q = screen_of((t3_vec3){c.x + (i & 1 ? hx : -hx), c.y, c.z + (i & 2 ? hz : -hz)});
    minx = fminf(minx, q.x), miny = fminf(miny, q.y), maxx = fmaxf(maxx, q.x), maxy = fmaxf(maxy, q.y);
  }
  return cw_rect_make(minx, miny, maxx - minx, maxy - miny);
}

static void tips_draw(const or_state *st, float dt, bool covered) {
  if (V.g.match) rule_missing = rule_words_check(st);
  if (covered) {
    bk_tip_hide(TIP, dt);
    return;
  }
  float u = V.canvas.y / 1080.0f;
  /* the table's furniture first, then the cards over it (the last region given wins the pointer) */
  for (int g = 0; g < OR_GOODS; g++) bk_tip_region(TIP, R_BOWL0 + g, proj(or_bowl_pos(g), 0.55f, 0.55f));
  for (int s = 0; s < st->players; s++) {
    float h = or_mat_h(st->players);
    for (int g = 0; g < OR_GOODS; g++) bk_tip_region(TIP, R_CHEST0 + s * OR_GOODS + g, proj(or_good_pos(st->players, s, g), 0.42f, (h - 0.6f) * 0.25f - 0.03f));
    t3_vec3 m = or_mat_pos(st->players, s);
    cw_vec2 tl = screen_of((t3_vec3){m.x - OR_MAT_W * 0.5f + 0.08f, 0, m.z - h * 0.5f + 0.06f});
    cw_vec2 tr = screen_of((t3_vec3){m.x + OR_MAT_W * 0.5f - 0.08f, 0, m.z - h * 0.5f + 0.06f});
    bk_tip_region(TIP, R_SEAT0 + s, cw_rect_make(tl.x, tl.y, tr.x - tl.x, 34 * u * or_mat_k(st->players)));
  }
  if (!or_game_over(&V.g)) {
    uint8_t list[OR_CARDS];
    int n = or_cards_at(st, st->seat, OR_AT_PLAYED, list);
    t3_vec3 a = or_played_pos(n, 0);
    bk_tip_region(TIP, R_PLAYED, proj((t3_vec3){2.97f, 0, a.z}, 1.27f, 1.15f));
  }
  if (st->gold + st->silver) bk_tip_region(TIP, R_COINS, proj((t3_vec3){or_coin_pos(0).x + 0.6f, 0, or_coin_pos(0).z}, 1.2f, 0.4f));
  if (st->tdeck_n) bk_tip_region(TIP, R_TDECK, proj(or_row_pos(OR_ROW), OR_CARD_W * 0.5f, OR_CARD_H * 0.5f));
  if (st->cdeck_n) bk_tip_region(TIP, R_CDECK, proj(or_comm_pos(OR_CROW), OR_CARD_W * 0.5f, OR_CARD_H * 0.5f));
  for (int k = 0; k < OR_COMMS; k++)
    if (st->cwhere[k] != OR_COMM_DECK) bk_tip_region(TIP, R_COMM0 + k, proj(V.comm_pose[k].pos, OR_CARD_W * 0.5f * V.comm_scale[k], OR_CARD_H * 0.5f * V.comm_scale[k]));
  for (int c = 0; c < OR_CARDS; c++) {
    int w = st->where[c];
    if (w == OR_AT_ROW || w == OR_AT_HAND || w == OR_AT_PLAYED)
      bk_tip_region(TIP, R_CARD0 + c, proj(V.card_pose[c].pos, OR_CARD_W * 0.5f * V.card_scale[c], OR_CARD_H * 0.5f * V.card_scale[c]));
  }
  int seat = st->seat;
  bool person = !or_game_over(&V.g) && !V.g.cpu[seat];
  /* the person's prompt band at the foot stays clear */
  bk_tip_keepout(TIP, cw_rect_make(0, V.canvas.y - 70 * u, V.canvas.x, 70 * u));
  bk_tip_draw(TIP, V.g.sel, person ? seat : -1, dt);
}
