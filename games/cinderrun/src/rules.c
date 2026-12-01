/* Cinder Run rules (rules.h): pure, a bk_game (cw_search_game). */
#include "rules.h"

#include <stdio.h>
#include <string.h>

/* rows from the rear (row 0) forward; lanes 1..7 of the road ('.' road, 'R' boulder, 'S' ash slick, 'V' lava vent,
 * 'C' loose cinder) */
const char *const CR_LAYOUT[CR_LAYOUTS][CR_SEC_ROWS] = {
  { ".......", "...R...", ".......", ".....S.", "S......", "......." },
  { ".......", ".R.....", ".......", "....R..", ".......", "......R" },
  { ".......", "...S...", "..S.S..", ".......", ".......", ".....R." },
  { ".......", ".......", ".V...V.", ".......", "...R...", "......." },
  { ".......", "R.....R", "R.....R", ".......", "...S...", "......." },
  { ".......", "CC.....", "CC..S..", ".......", "....CC.", "......." },
  { ".......", ".......", "R..R..R", ".......", ".V...V.", "......." },
  { ".......", ".......", "....V..", ".......", ".S.....", "......R" },
  { "R......", ".......", "...R...", ".......", "......R", "......." },
  { ".......", ".V.....", "....V..", ".V.....", ".......", "S.....S" },
};

int cr_hull_max(int kind) { return kind == CR_DART ? 4 : kind == CR_HAMMER ? 6 : 5; }
int cr_range(int kind) { return kind == CR_STING ? 4 : 2; }
int cr_reach(int kind, int value) { return value + (kind == CR_DART ? 1 : 0); }
int cr_ram_damage(int kind) { return kind == CR_HAMMER ? 2 : 1; }
int cr_ram_self(int kind) { return kind == CR_HAMMER ? 0 : 1; }
int cr_step_cost(int terrain) { return terrain == CR_T_CINDER ? 2 : 1; }
int cr_shot_hits(int face) { return face <= 3 ? 0 : face <= 5 ? 1 : 2; }
int cr_home_points(int place) {
  static const int8_t HOME_POINTS[6] = { 10, 8, 6, 5, 4, 3 };
  return place < 6 ? HOME_POINTS[place] : 2;
}

static int tkind(const cr_state *s, int r, int l) {
  if (l < 0 || l >= CR_LANES || r < 0 || r >= CR_ROWS) return CR_T_VOID;
  return CR_TKIND(s->terrain[r][l]);
}
static int car_at(const cr_state *s, int r, int l) {
  for (int c = 0; c < s->teams * CR_CARS_PER; c++)
    if (s->car[c].state == CR_RUN && s->car[c].row == r && s->car[c].lane == l) return c;
  return -1;
}
int cr_running(const cr_state *s, int team) {
  int n = 0;
  for (int k = 0; k < CR_CARS_PER; k++) n += s->car[team * CR_CARS_PER + k].state == CR_RUN;
  return n;
}
static int homes_of(const cr_state *s, int team) {
  int n = 0;
  for (int k = 0; k < CR_CARS_PER; k++) n += s->car[team * CR_CARS_PER + k].state == CR_HOME;
  return n;
}
static bool out_of_race(const cr_state *s, int team) { return cr_running(s, team) == 0 && homes_of(s, team) == 0; }

static void lay_section(cr_state *s, int slot, int code) {
  int base = slot * CR_SEC_ROWS;
  for (int r = 0; r < CR_SEC_ROWS; r++) {
    s->terrain[base + r][0] = s->terrain[base + r][CR_LANES - 1] = CR_T_CINDER;
    for (int l = 1; l < CR_LANES - 1; l++) {
      char ch = '.';
      if (code >= 0) {
        int id = code / 2, mirror = code & 1;
        ch = CR_LAYOUT[id][r][mirror ? CR_LANES - 3 - (l - 1) : l - 1];
      }
      s->terrain[base + r][l] = ch == 'R' ? CR_T_ROCK : ch == 'S' ? CR_T_SLICK : ch == 'V' ? CR_T_VENT : ch == 'C' ? CR_T_CINDER : CR_T_ROAD;
    }
  }
  s->section_layout[slot] = (int8_t)code;
}

