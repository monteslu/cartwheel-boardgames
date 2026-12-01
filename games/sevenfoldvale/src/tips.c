/* Sevenfold Vale tooltips (boardkit/bk_tip.h): every thing on the table and the HUD in words, whatever the pad cursor
 * is on or the pointer rests on.
 *
 * The inventory (kinds):
 *   hex      a hex of the valley: its land, any building and whose, what reshaping it to the person's home costs
 *   option   a plaque along the near edge (a folk, shipping, digging, a special step, pass, build or leave, shrine or
 *            keep, a town tile, take or decline power): what choosing it does and costs (its face, close up)
 *   path     a path's column on the path board: where each seat stands, what its steps pay
 *   power    a power action tile: what it gives, its power cost, taken or free this round (its face, close up)
 *   boon     a boon tile: its income and extra, whose it is, the coins on it (its face, close up)
 *   round    a round tile on the left: what scores while it is up, its end-of-round reward
 *   seat     a seat's panel (name, folk, points): whose, the folk's ability and keep, passed or not, keys
 *   coins, workers, sages, shipping, digging   a seat's resource with its count and what it is for
 *   bowl     a seat's power bowl (I, II, III): how many tokens and how power moves */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "boardkit/bk_card.h"
#include "boardkit/bk_tip.h"
#include "view_internal.h"

static const char *const KINDS[] = { "hex", "option", "path", "power", "boon", "round", "seat", "coins", "workers", "sages",
                                     "shipping", "digging", "bowl", NULL };
static const char *const FACES[] = { "option", "power", "boon", NULL };

enum {
  R_HEX0 = 0,
  R_PATH0 = R_HEX0 + SV_MAX_HEX,
  R_POWER0 = R_PATH0 + SV_PATHS,
  R_BOON0 = R_POWER0 + SV_POWER_ACTS,
  R_ROUND0 = R_BOON0 + SV_BOONS,
  R_SEAT0 = R_ROUND0 + SV_ROUNDS,
  R_SEAT_FIELDS = 9, /* the panel, coins, workers, sages, shipping, digging, bowls I to III */
  R_COUNT = R_SEAT0 + SV_MAX_PLAYERS * R_SEAT_FIELDS,
};
_Static_assert(R_COUNT <= BK_TIP_REGIONS_MAX, "sevenfoldvale: too many tooltip regions");

static bk_tip *TIP;
/* the seats' names, as main.c gives the lobby */
static const char *const SV_SEAT_NAMES[SV_MAX_PLAYERS] = { "Amber", "Teal", "Ivory", "Plum" };
static const char *const LEVELS[3] = { "Computer, Easy", "Computer, Normal", "Computer, Hard" };
static const char *const REWARD[4] = { "sage", "worker", "coins", "power" };

static int turn_seat(void) { return SV.g->match && !bk_match_over(SV.g->match) ? bk_match_turn(SV.g->match) : -1; }
static cw_color seat_rgb(int p) { return cw_hex((SV_SEAT_RGB[p] << 8) | 0xff); }
static cw_vec2 screen(t3_vec3 p) {
  cw_vec2 sz = cw_r2d_canvas_size();
  return cw_camera3d_world_to_screen(SV.cam, (cw_rect){ 0, 0, sz.x, sz.y }, p, NULL);
}
/* a flat square of the table (half extents hx, hz) on the canvas: its bounding box */
static cw_rect box_of(t3_vec3 c, float hx, float hz) {
  cw_vec2 a = screen((t3_vec3){ c.x - hx, c.y, c.z - hz }), b = screen((t3_vec3){ c.x + hx, c.y, c.z + hz });
  cw_vec2 d = screen((t3_vec3){ c.x - hx, c.y, c.z + hz }), e = screen((t3_vec3){ c.x + hx, c.y, c.z - hz });
  float x0 = fminf(fminf(a.x, b.x), fminf(d.x, e.x)), x1 = fmaxf(fmaxf(a.x, b.x), fmaxf(d.x, e.x));
  float y0 = fminf(fminf(a.y, b.y), fminf(d.y, e.y)), y1 = fmaxf(fmaxf(a.y, b.y), fmaxf(d.y, e.y));
  return cw_rect_make(x0, y0, x1 - x0, y1 - y0);
}

static void say_choice(const sv_state *s, int seat, bk_move m, bk_tip_text *t) {
  char l1[256], l2[256];
  sv_choice_words(s, seat, m, l1, l2, sizeof l1);
  if (l1[0]) bk_tip_line(t, "%s", l1);
  if (l2[0]) bk_tip_line(t, "%s", l2);
}

