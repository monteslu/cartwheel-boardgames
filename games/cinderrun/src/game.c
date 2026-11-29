/* Cinder Run's match (game.h). */
#include "game.h"

#include <string.h>

#include "cartwheel/shell.h"

const cr_state *cr_game_state(const cr_game *g) { return bk_match_state(g->match); }
bool cr_game_is_cpu(const cr_game *g, int seat) { return seat >= 0 && seat < g->teams && g->seat[seat].kind == BK_SEAT_CPU; }

int cr_game_target_of(const cr_state *s, bk_move m) {
  (void)s;
  switch (CR_MV_KIND(m)) {
  case CR_M_DIE: return CR_T_DIE0 + CR_MV_A(m);
  case CR_M_CAR: case CR_M_TARGET: return CR_T_CAR0 + CR_MV_A(m);
  case CR_M_PATH: return CR_T_PATH0 + CR_MV_A(m);
  case CR_M_HOLD: return CR_T_HOLD;
  case CR_M_ROCK: return CR_T_LANE0 + CR_MV_A(m) - 1;
  case CR_M_PASS: return CR_T_PASS;
  default: return -1;
  }
}

static bk_move raw_move_of(const cr_state *s, int t) {
  switch (s->phase) {
  case CR_P_DIE:
    if (t >= CR_T_DIE0 && t < CR_T_DIE0 + CR_DICE && !s->die_used[t - CR_T_DIE0]) {
      int i = t - CR_T_DIE0;
      for (int j = 0; j < i; j++) /* a die showing the same as an earlier unused one is that move */
        if (!s->die_used[j] && s->dice[j] == s->dice[i]) return CR_MV(CR_M_DIE, j, 0, 0);
      return CR_MV(CR_M_DIE, i, 0, 0);
    }
    break;
  case CR_P_CAR:
    if (t >= CR_T_CAR0 && t < CR_T_CAR0 + CR_MAX_CARS) return CR_MV(CR_M_CAR, t - CR_T_CAR0, 0, 0);
    break;
  case CR_P_PATH:
    if (t >= CR_T_PATH0 && t < CR_T_PATH0 + 3) return CR_MV(CR_M_PATH, t - CR_T_PATH0, 0, 0);
    break;
  case CR_P_ATTACK:
    if (t >= CR_T_CAR0 && t < CR_T_CAR0 + CR_MAX_CARS) return CR_MV(CR_M_TARGET, t - CR_T_CAR0, 0, 0);
    if (t == CR_T_HOLD) return CR_MV(CR_M_HOLD, 0, 0, 0);
    break;
  case CR_P_ROCK:
    if (t >= CR_T_LANE0 && t < CR_T_LANE0 + CR_LANES - 2) return CR_MV(CR_M_ROCK, t - CR_T_LANE0 + 1, 0, 0);
    if (t == CR_T_PASS) return CR_MV(CR_M_PASS, 0, 0, 0);
    break;
  default: break;
  }
  return BK_MOVE_NONE;
}

static int kind_of_move(bk_move m) {
  switch (CR_MV_KIND(m)) {
  case CR_M_DIE: return CR_K_DIE;
  case CR_M_CAR: return CR_K_CAR;
  case CR_M_PATH: return CR_MV_A(m) == 1 ? CR_K_STRAIGHT : CR_K_VEER;
  case CR_M_TARGET: return CR_K_FIRE;
  case CR_M_HOLD: return CR_K_HOLD;
  case CR_M_ROCK: return CR_K_ROCK;
  case CR_M_PASS: return CR_K_PASS;
  default: return CR_K_NONE;
  }
}

bk_move cr_game_move_of(const cr_game *g, int t) { return raw_move_of(cr_game_state(g), t); }

