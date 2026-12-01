/* Cupola: the match on the terrace (game.h). */
#include "game.h"

#include <stdio.h>
#include <string.h>

#include "boardkit/bk_shell.h"
#include "cartwheel/core.h"
#include "cartwheel/debug.h"
#include "cartwheel/render2d.h"
#include "cartwheel/shell.h"

#define OVER_WAIT 90
#define AUTO_REMATCH 300

static const char *const SIDE_NAME[CU_MAX_SIDES] = { "Coral", "Ink", "Saffron" };
const char *cg_side_name(int side) { return side >= 0 && side < CU_MAX_SIDES ? SIDE_NAME[side] : "?"; }

const cu_state *cg_state(const cg_game *g) { return g->match ? bk_match_state(g->match) : NULL; }
bool cg_seat_cpu(const cg_game *g, int seat) { return seat >= 0 && seat < g->players && g->level[seat] >= 0; }
int cg_turn(const cg_game *g) {
  const cu_state *s = cg_state(g);
  return s && !cu_terminal(s) ? s->seat : -1;
}
int cg_cursor(const cg_game *g) {
  int t = cg_turn(g);
  return t >= 0 ? bk_select_target(g->sel, t) : -1;
}

const char *cg_seat_label(const cg_game *g, int seat) {
  static char buf[CU_MAX_SEATS][32];
  if (g->level[seat] >= 0) snprintf(buf[seat], sizeof buf[seat], "CPU %s", g->level[seat] == 0 ? "Easy" : g->level[seat] == 1 ? "Normal" : "Hard");
  else snprintf(buf[seat], sizeof buf[seat], "Player %d", seat + 1);
  return buf[seat];
}

int cg_move_type(const cu_state *s, bk_move m) {
  switch (cu_mk(m)) {
  case CU_MK_PLACE: return MT_PLACE;
  case CU_MK_MOVE: return cu_builder_at(s, cu_mto(m), NULL) >= 0 ? MT_ONTO : MT_STEP;
  case CU_MK_BUILD: return MT_BUILD;
  case CU_MK_DOME: return MT_CUPOLA;
  case CU_MK_SKIP: return MT_SKIP;
  case CU_MK_PREBUILD: return MT_FIRST;
  default: CW_FATAL("cupola: a move of kind %d", cu_mk(m));
  }
  return -1;
}

/* ── the setup card ───────────────────────────────────────────────────── */

void cg_setup_rect(int i, float *x, float *y, float *w, float *h) {
  cw_vec2 sz = cw_r2d_canvas_size();
  float u = sz.y / 720.0f;
  *w = 300 * u, *h = 64 * u;
  if (i < S_BEGIN) *x = sz.x * 0.5f + (i == S_PLAIN ? -320 : 20) * u, *y = sz.y * 0.43f;
  else *x = sz.x * 0.5f - 150 * u, *y = sz.y * 0.645f;
}
int cg_setup_cursor(const cg_game *g) { return bk_select_target(g->setup_sel, cg_setup_seat(g)); }
int cg_setup_seat(const cg_game *g) {
  for (int i = 0; i < g->players; i++)
    if (g->level[i] < 0) return i;
  return 0;
}

static void setup_points(cg_game *g) {
  t3_vec3 pts[S_TARGETS];
  for (int i = 0; i < S_TARGETS; i++) {
    float x, y, w, h;
    cg_setup_rect(i, &x, &y, &w, &h);
    pts[i] = (t3_vec3){ x + w * 0.5f, y + h * 0.5f, 0 };
  }
  cw_cursors_set_points(bk_select_cursors(g->setup_sel), pts, S_TARGETS);
}

/* ── actions ──────────────────────────────────────────────────────────── */

