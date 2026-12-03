/* Lampline: the match on the table. See game.h. */
#include "game.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/debug.h"
#include "cartwheel/shell.h"
#include "layout.h"

static const char *const LEVEL_NAMES[3] = { "Easy", "Normal", "Hard" };
const char *tg_level_name(int level) { return level >= 0 && level < 3 ? LEVEL_NAMES[level] : "?"; }
/* each company's founder, a person's or a computer's alike (the level is shown beside the name, not in it) */
const char *const TG_SEAT_NAMES[LL_MAX_P] = { "Hedda", "Lars", "Signe", "Anton" };
const char *tg_seat_name(int p) { return p >= 0 && p < LL_MAX_P ? TG_SEAT_NAMES[p] : "?"; }

static void setup_done(tg_game *g);

/* beats in ticks (60 a second); a self-playing cart uses a third */
static int beat_ticks(const tg_game *g, int t) { return g->fast ? (t + 2) / 3 : t; }

void tg_actions_init(tg_game *g) {
  static const char *const NAMES[A_COUNT] = { "left", "right", "up", "down", "choose", "back", "how_to_play" };
  static const char *const BINDS[A_COUNT] = {
    "pad:left, axis:lx-@0.5", "pad:right, axis:lx+@0.5",
    "pad:up, axis:ly-@0.5", "pad:down, axis:ly+@0.5",
    "pad:south", "pad:east", "pad:north",
  };
  for (int a = 0; a < A_COUNT; a++) {
    g->act[a] = cw_action_add(NAMES[a], 0.5f);
    if (!cw_action_bind_text(g->act[a], BINDS[a])) CW_FATAL("lampline: bad bindings for %s", NAMES[a]);
  }
}

const ll_state *tg_state(const tg_game *g) { return bk_match_state(g->match); }
bool tg_busy(const tg_game *g) { return g->match && (g->wait > 0 || bk_match_log_next(g->match) > g->log_seen); }
bool tg_cpu(const tg_game *g, int p) { return p >= 0 && p < g->players && g->level[p] >= 0; }
int tg_input_seat(const tg_game *g) {
  if (g->mode == UI_SETUP) {
    for (int i = 0; i < g->seats; i++)
      if (g->seat_level[i] < 0) return i;
    return 0;
  }
  return g->turn >= 0 && g->turn < g->players ? g->ctl[g->turn] : 0;
}

/* ── targets ─────────────────────────────────────────────────────────── */

static void add_target(tg_game *g, tg_target t) {
  if (t.kind == g->hide_kind) return;
  if (g->ntargets >= TG_MAX_TARGETS) CW_FATAL("lampline: more than %d targets", TG_MAX_TARGETS);
  g->target[g->ntargets++] = t;
}

void tg_target_label(const tg_game *g, const tg_target *t, char *buf, size_t cap) {
  const ll_state *s = &g->shown;
  switch (t->kind) {
  case TG_SETUP:
    if (t->setup == SU_MAP) snprintf(buf, cap, "%s", LL_MAPS[t->value].title);
    else if (t->setup == SU_RIVALS) snprintf(buf, cap, t->value == 1 ? "1 rival" : "%d rivals", t->value);
    else if (t->setup == SU_LEVEL) snprintf(buf, cap, "%s", LEVEL_NAMES[t->value]);
    else snprintf(buf, cap, "Begin");
    break;
  case TG_ROUTE: {
    const ll_route *r = &LL_MAP->route[t->value];
    snprintf(buf, cap, "%s to %s", LL_MAP->city[r->a].name, LL_MAP->city[r->b].name);
    break;
  }
  case TG_MARKET: snprintf(buf, cap, "Take the %s card", s->market[t->value] == LL_ENGINE ? "engine" : ll_colour_name(s->market[t->value])); break;
  case TG_DECK: snprintf(buf, cap, "Draw from the deck"); break;
  case TG_TICKETS: snprintf(buf, cap, "Draw tickets"); break;
  case TG_STAND: snprintf(buf, cap, "Build a station"); break;
  case TG_CITY: snprintf(buf, cap, "Station in %s", LL_MAP->city[t->value].name); break;
  case TG_PAY: snprintf(buf, cap, t->value ? "Pay with %s" : "Pay with engines", ll_colour_name(t->value)); break;
  case TG_BACK: snprintf(buf, cap, "Back"); break;
  case TG_KEEP: snprintf(buf, cap, "Keep"); break;
  case TG_RETURN: snprintf(buf, cap, "Send back"); break;
  case TG_TUNNEL_PAY: snprintf(buf, cap, "Pay %d more", s->tun_extra); break;
  case TG_TUNNEL_DROP: snprintf(buf, cap, "Give the tunnel up"); break;
  case TG_PASS: snprintf(buf, cap, "Pass"); break;
  default: snprintf(buf, cap, "?");
  }
}

