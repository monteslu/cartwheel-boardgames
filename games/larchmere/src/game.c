/* Larchmere: the match. See game.h. */
#include "game.h"

#include <stdlib.h>
#include <string.h>

#include "cartwheel/input.h"
#include "cartwheel/shell.h"

static const cw_cursor_desc CURSOR = { 0 }; /* the engine defaults: the CPUs walk the same hops */

static const char *const SEAT_NAMES[BK_MAX_SEATS] = { "Aldith", "Bram", "Corra", "Dunstan" };
const char *mg_seat_name(int seat) { return seat >= 0 && seat < BK_MAX_SEATS ? SEAT_NAMES[seat] : "?"; }

/* waits in ticks (60 a second); a self-playing cart uses a fifth */
static int wait_of(const mg_game *g, int w) { return g->fast ? (w + 4) / 5 : w; }

static void event(mg_game *g, mg_event e) {
  e.index = g->ev_next;
  g->ev[g->ev_next % MG_EVENTS] = e;
  g->ev_next++;
}

void mg_actions_init(mg_game *g) {
  static const char *const NAMES[A_COUNT] = { "left", "right", "up", "down", "choose", "back", "how_to_play" };
  static const char *const BINDS[A_COUNT] = {
    "key:left, key:a, pad:left, axis:lx-@0.5", "key:right, key:d, pad:right, axis:lx+@0.5",
    "key:up, key:w, pad:up, axis:ly-@0.5", "key:down, key:s, pad:down, axis:ly+@0.5",
    "key:space, key:return, pad:south", "key:backspace, pad:east", "key:h, pad:north",
  };
  for (int a = 0; a < A_COUNT; a++) {
    g->act[a] = cw_action_add(NAMES[a], 0.5f);
    if (!cw_action_bind_text(g->act[a], BINDS[a])) CW_FATAL("larchmere: bad bindings for %s", NAMES[a]);
  }
}

const lm_state *mg_state(const mg_game *g) { return bk_match_state(g->match); }
bool mg_busy(const mg_game *g) { return g->wait > 0 || g->ending; }
bool mg_seat_is_cpu(const mg_game *g, int seat) { return seat >= 0 && seat < g->players && g->cpu_level[seat] >= 0; }

int mg_live_die(const mg_game *g, int die) {
  const lm_state *s = mg_state(g);
  return die == 1 && s->dice[0] && s->dice[0] == s->dice[1] ? 0 : die;
}

static bool uses_die(bk_move m) {
  int t = lm_move_type(m);
  return t == M_TAKE || t == M_BUILD || t == M_SELL || t == M_HIRE;
}

int mg_moves_with(const mg_game *g, int die, int slot, bk_move *out, int cap) {
  bk_move mv[BK_MAX_MOVES];
  int n = bk_match_over(g->match) ? 0 : bk_match_moves(g->match, mv, BK_MAX_MOVES), k = 0;
  int d = die < 3 ? mg_live_die(g, die) : die;
  for (int i = 0; i < n && k < cap; i++) {
    if (!uses_die(mv[i]) || lm_move_a(mv[i]) != d) continue;
    if (slot >= 0 && (lm_move_type(mv[i]) != M_BUILD || lm_move_b(mv[i]) != slot)) continue;
    out[k++] = mv[i];
  }
  return k;
}

/* ── where things are ──────────────────────────────────────────────── */

static ly_point move_spot(const mg_game *g, bk_move m, float *y) {
  const lm_state *s = mg_state(g);
  int seat = s->seat, b = lm_move_b(m), c = lm_move_c(m);
  *y = 0.3f;
  switch (lm_move_type(m)) {
  case M_TAKE: return ly_stall_slot(b, c);
  case M_BUILD: return ly_space(&g->lay, seat, c);
  case M_SELL: return ly_cellar(&g->lay, seat, b);
  case M_HIRE: return ly_workers(&g->lay, seat);
  case M_BUY: return ly_market(b);
  case M_QUAY: return ly_quay(b);
  default: return ly_sign();
  }
}