void cg_init(cg_game *g) {
  memset(g, 0, sizeof *g);
  static const char *const NAMES[A_COUNT] = { "left", "right", "up", "down", "ok", "back", "help", "next", "prev" };
  static const char *const BINDS[A_COUNT] = {
    "pad:left, axis:lx-@0.5, key:left, key:a", "pad:right, axis:lx+@0.5, key:right, key:d",
    "pad:up, axis:ly-@0.5, key:up, key:w", "pad:down, axis:ly+@0.5, key:down, key:s",
    "pad:south, key:space, key:return", "pad:east, key:backspace, mouse:right", "pad:north, key:h, key:f1",
    "pad:rshoulder, key:e, key:tab", "pad:lshoulder, key:q",
  };
  for (int i = 0; i < A_COUNT; i++) {
    g->act[i] = cw_action_add(NAMES[i], 0.5f);
    cw_action_bind_text(g->act[i], BINDS[i]);
  }
  bk_select_desc d = { .left = g->act[A_LEFT], .right = g->act[A_RIGHT], .up = g->act[A_UP], .down = g->act[A_DOWN],
                       .confirm = g->act[A_OK], .back = g->act[A_BACK], .pick_radius = 46 };
  g->sel = bk_select_new(&d);
  d.pick_radius = 150;
  g->setup_sel = bk_select_new(&d);
  g->picked = g->cap_cell = -1;
}

void cg_free(cg_game *g) {
  bk_match_free(g->match);
  g->match = NULL;
  for (int i = 0; i < CU_MAX_SEATS; i++) bk_cpu_free(g->cpu[i]), g->cpu[i] = NULL;
}

static bool cpu_next_press(const void *state, bk_move move, int seat, bk_press *out, void *user);

static void begin_match(cg_game *g, int help) {
  cg_free(g);
  g->setup = false;
  cu_state s0;
  cu_init(&s0, g->players, g->gifts ? g->gift : NULL, g->first);
  g->match = bk_match_new(cupola_bk_game(g->players), &s0, g->seed);
  for (int i = 0; i < g->players; i++) {
    if (g->level[i] < 0) continue;
    cw_search_options o;
    cupola_level_options(g->level[i], g->players, &o);
    static const int THINK[3] = { 40, 45, 50 }, GAP[3] = { 8, 7, 6 };
    int lv = g->level[i] > 2 ? 2 : g->level[i];
    g->cpu[i] = bk_cpu_new(cupola_bk_game(g->players), &(bk_cpu_desc){ .level = lv, .options = &o, .units_per_tick = 6000,
                                                                      .think_ticks = g->fast ? 10 : THINK[lv], .press_gap = g->fast ? 3 : GAP[lv],
                                                                      .seed = bk_seed_mix(g->seed, (uint64_t)i), .next_press = cpu_next_press, .user = g });
  }
  for (int p = 0; p < CU_MAX_SEATS; p++) bk_select_place(g->sel, p, 12);
  g->picked = g->cap_cell = -1;
  g->first_mode = false;
  g->nturn = 0;
  g->over_ticks = 0;
  g->counted = false;
  g->last[0] = 0;
  g->last_seat = -1;
  g->last_serial = 0;
  bool person = false;
  for (int i = 0; i < g->players; i++) person = person || g->level[i] < 0;
  const char *hs = cw_test_env("CUPOLA_HELP"); /* test switch: 0, no how-to card when a match begins (tooltip pictures) */
  g->help = help >= 0 ? help != 0 : person && g->matches == 0 && !(hs && !strcmp(hs, "0"));
  g->start_help = g->help;
}

void cg_restart(cg_game *g) { begin_match(g, g->start_help); }

void cg_start(cg_game *g, int players, const int *level, uint64_t seed, int gifts, bool fast, bool setup) {
  if (players < 2 || players > 4) CW_FATAL("cupola: %d players", players);
  g->players = players;
  for (int i = 0; i < CU_MAX_SEATS; i++) g->level[i] = i < players ? level[i] : -1;
  g->seed = seed;
  g->fast = fast;
  g->first = (int)(g->matches % (unsigned)players);
  cu_deal_gifts(seed, players, g->gift);
  g->gifts = gifts > 0;
  bool person = false;
  for (int i = 0; i < players; i++) person = person || level[i] < 0;
  if (setup && person && gifts < 0) {
    cg_free(g);
    g->setup = true;
    g->gifts = false;
    setup_points(g);
    for (int p = 0; p < CU_MAX_SEATS; p++) bk_select_place(g->setup_sel, p, S_BEGIN);
    return;
  }
  begin_match(g, -1);
}

/* ── what each target does now ────────────────────────────────────────── */

