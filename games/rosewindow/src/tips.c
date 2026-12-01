/* Rose Window tooltips (boardkit/bk_tip.h): whatever the pad cursor is on or the pointer rests on, in words, with the
 * face of a die, a pane, a window or a card drawn big above them, and the close look while {look} is held.
 *
 * The inventory (kinds):
 *   die     a die in the pool: its colour and number, how many of the panes of the seat to move it fits, the dice of
 *           its colour still in the bag, whose own colour it is
 *   pane    a pane of a seat's window: its mark (a colour, a number or open) or the die set in it, whether the die in
 *           hand fits there, what an empty pane costs at the end
 *   window  a seat's whole window: its frame's name and difficulty, dice set, empty panes, its score so far
 *   frame   one of the two frames offered at setup: its name, difficulty, starting favour and its marks
 *   goal    a shared goal card: what it scores, and what each window scores from it now
 *   tool    a tool card: what it does, its price now, how often it was used, whether the seat to move can use it
 *   bell    the pass bell: ringing it passes
 *   choice  a step of a choice that is not a thing on the table: put the die back, take the tool back, lower or raise
 *   bag     the bag: the dice left in it by colour, how many come out a round
 *   favour  a seat's favour beads (and the favour number on its plate): how many, what they pay for and score
 *   colour  a seat's own colour (the gem by its window and the swatch on its plate): which, and what it scores now
 *   seat    a seat's plate: who plays it, its window, dice set, the score if the game ended now
 *   track   the round track (its words and each round's place): the dice left over each round, their total
 *   round   the round and the order of turns at the top left
 * Face kinds (a close-up above the words): die, pane, window, frame, goal, tool. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "boardkit/bk_shell.h"
#include "boardkit/bk_tip.h"
#include "cartwheel/debug.h"
#include "cartwheel/platform.h"
#include "cartwheel/shell.h"
#include "cartwheel/ui.h"
#include "view.h"

static const char *const KINDS[] = { "die", "pane", "window", "frame", "goal", "tool", "bell", "choice", "bag", "favour", "colour", "seat", "track", "round", NULL };
static const char *const FACES[] = { "die", "pane", "window", "frame", "goal", "tool", NULL };

/* HUD regions (ids) */
enum {
  R_WIN0 = 0,
  R_PANE0 = R_WIN0 + BK_MAX_SEATS,
  R_POOL0 = R_PANE0 + BK_MAX_SEATS * RW_CELLS,
  R_GOAL0 = R_POOL0 + RW_POOL_MAX,
  R_TOOL0 = R_GOAL0 + 3,
  R_LABEL0 = R_TOOL0 + RW_TOOLS_IN_PLAY, /* the cards' names over them: goals 0..2, tools 3..5 */
  R_BELL = R_LABEL0 + 6,
  R_BAG,
  R_BEADS0,
  R_GEM0 = R_BEADS0 + BK_MAX_SEATS,
  R_PLATE0 = R_GEM0 + BK_MAX_SEATS,
  R_SWATCH0 = R_PLATE0 + BK_MAX_SEATS,
  R_FAV0 = R_SWATCH0 + BK_MAX_SEATS,
  R_OFFER0 = R_FAV0 + BK_MAX_SEATS,
  R_TRACK0 = R_OFFER0 + 2, /* 0 the track's words, 1..10 each round's place */
  R_ROUND = R_TRACK0 + RW_ROUNDS + 1,
  R_COUNT,
};
_Static_assert(R_COUNT <= BK_TIP_REGIONS_MAX, "rosewindow: too many tooltip regions");

/* what a thing is */
enum { K_NONE, K_DIE, K_PANE, K_WINDOW, K_FRAME, K_GOAL, K_TOOL, K_BELL, K_BACK, K_DIR, K_BAG, K_FAVOUR, K_COLOUR, K_SEAT, K_TRACK, K_ROUND };

static bk_tip *TIP;
static const mg_game *G;

/* The rule words check: a goal or tool card's tooltip (and so its close look) carries the card's rule in words from the
 * rules' own data (rw_goal_infos / rw_tool_infos: the text, and a goal's points). Every describe checks it:
 * rw.tip_rule_missing counts the cards whose words lack it, rw.tip_rule_kinds the kinds checked (1 goal, 2 tool).
 * Control: ROSEWINDOW_TIP_DROP_RULE=1 empties the rule words of the tool in the first slot, which must be counted. */