static void add(mg_game *g, mg_target t) {
  if (g->ntargets >= MG_MAX_TARGETS) CW_FATAL("larchmere: more than %d choices on the table", MG_MAX_TARGETS);
  g->target[g->ntargets++] = t;
}

static void add_move(mg_game *g, bk_move m) {
  mg_target t = { TG_MOVE, m, -1, -1, { 0, 0 }, 0.3f };
  t.at = move_spot(g, m, &t.y);
  add(g, t);
}

static bool same_target(const mg_target *a, const mg_target *b) {
  if (a->kind != b->kind) return false;
  switch (a->kind) {
  case TG_MOVE: return a->move == b->move;
  case TG_DIE: case TG_BACK: return a->die == b->die;
  case TG_STORE: return a->die == b->die && a->slot == b->slot;
  }
  return false;
}

static void build_targets(mg_game *g) {
  const lm_state *s = mg_state(g);
  int old = bk_select_target(g->sel, g->turn);
  mg_target was = old >= 0 && old < g->ntargets ? g->target[old] : (mg_target){ TG_BACK, BK_MOVE_NONE, -9, -1, { 0, 0 }, 0 };
  g->ntargets = 0;
  bk_move mv[BK_MAX_MOVES];
  int n = bk_match_over(g->match) ? 0 : bk_match_moves(g->match, mv, BK_MAX_MOVES);
  int seat = s->seat;
  if (s->phase == ST_ACT || s->phase == ST_FREE_BUILD) {
    if (s->phase == ST_FREE_BUILD && g->die != LM_DIE_EFFECT) g->die = LM_DIE_EFFECT, g->mode = UI_ACTION;
    if (g->die < 0) {
      g->mode = UI_DIE;
      for (int d = 0; d < 3; d++)
        if (s->dice[d]) add(g, (mg_target){ TG_DIE, BK_MOVE_NONE, d, -1, ly_die(d), 0.4f });
      for (int i = 0; i < n; i++)
        if (!uses_die(mv[i])) add_move(g, mv[i]);
    } else if (g->mode == UI_ACTION) {
      bk_move dm[BK_MAX_MOVES];
      int k = mg_moves_with(g, g->die, -1, dm, BK_MAX_MOVES);
      bool slot_done[LM_STORE] = { false };
      for (int i = 0; i < k; i++) {
        if (lm_move_type(dm[i]) == M_BUILD) {
          int sl = lm_move_b(dm[i]);
          if (!slot_done[sl]) add(g, (mg_target){ TG_STORE, BK_MOVE_NONE, g->die, sl, ly_store(&g->lay, seat, sl), 0.3f });
          slot_done[sl] = true;
        } else add_move(g, dm[i]);
      }
      if (s->phase == ST_FREE_BUILD) {
        for (int i = 0; i < n; i++)
          if (lm_move_type(mv[i]) == M_SKIP) add_move(g, mv[i]);
      } else add(g, (mg_target){ TG_BACK, BK_MOVE_NONE, g->die, -1, ly_die(g->die), 0.4f }); /* the die again: put it back */
    } else { /* UI_SPACE */
      bk_move dm[BK_MAX_MOVES];
      int k = mg_moves_with(g, g->die, g->slot, dm, BK_MAX_MOVES);
      for (int i = 0; i < k; i++) add_move(g, dm[i]);
      add(g, (mg_target){ TG_BACK, BK_MOVE_NONE, g->die, g->slot, ly_store(&g->lay, seat, g->slot), 0.3f }); /* the tile again: put it back */
    }
  } else {
    g->mode = UI_DIE;
    g->die = -1;
    for (int i = 0; i < n; i++) add_move(g, mv[i]);
  }
  int keep = -1;
  for (int i = 0; i < g->ntargets && keep < 0; i++)
    if (same_target(&g->target[i], &was)) keep = i;
  t3_vec3 pts[MG_MAX_TARGETS];
  for (int i = 0; i < g->ntargets; i++) pts[i] = (t3_vec3){ g->target[i].at.x, g->target[i].y, g->target[i].at.z };
  cw_cursors_set_points(bk_select_cursors(g->sel), pts, g->ntargets);
  bk_select_enable_all(g->sel, true);
  bk_select_place(g->sel, g->turn, g->ntargets ? (keep >= 0 ? keep : 0) : -1);
  g->targets_dirty = false;
}

