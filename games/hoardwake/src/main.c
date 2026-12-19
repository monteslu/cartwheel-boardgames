/* Hoardwake: the shell, the match and the table.
 *
 * Test switches (cw_test_env):
 *   HOARDWAKE_SEATS=c1,p,...  skip the menus: p a person on a pad, h a hot seat, c0..c2 a CPU (read in the menu tick, bk_title)
 *   HOARDWAKE_RIVALS=1..3     one seat alone: how many CPU rivals (the setup card's default 2), and no setup card
 *   HOARDWAKE_LEVEL=0..2      their level (the setup card's default Normal)
 *   HOARDWAKE_SEED=<n>        the match's seed (default from the frame the match began)
 *   HOARDWAKE_FAST=1          short beats (a self-playing run)
 *   HOARDWAKE_HELP=0          no how-to card when a match begins (pictures)
 *   HOARDWAKE_TEST_KIT=1      every deck also holds a Smoke Pouch, a Cleanser and a Rope Ladder, and every burglar 7 gold
 *   HOARDWAKE_TEST_HIDE_SHOP=1  the table never offers a person the shops (a play test's control)
 *   BK_NO_HUD=1               the table alone (the launcher art's key frames, tools/make-art.sh)
 * The hoardwake_auto cart starts four Normal CPUs with short beats, match after match.
 *
 * Debug fields: hoardwake.done_once (a match has ended), .games_done, .matches, .turns, .phase, .turn (the burglar to
 * move), .decisions, .cpu_moves, .over, .winner, .hash (the match's state hash, low 32 bits), .moving, .mode (UI_*),
 * .help, .cursor (the target under it), .targets and per target (64): .target_px (canvas x then y), .target_kind (TG_*),
 * .target_value, .target_move (the move kind a confirm plays, 0 none), .target_on (legal); .kinds (bit per move kind a
 * person played), .ready (a person may choose now), per burglar (4): .room, .status, .wounds, .gold, .owned (cards),
 * .carried (treasure points carried), .goods (keys + satchels + crowns bought), .score; this turn's .skill, .sword,
 * .boot, .rune; .rage, .cd_step; and the replay check's .replaying, .replay_done, .replay_match, .replay_hash_match
 * (debug command `replay`). */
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
#include "tips.h"
#include "view.h"

#ifndef HOARDWAKE_AUTOPILOT
#define HOARDWAKE_AUTOPILOT 0
#endif

static struct {
  hg_game g;
  bool started, counted;
  int32_t done_once, ticks, games_done, turns, phase, turn, decisions, cpu_moves, over, winner, matches, moving;
  int32_t mode, targets, target_px[HG_MAX_TARGETS * 2], target_kind[HG_MAX_TARGETS], target_value[HG_MAX_TARGETS];
  int32_t target_move[HG_MAX_TARGETS], target_on[HG_MAX_TARGETS], help, cursor, kinds, ready;
  int32_t room[HW_MAX_P], status[HW_MAX_P], wounds[HW_MAX_P], gold[HW_MAX_P], owned[HW_MAX_P], carried[HW_MAX_P], goods[HW_MAX_P], score[HW_MAX_P];
  int32_t skill, sword, boot, rune, rage, cd_step;
  uint32_t hash;
  uint64_t frame_seed;
  int start_seats, start_lv[HW_MAX_P], start_rivals, start_level;
  uint64_t start_seed;
  bool start_fast, start_skip;
  int32_t replaying, replay_done, replay_match, replay_hash_match;
  uint32_t want_state, want_input;
  uint8_t *recording;
} M;

static const char *const CREDIT_LINES[] = {
  "Game design, rules text, cards, the warren, code and art: Luis Montes.",
  "Made with cartwheel-engine and three.c (MIT). The board, the icons and the table are drawn by the game's own scripts;",
  "the dragon, the burglars and the props are our own models, made in Blender.",
  "Sounds are synthesised in code. Font: the engine's built-in sans.",
  NULL,
};
static const bk_credits CREDITS = { .title = "Hoardwake", .inspired_by = "Inspired by Clank!: A Deck-Building Adventure (Paul Dennen)", .lines = CREDIT_LINES };