static int32_t RULE_MISSING, RULE_KINDS;
static bool said(const bk_tip_text *t, const char *want) {
  if (!want || !want[0]) return false;
  if (strstr(t->title, want)) return true;
  for (int i = 0; i < t->nlines; i++)
    if (strstr(t->lines[i], want)) return true;
  return false;
}
static void rule_check(const bk_tip_text *t, int kind_bit, const char *text, int points) {
  char pts[24];
  snprintf(pts, sizeof pts, "%d point", points);
  RULE_KINDS |= kind_bit;
  if (!said(t, text) || (points > 0 && !said(t, pts))) RULE_MISSING++;
}
static void face(int thing, cw_rect r, void *user);

static int resolve(int thing, int *a, int *b) {
  *a = *b = 0;
  if (!G || !G->match) return K_NONE;
  if (thing < BK_TIP_REGION) {
    if (thing < 0 || thing >= G->ntargets) return K_NONE;
    int id = G->target[thing], i = tg_index(id);
    switch (tg_kind(id)) {
    case TG_DIE: *a = i; return K_DIE;
    case TG_PANE: *a = G->turn, *b = i; return K_PANE;
    case TG_TOOL: *a = i; return K_TOOL;
    case TG_PASS: return K_BELL;
    case TG_FRAME: *a = i; return K_FRAME;
    case TG_DIR: *a = i; return K_DIR;
    case TG_BACK: return K_BACK;
    }
    return K_NONE;
  }
  int r = thing - BK_TIP_REGION;
  if (r < R_PANE0) { *a = r - R_WIN0; return K_WINDOW; }
  if (r < R_POOL0) { *a = (r - R_PANE0) / RW_CELLS, *b = (r - R_PANE0) % RW_CELLS; return K_PANE; }
  if (r < R_GOAL0) { *a = r - R_POOL0; return K_DIE; }
  if (r < R_TOOL0) { *a = r - R_GOAL0; return K_GOAL; }
  if (r < R_LABEL0) { *a = r - R_TOOL0; return K_TOOL; }
  if (r < R_BELL) { *a = (r - R_LABEL0) % 3; return r - R_LABEL0 < 3 ? K_GOAL : K_TOOL; }
  if (r == R_BELL) return K_BELL;
  if (r == R_BAG) return K_BAG;
  if (r < R_GEM0) { *a = r - R_BEADS0; return K_FAVOUR; }
  if (r < R_PLATE0) { *a = r - R_GEM0; return K_COLOUR; }
  if (r < R_SWATCH0) { *a = r - R_PLATE0; return K_SEAT; }
  if (r < R_FAV0) { *a = r - R_SWATCH0; return K_COLOUR; }
  if (r < R_OFFER0) { *a = r - R_FAV0; return K_FAVOUR; }
  if (r < R_TRACK0) { *a = r - R_OFFER0; return K_FRAME; }
  if (r < R_ROUND) { *a = r - R_TRACK0; return K_TRACK; }
  if (r == R_ROUND) return K_ROUND;
  return K_NONE;
}

/* ── words ─────────────────────────────────────────────────────────── */

static const char *cap_colour(int c) {
  static const char *const N[RW_COLOURS] = { "Ruby", "Cobalt", "Amber", "Verdigris", "Violet" };
  return c >= 0 && c < RW_COLOURS ? N[c] : "?";
}
static const char *who_plays(int p) {
  static char buf[48];
  if (!mg_seat_is_cpu(G, p)) return "a person";
  snprintf(buf, sizeof buf, "the computer, %s", cw_shell_cpu_level_label((cw_shell_cpu_level)G->cpu_level[p]));
  return buf;
}
static int dice_set(const rw_state *s, int p) {
  int n = 0;
  for (int i = 0; i < RW_CELLS; i++) n += s->p[p].cell[i] != 0;
  return n;
}
/* the die the seat to move holds (a die chosen, or a die a tool asked for), 0 none */
static uint8_t held_die(const rw_state *s) {
  for (int i = 0; i < G->plen; i++)
    if (tg_kind(G->path[i]) == TG_DIE) return s->pool[tg_index(G->path[i])];
  return 0;
}
static bool drafting(const rw_state *s) { return s->phase == RW_PHASE_DRAFT && !G->over; }

static void say_die(const rw_state *s, int slot, bk_tip_text *t) {
  uint8_t d = slot < s->pool_n ? s->pool[slot] : 0;
  if (!d) { t->absent = true; return; }
  int c = rw_die_colour(d), v = rw_die_value(d);
  t->kind = "die";
  t->accent = view_glass(c);
  bk_tip_title(t, "%s %d", cap_colour(c), v);
  bk_tip_line(t, "In the pool: take it and set it in your window");
  if (drafting(s)) {
    int fits = 0, p = G->turn;
    for (int i = 0; i < RW_CELLS; i++) fits += rw_can_place(s, p, i, d, 0, false);
    bk_tip_line(t, "Fits %d of %s's panes now", fits, mg_seat_name(p));
  }
  bk_tip_line(t, "%s dice still in the bag: %d", cap_colour(c), s->bag[c]);
  for (int p = 0; p < s->players; p++)
    if (s->p[p].colour == c) bk_tip_line(t, "%s's own colour: its %d scores for %s at the end", mg_seat_name(p), v, mg_seat_name(p));
}

