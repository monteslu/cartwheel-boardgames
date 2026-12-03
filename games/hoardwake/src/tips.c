/* Hoardwake tooltips (bk_tip.h): whatever a person's cursor is on, or the pointer rests on, in words beside it.
 *
 * The inventory (TIP_KINDS):
 *   card       a card: in the deep row, in the reserve, one to remove, in a burglar's open hand or played strip (its
 *              face big: cost, effects, points, danger)
 *   slot       an empty place in the deep row
 *   room       a room of the warren and the gate: what it holds, who is there, the way in when it is a choice now
 *   plate      a plate: end the turn, take the treasure, a shop's goods, done removing
 *   seat       a burglar's panel: wounds, noise, points, gold, treasure, goods, deck
 *   dragon     the dragon's anger and how many cubes it draws
 *   bag        the cubes in the dragon's bag
 *   countdown  the countdown after the first burglar is out
 *   treasures  the treasures still in the warren
 *   pool       this turn's skill, swords, boots and rune steps
 *   warren     the warren deck behind the deep row
 * The deep row's words come from the focus panel's own words (view_focus_words), so the two never disagree; the
 * panel keeps the longer text and the tooltip never covers it (a keep-out). */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "boardkit/bk_shell.h"
#include "boardkit/bk_tip.h"
#include "boardkit/bk_view.h"
#include "layout.h"
#include "tips.h"
#include "view.h"

static const char *const TIP_KINDS[] = { "card", "slot", "room", "plate", "seat", "dragon", "bag", "countdown", "treasures", "pool", "warren", NULL };
static const char *const TIP_FACES[] = { "card", NULL };
static const char *const BURGLARS[HW_MAX_P] = { "Wren", "Corvin", "Isolde", "Moth" };

enum { TH_TARGET, TH_HAND, TH_ROOM, TH_SEAT, TH_DRAGON, TH_BAG, TH_COUNTDOWN, TH_TREASURES, TH_POOL, TH_WARREN };
typedef struct thing { int8_t what, a, b; } thing;

static struct {
  bk_tip *tip;
  const hg_game *g;
  thing region[BK_TIP_REGIONS_MAX];
  int nregions;
} T;

/* text split into tooltip lines at sentence ends */
static void lines_of(bk_tip_text *t, const char *s) {
  char buf[240];
  snprintf(buf, sizeof buf, "%s", s);
  char *p = buf;
  while (*p) {
    while (*p == ' ') p++;
    if (!*p) break;
    char *e = strstr(p, ". ");
    if (e) e[1] = 0;
    bk_tip_line(t, "%s", p);
    if (!e) break;
    p = e + 2;
  }
}

static void card_face_fn(int th, cw_rect r, void *user);
static cw_rect stage(float x, float y, float w, float h);
static cw_rect room_rect(int r);

/* the rules check's control: this card's rule words left out */
static bool card_dropped(int c) {
  char item[16];
  snprintf(item, sizeof item, "card%d", c);
  return c >= 0 && bk_tip_rule_dropped(item);
}

static void card_words(int c, bk_tip_text *t) {
  hg_target fake = { .kind = TG_RES, .value = c };
  char title[64], sub[96], body[220];
  view_focus_words(T.g, &fake, title, sub, body);
  t->kind = "card";
  bk_tip_title(t, "%s", title);
  if (sub[0]) bk_tip_line(t, "%s", sub);
  if (!card_dropped(c)) lines_of(t, body);
  t->face = card_face_fn, t->face_aspect = LY_ROW_W / LY_ROW_H;
}

static int card_of(thing x) {
  const hg_game *g = T.g;
  const hw_state *s = &g->shown;
  if (x.what == TH_HAND) return x.b;
  if (x.what != TH_TARGET || x.a >= g->ntargets) return -1;
  const hg_target *tg = &g->target[x.a];
  if (tg->kind == TG_ROW) return s->row[tg->value];
  if (tg->kind == TG_RES || tg->kind == TG_TRASH) return tg->value;
  return -1;
}
static thing thing_of(int th) { return th >= BK_TIP_REGION ? T.region[th - BK_TIP_REGION] : (thing){ TH_TARGET, (int8_t)th, 0 }; }
static void card_face_fn(int th, cw_rect r, void *user) {
  (void)user;
  int c = card_of(thing_of(th));
  if (c >= 0) view_paint_card(c, r);
}

