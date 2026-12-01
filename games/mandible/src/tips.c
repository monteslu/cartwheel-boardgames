/* Mandible tooltips (bk_tip.h): whatever a person's cursor is on, or the pointer rests on, in words beside it.
 *
 * The inventory (TIP_KINDS):
 *   piece     a piece on the table: whose, which, how it moves, whether it may move now, its stack
 *   hand      the pieces of a kind still in a side's tray (on the table and in its panel): how many, how it moves
 *   choice    a space a picked piece may go to now (place, step or climb), or the pass
 *   seat      a side's panel: who plays it, the pieces left in the tray, wins
 *   pressure  the six hexes in a panel: how surrounded that side's Empress is
 * No face kinds: the pieces are carved models, not painted faces; the close look shows the words big.
 *
 * Mandible's cursor is its own (match.c's picks), so the kit's select here only mirrors it: its targets are the
 * picks at their canvas points and the person's target is placed on the match's cursor each frame. It is never fed
 * or ticked: the match reads its own actions as before. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "boardkit/bk_select.h"
#include "boardkit/bk_tip.h"
#include "cartwheel/shell.h"
#include "tips.h"

static const char *const TIP_KINDS[] = { "piece", "hand", "choice", "seat", "pressure", NULL };
static const char *const SIDE[2] = { "Ivory", "Ebony" };
/* a kind's move in words, from the rules (sw_kind_rule); the rules check's control leaves one kind's out */
static void kind_rule(int kind, bk_tip_text *t) {
  char item[16], rule[112];
  snprintf(item, sizeof item, "kind%d", kind);
  if (bk_tip_rule_dropped(item)) return;
  sw_kind_rule(kind, rule, sizeof rule);
  bk_tip_line(t, "%s", rule);
}

enum { TH_PICK, TH_PIECE, TH_HAND, TH_SEAT, TH_PRESSURE };
typedef struct thing { int16_t what, a, b; } thing;

static struct {
  bk_tip *tip;
  bk_select *sel;
  const sw_match *m;
  sw_pick picks[MAX_PICKS];
  int npicks;
  thing region[BK_TIP_REGIONS_MAX];
  int nregions;
} T;

static int pick_of_src(int src) {
  if (T.m->phase != PH_SELECT) return -1;
  for (int i = 0; i < T.npicks; i++)
    if (T.picks[i].src == src) return i;
  return -1;
}

static void piece_words(int id, bk_tip_text *t) {
  const sw_state *s = &T.m->st;
  const sw_piece *p = &s->p[id];
  t->kind = "piece";
  bk_tip_title(t, "%s %s", SIDE[p->side], sw_kind_name(p->kind));
  kind_rule(p->kind, t);
  if (p->kind == SW_EMPRESS) bk_tip_line(t, "Surrounded on %d of 6 sides: all six and %s loses", sw_empress_pressure(s, p->side), SIDE[p->side]);
  bool covered = false;
  for (int j = 0; j < SW_PIECES; j++) covered |= s->p[j].placed && s->p[j].below == id;
  if (covered) bk_tip_line(t, "Covered by a climber: it cannot move");
  else if (p->h > 0) bk_tip_line(t, "On top of the pile, %d high", p->h + 1);
  if (T.m->phase != PH_OVER && p->side == s->to_move) {
    if (pick_of_src(id) >= 0) bk_tip_line(t, "Pick it up to move it");
    else if (!sw_empress_placed(s, p->side)) bk_tip_line(t, "Cannot move until the %s Empress is down", SIDE[p->side]);
    else if (T.m->phase == PH_SELECT && !covered) bk_tip_line(t, "Cannot move now: it would split the group or has no room");
  }
}

static void hand_words(int side, int kind, bk_tip_text *t) {
  const sw_state *s = &T.m->st;
  int n = sw_in_hand(s, side, kind);
  t->kind = "hand";
  bk_tip_title(t, "%s %s%s in the tray", SIDE[side], sw_kind_name(kind), n == 1 ? "" : "s");
  bk_tip_line(t, n ? "%d left to place" : "None left", n);
  kind_rule(kind, t);
  if (T.m->phase != PH_OVER && side == s->to_move) {
    if (pick_of_src(SRC_HAND + kind) >= 0) bk_tip_line(t, "Pick one up to place it: touching your pieces, none of theirs");
    else if (n && kind != SW_EMPRESS && s->turns[side] == SW_EMPRESS_BY - 1 && !sw_empress_placed(s, side)) bk_tip_line(t, "The Empress must go down this turn");
  }
}

