/* Lampline: the shell, the match and the table.
 *
 * Test switches (cw_test_env):
 *   LAMPLINE_SEATS=c1,p,...  skip the menus: p a person on a pad, h a hot seat, c0..c2 a CPU (read in the menu tick, bk_title)
 *   LAMPLINE_MAP=0..6        the map (LL_MAPS order: Europe first), and with a person: no setup card
 *   LAMPLINE_RIVALS=1..3     CPU rivals for one person alone (the setup card's default); LAMPLINE_LEVEL=0..2 their level
 *   LAMPLINE_SEED=<n>        the match's seed (default from the frame the match began)
 *   LAMPLINE_FAST=1          short beats (a self-playing run)
 *   LAMPLINE_NO_HELP=1       no how-to-play card at the start (the tooltip pictures)
 *   LAMPLINE_TEST_HIDE=<k>   the table never offers targets of kind k (TG_*: the moves test's control)
 *   LAMPLINE_TEST_BANNER_OLD=1  the news banner at its old fixed place, over the top cities' names (lampline.banner_hits' control)
 *   BK_NO_HUD=1              the table alone (the launcher art's key frames, tools/make-art.sh)
 * The lampline_auto cart starts four Normal CPUs on Europe with short beats, match after match.
 *
 * Debug fields (lampline.*): done_once, games_done, matches, turns, phase, seat (to move), decisions, cpu_moves, over,
 * winner, score[4], trains[4], hand[4], hand_colours[4 x 9] (the open hands: engines first), tickets[4] (held), joined[4], stations[4], routes[4], hash (the match's state
 * hash, low 32 bits), map, mode, targets, target_px (each target's canvas point, x then y), target_kind (TG_*), target_value
 * (its route, slot, city, colour or ticket), cursor, help,
 * busy, moving, last_kind, pad_kinds[16], pointer_kinds[16], and the replay check's replaying, replay_done,
 * replay_match, replay_hash_match (debug command `replay`). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "boardkit/bk_select.h"
#include "boardkit/bk_shell.h"
#include "cartwheel/debug.h"
#include "cartwheel/pick3d.h"
#include "cartwheel/platform.h"
#include "cartwheel/render2d.h"
#include "cartwheel/scene_file.h"
#include "cartwheel/shell.h"
#include "cartwheel/ui.h"
#include "game.h"
#include "view.h"

#ifndef LAMPLINE_AUTOPILOT
#define LAMPLINE_AUTOPILOT 0
#endif

static struct {
  tg_game g;
  bool started, counted;
  int32_t done_once, ticks, games_done, turns, phase, seat, decisions, cpu_moves, over, winner, matches, moving, map;
  int32_t score[4], trains[4], hand[4], hand_colours[4 * LL_NCOL], tickets[4], joined[4], stations[4], routes[4];
  int32_t mode, targets, target_px[TG_MAX_TARGETS * 2], target_kind[TG_MAX_TARGETS], target_value[TG_MAX_TARGETS], help, cursor, busy, last_kind;
  int32_t pad_kinds[16], pointer_kinds[16];
  uint32_t hash;
  uint64_t frame_seed;
  int start_seats, start_lv[LL_MAX_P], start_map, start_rivals, start_level;
  uint64_t start_seed;
  bool start_fast, start_skip;
  int32_t replaying, replay_done, replay_match, replay_hash_match;
  uint32_t want_state, want_input;
  uint8_t *recording;
} M;

static const char *const CREDIT_LINES[] = {
  "Game design, code and art: Luis Montes, made with cartwheel-engine and three.c (MIT).",
  "The maps: city names and places from GeoNames (geonames.org, CC BY 4.0); coasts, borders, rivers, lakes,",
  "deserts and mountain ranges from Natural Earth (public domain); the Southwest's relief from ETOPO 2022",
  "(NOAA, public domain). The game's own scripts pick the cities, lay the routes and paint the boards and cards.",
  "Sounds are made in code. Font: the engine's built-in sans.",
  NULL,
};
static const bk_credits CREDITS = { .title = "Lampline", .inspired_by = "Inspired by Ticket to Ride and Ticket to Ride: Europe (Alan R. Moon)", .lines = CREDIT_LINES };

static int env_int(const char *name, int def, int lo, int hi) {
  const char *v = cw_test_env(name);
  if (!v || !*v) return def;
  int x = atoi(v);
  if (x < lo || x > hi) CW_FATAL("lampline: %s=%s (%d..%d)", name, v, lo, hi);
  return x;
}

static void start(int players, void *user) {
  (void)user, (void)players;
  bk_seat seats[4];
  int n = bk_lobby_seats(seats, 4);
  int lv[LL_MAX_P], k = 0;
  for (int i = 0; i < n; i++)
    if (seats[i].kind != BK_SEAT_EMPTY) lv[k++] = seats[i].kind == BK_SEAT_CPU ? seats[i].level : -1;
  if (k < 1) CW_FATAL("lampline: no seats");
  const char *sd = cw_test_env("LAMPLINE_SEED");
  uint64_t seed = sd ? (uint64_t)strtoull(sd, NULL, 10) : M.frame_seed;
  bool fast = LAMPLINE_AUTOPILOT || cw_test_env("LAMPLINE_FAST") != NULL;
  int map = env_int("LAMPLINE_MAP", 0, 0, LL_NMAPS - 1);
  int rivals = env_int("LAMPLINE_RIVALS", 2, 1, 3), level = env_int("LAMPLINE_LEVEL", 1, 0, 2);
  bool skip = cw_test_env("LAMPLINE_MAP") != NULL;
  M.g.hide_kind = env_int("LAMPLINE_TEST_HIDE", -1, -1, 15);
  M.start_seats = k, M.start_map = map, M.start_rivals = rivals, M.start_level = level, M.start_seed = seed, M.start_fast = fast, M.start_skip = skip;
  memcpy(M.start_lv, lv, sizeof lv);
  M.replaying = M.replay_done = 0;
  tg_begin(&M.g, k, lv, map, rivals, level, seed, fast, skip);
  M.counted = false;
  view_start(&M.g);
  M.started = true;
  M.matches++;
  cw_input_record_begin();
}

/* `replay`: put the match back as it began and replay its own recording; when the recording runs out the match's
 * state and the input hash must be what they were at the request */