static int env_int(const char *name, int def, int lo, int hi) {
  const char *v = cw_test_env(name);
  if (!v || !*v) return def;
  int x = atoi(v);
  if (x < lo || x > hi) CW_FATAL("hoardwake: %s=%s (%d..%d)", name, v, lo, hi);
  return x;
}

static void start(int players, void *user) {
  (void)user, (void)players;
  bk_seat seats[4];
  int n = bk_lobby_seats(seats, 4);
  int lv[HW_MAX_P], k = 0;
  for (int i = 0; i < n; i++)
    if (seats[i].kind != BK_SEAT_EMPTY) lv[k++] = seats[i].kind == BK_SEAT_CPU ? seats[i].level : -1;
  if (k < 1) CW_FATAL("hoardwake: no seats");
  const char *sd = cw_test_env("HOARDWAKE_SEED");
  uint64_t seed = sd ? (uint64_t)strtoull(sd, NULL, 10) : M.frame_seed;
  bool fast = HOARDWAKE_AUTOPILOT || cw_test_env("HOARDWAKE_FAST") != NULL;
  int rivals = env_int("HOARDWAKE_RIVALS", 2, 1, 3), level = env_int("HOARDWAKE_LEVEL", 1, 0, 2);
  bool skip = cw_test_env("HOARDWAKE_RIVALS") != NULL;
  M.start_seats = k, M.start_rivals = rivals, M.start_level = level, M.start_seed = seed, M.start_fast = fast, M.start_skip = skip;
  memcpy(M.start_lv, lv, sizeof lv);
  M.replaying = M.replay_done = 0;
  hg_test_switches(cw_test_env("HOARDWAKE_TEST_KIT") != NULL, cw_test_env("HOARDWAKE_TEST_HIDE_SHOP") != NULL);
  hg_begin(&M.g, k, lv, rivals, level, seed, fast, skip);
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
  hg_begin(&M.g, M.start_seats, M.start_lv, M.start_rivals, M.start_level, M.start_seed, M.start_fast, M.start_skip);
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
  if (HOARDWAKE_AUTOPILOT && screen == CW_SHELL_TITLE && !M.started) {
    int seats[4] = { 1, 1, 1, 1 };
    cw_shell_start_seats(4, seats);
  }
}

static const bk_title TITLE = {
  .surface = { 0, 0.8f, 0.28f, 0.016f },
  .test_env = HOARDWAKE_AUTOPILOT ? NULL : "HOARDWAKE_SEATS", .credits = &CREDITS,
                                .how_to_play = how_to_play, .menu_update = menu_update };

#define DBG_ARR(name, arr, n) cw_debug_field("hoardwake." name, arr, CW_DBG_I32, n)