static bool thing_words(thing x, bk_tip_text *t) {
  const sw_match *m = T.m;
  const sw_state *s = &m->st;
  switch (x.what) {
  case TH_PICK: {
    if (x.a >= T.npicks) { t->absent = true; return false; }
    const sw_pick *p = &T.picks[x.a];
    if (m->phase == PH_SELECT) {
      if (p->src == SRC_PASS) {
        t->kind = "choice";
        bk_tip_title(t, "Pass");
        bk_tip_line(t, "No legal move: the turn passes to %s", SIDE[1 - s->to_move]);
        return true;
      }
      if (p->src < SW_PIECES) piece_words(p->src, t);
      else hand_words(s->to_move, p->src - SRC_HAND, t);
      return true;
    }
    int src = m->src, kind = src < SW_PIECES ? s->p[src].kind : src - SRC_HAND;
    int mt = match_move_type(s, p->move);
    t->kind = "choice";
    if (mt == MT_PASS) {
      bk_tip_title(t, "Pass");
      bk_tip_line(t, "No legal move: the turn passes");
      return true;
    }
    bk_tip_title(t, "%s the %s here", mt == MT_PLACE ? "Place" : mt == MT_CLIMB ? "Climb" : "Move", sw_kind_name(kind));
    int touch[2] = { 0, 0 };
    for (int d = 0; d < 6; d++) {
      cw_axial h = cw_hex_neighbor(p->hex, d);
      for (int j = 0; j < SW_PIECES; j++)
        if (j != src && s->p[j].placed && s->p[j].q == h.q && s->p[j].r == h.r) { touch[s->p[j].side]++; break; }
    }
    if (mt == MT_CLIMB) bk_tip_line(t, "On top of the pile here: it pins the piece below");
    bk_tip_line(t, "Beside %d Ivory and %d Ebony piece%s", touch[0], touch[1], touch[0] + touch[1] == 1 ? "" : "s");
    for (int side = 0; side < 2; side++) {
      int e = side * SW_SIDE_PIECES; /* each side's Empress is its first piece */
      if (!s->p[e].placed) continue;
      cw_axial eh = { s->p[e].q, s->p[e].r };
      for (int d = 0; d < 6; d++) {
        cw_axial h = cw_hex_neighbor(eh, d);
        if (h.q == p->hex.q && h.r == p->hex.r) bk_tip_line(t, "Next to the %s Empress", SIDE[side]);
      }
    }
    return true;
  }
  case TH_PIECE: piece_words(x.a, t); return true;
  case TH_HAND: hand_words(x.a, x.b, t); return true;
  case TH_SEAT: {
    int side = x.a;
    t->kind = "seat";
    bool now = m->phase != PH_OVER && s->to_move == side;
    bk_tip_title(t, "%s%s", SIDE[side], now ? ", to play" : "");
    if (m->cpu[side] >= 0) bk_tip_line(t, "Computer, %s", cw_shell_cpu_level_label((cw_shell_cpu_level)m->cpu[side]));
    else bk_tip_line(t, "A person");
    char tray[112] = "";
    for (int k = 0; k < SW_KINDS; k++) {
      size_t l = strlen(tray);
      snprintf(tray + l, sizeof tray - l, "%s%d %s", k ? ", " : "In the tray: ", sw_in_hand(s, side, k), sw_kind_name(k));
    }
    bk_tip_line(t, "%s", tray);
    bk_tip_line(t, "%d win%s this session", m->wins[side], m->wins[side] == 1 ? "" : "s");
    return true;
  }
  case TH_PRESSURE: {
    int side = x.a;
    t->kind = "pressure";
    bk_tip_title(t, "The %s Empress", SIDE[side]);
    if (!sw_empress_placed(s, side)) bk_tip_line(t, "Not on the table yet: she must go down by turn %d", SW_EMPRESS_BY);
    else bk_tip_line(t, "Surrounded on %d of 6 sides", sw_empress_pressure(s, side));
    bk_tip_line(t, "All six filled, by either side's pieces, and %s loses", SIDE[side]);
    return true;
  }
  default: return false;
  }
}

/* the rules check (BK_TIP_RULES=1): each kind of piece, on the table and in a tray, says how it moves (the movement
 * code's own numbers), and the Empress hexes say what surrounds her */
static void rules_check(void) {
  bk_tip_rules_reset();
  static const char *const NEED[SW_KINDS] = { "one step sliding", "one step climb on top", "jumps straight line over", NULL, "any number of steps" };
  char item[16], need[48];
  for (int k = 0; k < SW_KINDS; k++) {
    snprintf(item, sizeof item, "kind%d", k);
    if (NEED[k]) snprintf(need, sizeof need, "%s", NEED[k]);
    else snprintf(need, sizeof need, "exactly %d steps", SW_WEAVER_STEPS);
    bk_tip_text t;
    memset(&t, 0, sizeof t);
    hand_words(0, k, &t);
    bk_tip_rule_expect(&t, item, need);
    for (int id = 0; id < SW_PIECES; id++)
      if (T.m->st.p[id].kind == k) {
        memset(&t, 0, sizeof t);
        piece_words(id, &t);
        bk_tip_rule_expect(&t, item, need);
        break;
      }
  }
  bk_tip_text t;
  memset(&t, 0, sizeof t);
  thing_words((thing){ TH_PRESSURE, 0, 0 }, &t);
  bk_tip_rule_expect(&t, "pressure", "all six loses");
}

