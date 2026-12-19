/* Sunpeak Trail: the shell, the match and the table.
 *
 * Test switches (cw_test_env):
 *   SUNPEAKTRAIL_SEATS=c1,p,...  skip the menus: p a person on a pad, h a hot seat, c0..c2 a CPU (read in the menu tick, bk_title)
 *   SUNPEAKTRAIL_ROUTE=0..3      the route (Riverbend, Highland Pass, Market Road, Short Trail), and no setup card
 *   SUNPEAKTRAIL_RIVALS=1..3     one seat alone: how many CPU rivals (the setup card's default 2)
 *   SUNPEAKTRAIL_LEVEL=0..2      their level (the setup card's default Normal)
 *   SUNPEAKTRAIL_SEED=<n>        the match's seed (default from the frame the match began)
 *   SUNPEAKTRAIL_FAST=1          short beats (a self-playing run)
 *   SUNPEAKTRAIL_TEST_KIT=1      every deck also holds a guide, a botanist and a field diary (the play tests)
 *   SUNPEAKTRAIL_TEST_HIDE_KEEP=1  the table never offers keeping the hand (a play test's control)
 *   SUNPEAKTRAIL_NO_HELP=1       the how-to-play card starts closed (the tooltip pictures, tests/tips-shots.mjs)
 *   BK_NO_HUD=1                  the table alone (the launcher art's key frames, tools/make-art.sh)
 * The sunpeaktrail_auto cart starts four Normal CPUs on Riverbend with short beats, match after match.
 *
 * Debug fields: sunpeaktrail.done_once (a match has ended), .games_done, .matches, .round, .phase, .turn (the explorer
 * to move), .decisions, .cpu_moves, .over, .winner, .reason, .hash (the match's state hash, low 32 bits), .moving,
 * .mode (UI_*), .help, .cursor (the target under it), .targets and per target (96): .target_px (canvas x then y),
 * .target_kind (TG_*), .target_value, .target_move (the move kind a confirm plays, 0 none), .target_on (legal);
 * .kinds (bit per move kind a person played; bit 30 a kept hand), .hand (cards in the hand of the explorer to move),
 * .togo (hexes to go per explorer, 4), .pos, .owned (cards with finds), .blocks (barriers kept), .bought, .ready (a person may
 * choose now), and the replay check's .replaying, .replay_done, .replay_match,
 * .replay_hash_match (debug command `replay`). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "boardkit/bk_select.h"
#include "boardkit/bk_shell.h"
#include "cartwheel/debug.h"
#include "cartwheel/platform.h"
#include "cartwheel/render2d.h"
#include "cartwheel/scene_file.h"
#include "cartwheel/shell.h"
#include "cartwheel/ui.h"
#include "game.h"
#include "layout.h"
#include "view.h"

#ifndef SUNPEAKTRAIL_AUTOPILOT
#define SUNPEAKTRAIL_AUTOPILOT 0
#endif

static struct {
  tg_game g;
  bool started, counted;
  int32_t done_once, ticks, games_done, round, phase, turn, decisions, cpu_moves, over, winner, reason, matches, moving;
  int32_t mode, targets, target_px[TG_MAX_TARGETS * 2], target_kind[TG_MAX_TARGETS], target_value[TG_MAX_TARGETS];
  int32_t target_move[TG_MAX_TARGETS], target_on[TG_MAX_TARGETS], help, cursor, kinds, hand, togo[SP_MAX_P];
  int32_t ready, pos[SP_MAX_P], owned[SP_MAX_P], blocks[SP_MAX_P], bought;
  uint32_t hash;
  uint64_t frame_seed;
  int start_seats, start_lv[SP_MAX_P], start_route, start_rivals, start_level;
  uint64_t start_seed;
  bool start_fast, start_skip;
  int32_t replaying, replay_done, replay_match, replay_hash_match;
  uint32_t want_state, want_input;
  uint8_t *recording;
} M;

static const char *const CREDIT_LINES[] = {
  "Game design, rules text, cards, map pieces, code and art: Luis Montes.",
  "Made with cartwheel-engine and three.c (MIT). The map, the icons and the table are drawn by the game's own scripts.",
  "Sounds are synthesised in code. Font: the engine's built-in sans.",
  NULL,
};
static const bk_credits CREDITS = { .title = "Sunpeak Trail", .inspired_by = "Inspired by The Quest for El Dorado (Reiner Knizia)", .lines = CREDIT_LINES };

static int env_int(const char *name, int def, int lo, int hi) {
  const char *v = cw_test_env(name);
  if (!v || !*v) return def;
  int x = atoi(v);
  if (x < lo || x > hi) CW_FATAL("sunpeaktrail: %s=%s (%d..%d)", name, v, lo, hi);
  return x;
}

static void start(int players, void *user) {
  (void)user, (void)players;
  bk_seat seats[4];
  int n = bk_lobby_seats(seats, 4);
  int lv[SP_MAX_P], k = 0;
  for (int i = 0; i < n; i++)
    if (seats[i].kind != BK_SEAT_EMPTY) lv[k++] = seats[i].kind == BK_SEAT_CPU ? seats[i].level : -1;
  if (k < 1) CW_FATAL("sunpeaktrail: no seats");
  const char *sd = cw_test_env("SUNPEAKTRAIL_SEED");
  uint64_t seed = sd ? (uint64_t)strtoull(sd, NULL, 10) : M.frame_seed;
  bool fast = SUNPEAKTRAIL_AUTOPILOT || cw_test_env("SUNPEAKTRAIL_FAST") != NULL;
  int route = env_int("SUNPEAKTRAIL_ROUTE", SUNPEAKTRAIL_AUTOPILOT ? 0 : 3, 0, SP_NMAPS - 1);
  int rivals = env_int("SUNPEAKTRAIL_RIVALS", 2, 1, 3), level = env_int("SUNPEAKTRAIL_LEVEL", 1, 0, 2);
  bool skip = cw_test_env("SUNPEAKTRAIL_ROUTE") != NULL;
  M.start_seats = k, M.start_route = route, M.start_rivals = rivals, M.start_level = level, M.start_seed = seed, M.start_fast = fast,
  M.start_skip = skip;
  memcpy(M.start_lv, lv, sizeof lv);
  M.replaying = M.replay_done = 0;
  tg_test_switches(cw_test_env("SUNPEAKTRAIL_TEST_KIT") != NULL, cw_test_env("SUNPEAKTRAIL_TEST_HIDE_KEEP") != NULL);
  tg_test_no_help(cw_test_env("SUNPEAKTRAIL_NO_HELP") != NULL);
  tg_begin(&M.g, k, lv, route, rivals, level, seed, fast, skip);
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
  tg_begin(&M.g, M.start_seats, M.start_lv, M.start_route, M.start_rivals, M.start_level, M.start_seed, M.start_fast, M.start_skip);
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
  float u = fminf(canvas.x / LY_CANVAS_W, canvas.y / LY_CANVAS_H);
  cw_xform2d st = { u, 0, 0, u, (canvas.x - LY_CANVAS_W * u) * 0.5f, (canvas.y - LY_CANVAS_H * u) * 0.5f };
  cw_r2d_set_transform(&st);
  view_help(NULL, cw_v2(LY_CANVAS_W, LY_CANVAS_H), false);
  cw_xform2d id = cw_xform2d_identity();
  cw_r2d_set_transform(&id);
}

static void menu_update(cw_shell_screen screen, void *user) {
  (void)user;
  if (SUNPEAKTRAIL_AUTOPILOT && screen == CW_SHELL_TITLE && !M.started) {
    int seats[4] = { 1, 1, 1, 1 };
    cw_shell_start_seats(4, seats);
  }
}

static const bk_title TITLE = {
  .surface = { -0.13f, 0.7f, 0.8f, 0.018f },
  .test_env = SUNPEAKTRAIL_AUTOPILOT ? NULL : "SUNPEAKTRAIL_SEATS", .credits = &CREDITS,
                                .how_to_play = how_to_play, .menu_update = menu_update };

static void init(void *user) {
  (void)user;
  sp_maps_build();
  cw_shell_desc d = { 0 };
  static const char *const NAMES[SP_MAX_P] = { "Mara", "Tobin", "Inez", "Kofi" }; /* the explorers (view.c) */
  bk_lobby_desc(&d, SP_MAX_P, NAMES, NULL);
  d.title = "Sunpeak Trail";
  d.subtitle = "a deck-building race to the terrace under the sun";
  d.start = start;
  d.quit = quit;
  d.pause_items[0] = "How to play";
  d.pause_item = pause_item;
  d.accent = cw_hex(0xffc850ff);
  bk_title_desc(&d, &TITLE);
  cw_shell_init(&d);
  tg_actions_init(&M.g);
  view_init(cw_scene_app_tree(), &M.g);
  tips_init(&M.g);
  tg_set_canvas(&M.g, cw_v2(LY_CANVAS_W, LY_CANVAS_H));
  cw_debug_i32("sunpeaktrail.ticks", &M.ticks);
  cw_debug_i32("sunpeaktrail.games_done", &M.games_done);
  cw_debug_i32("sunpeaktrail.done_once", &M.done_once);
  cw_debug_i32("sunpeaktrail.matches", &M.matches);
  cw_debug_i32("sunpeaktrail.round", &M.round);
  cw_debug_i32("sunpeaktrail.phase", &M.phase);
  cw_debug_i32("sunpeaktrail.turn", &M.turn);
  cw_debug_i32("sunpeaktrail.decisions", &M.decisions);
  cw_debug_i32("sunpeaktrail.cpu_moves", &M.cpu_moves);
  cw_debug_i32("sunpeaktrail.over", &M.over);
  cw_debug_i32("sunpeaktrail.winner", &M.winner);
  cw_debug_i32("sunpeaktrail.reason", &M.reason);
  cw_debug_u32("sunpeaktrail.hash", &M.hash);
  cw_debug_i32("sunpeaktrail.moving", &M.moving);
  cw_debug_i32("sunpeaktrail.mode", &M.mode);
  cw_debug_i32("sunpeaktrail.help", &M.help);
  cw_debug_i32("sunpeaktrail.cursor", &M.cursor);
  cw_debug_i32("sunpeaktrail.targets", &M.targets);
  cw_debug_field("sunpeaktrail.target_px", M.target_px, CW_DBG_I32, TG_MAX_TARGETS * 2);
  cw_debug_field("sunpeaktrail.target_kind", M.target_kind, CW_DBG_I32, TG_MAX_TARGETS);
  cw_debug_field("sunpeaktrail.target_value", M.target_value, CW_DBG_I32, TG_MAX_TARGETS);
  cw_debug_field("sunpeaktrail.target_move", M.target_move, CW_DBG_I32, TG_MAX_TARGETS);
  cw_debug_field("sunpeaktrail.target_on", M.target_on, CW_DBG_I32, TG_MAX_TARGETS);
  cw_debug_i32("sunpeaktrail.kinds", &M.kinds);
  cw_debug_i32("sunpeaktrail.hand", &M.hand);
  cw_debug_field("sunpeaktrail.togo", M.togo, CW_DBG_I32, SP_MAX_P);
  cw_debug_i32("sunpeaktrail.ready", &M.ready);
  cw_debug_field("sunpeaktrail.pos", M.pos, CW_DBG_I32, SP_MAX_P);
  cw_debug_field("sunpeaktrail.owned", M.owned, CW_DBG_I32, SP_MAX_P);
  cw_debug_field("sunpeaktrail.blocks", M.blocks, CW_DBG_I32, SP_MAX_P);
  cw_debug_i32("sunpeaktrail.bought", &M.bought);
  cw_debug_i32("sunpeaktrail.replaying", &M.replaying);
  cw_debug_i32("sunpeaktrail.replay_done", &M.replay_done);
  cw_debug_i32("sunpeaktrail.replay_match", &M.replay_match);
  cw_debug_i32("sunpeaktrail.replay_hash_match", &M.replay_hash_match);
  cw_debug_command("replay", "replay: replay the match from its start out of its own recording, then compare (sunpeaktrail.replay_match)", cmd_replay);
}