static void say_hex(const sv_state *s, int h, bk_tip_text *t, bk_move legal) {
  int me = turn_seat(), land = s->terrain[h], b = s->bld[h], o = s->owner[h];
  t->kind = "hex";
  if (land == SV_T_RIVER) {
    bk_tip_title(t, "River");
    bk_tip_line(t, "Nothing is built on a river; shipping lets you settle across it");
    return;
  }
  if (b && o >= 0) {
    t->accent = seat_rgb(o);
    bk_tip_title(t, "%s's %s on %s", SV_SEAT_NAMES[o], SV_BUILD_NAMES[b], SV_LAND_NAMES[land]);
    bk_tip_line(t, "Worth %d power to a rival building next to it", sv_power_value(b));
    if (s->town[h]) bk_tip_line(t, "Part of a town");
  } else {
    bk_tip_title(t, "%s hex, bare", SV_LAND_NAMES[land]);
    bk_tip_line(t, "Settle it: reshape it to your home land (a step for each land between them on the cycle), then build");
    bk_tip_line(t, "Next to it on the cycle: %s and %s", SV_LAND_NAMES[(land + SV_LANDS - 1) % SV_LANDS], SV_LAND_NAMES[(land + 1) % SV_LANDS]);
  }
  if (me >= 0 && s->p[me].folk >= 0 && !b) {
    int steps = sv_steps(s, me, land);
    if (!steps) bk_tip_line(t, "%s's home land: no reshaping needed", SV_SEAT_NAMES[me]);
    else bk_tip_line(t, "Reshaping to %s for %s: %d step%s, %d workers", SV_LAND_NAMES[sv_home(s, me)], SV_SEAT_NAMES[me], steps,
                     steps == 1 ? "" : "s", steps * sv_step_workers(s, me));
    if (!sv_reachable(s, me, h)) bk_tip_line(t, "Not next to %s's buildings (nor within shipping)", SV_SEAT_NAMES[me]);
  }
  if (legal != BK_MOVE_NONE && me >= 0) say_choice(s, me, legal, t);
}

static void say_path(const sv_state *s, int p, bk_tip_text *t) {
  t->kind = "path";
  bk_tip_title(t, "%s path", SV_PATH_NAMES[p]);
  char pay[112];
  sv_path_pay_words(pay, sizeof pay);
  bk_tip_line(t, "Send a sage: %d steps up (Dunewalkers %d)", SV_SAGE_STEPS, SV_SAGE_STEPS + 1);
  bk_tip_line(t, "%s; step %d needs a key, one player only", pay, SV_PATH_TOP);
  char line[112];
  size_t n = (size_t)snprintf(line, sizeof line, "Now:");
  for (int i = 0; i < s->players && n < sizeof line; i++) n += (size_t)snprintf(line + n, sizeof line - n, "%s %s %d", i ? "," : "", SV_SEAT_NAMES[i], s->p[i].path[p]);
  bk_tip_line(t, "%s", line);
  bk_tip_line(t, "At the end the top three on each path score %d, %d and %d points", SV_PATH_END_VP[0], SV_PATH_END_VP[1], SV_PATH_END_VP[2]);
}

static void say_power(const sv_state *s, int a, bk_tip_text *t) {
  int me = turn_seat();
  t->kind = "power";
  bk_tip_title(t, "Power action: %s", SV_POWER_NAMES[a]);
  char g[96], item[16];
  snprintf(item, sizeof item, "power%d", a);
  sv_gain_words(&SV_POWER_GAIN[a], g, sizeof g);
  if (!bk_tip_rule_dropped(item)) bk_tip_line(t, "Gives %s, at once", g); /* the rules check's control leaves it out */
  bk_tip_line(t, "Costs %d power from bowl III%s", me >= 0 ? sv_power_act_cost(s, me, a) : SV_POWER_COST[a], me >= 0 && s->p[me].folk == SV_F_KILNFOLK ? " (Kilnfolk pay 1 less)" : "");
  bk_tip_line(t, (s->power_used >> a) & 1 ? "Taken this round: free again next round" : "Free this round: one player may take it");
  bk_tip_card(t, SV_FACE_POWER0 + a);
}