static void options(cg_game *g) {
  for (int t = 0; t < T_TARGETS; t++) g->op[t] = OP_NONE, g->opmove[t] = BK_MOVE_NONE;
  const cu_state *s = cg_state(g);
  if (!s || cu_terminal(s)) return;
  cu_move mv[CU_MAX_MOVES];
  int n = cu_moves(s, mv, CU_MAX_MOVES), side = cu_side_of(s, s->seat);
  if (s->phase == CU_PH_MOVE && s->mover >= 0) g->picked = s->mover; /* Rigger built first: that builder steps */
  if (g->cap_cell >= 0) {
    for (int i = 0; i < n; i++) {
      if (cu_mto(mv[i]) != g->cap_cell) continue;
      if (cu_mk(mv[i]) == CU_MK_BUILD) g->op[T_BLOCK] = OP_PLAY, g->opmove[T_BLOCK] = mv[i];
      if (cu_mk(mv[i]) == CU_MK_DOME) g->op[T_DOME] = OP_PLAY, g->opmove[T_DOME] = mv[i];
    }
    return;
  }
  for (int i = 0; i < n; i++) {
    cu_move m = mv[i];
    int k = cu_mk(m), to = cu_mto(m);
    switch (s->phase) {
    case CU_PH_PLACE: g->op[to] = OP_PLAY, g->opmove[to] = m; break;
    case CU_PH_MOVE:
      if (g->picked < 0) {
        int c = s->at[side][cu_mb(m)];
        g->op[c] = OP_PICK, g->opmove[c] = (bk_move)cu_mb(m);
      } else if (cu_mb(m) == g->picked) {
        if (k == CU_MK_MOVE && !g->first_mode) g->op[to] = OP_PLAY, g->opmove[to] = m;
        if (k == CU_MK_PREBUILD) {
          if (g->first_mode) g->op[to] = OP_PLAY, g->opmove[to] = m;
          else g->op[T_FIRST] = OP_FIRST;
        }
      }
      break;
    case CU_PH_MOVE2:
    case CU_PH_BUILD2:
      if (k == CU_MK_SKIP) g->op[T_SKIP] = OP_PLAY, g->opmove[T_SKIP] = m;
      else g->op[to] = OP_PLAY, g->opmove[to] = m;
      break;
    case CU_PH_BUILD:
      if (g->op[to] == OP_PLAY) g->op[to] = OP_CAP, g->opmove[to] = BK_MOVE_NONE; /* a level or a cupola: ask */
      else if (g->op[to] == OP_NONE) g->op[to] = OP_PLAY, g->opmove[to] = m;
      break;
    default: break;
    }
  }
}

static bool allow_cb(int player, int target, void *user) {
  (void)player;
  return bk_select_enabled(((cg_game *)user)->sel, target);
}

/* ── the CPU's presses ────────────────────────────────────────────────── */

static bool press_to(cg_game *g, int seat, int target, bk_press *out) {
  if (!bk_select_enabled(g->sel, target)) CW_FATAL("cupola: the CPU aims at target %d, which is not lit", target);
  return bk_cpu_press_toward_allow(bk_select_cursors(g->sel), NULL, allow_cb, g, seat, target, g->act[A_LEFT], g->act[A_RIGHT],
                                   g->act[A_UP], g->act[A_DOWN], g->act[A_OK], out);
}
static bool press_back(cg_game *g, bk_press *out) {
  memset(out, 0, sizeof *out);
  out->count = 1, out->hold = 1;
  out->v[0] = (cw_action_value){ g->act[A_BACK], 1.0f };
  return true;
}