/* the planner's choice for a person (the cursor starts there, so a newcomer who only confirms still plays sensibly) */
static bk_move hint(tg_game *g) {
  const ll_state *s = &g->shown;
  int who = ll_turn(s, NULL);
  if (who < 0 || tg_cpu(g, who) || ll_terminal(s, NULL)) return BK_MOVE_NONE;
  cw_search_options o;
  ll_cpu_options(1, bk_seed_mix(g->seed, (uint64_t)g->decisions), &o);
  o.mistake = 0;
  cw_search *sr = cw_search_new(&g->search[1], &o);
  bk_move m = BK_MOVE_NONE;
  if (!sr || !cw_search_run(sr, s, &m)) m = BK_MOVE_NONE;
  cw_search_free(sr);
  return m;
}

/* the wing's plates: a column down the right side */
static t3_vec3 wing_plate(int i, int n) {
  float z0 = -5.6f, dz = n > 7 ? 1.25f : 1.5f;
  return (t3_vec3){ LY_WING_X - 0.4f, 0.3f, z0 + (float)i * dz };
}

#define PACK(k, a) bk_move_pack((k), (a), 0, 0, 0, 0, 0, 0)

static void finish_targets(tg_game *g, int keep) {
  t3_vec3 pts[TG_MAX_TARGETS];
  for (int i = 0; i < g->ntargets; i++) pts[i] = g->target[i].at;
  cw_cursors_set_points(bk_select_cursors(g->sel), pts, g->ntargets);
  bk_select_enable_all(g->sel, true);
  bk_select_place(g->sel, tg_input_seat(g), g->ntargets ? keep : -1);
  g->dirty = false;
}