static void room_words(int r, bk_tip_text *t) {
  const hw_state *s = &T.g->shown;
  t->kind = "room";
  if (r == HW_OUTSIDE) {
    bk_tip_title(t, "The gate");
    bk_tip_line(t, "Walk out holding a treasure: safe, and 20 points for escaping");
  } else {
    bk_tip_title(t, "%s%s", HW_ROOM[r].name, HW_ROOM[r].deep ? " (depths)" : "");
    if (HW_ROOM[r].kind == RM_TREASURE) {
      if (s->treasure[r]) bk_tip_line(t, "A treasure worth %d points lies here", HW_ROOM[r].value);
      else bk_tip_line(t, "Its treasure is taken");
    } else if (HW_ROOM[r].kind == RM_MINOR || HW_ROOM[r].kind == RM_MAJOR) {
      lines_of(t, view_room_text(r));
      if (!s->cache[r]) bk_tip_line(t, "Its cache is opened");
    } else if (view_room_text(r)[0]) lines_of(t, view_room_text(r));
    if (HW_ROOM[r].deep) bk_tip_line(t, "In the depths: knocked out here, a burglar scores nothing");
  }
  char who[96] = "";
  for (int p = 0; p < s->players; p++)
    if (s->status[p] == ST_IN && s->room[p] == r) {
      size_t l = strlen(who);
      snprintf(who + l, sizeof who - l, "%s%s", l ? ", " : "", BURGLARS[p]);
    }
  if (who[0]) bk_tip_line(t, "Here: %s", who);
}

static bool target_words(int i, bk_tip_text *t) {
  const hg_game *g = T.g;
  const hw_state *s = &g->shown;
  if (i < 0 || i >= g->ntargets) { t->absent = true; return false; }
  const hg_target *tg = &g->target[i];
  char title[64], sub[96], body[220];
  /* the whole thing on screen, so the box never covers it */
  cw_vec2 at = hg_unstage(g, tg->at);
  if (tg->kind == TG_ROW) t->bounds = stage(ly_row_x(tg->value), ly_row_y(tg->value), LY_ROW_W, LY_ROW_H);
  else if (tg->kind == TG_RES) t->bounds = stage(ly_res_x(tg->value - C_SELLSWORD), ly_res_y(tg->value - C_SELLSWORD), LY_ROW_W, LY_RES_H);
  else if (tg->kind == TG_PLATE) t->bounds = stage(at.x - LY_PLATE_W * 0.5f, at.y - LY_PLATE_H * 0.5f, LY_PLATE_W, LY_PLATE_H);
  else if (tg->kind == TG_TRASH) t->bounds = stage(at.x - 32, at.y - 16, 64, 44);
  else if (tg->kind == TG_ROOM) t->bounds = room_rect(tg->value);
  switch (tg->kind) {
  case TG_ROW:
    if (s->row[tg->value] < 0) {
      t->kind = "slot";
      bk_tip_title(t, "Empty place in the deep row");
      bk_tip_line(t, "Refills from the warren deck at the end of the turn");
      return true;
    }
    /* fall through */
  case TG_RES:
  case TG_TRASH: {
    int c = card_of((thing){ TH_TARGET, (int8_t)i, 0 });
    view_focus_words(g, tg, title, sub, body);
    t->kind = "card";
    bk_tip_title(t, "%s", title);
    if (sub[0]) bk_tip_line(t, "%s", sub);
    if (!card_dropped(c)) lines_of(t, body);
    if (tg->kind == TG_RES) {
      if (c == C_RAT) bk_tip_line(t, "Reserve: always here to fight");
      else bk_tip_line(t, "Reserve: always here, %d left", s->stock[c - C_SELLSWORD]);
    }
    if (tg->kind != TG_TRASH && !tg->on && g->mode == UI_ACT && !g->over) bk_tip_line(t, "Not a choice now: too dear for this turn's skill or swords");
    t->face = card_face_fn, t->face_aspect = LY_ROW_W / LY_ROW_H;
    return true;
  }
  case TG_ROOM: {
    view_focus_words(g, tg, title, sub, body);
    room_words(tg->value, t);
    if (sub[0]) bk_tip_line(t, "Way in: %s", sub);
    return true;
  }
  case TG_PLATE:
  case TG_SETUP:
    view_focus_words(g, tg, title, sub, body);
    t->kind = "plate";
    bk_tip_title(t, "%s", title[0] ? title : "Begin");
    if (sub[0]) bk_tip_line(t, "%s", sub);
    lines_of(t, body);
    if (!tg->on) bk_tip_line(t, "Not a choice now");
    return true;
  default: return false;
  }
}