void cr_setup(cr_state *s, int teams) {
  if (teams < 2 || teams > CR_MAX_TEAMS) CW_FATAL("cinderrun: %d crews (2 to 4)", teams);
  memset(s, 0, sizeof *s);
  s->teams = (int8_t)teams;
  for (int sl = 0; sl < CR_SECS; sl++) lay_section(s, sl, -1);
  s->section_layout[1] = s->section_layout[2] = -3; /* drawn by the opening chance */
  s->placed = CR_SECS;
  s->front_row = CR_ROWS - 1;
  /* the grid: staggered so no car starts right behind another; Darts in front, then Hammers, then Stings, the crews
   * taking turns at the front slots kind by kind */
  static const int8_t SLOT[12][2] = { { 5, 1 }, { 5, 3 }, { 5, 5 }, { 5, 7 }, { 3, 2 }, { 3, 4 }, { 3, 6 }, { 3, 1 },
                                      { 1, 1 }, { 1, 3 }, { 1, 5 }, { 1, 7 } };
  int slot = 0;
  for (int k = 0; k < CR_CARS_PER; k++)
    for (int i = 0; i < teams; i++) {
      int t = (i + k) % teams;
      cr_car *c = &s->car[t * CR_CARS_PER + k];
      c->team = (int8_t)t, c->kind = (int8_t)k, c->hull = (int8_t)cr_hull_max(k), c->state = CR_RUN, c->by = -1;
      c->row = SLOT[slot][0], c->lane = SLOT[slot][1];
      slot++;
    }
  for (int t = teams; t < CR_MAX_TEAMS; t++)
    for (int k = 0; k < CR_CARS_PER; k++) s->car[t * CR_CARS_PER + k].state = CR_LOST, s->car[t * CR_CARS_PER + k].row = -100;
  s->phase = CR_P_SECTION;
  s->die = s->pick_car = s->target = s->shooter = -1;
  s->drive.car = -1;
  s->last_rock_row = s->last_rock_lane = -1;
  s->last_standing = -1;
}

int cr_turn(const cr_state *s) {
  switch (s->phase) {
  case CR_P_SETUP: case CR_P_ROLL: case CR_P_DAMAGE: case CR_P_SECTION: return BK_CHANCE;
  case CR_P_OVER: return -1;
  default: return s->team;
  }
}
bool cr_over(const cr_state *s) { return s->phase == CR_P_OVER; }

int cr_winner(const cr_state *s) {
  if (s->phase != CR_P_OVER) return -1;
  int best = -1;
  bool tie = false;
  for (int t = 0; t < s->teams; t++) {
    if (best < 0) { best = t; continue; }
    int d = s->points[t] - s->points[best];
    if (d == 0) d = homes_of(s, t) - homes_of(s, best);
    if (d > 0) best = t, tie = false;
    else if (d == 0) tie = true;
  }
  return tie ? CR_DRAW : best;
}

int cr_shooter(const cr_state *s, int team, int target) {
  const cr_car *tc = &s->car[target];
  if (tc->state != CR_RUN || tc->team == team) return -1;
  /* only the Sting carries a gun */
  const cr_car *c = &s->car[team * CR_CARS_PER + CR_STING];
  if (c->state != CR_RUN) return -1;
  int dr = c->row - tc->row, dl = c->lane - tc->lane;
  if (dr < 0) dr = -dr;
  if (dl < 0) dl = -dl;
  return dl <= 1 && dr <= cr_range(CR_STING) ? team * CR_CARS_PER + CR_STING : -1;
}