static void say_boon(const sv_state *s, int b, bk_tip_text *t) {
  int o = s->boon_owner[b];
  t->kind = "boon";
  bk_tip_title(t, "Boon: %s", SV_BOON_NAMES[b]);
  if (o >= 0) {
    t->accent = seat_rgb(o);
    bk_tip_line(t, "Held by %s this round", SV_SEAT_NAMES[o]);
  } else bk_tip_line(t, "Free: whoever passes may swap their boon for it");
  if (s->boon_coins[b]) bk_tip_line(t, "%d coin%s on it, which come with it", s->boon_coins[b], s->boon_coins[b] == 1 ? "" : "s");
  char item[16];
  snprintf(item, sizeof item, "boon%d", b);
  if (!bk_tip_rule_dropped(item)) {
    const sv_boon_def *bd = &SV_BOON[b];
    char g[96];
    sv_gain_words(&bd->income, g, sizeof g);
    bk_tip_line(t, "Each round: %s", g);
    if (bd->free_step) bk_tip_line(t, "Once a round: a free reshaping step");
    if (bd->pass_vp) bk_tip_line(t, "On passing: %d point%s for each of your %ss", bd->pass_vp, bd->pass_vp == 1 ? "" : "s", SV_BUILD_NAMES[bd->pass_build]);
    if (bd->ship) bk_tip_line(t, "Shipping %d higher while you hold it", bd->ship);
  }
  bk_tip_card(t, SV_FACE_BOON0 + b);
}

static void say_round(const sv_state *s, int i, bk_tip_text *t) {
  const sv_round_tile *rt = &SV_ROUND_TILE[s->tiles[i]];
  t->kind = "round";
  bk_tip_title(t, "Round %d tile%s", i + 1, s->round == i + 1 ? " (now)" : s->round > i + 1 ? " (done)" : "");
  if (rt->build > 0) bk_tip_line(t, "Each %s built while it is up: %d points", SV_BUILD_NAMES[rt->build], rt->vp);
  else if (rt->build == 0) bk_tip_line(t, "Each reshaping step while it is up: %d points", rt->vp);
  else if (rt->build == -1) bk_tip_line(t, "Each town founded while it is up: %d points", rt->vp);
  else bk_tip_line(t, "Each sage sent up a path while it is up: %d points", rt->vp);
  if (i < SV_ROUNDS - 1)
    bk_tip_line(t, "End of the round: every %d steps on the %s path pay %d %s", rt->per, SV_PATH_NAMES[rt->path], rt->amount, REWARD[rt->reward]);
  else bk_tip_line(t, "The last round: no reward after it");
}

static void say_seat(const sv_state *s, int p, int field, bk_tip_text *t) {
  const sv_player *pl = &s->p[p];
  t->accent = seat_rgb(p);
  const char *name = SV_SEAT_NAMES[p];
  switch (field) {
  case 0: {
    const bk_seat *st = &SV.g->seat[p];
    t->kind = "seat";
    bk_tip_title(t, "%s%s, %d points", name, turn_seat() == p ? " (to play)" : "", pl->vp);
    bk_tip_line(t, "%s", st->kind == BK_SEAT_CPU ? LEVELS[st->level] : "A person");
    if (pl->folk >= 0) {
      bk_tip_line(t, "%s, home land %s: %s", SV_FOLK[pl->folk].name, SV_LAND_NAMES[pl->folk], SV_FOLK[pl->folk].ability);
      bk_tip_line(t, "With its keep: %s", SV_FOLK[pl->folk].keep);
    } else bk_tip_line(t, "No folk chosen yet");
    if (pl->passed && s->phase != SV_PH_OVER) bk_tip_line(t, "Passed this round");
    if (pl->keys) bk_tip_line(t, "%d key%s (from towns): open step 10 of a path", pl->keys, pl->keys == 1 ? "" : "s");
    break;
  }
  case 1: {
    sv_income in = sv_income_of(s, p);
    t->kind = "coins";
    bk_tip_title(t, "%s's coins: %d", name, pl->coins);
    bk_tip_line(t, "Pay for buildings, shipping, digging; every 3 left score 1 point");
    bk_tip_line(t, "Next round's income: %d", in.coins);
    break;
  }
  case 2: {
    sv_income in = sv_income_of(s, p);
    t->kind = "workers";
    bk_tip_title(t, "%s's workers: %d", name, pl->workers);
    bk_tip_line(t, "Pay for reshaping steps and buildings");
    bk_tip_line(t, "Next round's income: %d (1 plus one per cottage)", in.workers);
    break;
  }
  case 3: {
    sv_income in = sv_income_of(s, p);
    t->kind = "sages";
    bk_tip_title(t, "%s's sages: %d", name, pl->sages);
    bk_tip_line(t, "Send one up a path, or pay for shipping and digging");
    bk_tip_line(t, "Next round's income: %d (shrines and the sanctum)", in.sages);
    break;
  }
  case 4:
    t->kind = "shipping";
    bk_tip_title(t, "%s's shipping: %d", name, pl->ship + (pl->boon == 6));
    bk_tip_line(t, "Settle across this many river hexes; it also joins networks across rivers");
    bk_tip_line(t, "Improve it: 1 sage and 4 coins");
    break;
  case 5:
    t->kind = "digging";
    bk_tip_title(t, "%s's digging: %d workers a step", name, sv_step_workers(s, p));
    bk_tip_line(t, "Each step of reshaping land costs this many workers");
    bk_tip_line(t, "Improve it: 2 workers, 5 coins and 1 sage (6 points)");
    break;
  default: {
    int b = field - 6;
    static const char *const NUM[3] = { "I", "II", "III" };
    t->kind = "bowl";
    bk_tip_title(t, "%s's power bowl %s: %d", name, NUM[b], pl->bowl[b]);
    if (b == 2) bk_tip_line(t, "Spend it on power actions, or to make up what you lack: a coin costs 1, a worker 3, a sage 5");
    else bk_tip_line(t, "Gaining power moves tokens from bowl I to II, then II to III");
    bk_tip_line(t, "Burning: two tokens leave bowl II, one reaches bowl III");
    break;
  }
  }
}