static void fixed_update(void *user, double dt) {
  (void)user, (void)dt;
  M.ticks++;
  M.frame_seed = M.frame_seed * 6364136223846793005ull + 1442695040888963407ull + (uint64_t)cw_frame_index();
  if (!cw_shell_update()) return;
  if (!M.started) return;
  tg_tick(&M.g);
  if (M.replaying && !cw_input_replay_active()) {
    M.replay_match = M.g.match && (uint32_t)bk_match_hash(M.g.match) == M.want_state;
    M.replay_hash_match = cw_input_replay_hash() == M.want_input;
    M.replaying = 0;
    M.replay_done = 1;
    cw_info("sunpeaktrail replay: state %s, input hash %s", M.replay_match ? "same" : "DIFFERENT", M.replay_hash_match ? "same" : "DIFFERENT");
  }
  if (M.g.over && !M.counted) {
    M.counted = true;
    M.games_done++;
    M.done_once = 1;
  }
  if (M.g.over) {
    bool again = SUNPEAKTRAIL_AUTOPILOT && M.g.over_ticks > 240;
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
  for (int i = 0; i < TG_MAX_TARGETS; i++) {
    bool in = i < M.g.ntargets;
    const tg_target *t = &M.g.target[i];
    M.target_px[i * 2] = in ? (int32_t)t->at.x : -1, M.target_px[i * 2 + 1] = in ? (int32_t)t->at.y : -1;
    M.target_kind[i] = in ? t->kind : -1;
    M.target_value[i] = in ? t->value : -1;
    M.target_move[i] = in && t->move != BK_MOVE_NONE ? bk_move_field(t->move, 0) : 0;
    M.target_on[i] = in && t->on;
  }
  M.kinds = (int32_t)M.g.kinds_played;
  M.ready = tg_ready(&M.g);
  if (!M.g.match) return;
  const sp_state *s = &M.g.shown;
  M.round = s->round;
  M.phase = s->phase;
  M.turn = M.g.turn;
  M.decisions = M.g.decisions;
  M.cpu_moves = M.g.cpu_moves;
  M.over = M.g.over;
  M.winner = s->winner;
  M.reason = s->reason;
  M.hand = s->cur >= 0 ? sp_count(s, s->cur, Z_HAND) : 0;
  for (int p = 0; p < SP_MAX_P; p++) {
    bool in = p < s->players;
    M.togo[p] = in ? sp_goal_distance(s, p) : -1;
    M.pos[p] = in ? s->pos[p] : -1;
    M.owned[p] = in ? sp_owned(s, p) + sp_count(s, p, Z_TRAY) : -1;
    M.blocks[p] = in ? s->blocks_won[p] : -1;
  }
  M.bought = s->bought;
  M.hash = (uint32_t)bk_match_hash(M.g.match);
}

static void update(void *user, double dt) {
  (void)user;
  tg_set_canvas(&M.g, cw_r2d_canvas_size());
  if (!M.started) return;
  int seat = tg_input_seat(&M.g);
  bool person = M.g.mode == UI_SETUP || (M.g.turn >= 0 && !tg_cpu(&M.g, M.g.turn));
  if (M.g.sel && person && !tg_busy(&M.g)) bk_select_pointer(M.g.sel, seat, cw_scene_app_tree());
  if (M.g.sel) bk_select_update(M.g.sel, (float)dt);
  view_update(&M.g, (float)dt);
  M.moving = view_moving();
}

static void render(void *user, double alpha) {
  bk_prompt_pad(); /* a keyboard or mouse seat reads the pad's glyphs: the game binds no keys */
  (void)user, (void)alpha;
  cw_r2d_begin(&(cw_r2d_pass_desc){ .clear = false });
  if (M.started && cw_shell_hud_shown() && !bk_hud_hidden()) {
    cw_xform2d st = { M.g.st_u, 0, 0, M.g.st_u, M.g.st_x, M.g.st_y };
    view_accents();
    cw_r2d_set_transform(&st);
    view_hud(&M.g, 1.0f / 60.0f);
    cw_xform2d id = cw_xform2d_identity();
    cw_r2d_set_transform(&id);
  }
  if (M.started) tips_draw(&M.g, 1.0f / 60.0f); /* the tooltips in canvas pixels, over the HUD */
  cw_r2d_end();
  cw_shell_draw();
}

cw_app_desc cw_main(int argc, char **argv) {
  (void)argc, (void)argv;
  static cw_app_desc base = { .title = "Sunpeak Trail", .width = 1280, .height = 720, .init = init, .fixed_update = fixed_update,
                              .update = update, .render = render, .debug = true };
  base.save = cw_shell_save_region();
  base.save_size = cw_shell_save_region_size();
  return cw_scene_app("main.cwscene", &base);
}