int cr_rock_row(const cr_state *s, int lane) {
  if (lane < 1 || lane > CR_LANES - 2) return -1;
  int lead = -1;
  for (int c = 0; c < s->teams * CR_CARS_PER; c++)
    if (s->car[c].state == CR_RUN && s->car[c].row > lead) lead = s->car[c].row;
  if (lead < 0) return -1;
  int r = lead + 3 > s->front_row ? s->front_row : lead + 3;
  for (; r <= s->front_row; r++) {
    int k = tkind(s, r, lane);
    if (k != CR_T_ROCK && k != CR_T_WRECK && k != CR_T_VOID && car_at(s, r, lane) < 0) return r;
  }
  return -1;
}

static bool blocked(const cr_state *s, int r, int l) {
  int k = tkind(s, r, l);
  return k == CR_T_ROCK || k == CR_T_WRECK || car_at(s, r, l) >= 0;
}

bool cr_simulate(const cr_state *s, int c, int value, int steer, cr_drive *d) {
  const cr_car *car = &s->car[c];
  memset(d, 0, sizeof *d);
  d->car = (int8_t)c, d->steer = (int8_t)steer, d->value = (int8_t)value;
  d->hit_car = -1, d->rock_owner = -1, d->bump_row = d->bump_lane = -1, d->hit_to_lane = -1;
  if (car->state != CR_RUN || car->lane + steer < 0 || car->lane + steer >= CR_LANES) return false;
  int r = car->row, l = car->lane, pts = cr_reach(car->kind, value) + (car->row < CR_SEC_ROWS ? CR_TAILWIND : 0), hull = car->hull;
  d->row[0] = (int8_t)r, d->lane[0] = (int8_t)l, d->n = 1;
  bool first = true;
  while (pts > 0 && d->n < CR_PATH_MAX) {
    int nr = r + 1, nl = l + (first ? steer : 0);
    if (nr > s->front_row) {
      if (s->finish_laid) { /* across the line */
        d->row[d->n] = (int8_t)nr, d->lane[d->n] = (int8_t)nl, d->event[d->n] = CR_E_HOME, d->n++;
        d->home = 1;
      } else d->bump = CR_B_EDGE; /* the road ahead is not laid yet */
      break;
    }
    int k = tkind(s, nr, nl);
    int cost = cr_step_cost(k);
    int o = car_at(s, nr, nl);
    if (o >= 0) {
      const cr_car *oc = &s->car[o];
      d->bump_row = (int8_t)nr, d->bump_lane = (int8_t)nl, d->hit_car = (int8_t)o;
      if (first && steer != 0) {
        int sl = nl + steer;
        if (sl < 0 || sl >= CR_LANES) { /* shoved off the edge into the dunes */
          d->bump = CR_B_SHOVED_OFF, d->hit_to_lane = (int8_t)sl, d->wrecked_hit = 1;
          d->row[d->n] = (int8_t)nr, d->lane[d->n] = (int8_t)nl, d->n++;
        } else if (blocked(s, nr, sl)) { /* pinned against something: a second hit, and nobody moves */
          d->bump = CR_B_PINNED, d->hit_damage = 2;
        } else {
          d->bump = CR_B_SWIPE, d->hit_to_lane = (int8_t)sl, d->hit_damage = 1;
          d->row[d->n] = (int8_t)nr, d->lane[d->n] = (int8_t)nl, d->n++;
        }
      } else {
        d->bump = CR_B_RAM, d->hit_damage = (int8_t)cr_ram_damage(car->kind);
        d->self_damage += cr_ram_self(car->kind);
      }
      if (d->hit_damage >= oc->hull) d->wrecked_hit = 1;
      break;
    }
    if (k == CR_T_ROCK || k == CR_T_WRECK || k == CR_T_VOID) {
      d->bump = CR_B_CRASH, d->bump_row = (int8_t)nr, d->bump_lane = (int8_t)nl, d->self_damage += CR_CRASH_HITS;
      if (k == CR_T_ROCK) d->rock_owner = (int8_t)CR_TOWNER(s->terrain[nr][nl]);
      break;
    }
    if (pts < cost) { d->bump = CR_B_STUCK; break; }
    pts -= cost;
    r = nr, l = nl, first = false;
    d->row[d->n] = (int8_t)r, d->lane[d->n] = (int8_t)l, d->n++;
    if (k == CR_T_SLICK) { d->event[d->n - 1] = CR_E_SLICK; break; }
    if (k == CR_T_VENT) {
      d->event[d->n - 1] = CR_E_VENT, d->self_damage += CR_VENT_HITS;
      if (hull - d->self_damage <= 0) break;
    }
  }
  if (hull - d->self_damage <= 0) d->wrecked_self = 1;
  return true;
}