int mg_cursor(const mg_game *g) { return bk_select_target(g->sel, g->turn); }
const mg_target *mg_cursor_target(const mg_game *g) {
  if (g->targets_dirty) return NULL; /* the list belongs to a table already gone */
  int t = mg_cursor(g);
  return t >= 0 && t < g->ntargets ? &g->target[t] : NULL;
}

bk_move mg_preview(const mg_game *g) {
  if (g->over || mg_busy(g)) return BK_MOVE_NONE;
  const mg_target *t = mg_cursor_target(g);
  return t && t->kind == TG_MOVE ? t->move : BK_MOVE_NONE;
}

static int find_target(const mg_game *g, mg_target want) {
  for (int i = 0; i < g->ntargets; i++)
    if (same_target(&g->target[i], &want)) return i;
  return -1;
}

/* ── entering a move by presses (the CPU) ──────────────────────────── */

static bool cpu_next_press(const void *state, bk_move move, int seat, bk_press *out, void *user) {
  (void)state;
  mg_game *g = user;
  if (mg_busy(g) || g->help || seat != g->turn) return false;
  if (g->targets_dirty) build_targets(g);
  memset(out, 0, sizeof *out);
  out->hold = 1;
  int target = -1;
  bool back = false;
  if (uses_die(move) && (mg_state(g)->phase == ST_ACT || mg_state(g)->phase == ST_FREE_BUILD)) {
    int d = lm_move_a(move);
    if (g->die >= 0 && mg_live_die(g, g->die) != d && g->die != d) back = true;
    else if (g->die < 0) target = find_target(g, (mg_target){ .kind = TG_DIE, .die = d });
    else if (lm_move_type(move) == M_BUILD) {
      if (g->mode == UI_ACTION) target = find_target(g, (mg_target){ .kind = TG_STORE, .die = g->die, .slot = lm_move_b(move) });
      else if (g->slot != lm_move_b(move)) back = true;
      else target = find_target(g, (mg_target){ .kind = TG_MOVE, .move = move });
    } else if (g->mode == UI_SPACE) back = true;
    else target = find_target(g, (mg_target){ .kind = TG_MOVE, .move = move });
  } else if (g->die >= 0 && g->die != LM_DIE_EFFECT) {
    back = true;
  } else if (g->mode == UI_SPACE) {
    back = true;
  } else {
    target = find_target(g, (mg_target){ .kind = TG_MOVE, .move = move });
  }
  if (back) {
    out->v[0] = (cw_action_value){ g->act[A_BACK], 1 };
    out->count = 1;
    return true;
  }
  if (target < 0) CW_FATAL("larchmere: a CPU press toward a move that is not on the table (%llx)", (unsigned long long)move);
  return bk_cpu_press_toward(bk_select_cursors(g->sel), &CURSOR, seat, target, g->act[A_LEFT], g->act[A_RIGHT], g->act[A_UP], g->act[A_DOWN],
                             g->act[A_OK], out);
}

void mg_set_view(mg_game *g, cw_view3d view) { g->view = view; }

void mg_pointer(mg_game *g, cw_tree *t) {
  bool person = !g->over && !g->help && !mg_busy(g) && !mg_seat_is_cpu(g, g->turn);
  bk_select_pointer(g->sel, person ? g->turn : -1, t);
}

/* ── the match ─────────────────────────────────────────────────────── */