int cr_game_target_kind(const cr_game *g, int t) {
  bk_move m = cr_game_move_of(g, t);
  if (m == BK_MOVE_NONE) return CR_K_NONE;
  const cr_state *s = cr_game_state(g);
  if (!bk_is_legal(cr_rules(s->teams), s, m)) return CR_K_NONE;
  return kind_of_move(m);
}

bool cr_game_target_on(const cr_game *g, int t) {
  int k = cr_game_target_kind(g, t);
  return k != CR_K_NONE && k != g->hide_kind;
}

bk_move cr_game_cpu_intent(const cr_game *g) {
  if (!g->match || bk_match_over(g->match)) return BK_MOVE_NONE;
  int turn = bk_match_turn(g->match);
  if (turn < 0) return BK_MOVE_NONE;
  if (g->cpu[turn]) return bk_cpu_intent(g->cpu[turn]);
  if (g->standin_seat == turn) return bk_cpu_intent(g->standin);
  return BK_MOVE_NONE;
}

/* the cursor's hops land only on targets that are on (the CPU predicts the same hops) */
static bool allow(int player, int target, void *user) {
  (void)player;
  return bk_select_enabled(((cr_game *)user)->sel, target);
}

/* a CPU's next press toward its move: walk its cursor there through the hops a pad makes, then confirm */
static bool enter_move(const void *state, bk_move move, int seat, bk_press *out, void *user) {
  cr_game *g = user;
  int t = cr_game_target_of(state, move);
  if (t < 0) CW_FATAL("cinderrun: the CPU chose move %llx with no target", (unsigned long long)move);
  return bk_cpu_press_toward_allow(bk_select_cursors(g->sel), NULL, allow, g, seat, t, g->left, g->right, g->up, g->down,
                                   g->ok, out);
}

void cr_game_init(cr_game *g) {
  memset(g, 0, sizeof *g);
  static const char *const NAMES[6] = { "left", "right", "up", "down", "ok", "back" };
  static const char *const BINDS[6] = {
    "pad:left, axis:lx-@0.5, key:left, key:a", "pad:right, axis:lx+@0.5, key:right, key:d",
    "pad:up, axis:ly-@0.5, key:up, key:w", "pad:down, axis:ly+@0.5, key:down, key:s",
    "pad:south, key:space, key:return", "pad:east, key:backspace",
  };
  cw_action *acts[6] = { &g->left, &g->right, &g->up, &g->down, &g->ok, &g->back };
  for (int i = 0; i < 6; i++) {
    *acts[i] = cw_action_add(NAMES[i], 0.5f);
    cw_action_bind_text(*acts[i], BINDS[i]);
  }
  g->sel = bk_select_new(&(bk_select_desc){ .left = g->left, .right = g->right, .up = g->up, .down = g->down,
                                            .confirm = g->ok, .back = g->back, .pick_radius = 44 });
  g->idle_limit = CR_IDLE_TICKS;
  g->standin_seat = -1;
}

