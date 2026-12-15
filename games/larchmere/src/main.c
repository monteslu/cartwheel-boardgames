/* Larchmere (larchmere): roll two dice, take hex tiles from the numbered stalls and build them into a lakeside estate.
 * Two to four seats on one screen: people on pads, people passing a pad, or the computer at Easy, Normal or Hard (one
 * person alone plays the computer). The title carries How to play and Credits; the credits name the game it is
 * inspired by (the only place it is named).
 *
 * src/rules.c is the game (pure, a bk_game), src/game.c the match (seats, the cursor, the table shown move by move),
 * src/view.c the table and the HUD, this file the shell and the frame.
 *
 * Test switches (cw_test_env):
 *   LARCHMERE_SEATS=c2,p,...  skip the menus (the shell's menu tick, bk_title_desc): p a person on a pad, h a hot seat,
 *                             c0..c2 a computer at that level (the self-playing cart larchmere_auto starts c2,c1,c1,c0)
 *   LARCHMERE_SEED=n          the match seed (default: a new one each match; the self-playing cart: 1)
 *   LARCHMERE_FAST=1          short waits between moves
 *   LARCHMERE_NEWCOMER=1      a test player on seat 1 who only follows the screen (=lost: it never chooses)
 * The debug request `replay` replays the match from its own input recording and compares (game.replay_match). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "boardkit/bk_shell.h"
#include "cartwheel/debug.h"
#include "cartwheel/input.h"
#include "cartwheel/pick3d.h"
#include "cartwheel/platform.h"
#include "cartwheel/prompt.h"
#include "cartwheel/render2d.h"
#include "cartwheel/render3d.h"
#include "cartwheel/scene_file.h"
#include "cartwheel/shell.h"
#include "cartwheel/ui.h"
#include "game.h"
#include "tips.h"
#include "view.h"

typedef struct save_data {
  uint8_t seen_help;
  uint8_t pad[3];
  uint32_t matches;
} save_data;

static struct {
  mg_game g;
  bool started_by_env, fresh, in_match;
  int seats_cpu[BK_MAX_SEATS];
  int players;
  uint64_t seed;
  bool fast;
  /* the replay check */
  int32_t replaying, replay_done, replay_match, replay_hash_match;
  uint64_t want_state;
  uint32_t want_input;
  uint8_t *recording;
  size_t recording_len;
  /* debug fields */
  int32_t turn, season, round, phase, over, score[BK_MAX_SEATS], cpu_moves, moves, help, mode, die, walks, busy, ticks, players_dbg;
  uint32_t state_hash, shown_hash;
  int32_t marked, cursor, filled[BK_MAX_SEATS], store[LM_STORE], quays, dice[3];
  int32_t over_tick, matches_done;
  int32_t ntargets, target_px[2 * 48], target_code[48]; /* the cursor's targets: canvas points (tests tap there) and what each is */
} M;

static void backdrop(cw_shell_screen screen, cw_vec2 canvas, void *user);

static struct { int mode, wait, hops, search, last_cursor; bool flip; cw_rng rng; int32_t moves; } NB; /* the newcomer test player (newcomer_tick) */

static void set_view(void) {
  mg_set_view(&M.g, (cw_view3d){ cw_node_get(cw_node_get(cw_tree_root(cw_scene_app_tree()), "World"), "Camera"), { 0, 0, 1280, 720 } });
}

static void new_match(void) {
  set_view();
  const char *nb = cw_test_env("LARCHMERE_NEWCOMER");
  NB.mode = nb && *nb ? (strcmp(nb, "lost") == 0 ? 2 : 1) : 0;
  cw_rng_seed(&NB.rng, 77);
  NB.hops = 2;
  NB.search = 0;
  NB.moves = 0;
  save_data *sv = cw_shell_game_save();
  mg_start(&M.g, M.players, M.seats_cpu, M.seed, M.fast);
  view_start(&M.g);
  bool any_person = false;
  for (int i = 0; i < M.players; i++) any_person |= M.seats_cpu[i] < 0;
  M.g.help = any_person && sv && !sv->seen_help && !cw_test_env("LARCHMERE_SEATS");
  if (sv && any_person) {
    sv->seen_help = 1;
    sv->matches++;
    cw_shell_save_commit();
  }
  M.fresh = true;
  M.in_match = true;
  cw_input_record_begin();
}