/* ── turn flow ── */
static void check_end(cr_state *s) {
  if (s->phase == CR_P_OVER) return;
  int running = 0, in = 0, last = -1;
  for (int t = 0; t < s->teams; t++) {
    running += cr_running(s, t);
    if (!out_of_race(s, t)) in++, last = t;
  }
  if (in == 1) {
    s->points[last] += CR_LAST_POINTS, s->last_standing = (int8_t)last, s->phase = CR_P_OVER;
    s->events++;
    return;
  }
  if (in == 0 || running == 0 || s->front_row < 0) s->phase = CR_P_OVER;
}

static void wreck(cr_state *s, int c, int by) {
  cr_car *car = &s->car[c];
  car->state = CR_WRECKED, car->hull = 0, car->by = (int8_t)by;
  if (car->lane >= 0 && car->lane < CR_LANES && car->row >= 0 && car->row < CR_ROWS) s->terrain[car->row][car->lane] = CR_T_WRECK;
  if (by >= 0 && by != car->team) s->points[by] += CR_WRECK_POINTS, s->wrecks[by]++;
}

static void damage(cr_state *s, int c, int n, int by) {
  cr_car *car = &s->car[c];
  if (car->state != CR_RUN || n <= 0) return;
  car->hull = (int8_t)(car->hull - n);
  if (car->hull <= 0) wreck(s, c, by);
}

static void begin_turn(cr_state *s) {
  int first = s->round % s->teams;
  s->team = (int8_t)((first + s->order_i) % s->teams);
  s->die = s->pick_car = s->target = s->shooter = -1;
  for (int k = 0; k < CR_CARS_PER; k++) s->car[s->team * CR_CARS_PER + k].moved = 0;
  for (int i = 0; i < CR_DICE; i++) s->die_used[i] = 0;
  s->phase = cr_running(s, s->team) ? CR_P_ROLL : CR_P_ROCK;
}

/* the rear section falls away, the road shifts back a section, and a new one is laid ahead (code: the drawn layout) */
static void scroll(cr_state *s, int code) {
  for (int c = 0; c < s->teams * CR_CARS_PER; c++) {
    cr_car *car = &s->car[c];
    if (car->state == CR_RUN || car->state == CR_WRECKED) {
      if (car->row < CR_SEC_ROWS) {
        if (car->state == CR_RUN) car->state = CR_LOST, car->hull = 0;
        car->row = -100;
      } else car->row = (int8_t)(car->row - CR_SEC_ROWS);
    }
  }
  memmove(s->terrain[0], s->terrain[CR_SEC_ROWS], sizeof s->terrain[0] * (CR_ROWS - CR_SEC_ROWS));
  s->section_layout[0] = s->section_layout[1], s->section_layout[1] = s->section_layout[2];
  s->scrolls++;
  s->events++;
  if (s->finish_laid) {
    for (int r = CR_ROWS - CR_SEC_ROWS; r < CR_ROWS; r++)
      for (int l = 0; l < CR_LANES; l++) s->terrain[r][l] = CR_T_VOID;
    s->front_row = (int8_t)(s->front_row - CR_SEC_ROWS);
    s->section_layout[2] = -4; /* nothing: past the finish */
  } else {
    s->placed++;
    if (s->placed == CR_COURSE) {
      lay_section(s, CR_SECS - 1, -1);
      s->section_layout[2] = -2;
      s->finish_laid = 1;
    } else lay_section(s, CR_SECS - 1, code);
  }
}