static void build_targets(tg_game *g) {
  g->ntargets = 0;
  int keep = 0;
  if (g->mode == UI_SETUP) {
    /* the maps in two rows: three and three, or four over three (a wider step for the four) */
    int first = LL_NMAPS > 6 ? LL_NMAPS - 3 : 3;
    for (int m = 0; m < LL_NMAPS; m++) {
      int row = m < first ? 0 : 1, col = row ? m - first : m, in_row = row ? LL_NMAPS - first : first;
      float step = in_row > 3 ? 7.1f : 6.4f, x = ((float)col - (float)(in_row - 1) * 0.5f) * step;
      add_target(g, (tg_target){ TG_SETUP, m, SU_MAP, BK_MOVE_NONE, { x, 1.0f, -3.4f + 1.5f * (float)row } });
    }
    if (g->seats == 1) {
      for (int r = 1; r <= 3; r++) add_target(g, (tg_target){ TG_SETUP, r, SU_RIVALS, BK_MOVE_NONE, { ((float)r - 2.0f) * 6.4f, 1.0f, 0.4f } });
      for (int l = 0; l < 3; l++) add_target(g, (tg_target){ TG_SETUP, l, SU_LEVEL, BK_MOVE_NONE, { ((float)l - 1.0f) * 6.4f, 1.0f, 2.0f } });
    }
    add_target(g, (tg_target){ TG_SETUP, 0, SU_GO, BK_MOVE_NONE, { 0.0f, 1.0f, 3.8f } });
    finish_targets(g, g->ntargets - 1);
    return;
  }
  const ll_state *s = &g->shown;
  bk_move h = g->hint = hint(g);
  bk_move mv[BK_MAX_MOVES];
  int n = ll_moves(s, mv, BK_MAX_MOVES, NULL);
  bool has_station = false;
  for (int i = 0; i < n; i++) has_station |= bk_move_field(mv[i], 0) == LL_M_STATION;
  if (s->phase == LL_PH_KEEP0 || s->phase == LL_PH_KEEP) g->mode = UI_KEEP;
  else if (s->phase == LL_PH_TUNNEL) g->mode = UI_TUNNEL;
  else if (s->phase == LL_PH_PAY) g->mode = UI_PAY;
  else if (s->phase == LL_PH_DRAW2) g->mode = UI_DRAW2;
  else if (g->mode != UI_STATION || !has_station) g->mode = UI_MAIN;
  int hk = h == BK_MOVE_NONE ? -1 : bk_move_field(h, 0), ha = h == BK_MOVE_NONE ? -1 : bk_move_field(h, 1);
  switch (g->mode) {
  case UI_MAIN:
  case UI_DRAW2:
    for (int i = 0; i < n; i++) {
      int k = bk_move_field(mv[i], 0), a = bk_move_field(mv[i], 1);
      if (k == LL_M_TAKE) add_target(g, (tg_target){ TG_MARKET, a, 0, mv[i], ly_market(a) });
      else if (k == LL_M_DECK) add_target(g, (tg_target){ TG_DECK, 0, 0, mv[i], ly_deck() });
      else if (k == LL_M_TICKETS) add_target(g, (tg_target){ TG_TICKETS, 0, 0, mv[i], ly_tickets() });
      else if (k == LL_M_CLAIM) add_target(g, (tg_target){ TG_ROUTE, a, 0, mv[i], ly_route_mid(a) });
      else if (k == LL_M_PASS) add_target(g, (tg_target){ TG_PASS, 0, 0, mv[i], ly_station_stand() });
      else continue;
      if (mv[i] == h) keep = g->ntargets - 1;
    }
    if (has_station && g->mode == UI_MAIN) {
      add_target(g, (tg_target){ TG_STAND, 0, 0, BK_MOVE_NONE, ly_station_stand() });
      if (hk == LL_M_STATION) keep = g->ntargets - 1;
    }
    break;
  case UI_STATION:
    for (int i = 0; i < n; i++)
      if (bk_move_field(mv[i], 0) == LL_M_STATION) {
        int c = bk_move_field(mv[i], 1);
        if (hk == LL_M_STATION && ha == c) keep = g->ntargets;
        add_target(g, (tg_target){ TG_CITY, c, 0, mv[i], ly_city(c) });
      }
    add_target(g, (tg_target){ TG_BACK, 0, 0, BK_MOVE_NONE, ly_station_stand() });
    break;
  case UI_PAY: {
    int k = 0, np = 0;
    for (int i = 0; i < n; i++) np += bk_move_field(mv[i], 0) == LL_M_PAY;
    for (int i = 0; i < n; i++) {
      int kind = bk_move_field(mv[i], 0), a = bk_move_field(mv[i], 1);
      if (kind == LL_M_PAY) {
        if (mv[i] == h) keep = g->ntargets;
        add_target(g, (tg_target){ TG_PAY, a, 0, mv[i], wing_plate(k++, np + 1) });
      } else if (kind == LL_M_CANCEL) {
        add_target(g, (tg_target){ TG_BACK, 0, 0, mv[i], wing_plate(k++, np + 1) });
      }
    }
    break;
  }
  case UI_TUNNEL:
    for (int i = 0; i < n; i++) {
      int kind = bk_move_field(mv[i], 0);
      if (mv[i] == h) keep = g->ntargets;
      add_target(g, (tg_target){ kind == LL_M_TUNNEL_PAY ? TG_TUNNEL_PAY : TG_TUNNEL_DROP, 0, 0, mv[i], wing_plate(kind == LL_M_TUNNEL_PAY ? 0 : 1, 2) });
    }
    break;
  case UI_KEEP: {
    int off[LL_MAX_TICKET], no = ll_offered(s, off, LL_MAX_TICKET);
    for (int j = 0; j < no; j++) {
      float z = -5.7f + (float)j * (no > 3 ? 3.05f : 3.5f);
      bk_move km = PACK(LL_M_KEEP, off[j]), rm = PACK(LL_M_RETURN, off[j]);
      bool can_ret = false;
      for (int i = 0; i < n; i++) can_ret |= mv[i] == rm;
      if (km == h) keep = g->ntargets;
      add_target(g, (tg_target){ TG_KEEP, off[j], 0, km, { LY_WING_X - 1.0f, 0.3f, z } });
      if (can_ret) {
        if (rm == h) keep = g->ntargets;
        add_target(g, (tg_target){ TG_RETURN, off[j], 0, rm, { LY_WING_X - 1.0f, 0.3f, z + 1.5f } });
      }
    }
    break;
  }
  default: break;
  }
  if (keep >= g->ntargets) keep = 0;
  finish_targets(g, keep);
}