static uint64_t fresh_seed(void) {
  const char *e = cw_test_env("LARCHMERE_SEED");
  if (e && *e) return strtoull(e, NULL, 10);
#ifdef LARCHMERE_AUTOPILOT
  return 1;
#else
  save_data *sv = cw_shell_game_save();
  return bk_seed_mix((uint64_t)(cw_time() * 1e6), sv ? sv->matches : 0);
#endif
}

static void start(int players, void *user) {
  (void)user;
  for (int i = 0; i < BK_MAX_SEATS; i++) {
    cw_shell_cpu_level lv;
    M.seats_cpu[i] = i < players && cw_shell_seat_cpu(i, &lv) ? (int)lv : -1;
  }
  if (players < 2) { /* one person alone plays the computer */
    players = 2;
    M.seats_cpu[1] = CW_SHELL_CPU_NORMAL;
    cw_input_assign(1, -1, 0);
  }
  M.players = players > BK_MAX_SEATS ? BK_MAX_SEATS : players;
  M.seed = fresh_seed();
  const char *f = cw_test_env("LARCHMERE_FAST");
  M.fast = f && *f == '1';
#ifdef LARCHMERE_AUTOPILOT
  M.fast = true;
#endif
  new_match();
}

static void quit(void *user) {
  (void)user;
  M.in_match = false;
}

static void pause_item(int index, void *user) {
  (void)user;
  if (index == 0) M.g.help = true;
}

static const char *const CREDIT_LINES[] = { "Design, code and art: Luis Montes", "Tiles, boards and table drawn by the game's own code and scripts",
                                            "Made with cartwheel-engine and three.c (MIT)", NULL };
static const bk_credits CREDITS = { .title = "Larchmere", .inspired_by = "Inspired by The Castles of Burgundy (Stefan Feld)", .lines = CREDIT_LINES };

static void how_to_play(cw_vec2 canvas, void *user) {
  (void)user;
  view_help_page(canvas);
}

/* the menus tick (bk_title, after the kit reads LARCHMERE_SEATS): the self-playing cart seats itself when no switch
 * did. Frame 4: a switch sent with the load is in by then. */
static void menu_update(cw_shell_screen screen, void *user) {
  (void)user;
#ifdef LARCHMERE_AUTOPILOT
  if (screen == CW_SHELL_TITLE && !M.started_by_env && !bk_lobby_started_by_test() && cw_frame_index() >= 4) {
    static const int AUTO[4] = { CW_SHELL_CPU_HARD, CW_SHELL_CPU_NORMAL, CW_SHELL_CPU_NORMAL, CW_SHELL_CPU_EASY };
    cw_shell_start_seats(4, AUTO);
    M.started_by_env = true;
  }
#else
  (void)screen;
#endif
}

static const bk_title TITLE = {
  .surface = { -0.01f, 0.37f, -1, 0.008f },
  .test_env = "LARCHMERE_SEATS", .credits = &CREDITS, .how_to_play = how_to_play, .menu_update = menu_update };

static void cmd_replay(int argc, const char **argv, cw_reply *r) {
  (void)argc, (void)argv;
  if (cw_shell_screen_now() != CW_SHELL_PLAY || !cw_input_recording_active()) {
    cw_reply_error(r, "replay needs a match in play (it replays the match from its start)");
    return;
  }
  M.want_state = bk_match_hash(M.g.match);
  cw_input_record_end();
  M.want_input = cw_input_record_hash();
  size_t len = 0;
  const uint8_t *d = cw_input_recording(&len);
  cw_free(M.recording);
  M.recording = cw_alloc(len ? len : 1, CW_MEM_GAME);
  memcpy(M.recording, d, len);
  M.recording_len = len;
  uint32_t ticks = cw_input_record_ticks();
  mg_start(&M.g, M.players, M.seats_cpu, M.seed, M.fast);
  M.g.help = false;
  view_start(&M.g);
  if (!cw_input_replay_begin(M.recording, M.recording_len)) {
    cw_reply_error(r, "the recording did not load");
    return;
  }
  M.replaying = 1;
  M.replay_done = M.replay_match = M.replay_hash_match = 0;
  cw_reply_printf(r, "{\"ticks\":%u,\"bytes\":%zu,\"input\":%u}", ticks, len, M.want_input);
}