static void say_pane(const rw_state *s, int w, int pane, bk_tip_text *t) {
  if (w >= s->players || s->p[w].frame >= RW_FRAMES) { t->absent = true; return; }
  const rw_frame *fr = &rw_frames[s->p[w].frame];
  uint8_t d = s->p[w].cell[pane];
  int code = fr->cell[pane], mc = rw_mark_colour(code), mv = rw_mark_value(code);
  t->kind = "pane";
  t->accent = bk_seat_color(w);
  if (d) {
    bk_tip_title(t, "%s %d, set in %s's window", cap_colour(rw_die_colour(d)), rw_die_value(d), mg_seat_name(w));
    bk_tip_line(t, "Set for good: the dice beside it may not share its colour or number");
    if (rw_die_colour(d) == s->p[w].colour) bk_tip_line(t, "%s's own colour: its %d scores at the end", mg_seat_name(w), rw_die_value(d));
    if (mc >= 0) bk_tip_line(t, "Its pane is marked %s", rw_colour_name[mc]);
    else if (mv) bk_tip_line(t, "Its pane is marked %d", mv);
    return;
  }
  if (mc >= 0) bk_tip_title(t, "%s pane", cap_colour(mc));
  else if (mv) bk_tip_title(t, "Pane marked %d", mv);
  else bk_tip_title(t, "Open pane");
  bk_tip_line(t, "In %s's window", mg_seat_name(w));
  if (mc >= 0) bk_tip_line(t, "Takes only a %s die", rw_colour_name[mc]);
  else if (mv) bk_tip_line(t, "Takes only a die showing %d", mv);
  else bk_tip_line(t, "Takes any die, if its neighbours allow");
  if (!s->p[w].placed) bk_tip_line(t, "The first die goes on an edge or a corner; each later one touches a die already set");
  uint8_t h = held_die(s);
  if (h && w == G->turn && drafting(s))
    bk_tip_line(t, "The %s %d in hand %s", rw_colour_name[rw_die_colour(h)], rw_die_value(h), rw_can_place(s, w, pane, h, 0, false) ? "fits here" : "does not fit here");
  bk_tip_line(t, "Left empty at the end: %d point%s off", s->players == 1 ? 2 : 1, s->players == 1 ? "s" : "");
}

static void say_score(const rw_state *s, int p, bk_tip_text *t) {
  rw_breakdown b;
  rw_score(s, p, &b);
  bk_tip_line(t, "If it ended now: %d (goals %d, own colour %d, favour %d, empty %d)", b.total, b.goal[0] + b.goal[1] + b.goal[2], b.colour, b.favour, b.empty);
}

static void say_window(const rw_state *s, int w, bk_tip_text *t) {
  if (w >= s->players || s->p[w].frame >= RW_FRAMES) { t->absent = true; return; }
  const rw_frame *fr = &rw_frames[s->p[w].frame];
  int n = dice_set(s, w);
  t->kind = "window";
  t->accent = bk_seat_color(w);
  bk_tip_title(t, "%s's window: %s", mg_seat_name(w), fr->name);
  bk_tip_line(t, "Difficulty %d: it started with %d favour", fr->rating, fr->rating);
  bk_tip_line(t, "Dice set: %d of %d, empty panes: %d", n, RW_CELLS, RW_CELLS - n);
  if (s->p[w].frame < RW_FRAMES && s->phase != RW_PHASE_SETUP) say_score(s, w, t);
}

static void marks(const rw_frame *fr, int *col, int *num) {
  *col = *num = 0;
  for (int i = 0; i < RW_CELLS; i++) *col += rw_mark_colour(fr->cell[i]) >= 0, *num += rw_mark_value(fr->cell[i]) != 0;
}

static void say_frame(const rw_state *s, int i, bk_tip_text *t) {
  if (s->phase != RW_PHASE_SETUP) { t->absent = true; return; }
  int who = s->setup_seat;
  const rw_frame *fr = &rw_frames[s->p[who].offer[i & 1]];
  int col, num;
  marks(fr, &col, &num);
  t->kind = "frame";
  t->accent = bk_seat_color(who);
  bk_tip_title(t, "%s window", fr->name);
  bk_tip_line(t, "Difficulty %d: it starts with %d favour beads", fr->rating, fr->rating);
  bk_tip_line(t, "%d panes marked with a colour, %d with a number, %d open", col, num, RW_CELLS - col - num);
  bk_tip_line(t, "Harder windows start with more favour for tools");
  bk_tip_line(t, "Offered to %s: choose one of the two", mg_seat_name(who));
}

