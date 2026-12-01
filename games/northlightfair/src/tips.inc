/* Northlight Fair tooltips (bk_tip.h), included by main.c (the view's state is main.c's own): whatever the pad cursor is
 * on or the pointer rests on, in words beside it, with a tile's or a stone's face big above the words, and the held look
 * closer.
 *
 * The inventory (TIP_KINDS):
 *   good     a good on the row: what it is and scores, how many of it the row holds (close-up: the tile)
 *   light    a northern light on the season's sky board: how many this season, what the fourth does (close-up)
 *   stone    a seal stone: its number, whose, face up or spent, in the middle or bid now (close-up: the stone)
 *   bag      the cloth bag (and its count at the top): goods left, drawing one
 *   bell     the bell: ringing it puts the row up for sale
 *   pass     the Pass plaque of the trader bidding
 *   ledger   a good on a trader's mat ledger: how many they hold and how it scores
 *   seat     a trader's name plate: points, what the row is worth to them, stones
 *   season   the season bar: season, lights drawn
 * Things: the cursor's targets (a target whose thing is not on the table, such as Pass outside a sale or a stone slot a
 * seat does not have, is absent), and a HUD region per table thing (projected each frame) so the pointer reaches
 * every good, light, stone, ledger icon and plate whatever is legal; a target and the region at its spot give the
 * same words. The lot panel (the row's goods in a list while a sale is in view) stays beside the tooltip, kept clear. */

static const char *const TIP_KINDS[] = { "good", "light", "stone", "bag", "bell", "pass", "ledger", "seat", "season", NULL };
static const char *const TIP_FACES[] = { "good", "light", "stone", NULL };
enum {
  R_SLOT0 = 0,
  R_LIGHT0 = R_SLOT0 + NF_TRACK,
  R_STONE0 = R_LIGHT0 + NF_LIGHTS, /* + stone number 1..13 */
  R_LEDGER0 = R_STONE0 + 14,       /* + seat * NF_KINDS + kind */
  R_SEAT0 = R_LEDGER0 + NF_MAX_SEATS * NF_KINDS,
  R_SEASON = R_SEAT0 + NF_MAX_SEATS,
  R_BAGTOP,
  R_BAG,
  R_BELL,
  R_COUNT
};
static bk_tip *TIP;

static int tip_turn(void) { return bk_match_over(V.g.match) ? -1 : nf_game_turn(&V.g); }
static void move_line(bk_tip_text *t, int target) {
  int turn = tip_turn();
  if (target < 0 || turn < 0 || !bk_select_enabled(V.g.sel, target)) return;
  bk_move m = nf_target_move(&V.g, target);
  if (m == BK_MOVE_NONE) return;
  char b[64];
  bk_tip_line(t, "%s may: %s", seat_name(turn), move_words(m, st_now(), b, sizeof b));
}