static bool thing_words(thing x, bk_tip_text *t) {
  const hg_game *g = T.g;
  const hw_state *s = &g->shown;
  switch (x.what) {
  case TH_TARGET: return target_words(x.a, t);
  case TH_HAND: {
    card_words(x.b, t);
    int p = x.a;
    bool playing = p == s->cur && !g->over;
    bk_tip_line(t, playing ? "%s played it this turn" : "In %s's open hand: played at the start of the next turn", BURGLARS[p]);
    t->accent = bk_seat_color(p);
    return true;
  }
  case TH_ROOM: {
    /* a room the table offers now speaks as its target */
    for (int i = 0; i < g->ntargets; i++)
      if (g->target[i].kind == TG_ROOM && g->target[i].value == x.a && g->target[i].on) return target_words(i, t);
    room_words(x.a, t);
    return true;
  }
  case TH_SEAT: {
    int p = x.a;
    t->kind = "seat";
    t->accent = bk_seat_color(p);
    bool now = p == s->cur && !g->over && s->status[p] == ST_IN;
    bk_tip_title(t, "%s%s", BURGLARS[p], now ? ", to play" : "");
    if (hg_cpu(g, p)) bk_tip_line(t, "Computer, %s", hg_level_name(g->level[p]));
    else bk_tip_line(t, "A person");
    const char *where = s->status[p] == ST_ESCAPED ? "Escaped" : s->status[p] == ST_OUT ? (s->ko_deep[p] ? "Knocked out in the depths: no points" : "Knocked out, dragged out by the villagers")
                      : s->room[p] == HW_OUTSIDE ? "At the gate" : HW_ROOM[s->room[p]].deep ? "In the depths" : "In the upper halls";
    bk_tip_line(t, "%s", where);
    bk_tip_line(t, "Wounds %d of %d; %d noise cube%s in the tray", s->wounds[p], HW_HEALTH, s->pile[p], s->pile[p] == 1 ? "" : "s");
    char carry[64] = "no treasure";
    for (int k = 0; k < 2; k++)
      if (s->carry[p][k] != HW_NO) {
        if (k == 0) snprintf(carry, sizeof carry, "a treasure of %d", HW_ROOM[s->carry[p][k]].value);
        else { size_t l = strlen(carry); snprintf(carry + l, sizeof carry - l, " and one of %d", HW_ROOM[s->carry[p][k]].value); }
      }
    bk_tip_line(t, "%d gold, %s%s%s%s", s->gold[p], carry, s->keys[p] ? ", a key" : "", s->satchels[p] ? ", a satchel" : "", s->crown_pts[p] ? ", a crown" : "");
    bk_tip_line(t, "%d points now; %d cards in deck and discards", hw_score(s, p), hw_count(s, p, Z_DECK) + hw_count(s, p, Z_DISC));
    return true;
  }
  case TH_DRAGON:
    t->kind = "dragon";
    bk_tip_title(t, "The dragon");
    bk_tip_line(t, "Anger %d: when it wakes it draws %d cubes from its bag", s->rage + 1, hw_wake_size(s, 0));
    bk_tip_line(t, "Each treasure taken makes it angrier");
    if (hw_danger(s)) bk_tip_line(t, "Danger cards in the row add %d", hw_danger(s));
    bk_tip_line(t, "A card with the dragon's mark coming into the row wakes it");
    return true;
  case TH_BAG: {
    t->kind = "bag";
    bk_tip_title(t, "The dragon's bag");
    bk_tip_line(t, "%d of its own black cubes", s->bag_dragon);
    char each[96] = "";
    for (int p = 0; p < s->players; p++) {
      size_t l = strlen(each);
      snprintf(each + l, sizeof each - l, "%s%s %d", p ? ", " : "", BURGLARS[p], s->bag[p]);
    }
    bk_tip_line(t, "%s", each);
    bk_tip_line(t, "Each of your cubes drawn is a wound; noise in the tray goes in when it wakes");
    return true;
  }
  case TH_COUNTDOWN:
    t->kind = "countdown";
    bk_tip_title(t, "The countdown");
    if (s->cd_holder >= 0) bk_tip_line(t, "Running: %s is out, step %d of 4", BURGLARS[s->cd_holder], s->cd_step);
    else bk_tip_line(t, "Starts when the first burglar is out");
    bk_tip_line(t, "Steps one to three wake the dragon with one, two, then three cubes more");
    bk_tip_line(t, "Step four knocks out everyone still inside");
    return true;
  case TH_TREASURES: {
    t->kind = "treasures";
    bk_tip_title(t, "Treasures left in the warren");
    char list[96] = "";
    int n = 0;
    for (int r = 0; r < HW_ROOMS; r++)
      if (HW_ROOM[r].kind == RM_TREASURE && s->treasure[r]) {
        size_t l = strlen(list);
        snprintf(list + l, sizeof list - l, "%s%d", n++ ? ", " : "", HW_ROOM[r].value);
      }
    if (n) bk_tip_line(t, "%d left, worth %s points", n, list);
    else bk_tip_line(t, "None left");
    return true;
  }
  case TH_POOL: {
    static const char *const NAME[4] = { "Skill", "Swords", "Boots", "Rune steps" };
    static const char *const DOES[4] = { "Buys cards from the deep row and the reserve", "Fight monsters and pay a tunnel's fangs",
                                         "Walk tunnels: one or two each", "Step to a next room ignoring fangs and monsters" };
    int v[4] = { s->skill, s->sword, s->boot, s->rune };
    t->kind = "pool";
    bk_tip_title(t, "%s this turn: %d", NAME[x.a], v[x.a]);
    bk_tip_line(t, "%s", DOES[x.a]);
    if (x.a == 2 && s->stopped) bk_tip_line(t, "A crystal cave stopped the walking for this turn");
    return true;
  }
  case TH_WARREN: {
    int left = 0;
    for (int c = 0; c < HW_NCARDS; c++) left += s->warren[c];
    t->kind = "warren";
    bk_tip_title(t, "The warren deck");
    bk_tip_line(t, "%d card%s left to fill the deep row", left, left == 1 ? "" : "s");
    bk_tip_line(t, "A new card with the dragon's mark wakes the dragon");
    return true;
  }
  default: return false;
  }
}