static void cmd_replay(int argc, const char **argv, cw_reply *r) {
  (void)argc, (void)argv;
  if (!M.started || !M.g.match || !cw_input_recording_active()) {
    cw_reply_error(r, "replay needs a match in play (it replays the match from its start)");
    return;
  }
  M.want_state = (uint32_t)bk_match_hash(M.g.match);
  cw_input_record_end();
  M.want_input = cw_input_record_hash();
  size_t len = 0;
  const uint8_t *d = cw_input_recording(&len);
  free(M.recording);
  M.recording = malloc(len ? len : 1);
  memcpy(M.recording, d, len);
  tg_begin(&M.g, M.start_seats, M.start_lv, M.start_map, M.start_rivals, M.start_level, M.start_seed, M.start_fast, M.start_skip);
  view_start(&M.g);
  if (!cw_input_replay_begin(M.recording, len)) {
    cw_reply_error(r, "the recording did not load");
    return;
  }
  M.replaying = 1;
  M.replay_done = M.replay_match = M.replay_hash_match = 0;
  cw_reply_printf(r, "{\"bytes\":%zu,\"state\":%u,\"input\":%u}", len, M.want_state, M.want_input);
}

static void quit(void *user) {
  (void)user;
  M.started = false;
}

static void pause_item(int index, void *user) {
  (void)user;
  if (index == 0) M.g.help = true;
}

static void how_to_play(cw_vec2 canvas, void *user) {
  (void)user;
  view_help(NULL, canvas, false);
}

static void menu_update(cw_shell_screen screen, void *user) {
  (void)user;
  if (LAMPLINE_AUTOPILOT && screen == CW_SHELL_TITLE && !M.started) {
    int seats[4] = { 1, 1, 1, 1 };
    cw_shell_start_seats(4, seats);
  }
}

static const bk_title TITLE = { .test_env = LAMPLINE_AUTOPILOT ? NULL : "LAMPLINE_SEATS", .credits = &CREDITS,
                                .how_to_play = how_to_play, .menu_update = menu_update };