/* a good's rule check item: its name in lower case ("amber"), the name BK_TIP_DROP_RULE takes */
static const char *good_item(int k) {
  static char buf[32];
  const char *n = nf_kind_name(k);
  size_t i = 0;
  for (; n[i] && i + 1 < sizeof buf; i++) buf[i] = (char)(n[i] >= 'A' && n[i] <= 'Z' ? n[i] + 32 : n[i]);
  buf[i] = 0;
  return buf;
}
static void good_words(const nf_state *s, int k, bk_tip_text *t) {
  t->kind = "good";
  t->accent = nf_kind_color(k, 1);
  bk_tip_title(t, "%s", nf_kind_name(k));
  /* BK_TIP_DROP_RULE=<the good's name, lower case>: its rule left out (the check's control) */
  if (!bk_tip_rule_dropped(good_item(k))) bk_tip_line(t, "%s", k == NF_LIGHT ? "Starts a sale; the fourth of a season ends it at once" : effect_words(k));
  if (nf_is_hazard(k)) bk_tip_line(t, "A hazard: it strikes whoever wins the row");
  int n = 0;
  for (int i = 0; i < s->track_n; i++) n += s->track[i] == k;
  bk_tip_line(t, "The row holds %d of %d goods; %d of these", s->track_n, NF_TRACK, n);
  bk_tip_card(t, FACE_TILE + k);
}
static void stone_words(const nf_state *s, int v, bk_tip_text *t) {
  t->kind = "stone";
  bk_tip_title(t, "Seal stone %d", v);
  if (s->centre == v) {
    bk_tip_line(t, "In the middle of the table");
    bk_tip_line(t, "The next winner of a row takes it, face down, for next season");
  } else
    for (int p = 0; p < s->players; p++)
      for (int i = 0; i < s->ntok; i++)
        if (s->tok[p][i] == v) {
          t->accent = bk_seat_color(p);
          if (s->phase == NF_BID && s->bid[p] == v) bk_tip_line(t, "%s's bid in this sale%s", seat_name(p), s->high_seat == p ? ": the best so far" : "");
          else if (s->used[p][i]) bk_tip_line(t, "%s's, face down: spent this season", seat_name(p));
          else bk_tip_line(t, "%s's, face up: can be bid", seat_name(p));
          bk_tip_line(t, "%s's stones add up to %d (highest at the end +5, lowest -5)", seat_name(p), nf_stone_total(s, p));
        }
  if (s->phase == NF_BID && s->high) bk_tip_line(t, "Best bid now: %d", s->high);
  bk_tip_card(t, FACE_STONE + v);
}
static void ledger_words(const nf_state *s, int p, int k, bk_tip_text *t) {
  t->kind = "ledger";
  t->accent = bk_seat_color(p);
  bk_tip_title(t, "%s: %s", seat_name(p), nf_kind_name(k));
  bk_tip_line(t, "Holds %d", s->have[p][k]);
  bk_tip_line(t, "%s", effect_words(k));
}
static void seat_words(const nf_state *s, int p, bk_tip_text *t) {
  t->kind = "seat";
  t->accent = bk_seat_color(p);
  const bk_seat *st = &V.g.seat[p];
  bk_tip_title(t, "%s%s", seat_name(p), tip_turn() == p ? ", to play" : "");
  bk_tip_line(t, "%s", st->kind == BK_SEAT_CPU ? (st->level == 0 ? "Computer, Easy" : st->level == 1 ? "Computer, Normal" : "Computer, Hard") : "A person");
  bk_tip_line(t, "%d points now; %d if the season ended now", s->score[p], nf_projected(s, p));
  if (s->track_n > 0) {
    int worth[NF_MAX_SEATS];
    nf_lot_worth(s, worth);
    bk_tip_line(t, "The row is worth %+d to them", worth[p]);
  }
  bk_tip_line(t, "%d stone%s face up, numbers adding to %d", nf_up_count(s, p), nf_up_count(s, p) == 1 ? "" : "s", nf_stone_total(s, p));
}
static void bag_words(const nf_state *s, bk_tip_text *t) {
  t->kind = "bag";
  bk_tip_title(t, "The bag");
  bk_tip_line(t, "%d goods left inside", nf_bag_total(s));
  bk_tip_line(t, "Draw one onto the row; a northern light starts a sale");
  bk_tip_line(t, "%d light%s still inside", s->bag[NF_LIGHT], s->bag[NF_LIGHT] == 1 ? "" : "s");
}
static void bell_words(const nf_state *s, bk_tip_text *t) {
  t->kind = "bell";
  bk_tip_title(t, "The bell");
  bk_tip_line(t, "Ring it to put the whole row up for sale (%d good%s)", s->track_n, s->track_n == 1 ? "" : "s");
  bk_tip_line(t, "Everyone bids once, starting on the ringer's left");
  bk_tip_line(t, "A ringer nobody answers must bid");
}