static void say_goal(const rw_state *s, int i, bk_tip_text *t) {
  if (s->phase == RW_PHASE_SETUP || i >= s->ngoals) { t->absent = true; return; }
  int k = s->goals[i];
  const rw_goal_info *gi = &rw_goal_infos[k];
  t->kind = "goal";
  bk_tip_title(t, "%s: %d point%s each", gi->name, gi->points, gi->points == 1 ? "" : "s");
  bk_tip_line(t, "%s", gi->text);
  bk_tip_line(t, "A shared goal: every window scores it at the end");
  rule_check(t, 1, gi->text, gi->points);
  char buf[112];
  size_t n = (size_t)snprintf(buf, sizeof buf, "Now:");
  for (int p = 0; p < s->players && n < sizeof buf; p++)
    n += (size_t)snprintf(buf + n, sizeof buf - n, "%s %s %d", p ? "," : "", mg_seat_name(p), rw_goal_points(k, s->p[p].cell));
  bk_tip_line(t, "%s", buf);
  bk_tip_card(t, view_card_face(true, k));
}

static void say_tool(const rw_state *s, int i, bk_tip_text *t) {
  if (s->phase == RW_PHASE_SETUP) { t->absent = true; return; }
  int k = s->tools[i], cost = rw_tool_cost(s, i), p = G->turn;
  const rw_tool_info *ti = &rw_tool_infos[k];
  t->kind = "tool";
  const char *drop = cw_test_env("ROSEWINDOW_TIP_DROP_RULE");
  bk_tip_title(t, "%s", ti->name);
  bk_tip_line(t, "%s", drop && !strcmp(drop, "1") && k == s->tools[0] ? "" : ti->text);
  bk_tip_line(t, "Costs %d favour now (1 the first time, 2 after); used %d time%s", cost, s->tool_used[i], s->tool_used[i] == 1 ? "" : "s");
  if (drafting(s)) {
    if (s->tool_now) bk_tip_line(t, "%s has used a tool this turn: one a turn", mg_seat_name(p));
    else if (s->p[p].favour < cost) bk_tip_line(t, "%s has %d favour: not enough", mg_seat_name(p), s->p[p].favour);
    else bk_tip_line(t, "%s has %d favour: enough to use it, before setting a die", mg_seat_name(p), s->p[p].favour);
  }
  rule_check(t, 2, ti->text, 0);
  bk_tip_card(t, view_card_face(false, k));
}

static void say_seat(const rw_state *s, int p, bk_tip_text *t) {
  if (p >= s->players) { t->absent = true; return; }
  t->kind = "seat";
  t->accent = bk_seat_color(p);
  bk_tip_title(t, "%s%s", mg_seat_name(p), drafting(s) && G->turn == p ? ", to choose" : "");
  bk_tip_line(t, "Played by %s", who_plays(p));
  if (s->p[p].frame < RW_FRAMES) {
    const rw_frame *fr = &rw_frames[s->p[p].frame];
    bk_tip_line(t, "%s window, difficulty %d", fr->name, fr->rating);
    bk_tip_line(t, "Dice set %d of %d, favour %d, own colour %s", dice_set(s, p), RW_CELLS, s->p[p].favour, rw_colour_name[s->p[p].colour]);
    say_score(s, p, t);
    if (s->players == 1) bk_tip_line(t, "Alone: beat the round track's total (now %d)", s->track_sum);
  } else {
    bk_tip_line(t, "Choosing a window");
  }
}

static void say_favour(const rw_state *s, int p, bk_tip_text *t) {
  if (p >= s->players || s->p[p].frame >= RW_FRAMES) { t->absent = true; return; }
  int f = s->p[p].favour;
  t->kind = "favour";
  t->accent = bk_seat_color(p);
  bk_tip_title(t, "%s's favour: %d bead%s", mg_seat_name(p), f, f == 1 ? "" : "s");
  bk_tip_line(t, "Pays for tools: 1 bead the first time a tool is used, 2 after");
  bk_tip_line(t, "Each bead left scores 1 point at the end");
}