static void init(void *user) {
  (void)user;
  static const char *const NAMES[BK_MAX_SEATS] = { "Aldith", "Bram", "Corra", "Dunstan" };
  cw_shell_desc d = { 0 };
  bk_lobby_desc(&d, BK_MAX_SEATS, NAMES, NULL);
  d = (cw_shell_desc){ .title = "Larchmere", .subtitle = "estates by the lake", .max_players = d.max_players, .cpu_seats = true,
                      .hot_seats = true, .start = start, .quit = quit, .game_save_size = sizeof(save_data),
                      .pause_items = { "How to play" }, .pause_item = pause_item, .draw_background = backdrop,
                      .accent = cw_rgba(0.93f, 0.74f, 0.36f, 1) };
  for (int i = 0; i < BK_MAX_SEATS; i++) d.seat_names[i] = NAMES[i], d.seat_colors[i] = bk_seat_color(i);
  bk_title_desc(&d, &TITLE);
  cw_shell_init(&d);
  mg_actions_init(&M.g);
  tips_init(&M.g); /* the look action, after the game's own */
  view_init(cw_scene_app_tree());
  cw_debug_i32("game.turn", &M.turn);
  cw_debug_i32("game.season", &M.season);
  cw_debug_i32("game.round", &M.round);
  cw_debug_i32("game.phase", &M.phase);
  cw_debug_i32("game.over", &M.over);
  cw_debug_field("game.score", M.score, CW_DBG_I32, BK_MAX_SEATS);
  cw_debug_field("game.filled", M.filled, CW_DBG_I32, BK_MAX_SEATS);
  cw_debug_i32("game.cpu_moves", &M.cpu_moves);
  cw_debug_field("game.moves_by", M.g.moves_by, CW_DBG_I32, BK_MAX_SEATS);
  cw_debug_i32("game.moves", &M.moves);
  cw_debug_i32("game.help", &M.help);
  cw_debug_i32("game.mode", &M.mode);
  cw_debug_i32("game.die", &M.die);
  cw_debug_i32("game.pointer_picks", &M.walks);
  cw_debug_i32("game.busy", &M.busy);
  cw_debug_i32("game.ticks", &M.ticks);
  cw_debug_i32("game.players", &M.players_dbg);
  cw_debug_i32("game.over_tick", &M.over_tick);
  cw_debug_i32("game.ntargets", &M.ntargets);
  cw_debug_field("game.target_px", M.target_px, CW_DBG_I32, 96);
  cw_debug_field("game.target_code", M.target_code, CW_DBG_I32, 48);
  cw_debug_i32("game.matches_done", &M.matches_done);
  cw_debug_i32("game.cursor", &M.cursor);
  cw_debug_i32("game.marked", &M.marked);
  cw_debug_field("game.store", M.store, CW_DBG_I32, LM_STORE); /* the seat to move: its stored tiles (rules.h tile ids, -1 empty) */
  cw_debug_field("game.dice", M.dice, CW_DBG_I32, 3);
  cw_debug_i32("game.quays", &M.quays); /* crates waiting at the quays */
  /* a person's moves by type (rules.h M_TAKE..M_DONE), entered on the pad and by the pointer; moves with the free die */
  cw_debug_field("game.pad_types", M.g.ui_types[0], CW_DBG_I32, LM_MOVE_TYPES);
  cw_debug_field("game.pointer_types", M.g.ui_types[1], CW_DBG_I32, LM_MOVE_TYPES);
  cw_debug_field("game.free_die", M.g.free_die_moves, CW_DBG_I32, 2);
  cw_debug_i32("game.newcomer_moves", &NB.moves);
  cw_debug_u32("game.state_hash", &M.state_hash);
  cw_debug_u32("game.shown_hash", &M.shown_hash);
  cw_debug_i32("game.replaying", &M.replaying);
  cw_debug_i32("game.replay_done", &M.replay_done);
  cw_debug_i32("game.replay_match", &M.replay_match);
  cw_debug_i32("game.replay_hash_match", &M.replay_hash_match);
  cw_debug_command("replay", "replay: replay the match from its start out of its own recording, then compare (game.replay_match)", cmd_replay);
}