static bool describe(int thing, bk_tip_text *t, void *user) {
  (void)user;
  if (!V.g.match) return false;
  const nf_state *s = st_now();
  if (thing >= BK_TIP_REGION) {
    int id = thing - BK_TIP_REGION;
    if (id < R_LIGHT0) {
      if (id - R_SLOT0 >= s->track_n) return t->absent = true, false;
      good_words(s, s->track[id - R_SLOT0], t);
    } else if (id < R_STONE0) {
      t->kind = "light";
      t->accent = nf_kind_color(NF_LIGHT, 1);
      bk_tip_title(t, "Northern light %d of %d", id - R_LIGHT0 + 1, NF_LIGHTS);
      bk_tip_line(t, "%d drawn this season", s->lights);
      bk_tip_line(t, "Each one starts a sale; the fourth ends the season at once");
      bk_tip_card(t, FACE_TILE + NF_LIGHT);
    } else if (id < R_LEDGER0) stone_words(s, id - R_STONE0, t);
    else if (id < R_SEAT0) ledger_words(s, (id - R_LEDGER0) / NF_KINDS, (id - R_LEDGER0) % NF_KINDS, t);
    else if (id < R_SEASON) seat_words(s, id - R_SEAT0, t);
    else if (id == R_SEASON) {
      t->kind = "season";
      bk_tip_title(t, "Season %d of %d", s->season + 1, NF_SEASONS);
      bk_tip_line(t, "%d of %d northern lights drawn", s->lights, NF_LIGHTS);
      bk_tip_line(t, "The fourth light, or the last face-up stone spent, ends the season");
      bk_tip_line(t, "Then it is scored; landmarks and stones only after the third");
    } else if (id == R_BAGTOP || id == R_BAG) bag_words(s, t);
    else if (id == R_BELL) bell_words(s, t);
    else return false;
    if (id == R_BAG) move_line(t, TG_BAG);
    if (id == R_BELL) move_line(t, TG_BELL);
    return true;
  }
  if (thing == TG_BAG) bag_words(s, t);
  else if (thing == TG_BELL) bell_words(s, t);
  else if (thing == TG_PASS) {
    if (s->phase != NF_BID) return t->absent = true, false;
    t->kind = "pass";
    bk_tip_title(t, "Pass");
    bk_tip_line(t, "%s bids nothing in this sale", seat_name(s->bidder));
    if (s->bidder == s->caller && !s->forced && s->high == 0) bk_tip_line(t, "Not open: a ringer nobody answered must bid");
  } else if (thing >= TG_STONE0 && thing < TG_COUNT) {
    int p = (thing - TG_STONE0) / NF_TOKENS, i = (thing - TG_STONE0) % NF_TOKENS;
    if (p >= s->players || i >= s->ntok || !s->tok[p][i]) return t->absent = true, false;
    stone_words(s, s->tok[p][i], t);
  } else return false;
  move_line(t, thing);
  return true;
}

/* the rule words check (bk_tip.h, run with BK_TIP_RULES=1): every good's tile says its rule in words (what it scores,
 * or what it strikes), the same words the how-to-play card gives. Fields bk.tip_rules, bk.tip_rules_missing,
 * bk.tip_rules_ok; control BK_TIP_DROP_RULE=<a good's name, lower case> */
static void rule_words_check(const nf_state *s) {
  bk_tip_rules_reset();
  for (int k = 0; k < NF_KINDS; k++) {
    bk_tip_text t;
    memset(&t, 0, sizeof t);
    good_words(s, k, &t);
    const char *w = k == NF_LIGHT ? "the fourth of a season ends it" : effect_words(k);
    bk_tip_rule_expect(&t, good_item(k), w[0] ? w : "(no rule words)");
  }
}

static void tips_init(void) {
  TIP = bk_tip_new(&(bk_tip_desc){ .describe = describe, .kinds = TIP_KINDS, .face_kinds = TIP_FACES });
}

static cw_rect proj(t3_vec3 c, float hx, float hz) {
  float minx = 1e9f, miny = 1e9f, maxx = -1e9f, maxy = -1e9f;
  for (int i = 0; i < 4; i++) {
    cw_vec2 q = screen_of(v3(c.x + (i & 1 ? hx : -hx), c.y, c.z + (i & 2 ? hz : -hz)));
    minx = fminf(minx, q.x), miny = fminf(miny, q.y), maxx = fmaxf(maxx, q.x), maxy = fmaxf(maxy, q.y);
  }
  return cw_rect_make(minx, miny, maxx - minx, maxy - miny);
}