/* the road falls away now: the finish is laid and a section still lies behind it, or a car is in the front three rows */
static bool road_moves(const cr_state *s) {
  if (s->finish_laid) return s->front_row >= 2 * CR_SEC_ROWS - 1;
  for (int c = 0; c < s->teams * CR_CARS_PER; c++)
    if (s->car[c].state == CR_RUN && s->car[c].row >= CR_ROWS - 3) return true;
  return false;
}
/* the coming scroll lays a drawn section (not the finish, not nothing past it) */
static bool scroll_draws(const cr_state *s) { return !s->finish_laid && s->placed + 1 < CR_COURSE; }

static void end_turn(cr_state *s) {
  check_end(s);
  if (s->phase == CR_P_OVER) return;
  s->order_i++;
  if (s->order_i < s->teams) { begin_turn(s); return; }
  /* the round is over: the road moves on */
  s->order_i = 0;
  s->round++;
  if (s->round >= CR_MAX_ROUNDS) { s->phase = CR_P_OVER; return; }
  if (road_moves(s)) { s->phase = CR_P_SECTION, s->pending_scroll = 1; return; } /* a chance event: the next section */
  begin_turn(s);
}

static bool any_target(const cr_state *s) {
  for (int c = 0; c < s->teams * CR_CARS_PER; c++)
    if (cr_shooter(s, s->team, c) >= 0) return true;
  return false;
}

/* after a drive: the next die, the attack, or the end of the turn */
static void after_drive(cr_state *s) {
  check_end(s);
  if (s->phase == CR_P_OVER) return;
  bool die_left = false, car_left = false;
  for (int i = 0; i < CR_DICE; i++) die_left |= !s->die_used[i];
  for (int k = 0; k < CR_CARS_PER; k++) {
    const cr_car *c = &s->car[s->team * CR_CARS_PER + k];
    car_left |= c->state == CR_RUN && !c->moved;
  }
  s->die = s->pick_car = -1;
  if (die_left && car_left) { s->phase = CR_P_DIE; return; }
  if (any_target(s)) { s->phase = CR_P_ATTACK; return; }
  end_turn(s);
}

static void apply_drive(cr_state *s, const cr_drive *d) {
  cr_car *car = &s->car[d->car];
  int me = car->team;
  s->drive = *d;
  if (d->hit_car >= 0) {
    cr_car *o = &s->car[d->hit_car];
    if (d->bump == CR_B_SHOVED_OFF) {
      o->lane = d->hit_to_lane;
      wreck(s, d->hit_car, me);
    } else {
      if (d->bump == CR_B_SWIPE) o->lane = d->hit_to_lane;
      damage(s, d->hit_car, d->hit_damage, me);
    }
  }
  car->row = d->row[d->n - 1], car->lane = d->lane[d->n - 1];
  car->moved = 1;
  if (d->home) {
    car->state = CR_HOME;
    int place = s->homes++;
    car->by = (int8_t)place; /* a car home keeps its place in the finish order here */
    s->points[me] += cr_home_points(place);
    s->home_n[me]++;
  } else if (d->self_damage) {
    int owner = d->bump == CR_B_CRASH ? d->rock_owner : -1;
    if (owner >= 0 && owner != me) {
      if (d->wrecked_self) s->rock_hits[owner]++; /* the wreck's 3 points come through wreck() */
      else s->points[owner] += CR_ROCK_POINTS, s->rock_hits[owner]++;
    }
    damage(s, d->car, d->self_damage, owner >= 0 ? owner : -1);
  }
  s->events++;
}

/* ── the bk_game ── */
static int g_turn(const void *st, void *u) { (void)u; return cr_turn(st); }
static bool g_terminal(const void *st, void *u) { (void)u; return cr_over(st); }

static int distinct_dice(const cr_state *s, int *idx) {
  int n = 0;
  for (int i = 0; i < CR_DICE; i++) {
    if (s->die_used[i]) continue;
    bool seen = false;
    for (int j = 0; j < n; j++) seen |= s->dice[idx[j]] == s->dice[i];
    if (!seen) idx[n++] = i;
  }
  return n;
}