/* the rules check (BK_TIP_RULES=1): every card says its rule, every number from HW_CARD */
static void rules_check(void) {
  bk_tip_rules_reset();
  char item[16], need[64];
  for (int c = 0; c < HW_NCARDS; c++) {
    const hw_card *d = &HW_CARD[c];
    bk_tip_text t;
    memset(&t, 0, sizeof t);
    card_words(c, &t);
    snprintf(item, sizeof item, "card%d", c);
#define EXPECT(...) (snprintf(need, sizeof need, __VA_ARGS__), bk_tip_rule_expect(&t, item, need))
    if (d->kind == K_MONSTER) EXPECT("needs %d swords", d->cost);
    else if (d->kind != K_START) EXPECT("costs %d skill", d->cost);
    if (d->skill) EXPECT("%d skill", d->skill);
    if (d->sword) EXPECT("%d sword", d->sword);
    if (d->boot) EXPECT("%d boot", d->boot);
    if (d->gold) EXPECT("%d gold", d->gold);
    if (d->rune) EXPECT("%d rune step", d->rune);
    if (d->draw) EXPECT("draw %d card", d->draw);
    if (d->heal) EXPECT("heal %d wound", d->heal);
    if (d->trash) EXPECT("remove %d card", d->trash);
    if (d->noise > 0) EXPECT("makes %d noise", d->noise);
    if (d->noise < 0) EXPECT("hushes %d noise", -d->noise);
    if (d->pts) EXPECT("worth %d point", d->pts);
    if (d->acq_noise) EXPECT("buying makes %d noise", d->acq_noise);
    if (d->danger) EXPECT("danger %d more cube", d->danger);
    if (d->mark) EXPECT("wakes the dragon");
    if (d->fx == FX_RINGLEADER) EXPECT("each other hero");
    if (d->fx == FX_GONG) EXPECT("every rival makes %d noise", HW_GONG_NOISE);
    if (d->kind == K_DEVICE) EXPECT("used at once then gone");
#undef EXPECT
  }
}