/* a target's code for the tests: a move, type * 10000 + a * 1000 + b * 100 + c; a die 90000 + die; a stored tile
 * 91000 + slot; put back 92000 */
static int32_t target_code(const mg_target *t) {
  switch (t->kind) {
  case TG_DIE: return 90000 + t->die;
  case TG_STORE: return 91000 + t->slot;
  case TG_BACK: return 92000;
  default: return lm_move_type(t->move) * 10000 + lm_move_a(t->move) * 1000 + lm_move_b(t->move) * 100 + lm_move_c(t->move);
  }
}

static void debug_fields(void) {
  const lm_state *s = mg_state(&M.g);
  M.turn = M.g.turn;
  M.season = s->season;
  M.round = s->round;
  M.phase = s->phase;
  M.over = M.g.over;
  if (M.g.over && !M.over_tick) M.over_tick = M.g.ticks, M.matches_done++;
  if (!M.g.over) M.over_tick = 0;
  for (int i = 0; i < BK_MAX_SEATS; i++) {
    M.score[i] = i < s->players ? lm_score(&s->p[i]) : 0;
    M.filled[i] = i < s->players ? lm_filled(&s->p[i]) : 0;
  }
  M.cpu_moves = M.g.cpu_moves;
  M.moves = s->moves_played;
  M.help = M.g.help;
  M.mode = M.g.mode;
  M.die = M.g.die;
  M.walks = M.g.pointer_picks;
  M.busy = mg_busy(&M.g) || M.g.targets_dirty; /* tests: the targets this field lists are current only once rebuilt */
  M.ticks = M.g.ticks;
  M.players_dbg = M.g.players;
  M.state_hash = (uint32_t)bk_match_hash(M.g.match);
  M.ntargets = M.g.ntargets < 48 ? M.g.ntargets : 48;
  M.cursor = M.g.sel ? mg_cursor(&M.g) : -1;
  M.marked = view_marked();
  M.quays = 0;
  for (int i = 0; i < 6; i++) M.quays += s->quay[i];
  for (int i = 0; i < LM_STORE; i++) M.store[i] = s->p[s->seat].store[i] == LM_NONE ? -1 : s->p[s->seat].store[i];
  for (int i = 0; i < 3; i++) M.dice[i] = s->dice[i];
  for (int i = 0; i < 48; i++) {
    cw_vec2 q = i < M.ntargets ? cw_cursors_screen(bk_select_cursors(M.g.sel), M.g.turn, i) : (cw_vec2){ -1, -1 };
    M.target_px[2 * i] = (int32_t)(q.x + 0.5f), M.target_px[2 * i + 1] = (int32_t)(q.y + 0.5f);
    M.target_code[i] = i < M.ntargets ? target_code(&M.g.target[i]) : -1;
  }
  M.shown_hash = (uint32_t)lm_hash(&M.g.shown);
}

/* how much the newcomer wants a choice, from what the table and the focus panel show: a kind of move it has not
 * made yet, a die or a stored tile that leads to one, a tile whose panel offers a kind of move not had yet (a barge
 * when crates wait at a quay, a keep's free die, a workshop that offers a free pick it may leave) */
static int newcomer_want(const mg_target *t);
static int newcomer_best(void) {
  int best = 0;
  for (int i = 0; i < M.g.ntargets; i++) {
    int w = newcomer_want(&M.g.target[i]);
    if (w > best) best = w;
  }
  return best;
}