static int g_moves(const void *st, bk_move *out, int cap, void *u) {
  (void)u, (void)cap;
  const cr_state *s = st;
  int n = 0;
  switch (s->phase) {
  case CR_P_DIE: {
    int idx[CR_DICE];
    int k = distinct_dice(s, idx);
    for (int i = 0; i < k; i++) out[n++] = CR_MV(CR_M_DIE, idx[i], 0, 0);
    break;
  }
  case CR_P_CAR:
    for (int k = 0; k < CR_CARS_PER; k++) {
      const cr_car *c = &s->car[s->team * CR_CARS_PER + k];
      if (c->state == CR_RUN && !c->moved) out[n++] = CR_MV(CR_M_CAR, s->team * CR_CARS_PER + k, 0, 0);
    }
    break;
  case CR_P_PATH: {
    const cr_car *c = &s->car[s->pick_car];
    for (int st2 = -1; st2 <= 1; st2++)
      if (c->lane + st2 >= 0 && c->lane + st2 < CR_LANES) out[n++] = CR_MV(CR_M_PATH, st2 + 1, 0, 0);
    break;
  }
  case CR_P_ATTACK:
    for (int c = 0; c < s->teams * CR_CARS_PER; c++)
      if (cr_shooter(s, s->team, c) >= 0) out[n++] = CR_MV(CR_M_TARGET, c, 0, 0);
    out[n++] = CR_MV(CR_M_HOLD, 0, 0, 0);
    break;
  case CR_P_ROCK:
    for (int l = 1; l < CR_LANES - 1; l++)
      if (cr_rock_row(s, l) >= 0) out[n++] = CR_MV(CR_M_ROCK, l, 0, 0);
    out[n++] = CR_MV(CR_M_PASS, 0, 0, 0);
    break;
  default: break;
  }
  return n;
}

static int g_outcomes(const void *st, bk_move *out, uint32_t *w, int cap, void *u) {
  (void)u, (void)cap;
  const cr_state *s = st;
  int n = 0;
  if (s->phase == CR_P_ROLL) {
    for (int a = 1; a <= 6; a++)
      for (int b = a; b <= 6; b++)
        for (int c = b; c <= 6; c++) {
          out[n] = CR_MV(CR_M_ROLL, a, b, c);
          w[n++] = a == b && b == c ? 1 : (a == b || b == c) ? 3 : 6;
        }
  } else if (s->phase == CR_P_DAMAGE) { /* 1-3 a miss, 4-5 one hit, 6 two hits */
    for (int f = 1; f <= 6; f++) out[n] = CR_MV(CR_M_DAMAGE, f, 0, 0), w[n++] = 1;
  } else if (s->phase == CR_P_SECTION) {
    if (s->pending_scroll && !scroll_draws(s)) out[n] = CR_MV(CR_M_SECTION, 255, 0, 0), w[n++] = 1; /* nothing to draw */
    else
      for (int i = 0; i < CR_LAYOUTS * 2; i++) out[n] = CR_MV(CR_M_SECTION, i, 0, 0), w[n++] = 1;
  }
  return n;
}