static bool describe(int th, bk_tip_text *t, void *user) {
  (void)user;
  if (!T.m) return false;
  if (th >= BK_TIP_REGION) {
    int id = th - BK_TIP_REGION;
    return id < T.nregions && thing_words(T.region[id], t);
  }
  return thing_words((thing){ TH_PICK, (int16_t)th, 0 }, t);
}

static void region(thing x, cw_rect r) {
  if (T.nregions >= BK_TIP_REGIONS_MAX || !(r.w > 0) || !(r.h > 0)) return;
  cw_vec2 sz = cw_r2d_canvas_size();
  if (r.x + r.w < 0 || r.y + r.h < 0 || r.x > sz.x || r.y > sz.y) return;
  T.region[T.nregions] = x;
  bk_tip_region(T.tip, T.nregions++, r);
}

void md_tips_init(const cw_action act[A_COUNT]) {
  T.sel = bk_select_new(&(bk_select_desc){ .left = act[A_LEFT], .right = act[A_RIGHT], .up = act[A_UP], .down = act[A_DOWN], .confirm = act[A_CONFIRM],
                                           .back = act[A_BACK] });
  T.tip = bk_tip_new(&(bk_tip_desc){ .describe = describe, .kinds = TIP_KINDS });
}

void md_tips_hide(float dt) {
  T.nregions = 0;
  bk_tip_hide(T.tip, dt);
}

void md_tips_draw(const sw_match *m, const md_tips_view *v, float dt) {
  T.m = m;
  if (bk_tip_rules_on()) rules_check();
  T.nregions = 0;
  const sw_state *s = &m->st;
  cw_vec2 sz = cw_r2d_canvas_size();
  T.npicks = match_picks(m, T.picks, MAX_PICKS);
  /* the kit's cursor mirrors the match's: the picks at their canvas points */
  t3_vec3 pts[MAX_PICKS];
  for (int i = 0; i < T.npicks; i++) pts[i] = (t3_vec3){ v->pick_px[2 * i], v->pick_px[2 * i + 1], 0 };
  cw_cursors_set_points(bk_select_cursors(T.sel), pts, T.npicks);
  /* the table: every top piece, the trays' stacks, then (TARGET) the spaces on offer, given last to win */
  for (int id = 0; id < SW_PIECES; id++) {
    const sw_piece *p = &s->p[id];
    bool top = true;
    for (int j = 0; j < SW_PIECES; j++) top &= !(s->p[j].placed && s->p[j].below == id);
    if (p->placed && !top) continue;
    if (!p->placed) continue; /* in a tray: the stack below speaks for it */
    region((thing){ TH_PIECE, (int16_t)id, 0 }, v->piece_rect[id]);
  }
  for (int side = 0; side < 2; side++)
    for (int k = 0; k < SW_KINDS; k++)
      if (sw_in_hand(s, side, k)) region((thing){ TH_HAND, (int16_t)side, (int16_t)k }, v->tray_rect[side][k]);
  float rr = 34 * sz.y / 1080.0f;
  if (m->phase == PH_TARGET)
    for (int i = 0; i < T.npicks; i++)
      region((thing){ TH_PICK, (int16_t)i, 0 }, cw_rect_make(v->pick_px[2 * i] - rr, v->pick_px[2 * i + 1] - rr, 2 * rr, 2 * rr));
  /* the panels: each side's whole panel, the tray counts and the Empress's six hexes in it */
  for (int side = 0; side < 2; side++) {
    region((thing){ TH_SEAT, (int16_t)side, 0 }, v->panel[side]);
    for (int k = 0; k < SW_KINDS; k++) region((thing){ TH_HAND, (int16_t)side, (int16_t)k }, v->panel_tray[side][k]);
    region((thing){ TH_PRESSURE, (int16_t)side, 0 }, v->panel_pressure[side]);
  }
  bool person = m->phase != PH_OVER && !match_cpu_turn(m);
  int seat = person ? match_seat_of_side(m, s->to_move) : -1;
  if (seat >= 0) {
    bk_select_place(T.sel, seat, m->cursor < T.npicks ? m->cursor : -1);
    bk_tip_keepout(T.tip, v->panel[s->to_move]);
  }
  bk_tip_keepout(T.tip, cw_rect_make(sz.x * 0.25f, sz.y - sz.y * 0.09f, sz.x * 0.5f, sz.y * 0.09f)); /* the prompt */
  bk_tip_draw(T.tip, T.sel, seat, dt);
}