static void say_colour(const rw_state *s, int p, bk_tip_text *t) {
  if (p >= s->players) { t->absent = true; return; }
  int c = s->p[p].colour, n = 0, sum = 0;
  for (int i = 0; i < RW_CELLS; i++)
    if (s->p[p].cell[i] && rw_die_colour(s->p[p].cell[i]) == c) n++, sum += rw_die_value(s->p[p].cell[i]);
  t->kind = "colour";
  t->accent = view_glass(c);
  bk_tip_title(t, "%s's own colour: %s", mg_seat_name(p), rw_colour_name[c]);
  bk_tip_line(t, "At the end the numbers on %s's %s dice score", mg_seat_name(p), rw_colour_name[c]);
  bk_tip_line(t, "Now %d point%s from %d %s di%s", sum, sum == 1 ? "" : "s", n, rw_colour_name[c], n == 1 ? "e" : "ce");
  bk_tip_line(t, "Every own colour is open on this table");
}

static void say_track(const rw_state *s, int r, bk_tip_text *t) {
  if (s->phase == RW_PHASE_SETUP) { t->absent = true; return; }
  t->kind = "track";
  if (r == 0) {
    bk_tip_title(t, "Round track");
    bk_tip_line(t, "The dice left in the pool at the end of each round stand here");
    bk_tip_line(t, "Their total: %d", s->track_sum);
    if (s->players == 1) bk_tip_line(t, "Alone: your score must beat this total");
    bk_tip_line(t, "Round %d of %d", s->round, RW_ROUNDS);
    return;
  }
  bk_tip_title(t, "Round %d on the track", r);
  char buf[112];
  size_t n = 0;
  buf[0] = 0;
  for (int i = 0; i < s->track_n && n < sizeof buf; i++)
    if (s->track_round[i] == r)
      n += (size_t)snprintf(buf + n, sizeof buf - n, "%s%s %d", n ? ", " : "", rw_colour_name[rw_die_colour(s->track[i])], rw_die_value(s->track[i]));
  if (n) bk_tip_line(t, "Dice left over: %s", buf);
  else if (r < s->round) bk_tip_line(t, "No dice were left over");
  else if (r == s->round) bk_tip_line(t, "This round: the dice left in the pool come here at its end");
  else bk_tip_line(t, "Not played yet");
  bk_tip_line(t, "The track's total so far: %d", s->track_sum);
}

static void say_round(const rw_state *s, bk_tip_text *t) {
  if (!drafting(s)) { t->absent = true; return; }
  t->kind = "round";
  bk_tip_title(t, "Round %d of %d", s->round, RW_ROUNDS);
  char buf[112];
  size_t n = (size_t)snprintf(buf, sizeof buf, "Turn order:");
  for (int k = 0; k < 2 * s->players && n < sizeof buf; k++) n += (size_t)snprintf(buf + n, sizeof buf - n, "%s %s", k ? "," : "", mg_seat_name(rw_seat_of(s, k)));
  bk_tip_line(t, "%s", buf);
  bk_tip_line(t, "Now %s, turn %d of %d", mg_seat_name(G->turn), s->turn_idx + 1, 2 * s->players);
  bk_tip_line(t, "Everyone chooses twice a round: first to last, then back");
}

static bool describe(int thing, bk_tip_text *t, void *user) {
  (void)user;
  int a, b, k = resolve(thing, &a, &b);
  if (k == K_NONE) { t->absent = true; return false; }
  const rw_state *s = mg_state(G);
  switch (k) {
  case K_DIE: say_die(s, a, t); break;
  case K_PANE: say_pane(s, a, b, t); break;
  case K_WINDOW: say_window(s, a, t); break;
  case K_FRAME: say_frame(s, a, t); break;
  case K_GOAL: say_goal(s, a, t); break;
  case K_TOOL: say_tool(s, a, t); break;
  case K_BELL:
    if (s->phase == RW_PHASE_SETUP) { t->absent = true; break; }
    t->kind = "bell";
    bk_tip_title(t, "Pass bell");
    bk_tip_line(t, "Ring it to pass: set no die this turn");
    bk_tip_line(t, "An empty pane costs a point at the end, so pass when nothing fits");
    break;
  case K_BACK:
    t->kind = "choice";
    if (G->plen) {
      bk_tip_title(t, "Put it back");
      bk_tip_line(t, "Step out of this choice and choose again");
    } else {
      bk_tip_title(t, "Take back the tool");
      bk_tip_line(t, "Undo the %s used this turn and get its favour back", rw_tool_infos[s->tools[G->undo_slot]].name);
    }
    break;
  case K_DIR: {
    uint8_t d = held_die(s);
    t->kind = "choice";
    bk_tip_title(t, "%s it to %d", a ? "Raise" : "Lower", rw_die_value(d) + (a ? 1 : -1));
    bk_tip_line(t, "The %s changes the %s die's number by one", rw_tool_infos[RW_T_NUDGE].name, d ? rw_colour_name[rw_die_colour(d)] : "chosen");
    break;
  }
  case K_BAG: {
    if (s->phase == RW_PHASE_SETUP) { t->absent = true; break; }
    int n = 0;
    for (int c = 0; c < RW_COLOURS; c++) n += s->bag[c];
    t->kind = "bag";
    bk_tip_title(t, "The bag: %d dice", n);
    bk_tip_line(t, "Ruby %d, cobalt %d, amber %d, verdigris %d, violet %d", s->bag[0], s->bag[1], s->bag[2], s->bag[3], s->bag[4]);
    bk_tip_line(t, "Each round %d come out into the pool and are rolled", s->players == 1 ? 3 : 2 * s->players + 1);
    break;
  }
  case K_FAVOUR: say_favour(s, a, t); break;
  case K_COLOUR: say_colour(s, a, t); break;
  case K_SEAT: say_seat(s, a, t); break;
  case K_TRACK: say_track(s, a, t); break;
  case K_ROUND: say_round(s, t); break;
  }
  if (t->absent) return false;
  /* the face painters read the thing again; the aspect of a window's face */
  if (k == K_DIE || k == K_PANE) t->face = face, t->face_aspect = 1;
  else if (k == K_WINDOW || k == K_FRAME) t->face = face, t->face_aspect = LY_WIN_W / LY_WIN_H;
  return true;
}