static int move_want(bk_move m) {
  const int32_t *used = M.g.ui_types[0];
  const lm_state *s = mg_state(&M.g);
  const lm_player *me = &s->p[0];
  int type = lm_move_type(m);
  /* a tile only when it can see a place for it on its estate */
  if (type == M_TAKE && !lm_open_spaces(me, lm_tile_kind(s->depot[lm_move_b(m)][lm_move_c(m)]))) return 0;
  if (type == M_BUY && !lm_open_spaces(me, lm_tile_kind(s->market[lm_move_b(m)]))) return 0;
  bool dice_left = s->dice[0] || s->dice[1] || s->dice[2];
  if (type == M_BUY && dice_left && !used[M_DONE]) return 0; /* (it keeps its silver for the end of a turn once) */
  if ((type == M_TAKE || type == M_BUY) && !M.g.free_die_moves[0]) {
    int tile = type == M_TAKE ? s->depot[lm_move_b(m)][lm_move_c(m)] : s->market[lm_move_b(m)];
    if (tile == T_KEEP) return 3; /* a keep: the free die it has not had */
  }
  if (!used[type]) return type == M_HIRE ? 2 : 3;
  if (type == M_BUILD) {
    int tile = me->store[lm_move_b(m)];
    if (tile == T_BARGE && !used[M_QUAY]) {
      for (int q = 0; q < 6; q++)
        if (s->quay[q]) return 3;
    }
    if (tile == T_KEEP && !M.g.free_die_moves[0]) return 3;
    int w = lm_tile_workshop(tile);
    if (!used[M_SKIP] && (w == W_JOINERY || w == W_CHAPEL || w == W_DROVERS || w == W_MOOT || w == W_WHARF)) return 3;
    return 2;
  }
  if (lm_move_a(m) == LM_DIE_FREE && !M.g.free_die_moves[0] && (type == M_BUILD || type == M_TAKE || type == M_SELL || type == M_HIRE)) return 3;
  if (type == M_TAKE) return 2;
  if (type == M_SELL) return used[M_BUY] ? 2 : 3; /* silver for the market */
  if (type == M_BUY) return 2;
  if (type == M_QUAY) return 2;
  return 1;
}

static int newcomer_want(const mg_target *t) {
  if (!t) return 0;
  if (t->kind == TG_BACK) return 0;
  if (t->kind == TG_MOVE) return move_want(t->move);
  bk_move mv[BK_MAX_MOVES];
  int n = mg_moves_with(&M.g, t->die, t->kind == TG_STORE ? t->slot : -1, mv, BK_MAX_MOVES), best = 0;
  for (int i = 0; i < n; i++) {
    int w = move_want(mv[i]);
    if (w > best) best = w;
  }
  return best;
}

/* LARCHMERE_NEWCOMER=1: a test player on seat 0 who knows only what the screen shows: the prompt says what to do,
 * the cursor glides over the choices the table offers (only legal ones) with the d-pad, and the highlights, the
 * ghost and the focus panel show what choose would do. It hops a few times at random, then on toward a kind of
 * choice it has not tried yet when the table offers one (newcomer_want), and chooses. LARCHMERE_NEWCOMER=lost hops
 * but never chooses (the control). Its presses go in as seat 0's actions, recorded like a pad's. */
static void newcomer_tick(void) {
  if (!NB.mode || M.g.over || mg_seat_is_cpu(&M.g, 0)) return;
  cw_action_value v[1];
  int n = 0;
  if (M.g.turn == 0 && !mg_busy(&M.g) && !M.g.help && !M.g.targets_dirty) {
    if (NB.wait > 0) NB.wait--;
    else if (NB.hops > 0) { v[n++] = (cw_action_value){ M.g.act[A_RIGHT], 1 }; NB.hops--; NB.wait = 3; }
    else if (NB.mode == 2) { v[n++] = (cw_action_value){ M.g.act[A_RIGHT], 1 }; NB.wait = 3; }
    else if (NB.search < 24 && newcomer_want(mg_cursor_target(&M.g)) < newcomer_best()) {
      /* toward the choice it wants, the way the eye goes: along the longer of the two distances on screen, the other
       * way when a press left the cursor where it was */
      int best = 0, bw = -1, cur = mg_cursor(&M.g);
      for (int i = 0; i < M.g.ntargets; i++) {
        int w = newcomer_want(&M.g.target[i]);
        if (w > bw) bw = w, best = i;
      }
      cw_cursors *cs = bk_select_cursors(M.g.sel);
      cw_vec2 a = cw_cursors_screen(cs, 0, cur), b = cw_cursors_screen(cs, 0, best);
      float dx = b.x - a.x, dy = b.y - a.y;
      bool horiz = fabsf(dx) >= fabsf(dy);
      if (cur == NB.last_cursor) NB.flip = !NB.flip;
      if (NB.flip) horiz = !horiz;
      if (horiz && fabsf(dx) < 2) horiz = false;
      if (!horiz && fabsf(dy) < 2) horiz = true;
      NB.last_cursor = cur;
      int act = horiz ? (dx > 0 ? A_RIGHT : A_LEFT) : (dy > 0 ? A_DOWN : A_UP);
      v[n++] = (cw_action_value){ M.g.act[act], 1 };
      NB.search++;
      NB.wait = 3;
    } else {
      v[n++] = (cw_action_value){ M.g.act[A_OK], 1 };
      const mg_target *t = mg_cursor_target(&M.g);
      if (t && t->kind == TG_MOVE) NB.moves++;
      NB.hops = t && t->kind == TG_MOVE ? cw_rng_int(&NB.rng, 0, 3) : 0;
      NB.search = 0;
      NB.last_cursor = -1;
      NB.flip = false;
      NB.wait = 4;
    }
  }
  cw_input_set_actions(0, v, n);
}