int tg_cursor(const tg_game *g) { return g->sel ? bk_select_target(g->sel, tg_input_seat(g)) : -1; }

bk_move tg_preview(const tg_game *g) {
  if (g->mode == UI_SETUP || g->over || tg_busy(g) || g->dirty) return BK_MOVE_NONE;
  int t = tg_cursor(g);
  if (t < 0 || t >= g->ntargets) return BK_MOVE_NONE;
  return g->target[t].move;
}

/* ── the CPU enters its move by pressing toward it ──────────────────── */

static int find_target(const tg_game *g, bk_move move) {
  int kind = bk_move_field(move, 0);
  for (int i = 0; i < g->ntargets; i++)
    if (g->target[i].move == move) return i;
  if (g->mode == UI_MAIN && kind == LL_M_STATION)
    for (int i = 0; i < g->ntargets; i++)
      if (g->target[i].kind == TG_STAND) return i;
  return -1;
}

static bool cpu_next_press(const void *state, bk_move move, int seat, bk_press *out, void *user) {
  (void)state, (void)seat;
  tg_game *g = user;
  if (tg_busy(g) || g->over || g->mode == UI_SETUP) return false;
  if (g->dirty) build_targets(g);
  memset(out, 0, sizeof *out);
  out->hold = 1;
  int target = find_target(g, move);
  if (target < 0 && g->mode == UI_STATION) /* back out of the station step for any other move */
    for (int i = 0; i < g->ntargets; i++)
      if (g->target[i].kind == TG_BACK) target = i;
  if (target < 0) {
    char lab[96];
    ll_label(&g->shown, move, lab, sizeof lab, NULL);
    CW_FATAL("lampline: the CPU wants a move the table does not offer (%s, mode %d)", lab, g->mode);
  }
  return bk_cpu_press_toward(bk_select_cursors(g->sel), NULL, g->ctl[g->turn], target, g->act[A_LEFT], g->act[A_RIGHT], g->act[A_UP],
                             g->act[A_DOWN], g->act[A_OK], out);
}

/* ── the match ───────────────────────────────────────────────────────── */

void tg_free(tg_game *g) {
  for (int i = 0; i < LL_MAX_P; i++) {
    bk_cpu_free(g->cpu[i]);
    g->cpu[i] = NULL;
  }
  bk_match_free(g->match);
  g->match = NULL;
  bk_select_free(g->sel);
  g->sel = NULL;
}

static void start_match(tg_game *g) {
  ll_game(&g->rules, g->players);
  for (int l = 0; l < 3; l++) ll_search_game(&g->search[l], g->players, l);
  ll_state init;
  ll_init(&init, g->players, g->map, g->seed);
  g->match = bk_match_new(&g->rules, &init, bk_seed_mix(g->seed, 0x1a3b));
  for (int p = 0; p < g->players; p++)
    if (g->level[p] >= 0) {
      cw_search_options o;
      ll_cpu_options(g->level[p], 0, &o);
      g->cpu[p] = bk_cpu_new(&g->search[g->level[p]], &(bk_cpu_desc){ .level = g->level[p], .kind = CW_SEARCH_MINIMAX, .options = &o,
                                                                       .units_per_tick = 6000, .think_ticks = g->fast ? 2 : 20, .press_gap = g->fast ? 2 : 6,
                                                                       .seed = g->seed + (uint64_t)p * 977, .next_press = cpu_next_press, .user = g });
    }
  g->shown = init;
  g->log_seen = 0;
  g->turn = -1;
  g->mode = UI_MAIN;
  g->dirty = true;
  g->started = true;
  g->wait = beat_ticks(g, 40);
  for (int i = 0; i < g->seats; i++)
    if (g->seat_level[i] < 0 && !cw_test_env("LAMPLINE_NO_HELP")) g->help = true; /* people start with the how-to-play card open */
}