/* ── faces ─────────────────────────────────────────────────────────── */

/* one pane drawn into r: the die set there, else its mark */
static void paint_pane(cw_rect r, int code, uint8_t d) {
  float s = fminf(r.w, r.h);
  cw_vec2 c = cw_v2(r.x + r.w * 0.5f, r.y + r.h * 0.5f);
  int mc = rw_mark_colour(code), mv = rw_mark_value(code);
  cw_color glass = mc >= 0 ? view_glass(mc) : cw_hex(0xe8e2d6ff);
  if (mc >= 0) glass = cw_rgba(glass.r * 0.55f + 0.2f, glass.g * 0.55f + 0.2f, glass.b * 0.55f + 0.2f, 1);
  cw_r2d_rect(r, glass);
  if (d) view_icon_die(c, s * 0.86f, rw_die_value(d), rw_die_colour(d));
  else if (mv) view_icon_die(c, s * 0.7f, mv, -1);
}

static void paint_window(cw_rect r, const rw_frame *fr, const uint8_t *cell, int lit) {
  cw_r2d_rect(r, cw_hex(0x8a5a32ff)); /* the oak frame */
  float bw = r.w * (LY_BORDER / LY_WIN_W), bh = r.h * (LY_BORDER / LY_WIN_H);
  cw_rect in = { r.x + bw, r.y + bh, r.w - 2 * bw, r.h - 2 * bh };
  cw_r2d_rect(in, cw_hex(0x3a3a3eff)); /* the lead */
  float pw = in.w / RW_COLS, ph = in.h / RW_ROWS, lead = fmaxf(2, pw * 0.06f);
  for (int i = 0; i < RW_CELLS; i++) {
    cw_rect pr = { in.x + (float)(i % RW_COLS) * pw + lead * 0.5f, in.y + (float)(i / RW_COLS) * ph + lead * 0.5f, pw - lead, ph - lead };
    paint_pane(pr, fr->cell[i], cell ? cell[i] : 0);
    if (i == lit) cw_r2d_rect_lines((cw_rect){ pr.x - lead * 0.5f, pr.y - lead * 0.5f, pr.w + lead, pr.h + lead }, lead * 1.6f, cw_hex(0xffd36aff));
  }
}

static void face(int thing, cw_rect r, void *user) {
  (void)user;
  int a, b, k = resolve(thing, &a, &b);
  if (k == K_NONE) return;
  const rw_state *s = mg_state(G);
  cw_r2d_rect(r, cw_hex(0x2a1a12ff));
  float sq = fminf(r.w, r.h);
  cw_vec2 c = cw_v2(r.x + r.w * 0.5f, r.y + r.h * 0.5f);
  switch (k) {
  case K_DIE: {
    uint8_t d = s->pool[a];
    if (d) view_icon_die(c, sq * 0.84f, rw_die_value(d), rw_die_colour(d));
    break;
  }
  case K_PANE: {
    const rw_frame *fr = &rw_frames[s->p[a].frame];
    paint_pane((cw_rect){ c.x - sq * 0.46f, c.y - sq * 0.46f, sq * 0.92f, sq * 0.92f }, fr->cell[b], s->p[a].cell[b]);
    break;
  }
  case K_WINDOW: paint_window(r, &rw_frames[s->p[a].frame], s->p[a].cell, -1); break;
  case K_FRAME: paint_window(r, &rw_frames[s->p[s->setup_seat].offer[a & 1]], NULL, -1); break;
  }
}

/* ── hooking up ────────────────────────────────────────────────────── */