static void g_apply(void *st, bk_move m, void *u) {
  (void)u;
  cr_state *s = st;
  int kind = CR_MV_KIND(m);
  switch (s->phase) {
  case CR_P_SECTION: {
    if (kind != CR_M_SECTION) CW_FATAL("cinderrun: move %d while a section is drawn", kind);
    if (s->pending_scroll) {
      s->pending_scroll = 0;
      scroll(s, CR_MV_A(m));
      check_end(s);
      if (s->phase != CR_P_OVER) begin_turn(s);
      break;
    }
    int slot = -1;
    for (int i = 0; i < CR_SECS && slot < 0; i++)
      if (s->section_layout[i] == -3) slot = i;
    if (slot < 0) CW_FATAL("cinderrun: no section to draw");
    lay_section(s, slot, CR_MV_A(m));
    s->events++;
    bool more = false;
    for (int i = 0; i < CR_SECS; i++) more |= s->section_layout[i] == -3;
    if (!more) begin_turn(s);
    break;
  }
  case CR_P_ROLL: {
    if (kind != CR_M_ROLL) CW_FATAL("cinderrun: move %d while dice roll", kind);
    /* highest first, so the tray reads big to small */
    s->dice[0] = (int8_t)CR_MV_C(m), s->dice[1] = (int8_t)CR_MV_B(m), s->dice[2] = (int8_t)CR_MV_A(m);
    s->events++;
    s->phase = CR_P_DIE;
    break;
  }
  case CR_P_DIE:
    if (kind != CR_M_DIE) CW_FATAL("cinderrun: move %d choosing a die", kind);
    s->die = (int8_t)CR_MV_A(m);
    s->phase = CR_P_CAR;
    s->moves++;
    break;
  case CR_P_CAR:
    if (kind != CR_M_CAR) CW_FATAL("cinderrun: move %d choosing a car", kind);
    s->pick_car = (int8_t)CR_MV_A(m);
    s->phase = CR_P_PATH;
    s->moves++;
    break;
  case CR_P_PATH: {
    if (kind != CR_M_PATH) CW_FATAL("cinderrun: move %d choosing a way", kind);
    cr_drive d;
    if (!cr_simulate(s, s->pick_car, s->dice[s->die], CR_MV_A(m) - 1, &d)) CW_FATAL("cinderrun: an illegal way");
    s->die_used[s->die] = 1;
    apply_drive(s, &d);
    s->moves++;
    after_drive(s);
    break;
  }
  case CR_P_ATTACK:
    s->moves++;
    if (kind == CR_M_HOLD) { s->target = -1; end_turn(s); break; }
    if (kind != CR_M_TARGET) CW_FATAL("cinderrun: move %d while firing", kind);
    s->target = (int8_t)CR_MV_A(m);
    s->shooter = (int8_t)cr_shooter(s, s->team, s->target);
    s->phase = CR_P_DAMAGE;
    break;
  case CR_P_DAMAGE: {
    if (kind != CR_M_DAMAGE) CW_FATAL("cinderrun: move %d on the damage die", kind);
    int f = CR_MV_A(m);
    s->last_face = (int8_t)f;
    damage(s, s->target, cr_shot_hits(f), s->team);
    s->events++;
    end_turn(s);
    break;
  }
  case CR_P_ROCK:
    s->moves++;
    if (kind == CR_M_ROCK) {
      int l = CR_MV_A(m), r = cr_rock_row(s, l);
      if (r < 0) CW_FATAL("cinderrun: no room for a boulder in lane %d", l);
      s->terrain[r][l] = (uint8_t)(CR_T_ROCK | (s->team + 1) << 4);
      s->last_rock_row = (int8_t)r, s->last_rock_lane = (int8_t)l;
      s->events++;
    } else if (kind != CR_M_PASS) CW_FATAL("cinderrun: move %d from the ridge", kind);
    end_turn(s);
    break;
  default: CW_FATAL("cinderrun: a move in phase %d", s->phase);
  }
}

/* ── evaluate: points plus what each running car is likely still worth ── */
static float car_worth(const cr_state *s, const cr_car *c) {
  int rows_left = (s->front_row - c->row) + CR_SEC_ROWS * (CR_COURSE - s->placed);
  float v = 3.0f + 0.45f * (float)c->hull - 0.05f * (float)rows_left;
  if (c->lane == 0 || c->lane == CR_LANES - 1) v -= 0.35f; /* slow ground, and one shove from the dunes */
  if (c->row < CR_SEC_ROWS) v -= 1.6f * (float)(CR_SEC_ROWS - c->row) / (float)CR_SEC_ROWS; /* the rear: next to fall */
  return v > 0.2f ? v : 0.2f;
}