static bool describe(int th, bk_tip_text *t, void *user) {
  (void)user;
  if (!T.g || !T.g->match) return false;
  if (th >= BK_TIP_REGION) {
    int id = th - BK_TIP_REGION;
    return id < T.nregions && thing_words(T.region[id], t);
  }
  return target_words(th, t);
}

static void region(thing x, cw_rect r) {
  if (T.nregions >= BK_TIP_REGIONS_MAX || !(r.w > 0) || !(r.h > 0)) return;
  cw_vec2 sz = cw_r2d_canvas_size();
  if (r.x + r.w < 0 || r.y + r.h < 0 || r.x > sz.x || r.y > sz.y) return;
  T.region[T.nregions] = x;
  bk_tip_region(T.tip, T.nregions++, r);
}
/* a stage rectangle (1280 x 720 units) on the canvas */
static cw_rect stage(float x, float y, float w, float h) {
  cw_vec2 a = hg_stage(T.g, x, y), b = hg_stage(T.g, x + w, y + h);
  return cw_rect_make(a.x, a.y, b.x - a.x, b.y - a.y);
}
static cw_rect room_rect(int r) {
  t3_vec3 c = ly_room(r);
  float h = 0.62f * LY_GRID, x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
  for (int i = 0; i < 4; i++) {
    cw_vec2 q = hg_project(T.g, (t3_vec3){ c.x + (i & 1 ? h : -h), c.y, c.z + (i & 2 ? h : -h) });
    x0 = fminf(x0, q.x), y0 = fminf(y0, q.y), x1 = fmaxf(x1, q.x), y1 = fmaxf(y1, q.y);
  }
  return cw_rect_make(x0, y0, x1 - x0, y1 - y0);
}

void hw_tips_init(void) {
  T.tip = bk_tip_new(&(bk_tip_desc){ .describe = describe, .kinds = TIP_KINDS, .face_kinds = TIP_FACES });
}