/* the rules check (BK_TIP_RULES=1): power actions, boons, round tiles, paths, town tiles and folks say their rules
 * with every number from the tables the rules read (SV_POWER_GAIN, SV_BOON, SV_ROUND_TILE, SV_PATH_*, SV_TOWN_GIFT,
 * SV_FOLK) */
/* (pre: a word the rule's own line holds, so a title that names the same numbers cannot stand in for it) */
static void expect_gain(const bk_tip_text *t, const char *item, const sv_gain *g, const char *pre) {
  char need[64];
  if (g->vp) snprintf(need, sizeof need, "%s %d point", pre, g->vp), bk_tip_rule_expect(t, item, need);
  if (g->coins) snprintf(need, sizeof need, "%s %d coin", pre, g->coins), bk_tip_rule_expect(t, item, need);
  if (g->workers) snprintf(need, sizeof need, "%s %d worker", pre, g->workers), bk_tip_rule_expect(t, item, need);
  if (g->sages) snprintf(need, sizeof need, "%s %d sage", pre, g->sages), bk_tip_rule_expect(t, item, need);
  if (g->power) snprintf(need, sizeof need, "%s %d power", pre, g->power), bk_tip_rule_expect(t, item, need);
  if (g->steps) snprintf(need, sizeof need, "%s %d free reshaping step", pre, g->steps), bk_tip_rule_expect(t, item, need);
}
static void rules_check(const sv_state *s) {
  bk_tip_rules_reset();
  char item[16], need[64];
  bk_tip_text t;
  for (int a = 0; a < SV_POWER_ACTS; a++) {
    memset(&t, 0, sizeof t);
    say_power(s, a, &t);
    snprintf(item, sizeof item, "power%d", a);
    expect_gain(&t, item, &SV_POWER_GAIN[a], "gives");
    snprintf(need, sizeof need, "costs %d power", SV_POWER_COST[a] - (turn_seat() >= 0 && s->p[turn_seat()].folk == SV_F_KILNFOLK));
    bk_tip_rule_expect(&t, item, need);
  }
  for (int b = 0; b < SV_BOONS; b++) {
    const sv_boon_def *bd = &SV_BOON[b];
    memset(&t, 0, sizeof t);
    say_boon(s, b, &t);
    snprintf(item, sizeof item, "boon%d", b);
    expect_gain(&t, item, &bd->income, "each round");
    if (bd->free_step) bk_tip_rule_expect(&t, item, "free reshaping step once a round");
    if (bd->pass_vp) snprintf(need, sizeof need, "passing %d point %s", bd->pass_vp, SV_BUILD_NAMES[bd->pass_build]), bk_tip_rule_expect(&t, item, need);
    if (bd->ship) snprintf(need, sizeof need, "shipping %d higher", bd->ship), bk_tip_rule_expect(&t, item, need);
  }
  for (int i = 0; i < SV_ROUNDS; i++) {
    const sv_round_tile *rt = &SV_ROUND_TILE[s->tiles[i]];
    memset(&t, 0, sizeof t);
    say_round(s, i, &t);
    snprintf(item, sizeof item, "round%d", i);
    snprintf(need, sizeof need, "%d points", rt->vp), bk_tip_rule_expect(&t, item, need);
    if (i < SV_ROUNDS - 1) snprintf(need, sizeof need, "every %d steps %s pay %d %s", rt->per, SV_PATH_NAMES[rt->path], rt->amount, REWARD[rt->reward]), bk_tip_rule_expect(&t, item, need);
  }
  for (int p = 0; p < SV_PATHS; p++) {
    memset(&t, 0, sizeof t);
    say_path(s, p, &t);
    snprintf(item, sizeof item, "path%d", p);
    for (int i = 0; i < SV_PATH_PAYS; i++) snprintf(need, sizeof need, "steps %d pay %d power", SV_PATH_AT[i], SV_PATH_POWER[i]), bk_tip_rule_expect(&t, item, need);
    snprintf(need, sizeof need, "%d steps up", SV_SAGE_STEPS), bk_tip_rule_expect(&t, item, need);
    snprintf(need, sizeof need, "score %d %d %d points", SV_PATH_END_VP[0], SV_PATH_END_VP[1], SV_PATH_END_VP[2]), bk_tip_rule_expect(&t, item, need);
  }
  for (int a = 0; a < SV_TOWN_KINDS; a++) {
    memset(&t, 0, sizeof t);
    say_choice(s, 0, sv_mv(SV_MV_TOWN, a, 0), &t);
    snprintf(item, sizeof item, "town%d", a);
    expect_gain(&t, item, &SV_TOWN_GIFT[a], "town");
  }
  for (int f = 0; f < SV_FOLKS; f++) {
    memset(&t, 0, sizeof t);
    say_choice(s, 0, sv_mv(SV_MV_FOLK, f, 0), &t);
    snprintf(item, sizeof item, "folk%d", f);
    bk_tip_rule_expect(&t, item, SV_FOLK[f].ability);
    bk_tip_rule_expect(&t, item, SV_FOLK[f].keep);
  }
}