static void tips_draw(const nf_state *s, float dt, bool covered) {
  if (bk_tip_rules_on() && V.g.match) rule_words_check(s);
  if (covered) {
    bk_tip_hide(TIP, dt);
    return;
  }
  float u = U();
  cw_vec2 cs = V.canvas;
  bk_tip_region(TIP, R_SEASON, cw_rect_make(24 * u, 20 * u, 470 * u, 74 * u));
  bk_tip_region(TIP, R_BAGTOP, cw_rect_make(cs.x - 250 * u, 20 * u, 226 * u, 74 * u));
  bk_tip_region(TIP, R_BAG, proj(v3(NF_BAG_POS.x, 0.6f, NF_BAG_POS.z), 0.8f, 0.8f));
  bk_tip_region(TIP, R_BELL, proj(v3(NF_BELL_POS.x, 0.6f, NF_BELL_POS.z), 0.8f, 0.8f));
  for (int i = 0; i < s->track_n; i++) bk_tip_region(TIP, R_SLOT0 + i, proj(nf_slot_pos(i), NF_TILE * 0.5f, NF_TILE * 0.5f));
  for (int i = 0; i < s->lights && i < NF_LIGHTS; i++) bk_tip_region(TIP, R_LIGHT0 + i, proj(nf_light_pos(i), NF_TILE * 0.5f, NF_TILE * 0.5f));
  for (int p = 0; p < s->players; p++) {
    /* the ledger icons, where hud_mats draws them */
    t3_vec3 m = nf_mat_pos(s->players, p);
    float y0 = 0.07f, mk = nf_mat_scale(s->players, p), MW = NF_MAT_W * mk, MD = NF_MAT_D * mk;
    cw_vec2 l0 = screen_of(v3(m.x - MW * 0.475f, y0, m.z - MD * 0.5f + MD * 0.48f));
    cw_vec2 l1 = screen_of(v3(m.x + MW * 0.475f, y0, m.z - MD * 0.5f + MD * 0.86f));
    float lw = l1.x - l0.x, lh = l1.y - l0.y;
    for (int row = 0; row < 2; row++) {
      int n = row == 0 ? 9 : 8;
      float step = lw / (float)n, cy = l0.y + lh * (row == 0 ? 0.26f : 0.74f), ir = fminf(step * 0.4f, lh * 0.25f) * 1.15f;
      for (int i = 0; i < n; i++) {
        int k = row == 0 ? (i < 4 ? i : NF_CRAFT0 + i - 4) : NF_LAND0 + i;
        float cx = l0.x + step * ((float)i + 0.5f);
        bk_tip_region(TIP, R_LEDGER0 + p * NF_KINDS + k, cw_rect_make(cx - ir, cy - ir, 2 * ir, 2 * ir));
      }
    }
    cw_vec2 tl = screen_of(v3(m.x - MW * 0.5f, y0, m.z - MD * 0.5f));
    cw_vec2 tr = screen_of(v3(m.x + MW * 0.5f, y0, m.z - MD * 0.5f));
    float pu = u * fminf(mk, 1.15f), ph = 50 * pu; /* the plate grows with the mat, as hud_mats draws it */
    bk_tip_region(TIP, R_SEAT0 + p, cw_rect_make(tl.x, tl.y - ph - 4 * pu, tr.x - tl.x, ph));
  }
  for (int v = 1; v <= 13; v++) {
    bk_pose to;
    bool shown;
    stone_target(s, v, &to, &shown);
    float sk = nf_scale_at(s->players, V.stone_pose[v].pos);
    if (shown) bk_tip_region(TIP, R_STONE0 + v, proj(V.stone_pose[v].pos, 0.32f * sk, 0.32f * sk));
  }
  int turn = tip_turn();
  bool person = turn >= 0 && !nf_game_is_cpu(&V.g, turn);
  if (person) { /* the person's own mat: name plate, stones and ledger stay in view */
    t3_vec3 m = nf_mat_pos(s->players, turn);
    float mk = nf_mat_scale(s->players, turn);
    cw_rect r = proj(m, NF_MAT_W * 0.5f * mk, NF_MAT_D * 0.5f * mk);
    bk_tip_keepout(TIP, cw_rect_make(r.x, r.y - 60 * u * fminf(mk, 1.15f), r.w, r.h + 60 * u * fminf(mk, 1.15f)));
  }
  if (tip_lot.w > 0) bk_tip_keepout(TIP, tip_lot);
  bk_tip_keepout(TIP, cw_rect_make(cs.x * 0.15f, 100 * u, cs.x * 0.7f, 60 * u)); /* the line of whose move it is */
  bk_tip_draw(TIP, V.g.sel, person ? turn : -1, dt);
}