void rw_tips_init(void) {
  cw_debug_i32("rw.tip_rule_missing", &RULE_MISSING);
  cw_debug_i32("rw.tip_rule_kinds", &RULE_KINDS);
  TIP = bk_tip_new(&(bk_tip_desc){ .describe = describe, .kinds = KINDS, .face_kinds = FACES, .radius = 34,
                                   /* west opens the cards panel and north the rules here: look closer on the right shoulder */
                                   .look_bind = "pad:rshoulder, key:v" });
}

/* the screen rectangle of a box in the world (its corners projected) */
static cw_rect box3(t3_vec3 lo, t3_vec3 hi) {
  float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
  for (int j = 0; j < 8; j++) {
    cw_vec2 q = view_project((t3_vec3){ j & 1 ? hi.x : lo.x, j & 2 ? hi.y : lo.y, j & 4 ? hi.z : lo.z });
    x0 = fminf(x0, q.x), y0 = fminf(y0, q.y), x1 = fmaxf(x1, q.x), y1 = fmaxf(y1, q.y);
  }
  return cw_rect_make(x0, y0, x1 - x0, y1 - y0);
}
/* a part of window w (local x, z ranges) on screen */
static cw_rect win_rect(int w, float lx0, float lz0, float lx1, float lz1) {
  float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
  for (int j = 0; j < 4; j++) {
    cw_vec2 q = view_project(ly_win_point(&G->lay, w, j & 1 ? lx1 : lx0, j & 2 ? lz1 : lz0, 0.05f));
    x0 = fminf(x0, q.x), y0 = fminf(y0, q.y), x1 = fmaxf(x1, q.x), y1 = fmaxf(y1, q.y);
  }
  return cw_rect_make(x0, y0, x1 - x0, y1 - y0);
}