static void init(void *user) {
  (void)user;
  cw_shell_desc d = { 0 };
  static const char *const NAMES[HW_MAX_P] = { "Wren", "Corvin", "Isolde", "Moth" }; /* the burglars (view.c) */
  bk_lobby_desc(&d, HW_MAX_P, NAMES, NULL);
  d.title = "Hoardwake";
  d.subtitle = "grab a treasure, keep quiet, get out";
  d.start = start;
  d.quit = quit;
  d.pause_items[0] = "How to play";
  d.pause_item = pause_item;
  d.accent = cw_hex(0xff9a50ff);
  bk_title_desc(&d, &TITLE);
  cw_shell_init(&d);
  hg_actions_init(&M.g);
  hw_tips_init(); /* after the game's own actions: adds look */
  view_init(cw_scene_app_tree(), &M.g);
  hg_set_canvas(&M.g, cw_v2(LY_CANVAS_W, LY_CANVAS_H));
  cw_debug_i32("hoardwake.ticks", &M.ticks);
  cw_debug_i32("hoardwake.games_done", &M.games_done);
  cw_debug_i32("hoardwake.done_once", &M.done_once);
  cw_debug_i32("hoardwake.matches", &M.matches);
  cw_debug_i32("hoardwake.turns", &M.turns);
  cw_debug_i32("hoardwake.phase", &M.phase);
  cw_debug_i32("hoardwake.turn", &M.turn);
  cw_debug_i32("hoardwake.decisions", &M.decisions);
  cw_debug_i32("hoardwake.cpu_moves", &M.cpu_moves);
  cw_debug_i32("hoardwake.over", &M.over);
  cw_debug_i32("hoardwake.winner", &M.winner);
  cw_debug_u32("hoardwake.hash", &M.hash);
  cw_debug_i32("hoardwake.moving", &M.moving);
  cw_debug_i32("hoardwake.mode", &M.mode);
  cw_debug_i32("hoardwake.help", &M.help);
  cw_debug_i32("hoardwake.cursor", &M.cursor);
  cw_debug_i32("hoardwake.targets", &M.targets);
  DBG_ARR("target_px", M.target_px, HG_MAX_TARGETS * 2);
  DBG_ARR("target_kind", M.target_kind, HG_MAX_TARGETS);
  DBG_ARR("target_value", M.target_value, HG_MAX_TARGETS);
  DBG_ARR("target_move", M.target_move, HG_MAX_TARGETS);
  DBG_ARR("target_on", M.target_on, HG_MAX_TARGETS);
  cw_debug_i32("hoardwake.kinds", &M.kinds);
  cw_debug_i32("hoardwake.ready", &M.ready);
  DBG_ARR("room", M.room, HW_MAX_P);
  DBG_ARR("status", M.status, HW_MAX_P);
  DBG_ARR("wounds", M.wounds, HW_MAX_P);
  DBG_ARR("gold", M.gold, HW_MAX_P);
  DBG_ARR("owned", M.owned, HW_MAX_P);
  DBG_ARR("carried", M.carried, HW_MAX_P);
  DBG_ARR("goods", M.goods, HW_MAX_P);
  DBG_ARR("score", M.score, HW_MAX_P);
  cw_debug_i32("hoardwake.skill", &M.skill);
  cw_debug_i32("hoardwake.sword", &M.sword);
  cw_debug_i32("hoardwake.boot", &M.boot);
  cw_debug_i32("hoardwake.rune", &M.rune);
  cw_debug_i32("hoardwake.rage", &M.rage);
  cw_debug_i32("hoardwake.cd_step", &M.cd_step);
  cw_debug_i32("hoardwake.replaying", &M.replaying);
  cw_debug_i32("hoardwake.replay_done", &M.replay_done);
  cw_debug_i32("hoardwake.replay_match", &M.replay_match);
  cw_debug_i32("hoardwake.replay_hash_match", &M.replay_hash_match);
  cw_debug_command("replay", "replay: replay the match from its start out of its own recording, then compare (hoardwake.replay_match)", cmd_replay);
}