static void init(void *user) {
  (void)user;
  cw_shell_desc d = { 0 };
  static const char *const NAMES[LL_MAX_P] = { "Player 1", "Player 2", "Player 3", "Player 4" };
  cw_color cols[LL_MAX_P];
  for (int i = 0; i < LL_MAX_P; i++) cols[i] = bk_seat_color(i);
  bk_lobby_desc(&d, LL_MAX_P, NAMES, cols);
  d.title = "Lampline";
  d.subtitle = "rail between real cities, every ticket face up";
  d.start = start;
  d.quit = quit;
  d.pause_items[0] = "How to play";
  d.pause_item = pause_item;
  d.accent = cw_hex(0xf2b84bff);
  bk_title_desc(&d, &TITLE);
  cw_shell_init(&d);
  tg_actions_init(&M.g);
  view_init(cw_scene_app_tree());
#define I32(n) cw_debug_i32("lampline." #n, &M.n)
  I32(ticks); I32(games_done); I32(done_once); I32(matches); I32(turns); I32(phase); I32(seat); I32(decisions); I32(cpu_moves);
  I32(over); I32(winner); I32(moving); I32(map); I32(mode); I32(targets); I32(help); I32(cursor); I32(busy); I32(last_kind);
  I32(replaying); I32(replay_done); I32(replay_match); I32(replay_hash_match);
#undef I32
  cw_debug_field("lampline.score", M.score, CW_DBG_I32, 4);
  cw_debug_field("lampline.trains", M.trains, CW_DBG_I32, 4);
  cw_debug_field("lampline.hand", M.hand, CW_DBG_I32, 4);
  cw_debug_field("lampline.hand_colours", M.hand_colours, CW_DBG_I32, 4 * LL_NCOL);
  cw_debug_field("lampline.tickets", M.tickets, CW_DBG_I32, 4);
  cw_debug_field("lampline.joined", M.joined, CW_DBG_I32, 4);
  cw_debug_field("lampline.stations", M.stations, CW_DBG_I32, 4);
  cw_debug_field("lampline.routes", M.routes, CW_DBG_I32, 4);
  cw_debug_field("lampline.target_px", M.target_px, CW_DBG_I32, TG_MAX_TARGETS * 2);
  cw_debug_field("lampline.target_kind", M.target_kind, CW_DBG_I32, TG_MAX_TARGETS);
  cw_debug_field("lampline.target_value", M.target_value, CW_DBG_I32, TG_MAX_TARGETS);
  cw_debug_field("lampline.pad_kinds", M.pad_kinds, CW_DBG_I32, 16);
  cw_debug_field("lampline.pointer_kinds", M.pointer_kinds, CW_DBG_I32, 16);
  cw_debug_u32("lampline.hash", &M.hash);
  cw_debug_command("replay", "replay: replay the match from its start out of its own recording, then compare (lampline.replay_match)", cmd_replay);
}

static void set_views(void) {
  cw_view3d v[1];
  if (!M.g.sel || cw_canvas_views3d(cw_scene_app_tree(), v, 1) < 1) return;
  for (int p = 0; p < LL_MAX_P; p++) cw_cursors_set_view(bk_select_cursors(M.g.sel), p, &v[0]);
}