void mg_free(mg_game *g) {
  for (int i = 0; i < BK_MAX_SEATS; i++) {
    bk_cpu_free(g->cpu[i]);
    g->cpu[i] = NULL;
  }
  bk_match_free(g->match);
  g->match = NULL;
  bk_select_free(g->sel);
  g->sel = NULL;
}

void mg_start(mg_game *g, int players, const int *cpu_level, uint64_t seed, bool fast) {
  mg_free(g);
  cw_action act[A_COUNT];
  memcpy(act, g->act, sizeof act);
  cw_view3d view = g->view;
  memset(g, 0, sizeof *g);
  memcpy(g->act, act, sizeof act);
  g->view = view;
  if (players < 2 || players > BK_MAX_SEATS) CW_FATAL("larchmere: a match of %d seats (2..4)", players);
  g->players = players;
  g->seed = seed;
  g->fast = fast;
  for (int i = 0; i < BK_MAX_SEATS; i++) g->cpu_level[i] = i < players ? cpu_level[i] : -1;
  lm_game(&g->rules, players);
  lm_state init;
  lm_init(&init, players, seed);
  g->match = bk_match_new(&g->rules, &init, bk_seed_mix(seed, 0x1a4c));
  ly_table_make(&g->lay, players);
  g->sel = bk_select_new(&(bk_select_desc){ .cursor = CURSOR, .left = g->act[A_LEFT], .right = g->act[A_RIGHT], .up = g->act[A_UP],
                                            .down = g->act[A_DOWN], .confirm = g->act[A_OK], .back = g->act[A_BACK], .pick_radius = 40 });
  for (int p = 0; p < BK_MAX_SEATS; p++) cw_cursors_set_view(bk_select_cursors(g->sel), p, &g->view);
  for (int i = 0; i < players; i++)
    if (g->cpu_level[i] >= 0) {
      cw_search_options o;
      lm_cpu_options(players, g->cpu_level[i], seed ^ (uint64_t)(i + 1) * 0x9e37u, &o);
      g->cpu[i] = bk_cpu_new(&g->rules, &(bk_cpu_desc){ .level = g->cpu_level[i], .kind = CW_SEARCH_MCTS, .options = &o, .units_per_tick = 25000,
                                                         .think_ticks = fast ? 1 : 0, .press_gap = fast ? 1 : 0,
                                                         .seed = seed + (uint64_t)i, .next_press = cpu_next_press, .user = g });
    }
  g->turn = bk_match_turn(g->match);
  g->mode = UI_DIE;
  g->die = -1;
  g->slot = -1;
  g->targets_dirty = true;
  g->wait = wait_of(g, 70); /* the stalls fill */
  g->shown = *mg_state(g);
  event(g, (mg_event){ .kind = EV_START });
  event(g, (mg_event){ .kind = EV_TURN, .seat = g->turn });
}

/* how long the table needs to show a decision */
static int wait_for(const lm_state *before, const lm_state *after, bk_move m) {
  int w;
  switch (lm_move_type(m)) {
  case M_TAKE: case M_BUY: w = 30; break;
  case M_BUILD: w = 34; break;
  case M_SELL: w = 32; break;
  case M_HIRE: w = 22; break;
  case M_QUAY: w = 30; break;
  default: w = 12;
  }
  int seat = before->seat;
  if (after->p[seat].points != before->p[seat].points) w += 24; /* points rise over the board */
  if (after->season != before->season) w += 70;                  /* the season ends: quarries pay, the stalls fill again */
  else if (after->round != before->round) w += 16;               /* a crate lands at a quay */
  if (after->seat != before->seat || (after->phase == ST_ACT && before->phase != ST_ACT)) w += 36; /* the dice roll */
  return w;
}