void tg_begin(tg_game *g, int seats, const int *seat_level, int map, int rivals, int rival_level, uint64_t seed, bool fast, bool skip_setup) {
  tg_free(g);
  cw_action act[A_COUNT];
  memcpy(act, g->act, sizeof act);
  int hide = g->hide_kind;
  memset(g, 0, sizeof *g);
  memcpy(g->act, act, sizeof act);
  g->hide_kind = hide;
  if (seats < 1 || seats > LL_MAX_P) CW_FATAL("lampline: %d seats (1..4)", seats);
  g->seats = seats;
  g->seed = seed;
  g->fast = fast;
  g->sel = bk_select_new(&(bk_select_desc){ .cursor = { .points_xz = true }, .left = act[A_LEFT], .right = act[A_RIGHT],
                                            .up = act[A_UP], .down = act[A_DOWN], .confirm = act[A_OK], .back = act[A_BACK] });
  bool person = false;
  for (int i = 0; i < seats; i++) g->seat_level[i] = seat_level[i], person |= seat_level[i] < 0;
  g->setup_map = g->map = map;
  g->setup_rivals = rivals < 1 ? 1 : rivals > 3 ? 3 : rivals;
  g->setup_level = rival_level < 0 ? 1 : rival_level > 2 ? 2 : rival_level;
  for (int i = 0; i < LL_MAX_P; i++) g->level[i] = -1;
  g->last_kind = TG_NONE;
  if (person && !skip_setup) {
    g->mode = UI_SETUP;
    g->dirty = true;
    return;
  }
  setup_done(g);
}

static void setup_done(tg_game *g) {
  g->map = g->setup_map;
  if (g->seats >= 2) {
    g->players = g->seats;
    for (int p = 0; p < g->players; p++) g->level[p] = g->seat_level[p], g->ctl[p] = p;
  } else {
    g->players = 1 + g->setup_rivals;
    g->level[0] = g->seat_level[0], g->ctl[0] = 0;
    for (int p = 1; p < g->players; p++) g->level[p] = g->seat_level[0] >= 0 ? g->seat_level[0] : g->setup_level, g->ctl[p] = p;
  }
  start_match(g);
}

/* how long the table holds a beat */
static int beat_length(const tg_game *g, const tg_beat *b) {
  int kind = bk_move_field(b->move, 0);
  if (b->after.phase == LL_PH_OVER) return beat_ticks(g, 150);
  switch (kind) {
  case LL_M_TAKE: return beat_ticks(g, 26);
  case LL_M_DECK: return beat_ticks(g, 8);
  case LL_M_CARD:
    if (b->before.ch == LL_CH_TUNNEL) return beat_ticks(g, 40);
    if (b->before.ch == LL_CH_MARKET) return beat_ticks(g, b->after.ev[0] == LL_EV_WIPE && b->before.ev[0] != LL_EV_WIPE ? 60 : 12);
    return beat_ticks(g, 26);
  case LL_M_PAY: return beat_ticks(g, b->after.ch == LL_CH_TUNNEL ? 20 : 54);
  case LL_M_TUNNEL_PAY: return beat_ticks(g, 54);
  case LL_M_TUNNEL_DROP: return beat_ticks(g, 40);
  case LL_M_TICKETS: return beat_ticks(g, 16);
  case LL_M_TICKET: return beat_ticks(g, 16);
  case LL_M_KEEP: case LL_M_RETURN: return beat_ticks(g, 18);
  case LL_M_CLAIM: case LL_M_STATION: case LL_M_CANCEL: return beat_ticks(g, 4);
  default: return beat_ticks(g, 16);
  }
}

static bool follow_log(tg_game *g) {
  bk_log_entry e;
  if (bk_match_log(g->match, g->log_seen, &e, 1) != 1) return false;
  g->log_seen = e.index + 1;
  if (e.kind == BK_LOG_UNDO) CW_FATAL("lampline: an undo in the log (the game offers none)");
  g->beat.before = g->shown;
  ll_apply(&g->shown, e.move, NULL);
  if (bk_hash(&g->rules, &g->shown) != e.hash) CW_FATAL("lampline: the table's state after step %d is not the match's", e.index);
  g->beat.after = g->shown;
  g->beat.move = e.move;
  g->beat.seat = e.seat;
  g->beat.serial++;
  g->wait = beat_length(g, &g->beat);
  g->dirty = true;
  return true;
}

static void play(tg_game *g, bk_move m) {
  if (!bk_match_play(g->match, m)) {
    char lab[96];
    ll_label(&g->shown, m, lab, sizeof lab, NULL);
    CW_FATAL("lampline: the table offered an illegal move (%s)", lab);
  }
  g->decisions++;
  if (tg_cpu(g, g->turn)) g->cpu_moves++;
  g->dirty = true;
}