/* where a person's cursor starts in this phase: a sensible suggestion, so confirming it is a fair move */
static int suggestion(const cr_game *g) {
  const cr_state *s = cr_game_state(g);
  switch (s->phase) {
  case CR_P_DIE: /* the biggest die left */
    for (int i = 0; i < CR_DICE; i++)
      if (!s->die_used[i]) return CR_T_DIE0 + i;
    break;
  case CR_P_CAR: { /* the car furthest back: the road falls away behind it first */
    int best = -1;
    for (int k = 0; k < CR_CARS_PER; k++) {
      int c = s->team * CR_CARS_PER + k;
      if (s->car[c].state == CR_RUN && !s->car[c].moved && (best < 0 || s->car[c].row < s->car[best].row)) best = c;
    }
    if (best >= 0) return CR_T_CAR0 + best;
    break;
  }
  case CR_P_PATH: { /* the way that gets furthest unhurt (straight on when it ties) */
    int best = 1;
    float bv = -1e9f;
    for (int a = 0; a < 3; a++) {
      cr_drive d;
      if (!cr_simulate(s, s->pick_car, s->dice[s->die], a - 1, &d)) continue;
      float v = (float)d.row[d.n - 1] + (d.home ? 10.0f : 0) - 2.5f * (float)d.self_damage + (a == 1 ? 0.1f : 0) +
                (d.hit_car >= 0 && s->car[d.hit_car].team != s->team ? 1.5f * (float)d.hit_damage : 0) -
                (d.hit_car >= 0 && s->car[d.hit_car].team == s->team ? 4.0f : 0);
      if (v > bv) bv = v, best = a;
    }
    return CR_T_PATH0 + best;
  }
  case CR_P_ATTACK: { /* the rival in range with the least hull left */
    int best = -1;
    for (int c = 0; c < s->teams * CR_CARS_PER; c++)
      if (cr_shooter(s, s->team, c) >= 0 && (best < 0 || s->car[c].hull < s->car[best].hull)) best = c;
    if (best >= 0 && g->hide_kind != CR_K_FIRE) return CR_T_CAR0 + best;
    return CR_T_HOLD;
  }
  case CR_P_ROCK: { /* in front of the leading rival car */
    int lead = -1;
    for (int c = 0; c < s->teams * CR_CARS_PER; c++)
      if (s->car[c].state == CR_RUN && s->car[c].team != s->team && (lead < 0 || s->car[c].row > s->car[lead].row)) lead = c;
    if (lead >= 0 && s->car[lead].lane >= 1 && s->car[lead].lane <= CR_LANES - 2 && cr_rock_row(s, s->car[lead].lane) >= 0)
      return CR_T_LANE0 + s->car[lead].lane - 1;
    return CR_T_PASS;
  }
  default: break;
  }
  return -1;
}

static void enable_targets(cr_game *g) {
  for (int t = 0; t < CR_TARGETS; t++) bk_select_set_enabled(g->sel, t, cr_game_target_on(g, t));
}

/* after any change: the seat to move's cursor on the suggestion */
static void place_cursor(cr_game *g) {
  if (bk_match_over(g->match)) return;
  enable_targets(g);
  int t = suggestion(g);
  if (t >= 0 && !bk_select_enabled(g->sel, t)) t = -1;
  bk_select_place(g->sel, bk_match_turn(g->match), t);
}

void cr_game_start(cr_game *g, uint64_t seed) {
  bk_match_free(g->match);
  for (int s = 0; s < CR_MAX_TEAMS; s++) bk_cpu_free(g->cpu[s]), g->cpu[s] = NULL;
  bk_cpu_free(g->standin), g->standin = NULL;
  int n = bk_lobby_seats(g->seat, CR_MAX_TEAMS);
  if (n == 1) g->seat[1] = (bk_seat){ BK_SEAT_CPU, 1 }, n = 2; /* alone at the start line: a Normal CPU crew races too */
  if (n < 2 || n > CR_MAX_TEAMS) CW_FATAL("cinderrun: %d crews (2 to 4)", n);
  g->teams = n;
  g->seed = seed;
  cr_state s0;
  cr_setup(&s0, n);
  g->match = bk_match_new(cr_rules(n), &s0, seed);
  static cw_search_options opts[CR_MAX_TEAMS + 1];
  for (int s = 0; s < n; s++) {
    if (g->seat[s].kind == BK_SEAT_CPU) {
      cr_cpu_options(g->seat[s].level, 0, &opts[s]);
      g->cpu[s] = bk_cpu_new(cr_rules(n), &(bk_cpu_desc){ .level = g->seat[s].level, .options = &opts[s], .next_press = enter_move,
                                                          .user = g, .seed = bk_seed_mix(seed, (uint64_t)s),
                                                          .think_ticks = g->fast ? 3 : 0, .press_gap = g->fast ? 2 : 0 });
    }
    bk_select_place(g->sel, s, -1);
  }
  cr_cpu_options(1, 0, &opts[CR_MAX_TEAMS]);
  g->standin = bk_cpu_new(cr_rules(n), &(bk_cpu_desc){ .level = 1, .options = &opts[CR_MAX_TEAMS], .next_press = enter_move,
                                                       .user = g, .seed = bk_seed_mix(seed, 99),
                                                       .think_ticks = g->fast ? 3 : 0, .press_gap = g->fast ? 2 : 0 });
  g->over_ticks = 0;
  g->idle_t = 0, g->standin_seat = -1;
  place_cursor(g);
}