static bool describe(int thing, bk_tip_text *t, void *user) {
  (void)user;
  if (!SV.g->match) { t->absent = true; return false; }
  const sv_state *s = sv_game_state(SV.g);
  int me = turn_seat();
  if (thing < BK_TIP_REGION) {
    if (thing >= SV_TARGETS || SV.g->tmove[thing] == BK_MOVE_NONE) { t->absent = true; return false; }
    bk_move m = SV.g->tmove[thing];
    if (thing < SV_T_PATH0) {
      t->kind = "option";
      int face = sv_option_face(s, m);
      bk_tip_title(t, "Choice");
      if (me >= 0) say_choice(s, me, m, t);
      if (t->nlines) { /* the first line is the clearest title */
        char first[112];
        snprintf(first, sizeof first, "%s", t->lines[0]);
        char *colon = strchr(first, ':');
        if (colon && colon - first < 48 && colon[1] == ' ' && colon[2]) { /* "Name: what it does": the name heads the box */
          *colon = 0;
          bk_tip_title(t, "%s", first);
          char rest[112];
          snprintf(rest, sizeof rest, "%c%s", (colon[2] >= 'a' && colon[2] <= 'z') ? colon[2] - 32 : colon[2], colon + 3);
          snprintf(t->lines[0], sizeof t->lines[0], "%s", rest);
        } else if (strlen(first) < 48) bk_tip_title(t, "%s", first);
      }
      bk_tip_card(t, face);
    } else if (thing < SV_T_POWER0) say_path(s, thing - SV_T_PATH0, t);
    else if (thing < SV_T_BOON0) say_power(s, thing - SV_T_POWER0, t);
    else if (thing < SV_T_HEX0) say_boon(s, thing - SV_T_BOON0, t);
    else say_hex(s, thing - SV_T_HEX0, t, m);
    return true;
  }
  int r = thing - BK_TIP_REGION;
  if (r < R_PATH0) {
    if (r >= sv_map()->nhex) { t->absent = true; return false; }
    say_hex(s, r, t, BK_MOVE_NONE);
  } else if (r < R_POWER0) say_path(s, r - R_PATH0, t);
  else if (r < R_BOON0) say_power(s, r - R_POWER0, t);
  else if (r < R_ROUND0) say_boon(s, r - R_BOON0, t);
  else if (r < R_SEAT0) say_round(s, r - R_ROUND0, t);
  else say_seat(s, (r - R_SEAT0) / R_SEAT_FIELDS, (r - R_SEAT0) % R_SEAT_FIELDS, t);
  return true;
}