static void fixed_update(void *user, double dt) {
  (void)user, (void)dt;
  M.ticks++;
  M.frame_seed = M.frame_seed * 6364136223846793005ull + 1442695040888963407ull + (uint64_t)cw_frame_index();
  if (!cw_shell_update()) return;
  if (!M.started) return;
  set_views();
  tg_tick(&M.g);
  if (M.replaying && !cw_input_replay_active()) {
    M.replay_match = M.g.match && (uint32_t)bk_match_hash(M.g.match) == M.want_state;
    M.replay_hash_match = cw_input_replay_hash() == M.want_input;
    M.replaying = 0;
    M.replay_done = 1;
    cw_info("lampline replay: state %s, input hash %s", M.replay_match ? "same" : "DIFFERENT", M.replay_hash_match ? "same" : "DIFFERENT");
  }
  if (M.g.over && !M.counted) {
    M.counted = true;
    M.games_done++;
    M.done_once = 1;
  }
  if (M.g.over) {
    bool again = LAMPLINE_AUTOPILOT && M.g.over_ticks > 300;
    for (int i = 0; i < M.g.seats && !again; i++)
      if (M.g.seat_level[i] < 0 && M.g.over_ticks > 60 && cw_action_just_pressed(i, M.g.act[A_OK])) again = true;
    if (again) {
      M.started = false;
      cw_shell_to_title();
    }
  }
  M.mode = M.g.mode;
  M.help = M.g.help;
  M.cursor = tg_cursor(&M.g);
  M.targets = M.g.ntargets;
  M.busy = tg_busy(&M.g) || M.g.dirty;
  M.last_kind = M.g.last_kind;
  memcpy(M.pad_kinds, M.g.pad_kinds, sizeof M.pad_kinds);
  memcpy(M.pointer_kinds, M.g.pointer_kinds, sizeof M.pointer_kinds);
  for (int i = 0; i < TG_MAX_TARGETS; i++) M.target_kind[i] = i < M.g.ntargets ? M.g.target[i].kind : 0, M.target_value[i] = i < M.g.ntargets ? M.g.target[i].value : 0;
  if (!M.g.match) return;
  const ll_state *s = &M.g.shown;
  M.map = s->map;
  M.turns = s->turns;
  M.phase = s->phase;
  M.seat = M.g.turn;
  M.decisions = M.g.decisions;
  M.cpu_moves = M.g.cpu_moves;
  M.over = M.g.over;
  M.winner = s->phase == LL_PH_OVER ? s->result : -1;
  for (int p = 0; p < 4; p++) {
    bool in = p < s->players;
    M.score[p] = in ? s->score[p] : 0;
    M.trains[p] = in ? s->trains[p] : 0;
    M.hand[p] = in ? ll_hand_count(s, p) : 0;
    for (int c = 0; c < LL_NCOL; c++) M.hand_colours[p * LL_NCOL + c] = in ? s->hand[p][c] : 0;
    M.stations[p] = in ? s->stations_built[p] : 0;
    int held = 0, joined = 0, routes = 0;
    for (int t = 0; in && t < LL_MAP->nticket; t++)
      if (s->tk[t] == LL_TK_HELD + p) held++, joined += ll_ticket_joined(s, p, t);
    for (int r = 0; in && r < LL_MAP->nroute; r++) routes += s->owner[r] == p;
    M.tickets[p] = held, M.joined[p] = joined, M.routes[p] = routes;
  }
  M.hash = (uint32_t)bk_match_hash(M.g.match);
}

static void update(void *user, double dt) {
  (void)user;
  if (!M.started) return;
  int seat = tg_input_seat(&M.g);
  bool person = M.g.mode == UI_SETUP || (M.g.turn >= 0 && !tg_cpu(&M.g, M.g.turn));
  if (M.g.sel && person && !tg_busy(&M.g)) bk_select_pointer(M.g.sel, seat, cw_scene_app_tree());
  if (M.g.sel) bk_select_update(M.g.sel, (float)dt);
  view_update(&M.g, (float)dt);
  M.moving = view_moving();
  for (int i = 0; i < TG_MAX_TARGETS; i++) {
    cw_vec2 p = i < M.g.ntargets ? view_to_screen(M.g.target[i].at) : cw_v2(-1, -1);
    M.target_px[i * 2] = (int32_t)p.x, M.target_px[i * 2 + 1] = (int32_t)p.y;
  }
}

static void render(void *user, double alpha) {
  bk_prompt_pad(); /* a keyboard or mouse seat reads the pad's glyphs: the game binds no keys */
  (void)user, (void)alpha;
  cw_r2d_begin(&(cw_r2d_pass_desc){ .clear = false });
  if (M.started && cw_shell_hud_shown() && !bk_hud_hidden()) view_hud(&M.g, 1.0f / 60.0f);
  cw_r2d_end();
  cw_shell_draw();
}

cw_app_desc cw_main(int argc, char **argv) {
  (void)argc, (void)argv;
  static cw_app_desc base = { .title = "Lampline", .width = 1280, .height = 720, .init = init, .fixed_update = fixed_update,
                              .update = update, .render = render, .debug = true };
  base.save = cw_shell_save_region();
  base.save_size = cw_shell_save_region_size();
  return cw_scene_app("main.cwscene", &base);
}