static bool cpu_next_press(const void *state, bk_move move, int seat, bk_press *out, void *user) {
  cg_game *g = user;
  const cu_state *s = state;
  int k = cu_mk(move), b = cu_mb(move), to = cu_mto(move), side = cu_side_of(s, seat);
  if (g->cap_cell >= 0) {
    if (g->cap_cell != to || (k != CU_MK_BUILD && k != CU_MK_DOME)) return press_back(g, out);
    return press_to(g, seat, k == CU_MK_DOME ? T_DOME : T_BLOCK, out);
  }
  switch (k) {
  case CU_MK_PLACE: return press_to(g, seat, to, out);
  case CU_MK_SKIP: return press_to(g, seat, T_SKIP, out);
  case CU_MK_BUILD:
  case CU_MK_DOME: return press_to(g, seat, to, out);
  case CU_MK_MOVE:
    if (s->phase == CU_PH_MOVE2) return press_to(g, seat, to, out);
    if (g->picked < 0) return press_to(g, seat, s->at[side][b], out);
    if (g->picked != b || g->first_mode) {
      if (s->mover >= 0) CW_FATAL("cupola: the CPU wants another builder after building first");
      return press_back(g, out);
    }
    return press_to(g, seat, to, out);
  case CU_MK_PREBUILD:
    if (g->picked < 0) return press_to(g, seat, s->at[side][b], out);
    if (g->picked != b) return press_back(g, out);
    if (!g->first_mode) return press_to(g, seat, T_FIRST, out);
    return press_to(g, seat, to, out);
  default: CW_FATAL("cupola: the CPU chose a move of kind %d", k);
  }
  return false;
}

/* ── the last decision in words (never coordinates) ───────────────────── */

static void describe(cg_game *g, const cu_state *b, bk_move m, int seat) {
  const cu_state *a = cg_state(g);
  const char *who = SIDE_NAME[cu_side_of(b, seat)];
  int k = cu_mk(m), to = cu_mto(m), from = cu_mfrom(m);
  char *o = g->last;
  size_t cap = sizeof g->last;
  switch (k) {
  case CU_MK_PLACE: snprintf(o, cap, "%s set a builder on the terrace", who); break;
  case CU_MK_MOVE: {
    int os = -1;
    if (cu_builder_at(b, to, &os) >= 0) {
      snprintf(o, cap, "%s stepped onto %s's builder and %s it", who, SIDE_NAME[os], cu_turn_gift(b) == CU_TIDE ? "swapped places with" : "pushed");
      break;
    }
    int d = b->h[to] - b->h[from];
    if (d > 0) snprintf(o, cap, "%s stepped up to level %d", who, b->h[to]);
    else if (d < 0) snprintf(o, cap, "%s stepped down to %s", who, b->h[to] ? (b->h[to] == 1 ? "level 1" : "level 2") : "the ground");
    else snprintf(o, cap, "%s stepped across, %s", who, b->h[to] ? (b->h[to] == 1 ? "on level 1" : b->h[to] == 2 ? "on level 2" : "on level 3") : "on the ground");
    break;
  }
  case CU_MK_BUILD:
  case CU_MK_DOME:
  case CU_MK_PREBUILD: {
    int h = a->h[to];
    bool under = cu_mfrom(m) == to;
    if (h == CU_DOME) snprintf(o, cap, "%s capped a tower with a cupola%s", who, b->h[to] < 3 ? " (Reef)" : "");
    else snprintf(o, cap, "%s built %s level %d%s", who, under ? "under its builder, up to" : "a tower to", h, k == CU_MK_PREBUILD ? " before stepping" : "");
    break;
  }
  case CU_MK_SKIP: snprintf(o, cap, "%s passed on its gift this turn", who); break;
  default: o[0] = 0;
  }
  g->last_seat = seat;
  g->last_move = m;
  g->last_before = *b;
  g->last_serial++;
}

/* ── the tick ─────────────────────────────────────────────────────────── */

static void setup_tick(cg_game *g) {
  setup_points(g);
  int seat = cg_setup_seat(g);
  for (int t = 0; t < S_TARGETS; t++) bk_select_set_enabled(g->setup_sel, t, true);
  bk_select_feed(g->setup_sel, seat);
  bk_sel_event e = bk_select_tick(g->setup_sel, seat);
  if (e.kind != BK_SEL_CONFIRM) return;
  if (e.pointer) g->pointer_picks++;
  if (e.target == S_PLAIN) g->gifts = false;
  else if (e.target == S_GIFTS) g->gifts = true;
  else {
    begin_match(g, -1);
    g->just_began = true;
  }
}