void rw_tips_draw(const mg_game *g, float dt, bool covered) {
  if (!TIP) return;
  G = g;
  if (covered || !g->match || cw_shell_screen_now() != CW_SHELL_PLAY) { bk_tip_hide(TIP, dt); return; } /* (the pause menu covers it too) */
  const rw_state *s = mg_state(g);
  cw_vec2 sz = cw_r2d_canvas_size();
  float u = sz.y / 720.0f;
  bool draft = s->phase == RW_PHASE_DRAFT;
  float hw = 0.5f * RW_COLS * LY_PANE, hh = 0.5f * RW_ROWS * LY_PANE;
  /* the windows, then their panes (a pane wins over its window) */
  for (int w = 0; w < s->players; w++) {
    if (s->p[w].frame >= RW_FRAMES) continue;
    bk_tip_region(TIP, R_WIN0 + w, win_rect(w, -0.5f * LY_WIN_W, -0.5f * LY_WIN_H, 0.5f * LY_WIN_W, 0.5f * LY_WIN_H));
    for (int i = 0; i < RW_CELLS; i++) {
      float lx = -hw + (float)(i % RW_COLS) * LY_PANE, lz = -hh + (float)(i / RW_COLS) * LY_PANE;
      bk_tip_region(TIP, R_PANE0 + w * RW_CELLS + i, win_rect(w, lx, lz, lx + LY_PANE, lz + LY_PANE));
    }
  }
  if (s->phase == RW_PHASE_SETUP)
    for (int i = 0; i < 2; i++) {
      float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
      for (int j = 0; j < 4; j++) {
        cw_vec2 q = view_project(ly_win_point(&g->lay, LY_OFFER0 + i, (j & 1 ? 0.5f : -0.5f) * LY_WIN_W, (j & 2 ? 0.5f : -0.5f) * LY_WIN_H, 0));
        x0 = fminf(x0, q.x), y0 = fminf(y0, q.y), x1 = fmaxf(x1, q.x), y1 = fmaxf(y1, q.y);
      }
      bk_tip_region(TIP, R_OFFER0 + i, cw_rect_make(x0, y0, x1 - x0, y1 - y0));
    }
  if (draft) {
    /* the round track: its words, then each round's place */
    t3_vec3 t0 = g->lay.track0;
    cw_vec2 tq = view_project((t3_vec3){ t0.x - 0.6f, 0.05f, t0.z });
    const char *tw = s->players == 1 ? "round track: your target" : "round track";
    float px22 = sz.y * (22.0f / 1080.0f);
    float w = cw_font_measure(cw_ui_font_sans(), tw, &(cw_text_style){ .size = px22 }).width;
    bk_tip_region(TIP, R_TRACK0, cw_rect_make(tq.x - w, tq.y - 14 * u, w, px22 * (s->players == 1 ? 2.8f : 1.4f)));
    for (int r = 1; r <= RW_ROUNDS; r++) {
      float x = t0.x + g->lay.track_step * (float)(r - 1);
      bk_tip_region(TIP, R_TRACK0 + r, box3((t3_vec3){ x - 0.42f, 0, t0.z - 0.8f }, (t3_vec3){ x + 0.42f, 0.1f, t0.z + 1.15f }));
    }
    bk_tip_region(TIP, R_ROUND, cw_rect_make(14 * u, 6 * u, fmaxf(170 * u, 40 * u + 44 * u * (float)s->players), 54 * u));
    t3_vec3 bg = g->lay.bag, bl = g->lay.pass;
    bk_tip_region(TIP, R_BAG, box3((t3_vec3){ bg.x - 0.6f, 0, bg.z - 0.6f }, (t3_vec3){ bg.x + 0.6f, 1.1f, bg.z + 0.6f }));
    bk_tip_region(TIP, R_BELL, box3((t3_vec3){ bl.x - 0.45f, 0, bl.z - 0.45f }, (t3_vec3){ bl.x + 0.45f, 0.65f, bl.z + 0.45f }));
    for (int i = 0; i < 3; i++) {
      t3_vec3 gp = g->lay.goal[i], tp = g->lay.tool[i];
      if (i < s->ngoals)
        bk_tip_region(TIP, R_GOAL0 + i, box3((t3_vec3){ gp.x - 0.5f * LY_CARD_W, 0, gp.z - 0.5f * LY_CARD_H }, (t3_vec3){ gp.x + 0.5f * LY_CARD_W, 0.05f, gp.z + 0.5f * LY_CARD_H }));
      bk_tip_region(TIP, R_TOOL0 + i, box3((t3_vec3){ tp.x - 0.5f * LY_CARD_W, 0, tp.z - 0.5f * LY_CARD_H }, (t3_vec3){ tp.x + 0.5f * LY_CARD_W, 0.05f, tp.z + 0.5f * LY_CARD_H }));
    }
    for (int k = 0; k < 6; k++) {
      if (k < 3 && k >= s->ngoals) continue;
      cw_rect lr = view_card_label_rect(k);
      if (lr.w > 0) bk_tip_region(TIP, R_LABEL0 + k, lr);
    }
    for (int k = 0; k < s->pool_n && k < RW_POOL_MAX; k++) {
      if (!s->pool[k]) continue;
      t3_vec3 p = g->lay.pool[k];
      bk_tip_region(TIP, R_POOL0 + k, box3((t3_vec3){ p.x - 0.36f, 0, p.z - 0.36f }, (t3_vec3){ p.x + 0.36f, LY_DIE + 0.05f, p.z + 0.36f }));
    }
  }
  /* by each window: the favour beads and the own colour's gem; then the plates and their parts */
  for (int p = 0; p < s->players; p++) {
    if (s->p[p].frame >= RW_FRAMES) continue;
    t3_vec3 b0 = ly_bead(&g->lay, p, 0), b7 = ly_bead(&g->lay, p, 7), gm = ly_gem(&g->lay, p);
    bk_tip_region(TIP, R_BEADS0 + p, box3((t3_vec3){ b0.x - 0.2f, 0, b0.z - 0.2f }, (t3_vec3){ b7.x + 0.2f, 0.25f, b7.z + 0.2f }));
    bk_tip_region(TIP, R_GEM0 + p, box3((t3_vec3){ gm.x - 0.25f, 0, gm.z - 0.25f }, (t3_vec3){ gm.x + 0.25f, 0.3f, gm.z + 0.25f }));
  }
  for (int p = 0; p < s->players; p++) {
    cw_rect pl = view_plate_rect(p);
    if (pl.w <= 0) continue;
    float h = pl.h, fav = pl.x + pl.w - h * 1.3f;
    bk_tip_region(TIP, R_PLATE0 + p, pl);
    if (s->p[p].frame < RW_FRAMES) {
      float sx = fmaxf(pl.x + pl.w * 0.5f - h * 0.45f, pl.x + h * 1.2f);
      if (fav - sx > h * 0.3f) bk_tip_region(TIP, R_SWATCH0 + p, cw_rect_make(sx, pl.y, fav - sx, h));
      bk_tip_region(TIP, R_FAV0 + p, cw_rect_make(fav, pl.y, pl.x + pl.w - fav, h));
    }
  }
  bool person = !g->over && !mg_seat_is_cpu(g, g->turn);
  if (person) bk_tip_keepout(TIP, view_plate_rect(g->turn));
  bk_tip_keepout(TIP, cw_rect_make(sz.x * 0.5f - 520 * u, sz.y - 50 * u, 1040 * u, 42 * u)); /* the prompt line */
  bk_tip_draw(TIP, g->sel, person ? g->turn : -1, dt);
}