void sv_tips_init(void) { TIP = bk_tip_new(&(bk_tip_desc){ .describe = describe, .kinds = KINDS, .face_kinds = FACES, .radius = 34 }); }

void sv_tips_draw(float dt, bool covered) {
  if (!TIP) return;
  if (bk_tip_rules_on() && SV.g->match) rules_check(sv_game_state(SV.g));
  if (covered || !SV.g->match || bk_match_over(SV.g->match)) { bk_tip_hide(TIP, dt); return; }
  const sv_state *s = sv_game_state(SV.g);
  cw_vec2 sz = cw_r2d_canvas_size();
  /* the table: hexes, path columns, power actions, boons in this game */
  for (int h = 0; h < sv_map()->nhex; h++) {
    t3_vec3 c = sv_hex_at(h, sv_ground(s->terrain[h]));
    bk_tip_region(TIP, R_HEX0 + h, box_of(c, SV_HEX_SIZE * 0.6f, SV_HEX_SIZE * 0.6f));
  }
  for (int p = 0; p < SV_PATHS; p++) {
    t3_vec3 a = sv_path_step_at(p, 0), b = sv_path_step_at(p, SV_PATH_TOP);
    bk_tip_region(TIP, R_PATH0 + p, box_of((t3_vec3){ a.x, a.y, (a.z + b.z) * 0.5f }, SV_PATH_W * 0.45f, fabsf(a.z - b.z) * 0.5f + 0.3f));
  }
  for (int a = 0; a < SV_POWER_ACTS; a++) bk_tip_region(TIP, R_POWER0 + a, box_of(sv_power_at(a), SV_TILE * 0.5f, SV_TILE * 0.5f));
  for (int b = 0; b < SV_BOONS; b++)
    if (s->boon_owner[b] != -2) bk_tip_region(TIP, R_BOON0 + b, box_of(sv_boon_at(s, b), SV_TILE * 0.5f, SV_TILE * 0.5f));
  /* the HUD: round tiles, then each seat's panel and its parts (the later wins under the pointer) */
  if (s->round > 0)
    for (int i = 0; i < SV_ROUNDS; i++) bk_tip_region(TIP, R_ROUND0 + i, sv_hud_round_rect(i));
  for (int p = 0; p < s->players; p++) {
    cw_rect r = sv_hud_panel_rect(p);
    float u = r.h;
    int base = R_SEAT0 + p * R_SEAT_FIELDS;
    bk_tip_region(TIP, base, r);
    for (int k = 0; k < 3; k++)
      bk_tip_region(TIP, base + 1 + k, cw_rect_make(r.x + u * 0.29f + (float)k * r.w * 0.19f - u * 0.12f, r.y + u * 0.47f, r.w * 0.17f, u * 0.26f));
    float sx = r.x + r.w * 0.8f;
    bk_tip_region(TIP, base + 4, cw_rect_make(sx - u * 0.1f, r.y + u * 0.47f, r.w * 0.19f, u * 0.24f));
    bk_tip_region(TIP, base + 5, cw_rect_make(sx - u * 0.1f, r.y + u * 0.73f, r.w * 0.19f, u * 0.24f));
    for (int b = 0; b < 3; b++) {
      cw_vec2 c = sv_hud_bowl_point(p, b);
      bk_tip_region(TIP, base + 6 + b, cw_rect_make(c.x - r.w * 0.075f, c.y - u * 0.1f, r.w * 0.15f, u * 0.2f));
    }
  }
  int turn = bk_match_turn(SV.g->match);
  bool person = turn >= 0 && !sv_game_is_cpu(SV.g, turn);
  if (person) bk_tip_keepout(TIP, sv_hud_panel_rect(turn));
  bk_tip_keepout(TIP, cw_rect_make(0, sz.y * 0.855f, sz.x, sz.y * 0.145f)); /* the band: the choice in words and the prompt */
  bk_tip_draw(TIP, SV.g->sel, person ? turn : -1, dt);
}