static bool any_input(const cr_game *g, int seat) {
  const cw_action a[6] = { g->left, g->right, g->up, g->down, g->ok, g->back };
  for (int i = 0; i < 6; i++)
    if (cw_action_pressed(seat, a[i])) return true;
  cw_pointer pt = cw_input_pointer();
  return pt.pressed;
}

void cr_game_tick(cr_game *g) {
  if (bk_match_over(g->match)) {
    if (g->over_ticks++ == 0) {
      int w = cr_winner(cr_game_state(g));
      g->wins[w == CR_DRAW ? CR_MAX_TEAMS : w]++, g->games_done++;
    }
    for (int p = 0; p < g->teams; p++)
      if (g->cpu[p]) cw_input_set_actions(p, NULL, 0);
    return;
  }
  int turn = bk_match_turn(g->match);
  cw_shell_set_turn(turn); /* hot seats: the free pads drive the seat whose turn it is */
  enable_targets(g);
  /* a person's turn left alone: the stand-in plays it until they press anything */
  bool person = !g->cpu[turn];
  if (person && !g->busy) {
    bool touched = g->standin_seat != turn && any_input(g, turn);
    if (g->standin_seat == turn) {
      /* the person is back when they press something the stand-in did not (its presses are set below) */
    } else if (touched) g->idle_t = 0;
    else if (g->idle_limit > 0 && ++g->idle_t >= g->idle_limit) g->standin_seat = turn, g->standin_turns++;
  }
  /* CPUs press first (the whole seat each tick), then the rules read every seat alike */
  for (int p = 0; p < g->teams; p++) {
    if (!g->cpu[p] && g->standin_seat != p) continue;
    bk_cpu *c = g->cpu[p] ? g->cpu[p] : g->standin;
    cw_action_value v[4];
    int n = g->busy ? 0 : bk_cpu_tick(c, g->match, p, v, 4);
    cw_input_set_actions(p, v, n);
  }
  if (g->busy) return;
  bool by_cpu = g->cpu[turn] || g->standin_seat == turn;
  if (!by_cpu) bk_select_feed(g->sel, turn); /* this tick's click or tap (recorded by the pointer channel) */
  bk_sel_event e = bk_select_tick(g->sel, turn);
  if (e.kind == BK_SEL_CONFIRM && e.target >= 0) {
    bk_move m = cr_game_move_of(g, e.target);
    int kind = kind_of_move(m);
    if (m != BK_MOVE_NONE && cr_game_target_on(g, e.target) && bk_match_play(g->match, m)) {
      g->decisions++;
      g->last_kind = kind;
      if (g->cpu[turn]) g->cpu_moves++;
      else if (g->standin_seat == turn) g->standin_moves++;
      else {
        g->kinds_used |= 1 << kind;
        if (e.pointer) g->pointer_picks++, g->pointer_kinds[kind]++;
        else g->pad_moves++, g->pad_kinds[kind]++;
      }
      if (bk_match_over(g->match) || bk_match_turn(g->match) != turn) {
        if (g->standin_seat == turn) g->standin_seat = -1; /* the stand-in plays one turn at a time */
        g->idle_t = 0;
      }
      place_cursor(g);
    }
  } else if (e.kind == BK_SEL_BACK && !by_cpu) {
    if (bk_match_undo(g->match)) {
      g->undos++;
      place_cursor(g);
    }
  }
}