static void fixed_update(void *user, double dt) {
  (void)user, (void)dt;
  newcomer_tick();
  if (!cw_shell_update()) return;
  if (!M.in_match || !M.g.match) return;
  if (M.fresh) { /* the tick the match began in is not recorded: play starts at the next */
    M.fresh = false;
    return;
  }
  if (M.replaying && !cw_input_replay_active()) {
    M.replay_match = bk_match_hash(M.g.match) == M.want_state;
    M.replay_hash_match = cw_input_replay_hash() == M.want_input;
    M.replaying = 0;
    M.replay_done = 1;
    cw_info("larchmere replay: state %s, input hash %s", M.replay_match ? "same" : "DIFFERENT", M.replay_hash_match ? "same" : "DIFFERENT");
  }
  mg_tick(&M.g);
  view_tick(&M.g);
  if (M.g.over) {
    bool again = false, title = false;
    for (int i = 0; i < M.g.players; i++) {
      if (mg_seat_is_cpu(&M.g, i)) continue;
      again |= cw_action_just_pressed(i, M.g.act[A_OK]);
      title |= cw_action_just_pressed(i, M.g.act[A_BACK]);
    }
    bool all_cpu = true;
    for (int i = 0; i < M.g.players; i++) all_cpu &= mg_seat_is_cpu(&M.g, i);
    static int over_ticks;
    over_ticks++;
    if (all_cpu && over_ticks > 600) again = true; /* a self-playing table deals again */
    if (again) {
      over_ticks = 0;
      M.seed = M.seed + 1;
      new_match();
    } else if (title) {
      over_ticks = 0;
      M.in_match = false;
      cw_shell_to_title();
    }
  }
  debug_fields();
}

static void backdrop(cw_shell_screen screen, cw_vec2 canvas, void *user) {
  (void)screen, (void)user, (void)canvas; /* the 3D table shows through: the shell dims it under its menus */
}

static void render(void *user, double alpha) {
  bk_prompt_pad(); /* a keyboard or mouse seat reads the pad's glyphs: the game binds no keys */
  (void)user;
  if (!M.in_match || !M.g.match) view_attract();
  if (M.in_match && M.g.match) {
    if (cw_shell_screen_now() == CW_SHELL_PLAY) mg_pointer(&M.g, cw_scene_app_tree());
    view_frame(&M.g, (float)alpha);
  }
  cw_r2d_begin(&(cw_r2d_pass_desc){ .clear = false });
  if (M.in_match && M.g.match && cw_shell_hud_shown() && !bk_hud_hidden()) {
    view_hud(&M.g);
    static double last;
    double now = cw_time();
    tips_frame(&M.g, last > 0 ? (float)(now - last) : 0);
    last = now;
  }
  cw_r2d_end();
  cw_shell_draw();
}

cw_app_desc cw_main(int argc, char **argv) {
  (void)argc, (void)argv;
  static cw_app_desc base = { .title = "Larchmere", .width = 1280, .height = 720, .init = init, .fixed_update = fixed_update,
                              .render = render, .debug = true, .touch_pointer = true };
  base.save = cw_shell_save_region();
  base.save_size = cw_shell_save_region_size();
  return cw_scene_app("main.cwscene", &base);
}