static void setup_tick(tg_game *g, bk_sel_event ev) {
  if (ev.kind != BK_SEL_CONFIRM || ev.target < 0 || ev.target >= g->ntargets) return;
  const tg_target *t = &g->target[ev.target];
  if (t->setup == SU_MAP) g->setup_map = t->value;
  else if (t->setup == SU_RIVALS) g->setup_rivals = t->value;
  else if (t->setup == SU_LEVEL) g->setup_level = t->value;
  else setup_done(g);
}

/* the payment when there is only one way to pay: the table makes it (no choice to offer) */
static bool only_payment(const tg_game *g, bk_move *out) {
  const ll_state *s = &g->shown;
  if (s->phase != LL_PH_PAY) return false;
  bk_move mv[BK_MAX_MOVES];
  int n = ll_moves(s, mv, BK_MAX_MOVES, NULL), k = 0;
  for (int i = 0; i < n; i++)
    if (bk_move_field(mv[i], 0) == LL_M_PAY) *out = mv[i], k++;
  return k == 1;
}

void tg_tick(tg_game *g) {
  g->ticks++;
  int seat_in = tg_input_seat(g);
  bool person_turn = g->mode == UI_SETUP || (g->turn >= 0 && !tg_cpu(g, g->turn));
  if (person_turn) bk_select_feed(g->sel, seat_in);
  bool closed = false;
  for (int i = 0; i < g->seats; i++) {
    if (g->seat_level[i] >= 0) continue;
    if (cw_action_just_pressed(i, g->act[A_HELP])) g->help = !g->help, closed = !g->help;
    else if (g->help && (cw_action_just_pressed(i, g->act[A_OK]) || cw_action_just_pressed(i, g->act[A_BACK]))) g->help = false, closed = true;
  }
  if (g->mode == UI_SETUP) {
    if (g->dirty) build_targets(g);
    cw_shell_set_turn(seat_in);
    if (g->help || closed) return;
    setup_tick(g, bk_select_tick(g->sel, seat_in));
    return;
  }
  {
    cw_action_value v[LL_MAX_P][4];
    int nv[LL_MAX_P] = { 0 };
    bool cpu_seat[LL_MAX_P] = { false };
    for (int p = 0; p < g->players; p++)
      if (g->cpu[p]) {
        cw_action_value tmp[4];
        int n = bk_cpu_tick(g->cpu[p], g->match, p, tmp, 4);
        int s = g->ctl[p];
        cpu_seat[s] = true;
        if (n > 0) memcpy(v[s], tmp, sizeof tmp), nv[s] = n;
      }
    for (int s = 0; s < LL_MAX_P; s++)
      if (cpu_seat[s]) cw_input_set_actions(s, v[s], nv[s]);
  }
  if (g->wait > 0) { g->wait--; return; }
  if (follow_log(g)) return;
  if (g->shown.phase == LL_PH_OVER) {
    g->over = true;
    g->over_ticks++;
    return;
  }
  int who = bk_match_turn(g->match);
  if (who == BK_CHANCE) return; /* the match resolves chance itself */
  if (who != g->turn) {
    g->turn = who;
    g->mode = UI_MAIN;
    g->dirty = true;
  }
  cw_shell_set_turn(g->ctl[who]);
  bk_move only;
  if (only_payment(g, &only)) {
    play(g, only);
    return;
  }
  if (g->dirty) build_targets(g);
  if (!tg_cpu(g, who) && (g->help || closed)) return;
  bk_sel_event ev = bk_select_tick(g->sel, g->ctl[who]);
  if (ev.kind == BK_SEL_BACK && g->mode == UI_STATION) {
    g->mode = UI_MAIN;
    g->dirty = true;
    return;
  }
  if (ev.kind == BK_SEL_BACK && g->mode == UI_PAY) {
    play(g, PACK(LL_M_CANCEL, 0));
    return;
  }
  if (ev.kind != BK_SEL_CONFIRM || ev.target < 0 || ev.target >= g->ntargets) return;
  const tg_target *t = &g->target[ev.target];
  if (!tg_cpu(g, who)) {
    g->last_kind = t->kind;
    if (t->kind < 16) (ev.pointer ? g->pointer_kinds : g->pad_kinds)[t->kind]++;
  }
  if (t->kind == TG_STAND) {
    g->mode = UI_STATION;
    build_targets(g);
    return;
  }
  if (t->kind == TG_BACK && t->move == BK_MOVE_NONE) {
    g->mode = UI_MAIN;
    build_targets(g);
    return;
  }
  play(g, t->move);
}