static void fixed_update(void *user, double dt) {
  (void)user, (void)dt;
  M.ticks++;
  M.frame_seed = M.frame_seed * 6364136223846793005ull + 1442695040888963407ull + (uint64_t)cw_frame_index();
  if (!cw_shell_update()) return;
  if (!M.started) return;
  hg_tick(&M.g);
  if (M.replaying && !cw_input_replay_active()) {
    M.replay_match = M.g.match && (uint32_t)bk_match_hash(M.g.match) == M.want_state;
    M.replay_hash_match = cw_input_replay_hash() == M.want_input;
    M.replaying = 0;
    M.replay_done = 1;
    cw_info("hoardwake replay: state %s, input hash %s", M.replay_match ? "same" : "DIFFERENT", M.replay_hash_match ? "same" : "DIFFERENT");
  }
  if (M.g.over && !M.counted) {
    M.counted = true;
    M.games_done++;
    M.done_once = 1;
  }
  if (M.g.over) {
    bool again = HOARDWAKE_AUTOPILOT && M.g.over_ticks > 240;
    for (int i = 0; i < M.g.seats && !again; i++)
      if (M.g.seat_level[i] < 0 && M.g.over_ticks > 60 && cw_action_just_pressed(i, M.g.act[A_OK])) again = true;
    if (again) {
      M.started = false;
      cw_shell_to_title();
    }
  }
  M.mode = M.g.mode;
  M.help = M.g.help;
  M.cursor = hg_cursor(&M.g);
  M.targets = M.g.ntargets;
  for (int i = 0; i < HG_MAX_TARGETS; i++) {
    bool in = i < M.g.ntargets;
    const hg_target *t = &M.g.target[i];
    M.target_px[i * 2] = in ? (int32_t)t->at.x : -1, M.target_px[i * 2 + 1] = in ? (int32_t)t->at.y : -1;
    M.target_kind[i] = in ? t->kind : -1;
    M.target_value[i] = in ? t->value : -1;
    M.target_move[i] = in && t->move != BK_MOVE_NONE ? bk_move_field(t->move, 0) : 0;
    M.target_on[i] = in && t->on;
  }
  M.kinds = (int32_t)M.g.kinds_played;
  M.ready = hg_ready(&M.g);
  if (!M.g.match) return;
  const hw_state *s = &M.g.shown;
  M.turns = s->turns;
  M.phase = s->phase;
  M.turn = M.g.turn;
  M.decisions = M.g.decisions;
  M.cpu_moves = M.g.cpu_moves;
  M.over = M.g.over;
  M.winner = s->winner;
  for (int p = 0; p < HW_MAX_P; p++) {
    bool in = p < s->players;
    M.room[p] = in ? s->room[p] : -1;
    M.status[p] = in ? s->status[p] : -1;
    M.wounds[p] = in ? s->wounds[p] : -1;
    M.gold[p] = in ? s->gold[p] : -1;
    M.owned[p] = in ? hw_owned(s, p) : -1;
    M.carried[p] = in ? hw_carry_value(s, p) : -1;
    M.goods[p] = in ? s->keys[p] + s->satchels[p] + (s->crown_pts[p] == 0 ? 0 : s->crown_pts[p] <= 10 ? 1 : s->crown_pts[p] <= 19 ? 2 : 3) : -1;
    M.score[p] = in ? hw_score(s, p) : -1;
  }
  M.skill = s->skill, M.sword = s->sword, M.boot = s->boot, M.rune = s->rune, M.rage = s->rage, M.cd_step = s->cd_step;
  M.hash = (uint32_t)bk_match_hash(M.g.match);
}

static void update(void *user, double dt) {
  (void)user;
  hg_set_canvas(&M.g, cw_r2d_canvas_size());
  if (!M.started) return;
  int seat = hg_input_seat(&M.g);
  bool person = M.g.mode == UI_SETUP || (M.g.turn >= 0 && !hg_cpu(&M.g, M.g.turn));
  if (M.g.sel && person && !hg_busy(&M.g)) bk_select_pointer(M.g.sel, seat, cw_scene_app_tree());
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
    hw_tips_draw(&M.g, 1.0f / 60.0f); /* last, in canvas px */
  }
  cw_r2d_end();
  cw_shell_draw();
}

cw_app_desc cw_main(int argc, char **argv) {
  (void)argc, (void)argv;
  static cw_app_desc base = { .title = "Hoardwake", .width = 1280, .height = 720, .init = init, .fixed_update = fixed_update,
                              .update = update, .render = render, .debug = true };
  base.save = cw_shell_save_region();
  base.save_size = cw_shell_save_region_size();
  return cw_scene_app("main.cwscene", &base);
}