static void play(cg_game *g, bk_move m, int seat, bool pointer) {
  cu_state before = *cg_state(g);
  if (!bk_match_play(g->match, m)) CW_FATAL("cupola: the match refused a lit move");
  if (g->level[seat] >= 0) g->cpu_moves++;
  else {
    g->person_moves++;
    int t = cg_move_type(&before, m);
    if (pointer) g->pointer_kinds[t]++, g->pointer_picks++;
    else g->pad_kinds[t]++;
  }
  describe(g, &before, m, seat);
  const cu_state *s = cg_state(g);
  g->cap_cell = -1;
  g->first_mode = false;
  if (s->seat != seat || cu_terminal(s) || s->phase == CU_PH_PLACE) {
    g->nturn = 0;
    g->picked = -1;
  } else if (g->nturn < 8) g->turn_moves[g->nturn++] = m;
  if (!cu_terminal(s) && s->seat != seat) {
    /* the next seat's cursor starts on its first builder, or the middle while setting out */
    int ns = s->seat, c = s->phase == CU_PH_PLACE ? 12 : s->at[cu_side_of(s, ns)][0];
    bk_select_place(g->sel, ns, c >= 0 ? c : 12);
  } else if (!cu_terminal(s) && cu_mk(m) == CU_MK_MOVE) {
    bk_select_place(g->sel, seat, cu_mto(m)); /* build near where it stands */
  }
}

static void back(cg_game *g, int seat) {
  const cu_state *s = cg_state(g);
  if (g->cap_cell >= 0) { g->cap_cell = -1; return; }
  if (g->first_mode) { g->first_mode = false; return; }
  if (s->phase == CU_PH_MOVE && g->picked >= 0 && s->mover < 0) {
    int c = s->at[cu_side_of(s, s->seat)][g->picked];
    g->picked = -1;
    bk_select_place(g->sel, seat, c);
    return;
  }
  if (!bk_match_can_undo(g->match)) return;
  if (!bk_match_undo(g->match)) return;
  g->undos++;
  bk_move m = g->nturn > 0 ? g->turn_moves[--g->nturn] : BK_MOVE_NONE;
  s = cg_state(g);
  g->picked = -1;
  if (m != BK_MOVE_NONE && cu_mk(m) == CU_MK_MOVE && s->phase == CU_PH_MOVE) {
    g->picked = cu_mb(m); /* back to choosing where that builder steps */
    bk_select_place(g->sel, seat, cu_mto(m));
  } else if (m != BK_MOVE_NONE && cu_mk(m) != CU_MK_PLACE) {
    bk_select_place(g->sel, seat, cu_mto(m));
  }
  g->last[0] = 0;
}