void hw_tips_draw(const hg_game *g, float dt) {
  T.g = g;
  T.nregions = 0;
  if (bk_tip_rules_on() && g->match) rules_check();
  if (!g->match || g->mode == UI_SETUP || g->help || g->over) { bk_tip_hide(T.tip, dt); return; } /* a card or the end over the table */
  const hw_state *s = &g->shown;
  /* the board: every room and the gate */
  for (int r = 0; r < HW_ROOMS; r++) region((thing){ TH_ROOM, (int8_t)r, 0 }, room_rect(r));
  region((thing){ TH_ROOM, HW_OUTSIDE, 0 }, room_rect(HW_OUTSIDE));
  /* the burglars down the left, each card of an open hand (or the played strip) */
  for (int p = 0; p < g->players; p++) {
    cw_rect pr;
    float sk;
    cw_vec2 h0;
    view_seat_panel(g->players, p, &pr, &sk, &h0); /* fewer burglars: a taller, grown panel */
    float x = pr.x, w = pr.w;
    region((thing){ TH_SEAT, (int8_t)p, 0 }, stage(x, pr.y, w, pr.h));
    if (s->status[p] != ST_IN) continue;
    bool turn = p == s->cur && !g->over;
    float hx = h0.x, hy = h0.y;
    for (int c = 0; c < HW_NCARDS; c++) {
      int n = turn ? s->played[c] : s->zone[p][Z_HAND][c];
      for (int k = 0; k < n && hx < x + w - 46 * sk; k++) region((thing){ TH_HAND, (int8_t)p, (int8_t)c }, stage(hx, hy, 44 * sk, 26 * sk)), hx += 48 * sk;
    }
  }
  /* the dragon's panel */
  float dx = LY_PL_X, dy = LY_DR_Y, dw = LY_PL_W;
  region((thing){ TH_DRAGON, 0, 0 }, stage(dx, dy, dw, 90));
  region((thing){ TH_BAG, 0, 0 }, stage(dx, dy + 92, dw, 28));
  region((thing){ TH_COUNTDOWN, 0, 0 }, stage(dx, dy + 120, dw, 50));
  region((thing){ TH_TREASURES, 0, 0 }, stage(dx, dy + 170, dw, 712 - LY_DR_Y - 170));
  /* the deep row's header, this turn's pools */
  region((thing){ TH_WARREN, 0, 0 }, stage(LY_ROW_X, 8, 2 * LY_ROW_W + LY_ROW_GAP, 28));
  for (int i = 0; i < 4; i++) region((thing){ TH_POOL, (int8_t)i, 0 }, stage(LY_POOL_X + 36 + (float)i * 72 - 34, LY_POOL_Y - 4, 68, 60));
  /* the row, the reserve, the plates and the cards to remove: each its target's own rectangle */
  for (int i = 0; i < g->ntargets; i++) {
    const hg_target *tg = &g->target[i];
    cw_vec2 at = hg_unstage(g, tg->at);
    if (tg->kind == TG_ROW) region((thing){ TH_TARGET, (int8_t)i, 0 }, stage(ly_row_x(tg->value), ly_row_y(tg->value), LY_ROW_W, LY_ROW_H));
    else if (tg->kind == TG_RES) {
      int r = tg->value - C_SELLSWORD;
      region((thing){ TH_TARGET, (int8_t)i, 0 }, stage(ly_res_x(r), ly_res_y(r), LY_ROW_W, LY_RES_H));
    } else if (tg->kind == TG_PLATE && !hg_busy(g) && !g->dirty) region((thing){ TH_TARGET, (int8_t)i, 0 }, stage(at.x - LY_PLATE_W * 0.5f, at.y - LY_PLATE_H * 0.5f, LY_PLATE_W, LY_PLATE_H));
    else if (tg->kind == TG_TRASH && !hg_busy(g) && !g->dirty) region((thing){ TH_TARGET, (int8_t)i, 0 }, stage(at.x - 32, at.y - 16, 64, 44));
  }
  /* the person's own panel and the focus panel (the longer words) stay clear */
  bool person = g->turn >= 0 && !hg_cpu(g, g->turn) && !hg_busy(g);
  if (person) {
    cw_rect pr;
    float sk;
    cw_vec2 h0;
    view_seat_panel(g->players, g->turn, &pr, &sk, &h0);
    bk_tip_keepout(T.tip, stage(pr.x, pr.y, pr.w, pr.h));
  }
  bk_tip_keepout(T.tip, stage(LY_ROW_X - 8, LY_FOCUS_Y, 2 * LY_ROW_W + LY_ROW_GAP + 16, 712 - LY_FOCUS_Y));
  /* the prompt bar (what to do, and the buttons), the dragon's panel, the turn's pools and every other seat's panel:
   * covered only when nothing else will do */
  bk_tip_avoid(T.tip, stage(642 - 302, LY_LINE_Y - 4, 604, 48));
  bk_tip_avoid(T.tip, stage(LY_PL_X, LY_DR_Y, LY_PL_W, 712 - LY_DR_Y));
  bk_tip_avoid(T.tip, stage(LY_POOL_X - 10, LY_POOL_Y - 16, 300, 96));
  for (int p = 0; p < g->players; p++) {
    if (person && p == g->turn) continue;
    cw_rect pr;
    float sk;
    cw_vec2 h0;
    view_seat_panel(g->players, p, &pr, &sk, &h0);
    bk_tip_avoid(T.tip, stage(pr.x, pr.y, pr.w, pr.h));
  }
  bk_tip_draw(T.tip, g->sel, person ? hg_input_seat(g) : -1, dt);
}