static void landed(mg_game *g, bk_move m, int seat, const lm_state *before) {
  g->shown = *mg_state(g);
  g->moves_by[seat]++;
  if (mg_seat_is_cpu(g, seat)) g->cpu_moves++;
  mg_event e = { .kind = EV_MOVE, .seat = seat, .move = m };
  e.before = *before;
  event(g, e);
  g->wait = wait_of(g, wait_for(before, &g->shown, m));
  g->mode = UI_DIE;
  g->die = -1;
  g->slot = -1;
  g->targets_dirty = true;
  if (bk_match_over(g->match)) g->ending = true;
}

void mg_tick(mg_game *g) {
  g->ticks++;
  for (int i = 0; i < g->players; i++)
    if (g->cpu[i]) {
      cw_action_value v[4];
      int n = bk_cpu_tick(g->cpu[i], g->match, i, v, 4);
      cw_input_set_actions(i, v, n);
    }
  for (int i = 0; i < g->players; i++) {
    if (cw_action_just_pressed(i, g->act[A_HELP])) g->help = !g->help;
    else if (g->help && !mg_seat_is_cpu(g, i) && (cw_action_just_pressed(i, g->act[A_OK]) || cw_action_just_pressed(i, g->act[A_BACK]))) {
      g->help = false;
      return;
    }
  }
  if (g->help) return;
  if (g->wait > 0) { g->wait--; return; }
  if (g->ending) {
    g->ending = false;
    g->over = true;
    event(g, (mg_event){ .kind = EV_OVER });
    return;
  }
  if (g->over) return;
  int seat = bk_match_turn(g->match);
  if (seat != g->turn) {
    g->turn = seat;
    g->mode = UI_DIE;
    g->die = -1;
    g->targets_dirty = true;
    event(g, (mg_event){ .kind = EV_TURN, .seat = seat });
  }
  cw_shell_set_turn(seat);
  if (g->targets_dirty) build_targets(g);
  if (!mg_seat_is_cpu(g, seat)) bk_select_feed(g->sel, seat);
  bk_sel_event e = bk_select_tick(g->sel, seat);
  if (e.pointer) g->pointer_picks++;
  int t = e.target;
  const lm_state *s = mg_state(g);
  if (e.kind == BK_SEL_BACK || (e.kind == BK_SEL_CONFIRM && t >= 0 && t < g->ntargets && g->target[t].kind == TG_BACK)) {
    if (g->mode == UI_SPACE) {
      int sl = g->slot;
      g->mode = UI_ACTION;
      g->slot = -1;
      build_targets(g);
      int k = find_target(g, (mg_target){ .kind = TG_STORE, .die = g->die, .slot = sl });
      if (k >= 0) bk_select_place(g->sel, seat, k);
    } else if (g->mode == UI_ACTION && s->phase == ST_ACT) {
      int d = g->die;
      g->die = -1;
      g->mode = UI_DIE;
      build_targets(g);
      int k = find_target(g, (mg_target){ .kind = TG_DIE, .die = d });
      if (k >= 0) bk_select_place(g->sel, seat, k);
    }
    return;
  }
  if (e.kind != BK_SEL_CONFIRM || t < 0 || t >= g->ntargets) return;
  mg_target tg = g->target[t];
  if (tg.kind == TG_DIE) {
    g->die = tg.die;
    g->mode = UI_ACTION;
    build_targets(g);
    return;
  }
  if (tg.kind == TG_STORE) {
    g->slot = tg.slot;
    g->mode = UI_SPACE;
    build_targets(g);
    return;
  }
  bk_move m = tg.move;
  lm_state before = *s;
  if (!bk_match_play(g->match, m)) CW_FATAL("larchmere: the cursor offered an illegal move");
  if (!mg_seat_is_cpu(g, seat)) {
    g->ui_types[e.pointer ? 1 : 0][lm_move_type(m) % LM_MOVE_TYPES]++;
    if (uses_die(m) && lm_move_a(m) == LM_DIE_FREE) g->free_die_moves[e.pointer ? 1 : 0]++;
  }
  landed(g, m, seat, &before);
}