void cg_tick(cg_game *g) {
  g->ticks++;
  if (g->setup) { setup_tick(g); return; }
  if (!g->match) return;
  const cu_state *s = cg_state(g);
  if (cu_terminal(s)) {
    if (!g->counted) {
      g->counted = true;
      g->matches++;
      g->wins[s->winner - 1]++;
    }
    g->over_ticks++;
    for (int i = 0; i < g->players; i++) cw_input_set_actions(i, NULL, 0);
    return;
  }
  int turn = s->seat;
  cw_shell_set_turn(turn);
  options(g);
  for (int t = 0; t < T_TARGETS; t++) bk_select_set_enabled(g->sel, t, g->op[t] != OP_NONE);
  /* CPUs press first, the whole seat each tick; then every seat is read alike */
  for (int i = 0; i < g->players; i++)
    if (g->cpu[i]) {
      cw_action_value v[4];
      int n = bk_cpu_tick(g->cpu[i], g->match, i, v, 4);
      cw_input_set_actions(i, v, n);
    }
  bool person = g->level[turn] < 0;
  if (g->help) {
    bool closed = false;
    for (int i = 0; i < g->players; i++)
      if (g->level[i] < 0 && (cw_action_just_pressed(i, g->act[A_OK]) || cw_action_just_pressed(i, g->act[A_BACK]) || cw_action_just_pressed(i, g->act[A_HELP])))
        closed = true;
    if (cw_input_pointer().pressed) closed = true;
    if (closed) { g->help = false; return; }
    if (person) return; /* a person reads the card; a CPU's turn goes on under it */
  } else if (person && cw_action_just_pressed(turn, g->act[A_HELP])) {
    g->help = true;
    return;
  }
  /* people waiting for their turn must not be heard (a pad of their own) */
  for (int i = 0; i < g->players; i++)
    if (i != turn && g->level[i] < 0 && cw_action_just_pressed(i, g->act[A_OK])) g->stray++;
  /* the shoulders step through the lit choices in order */
  bool nx = cw_action_just_pressed(turn, g->act[A_NEXT]), pv = cw_action_just_pressed(turn, g->act[A_PREV]);
  if (nx != pv) {
    int cur = bk_select_target(g->sel, turn);
    for (int k = 1; k <= T_TARGETS; k++) {
      int t = ((cur < 0 ? 0 : cur) + (nx ? k : T_TARGETS - k)) % T_TARGETS;
      if (g->op[t] != OP_NONE) { bk_select_place(g->sel, turn, t); break; }
    }
    return;
  }
  if (person) bk_select_feed(g->sel, turn);
  bk_sel_event e = bk_select_tick(g->sel, turn);
  if (e.kind == BK_SEL_POINTED || e.kind == BK_SEL_MOVED || e.kind == BK_SEL_NONE) return;
  if (e.kind == BK_SEL_BACK) { back(g, turn); return; }
  int t = e.target;
  if (t < 0 || t >= T_TARGETS) return;
  switch (g->op[t]) {
  case OP_PLAY: play(g, g->opmove[t], turn, e.pointer); break;
  case OP_PICK:
    g->picked = (int)g->opmove[t];
    if (e.pointer) g->pointer_picks++;
    break;
  case OP_FIRST:
    g->first_mode = true;
    if (e.pointer) g->pointer_picks++;
    bk_select_place(g->sel, turn, s->at[cu_side_of(s, turn)][g->picked]);
    break;
  case OP_CAP:
    g->cap_cell = t;
    if (e.pointer) g->pointer_picks++;
    bk_select_place(g->sel, turn, T_BLOCK);
    break;
  default: break;
  }
  /* the next tick's lit targets follow the new choice */
  options(g);
  for (int k = 0; k < T_TARGETS; k++) bk_select_set_enabled(g->sel, k, g->op[k] != OP_NONE);
}

/* ── test positions ───────────────────────────────────────────────────── */

static int C(int r, int q) { return r * CU_N + q; }

bool cg_setup_position(cg_game *g, const char *name) {
  static const struct { const char *name; int gift; } P[] = {
    { "plain", 0 }, { "reef", CU_REEF }, { "gull", CU_GULL }, { "tide", CU_TIDE }, { "rigger", CU_RIGGER }, { "mason", CU_MASON }, { "place", 0 },
  };
  int pi = -1;
  for (int i = 0; i < (int)(sizeof P / sizeof P[0]); i++)
    if (strcmp(P[i].name, name) == 0) pi = i;
  if (pi < 0 || !g->match) return false;
  uint8_t gifts[CU_MAX_SEATS] = { 0 };
  gifts[0] = (uint8_t)P[pi].gift;
  cu_state s;
  cu_init(&s, g->players, gifts, 0);
  if (strcmp(name, "place") != 0) {
    /* seat 0 (Coral) in the middle and a corner, its rivals round the far side; Tide's rival right beside */
    int cells[8] = { C(2, 1), C(4, 4), C(strcmp(name, "tide") == 0 ? 2 : 0, strcmp(name, "tide") == 0 ? 2 : 4), C(0, 0), C(4, 0), C(0, 2), -1, -1 };
    int k = 0;
    while (s.phase == CU_PH_PLACE) cu_apply(&s, cu_move_make(CU_MK_PLACE, 0, CU_NO_CELL, cells[k++]));
    s.h[C(1, 1)] = 1;
    s.h[C(3, 2)] = 2;
    s.ply = 0;
  }
  bk_match_free(g->match); /* the CPU seats stay */
  g->gifts = P[pi].gift != 0;
  memcpy(g->gift, gifts, sizeof gifts);
  g->match = bk_match_new(cupola_bk_game(g->players), &s, g->seed);
  g->picked = g->cap_cell = -1;
  g->first_mode = false;
  g->nturn = 0;
  g->help = false;
  g->over_ticks = 0;
  g->counted = false;
  g->last[0] = 0;
  g->last_seat = -1;
  g->last_serial++;
  bk_select_place(g->sel, 0, C(2, 1));
  return true;
}