static void g_evaluate(const void *st, float *score, void *u) {
  (void)u;
  const cr_state *s = st;
  float v[CR_MAX_TEAMS] = { 0 };
  if (s->phase == CR_P_OVER) {
    int w = cr_winner(s);
    float band = BK_WIN - (float)s->moves;
    for (int t = 0; t < s->teams; t++) score[t] = w == CR_DRAW ? 0 : t == w ? band : -band;
    return;
  }
  for (int t = 0; t < s->teams; t++) v[t] = (float)s->points[t];
  for (int c = 0; c < s->teams * CR_CARS_PER; c++)
    if (s->car[c].state == CR_RUN) v[s->car[c].team] += car_worth(s, &s->car[c]);
  /* dice not yet used are worth a little forward motion */
  if (s->phase == CR_P_DIE || s->phase == CR_P_CAR || s->phase == CR_P_PATH)
    for (int i = 0; i < CR_DICE; i++)
      if (!s->die_used[i]) v[s->team] += 0.05f * (float)s->dice[i];
  for (int t = 0; t < s->teams; t++) {
    float best = -1e9f;
    for (int o = 0; o < s->teams; o++)
      if (o != t && v[o] > best) best = v[o];
    score[t] = v[t] - best;
  }
}

uint64_t cr_hash(const cr_state *s) { return cw_hash_bytes(s, sizeof *s, 0); }

#define RULES(n) { .players = n, .state_size = sizeof(cr_state), .moves = g_moves, .apply = g_apply, .turn = g_turn, \
                   .terminal = g_terminal, .evaluate = g_evaluate, .outcomes = g_outcomes }
const bk_game CR_RULES2 = RULES(2), CR_RULES3 = RULES(3), CR_RULES4 = RULES(4);
const bk_game *cr_rules(int teams) { return teams == 2 ? &CR_RULES2 : teams == 3 ? &CR_RULES3 : &CR_RULES4; }

void cr_cpu_options(int level, uint64_t seed, cw_search_options *o) {
  cw_search_level_options(level, CW_SEARCH_MINIMAX, o);
  o->seed = seed;
  if (level <= 0) o->max_depth = 2, o->max_nodes = 6000, o->mistake = 0.4f, o->mistake_spread = 4;
  else if (level == 1) o->max_depth = 5, o->max_nodes = 40000, o->mistake = 0.08f;
  else o->max_depth = 10, o->max_nodes = 160000, o->mistake = 0;
}

void cr_move_label(const cr_state *s, bk_move m, char *buf, int cap) {
  static const char *const KIND[] = { "Dart", "Hammer", "Sting" };
  switch (CR_MV_KIND(m)) {
  case CR_M_DIE: snprintf(buf, (size_t)cap, "die %d", s->dice[CR_MV_A(m)]); break;
  case CR_M_CAR: snprintf(buf, (size_t)cap, "car %d (%s)", CR_MV_A(m), KIND[s->car[CR_MV_A(m)].kind]); break;
  case CR_M_PATH: snprintf(buf, (size_t)cap, "%s", CR_MV_A(m) == 0 ? "veer left" : CR_MV_A(m) == 1 ? "straight" : "veer right"); break;
  case CR_M_TARGET: snprintf(buf, (size_t)cap, "fire at car %d", CR_MV_A(m)); break;
  case CR_M_HOLD: snprintf(buf, (size_t)cap, "hold fire"); break;
  case CR_M_ROCK: snprintf(buf, (size_t)cap, "boulder in lane %d", CR_MV_A(m)); break;
  case CR_M_PASS: snprintf(buf, (size_t)cap, "pass"); break;
  case CR_M_ROLL: snprintf(buf, (size_t)cap, "roll %d %d %d", CR_MV_A(m), CR_MV_B(m), CR_MV_C(m)); break;
  case CR_M_DAMAGE: snprintf(buf, (size_t)cap, "damage die %d", CR_MV_A(m)); break;
  case CR_M_SECTION: snprintf(buf, (size_t)cap, "section %d", CR_MV_A(m)); break;
  default: snprintf(buf, (size_t)cap, "move %llx", (unsigned long long)m);
  }
}
