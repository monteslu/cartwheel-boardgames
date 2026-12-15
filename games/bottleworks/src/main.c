/* Bottleworks: run a soda bottling works for five rounds and finish with the most cash. Two to four players, people
 * or CPUs, at one table (rules.h has the rules). rules.c is pure, game.c runs the match, view.c and hud.c draw it.
 *
 *   bottleworks        the game
 *   bottleworks_auto   CPUs on every seat, match after match (cart-smoke runs it)
 *
 * Test switches (cw_test_env): BOTTLEWORKS_SEATS=p,c1 (bk_lobby_test_start: p a pad, h a hot seat, c0..c2 a CPU),
 * BOTTLEWORKS_SEED=<n>, BOTTLEWORKS_FAST=1 (CPUs without pauses), BOTTLEWORKS_TEST_HIDE=<kind> (the table never offers
 * that kind of move to a person: the every-move test control), BOTTLEWORKS_HELP=0 (no how-to-play card at the start),
 * BOTTLEWORKS_TEST_MUTE=1 (no sound is played), BK_NO_HUD=1 (the launcher art: the table alone). Debug command
 * `replay`: replay the match so far from its own input recording and compare the state (bw.replay_match) and the input
 * hash (bw.replay_hash_match). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/debug.h"
#include "cartwheel/platform.h"
#include "cartwheel/prompt.h"
#include "cartwheel/render3d.h"
#include "cartwheel/scene_file.h"
#include "cartwheel/ui.h"
#include "game.h"
#include "sound.h"
#include "view.h"

static struct {
  bw_game g;
  cw_tree *tree;
  cw_node world, cam;
  bool playing, fresh, started_by_env;
  uint64_t start_seed;
  int32_t phase, round, turn, price, nmarket, cash[BW_MAX_P], bottle[BW_MAX_P], store[BW_MAX_P], power[BW_MAX_P], free_crew[BW_MAX_P], temps[BW_MAX_P],
      order_tile[BW_MAX_P], kept[BW_MAX_P], placed[BW_MAX_P], decisions, undos, pointer_picks, pad_moves, cpu_moves, matches,
      games_done, winner, help, target, target_kind, target_px[2], players, ntargets, cursor, last_kind, kinds_used;
  int32_t tkind[LY_TARGETS], tval[LY_TARGETS], tpx[LY_TARGETS * 2];
  int32_t pad_kinds[BW_MV_KINDS], pointer_kinds[BW_MV_KINDS];
  int32_t tiles_landed, crew_moved, ghost_shown, machines_running, focus_shown, sounds, sound_kinds, belt_empty;
  uint32_t hash;
  int32_t replaying, replay_done, replay_match, replay_hash_match;
  uint32_t want_hash, want_input;
  uint8_t *recording;
  size_t recording_len;
} V;

static bool fast_mode(void) {
#ifdef BOTTLEWORKS_AUTO
  return true;
#else
  const char *f = cw_test_env("BOTTLEWORKS_FAST");
  return f && f[0] == '1';
#endif
}

static void start(int players, void *user) {
  (void)players, (void)user;
  const char *sd = cw_test_env("BOTTLEWORKS_SEED");
  V.start_seed = sd ? strtoull(sd, NULL, 10) : 2026u + (uint64_t)V.g.matches * 7919u + (uint64_t)cw_frame_index();
  bw_game_start(&V.g, V.start_seed, fast_mode());
  bw_view_start();
  V.fresh = true;
  V.replaying = V.replay_done = 0;
  cw_input_record_begin(); /* the whole match, CPU presses and pointer picks included */
}

static void pause_item(int index, void *user) {
  (void)user;
  if (index == 0) V.g.help_open = true;
}

static const char *const CREDIT_LINES[] = {
  "A factory game for two to four players, people or computer players.",
  "Code, rules and all art: this repository (MIT). The machines, crew and tiles are built by code in games/bottleworks/src, the "
  "floor is painted by games/bottleworks/tools/make-textures.mjs, and the sounds are made by games/bottleworks/src/sound.c.",
  "Font: Fira Sans (the engine's built-in sans), SIL Open Font License 1.1.",
  NULL,
};
static const bk_credits CREDITS = { .title = "Bottleworks", .inspired_by = "Inspired by Power Grid: Factory Manager (Friedemann Friese)", .lines = CREDIT_LINES };

static void how_to_play(cw_vec2 canvas, void *user) {
  (void)user;
  bw_view_help_page(canvas);
}

/* the menus tick: the self-playing cart starts three CPUs when no switch did (frame 3: a host env request is in) */
static void menu_update(cw_shell_screen screen, void *user) {
  (void)user;
#ifdef BOTTLEWORKS_AUTO
  if (screen == CW_SHELL_TITLE && !V.started_by_env && !bk_lobby_started_by_test() && cw_frame_index() >= 3) {
    static const int cpu[3] = { 1, 2, 0 };
    cw_shell_start_seats(3, cpu);
    V.started_by_env = true;
  }
#else
  (void)screen;
#endif
}

static const bk_title TITLE = {
  .surface = { 0, 0.8f, 0, 0.038f },
  .test_env = "BOTTLEWORKS_SEATS", .credits = &CREDITS, .how_to_play = how_to_play, .menu_update = menu_update };

static void cmd_replay(int argc, const char **argv, cw_reply *r) {
  (void)argc, (void)argv;
  if (cw_shell_screen_now() != CW_SHELL_PLAY || !cw_input_recording_active()) {
    cw_reply_error(r, "replay needs a match in play");
    return;
  }
  V.want_hash = (uint32_t)bk_match_hash(V.g.match);
  cw_input_record_end();
  V.want_input = cw_input_record_hash();
  size_t len = 0;
  const uint8_t *d = cw_input_recording(&len);
  free(V.recording);
  V.recording = malloc(len ? len : 1);
  memcpy(V.recording, d, len);
  V.recording_len = len;
  bw_game_start(&V.g, V.start_seed, fast_mode());
  bw_view_start();
  if (!cw_input_replay_begin(V.recording, V.recording_len)) {
    cw_reply_error(r, "the recording did not load");
    return;
  }
  V.replaying = 1;
  V.replay_done = V.replay_match = V.replay_hash_match = 0;
  cw_reply_printf(r, "{\"bytes\":%zu,\"state\":%u,\"input\":%u}", len, V.want_hash, V.want_input);
}

static void init(void *user) {
  (void)user;
  cw_shell_desc d = { .title = "Bottleworks", .subtitle = "a soda works, five rounds, the most cash wins", .start = start,
                      .pause_items = { "How to play" }, .pause_item = pause_item };
  cw_color cols[BW_MAX_P];
  for (int p = 0; p < BW_MAX_P; p++) cols[p] = cw_hex((BW_SEAT_RGB[p] << 8) | 0xff);
  bk_lobby_desc(&d, BW_MAX_P, BW_SEAT_NAMES, cols);
  bk_title_desc(&d, &TITLE);
  cw_shell_init(&d);
  V.tree = cw_scene_app_tree();
  V.world = cw_node_get(cw_tree_root(V.tree), "World");
  V.cam = cw_node_get(V.world, "Camera");
  bw_game_init(&V.g, V.world);
  bw_view_init(V.tree, V.world, V.cam, &V.g);
  bw_tips_init(); /* after the game's own actions: adds look */
  cw_node_set(V.cam, "cull_layers", cw_val_int(3));
  cw_debug_i32("bw.players", &V.players);
  cw_debug_i32("bw.phase", &V.phase);
  cw_debug_i32("bw.round", &V.round);
  cw_debug_i32("bw.turn", &V.turn);
  cw_debug_i32("bw.price", &V.price);
  cw_debug_i32("bw.nmarket", &V.nmarket);
  cw_debug_field("bw.cash", V.cash, CW_DBG_I32, BW_MAX_P);
  cw_debug_field("bw.bottle", V.bottle, CW_DBG_I32, BW_MAX_P);
  cw_debug_field("bw.store", V.store, CW_DBG_I32, BW_MAX_P);
  cw_debug_field("bw.power", V.power, CW_DBG_I32, BW_MAX_P);
  cw_debug_field("bw.free", V.free_crew, CW_DBG_I32, BW_MAX_P);
  cw_debug_field("bw.temps", V.temps, CW_DBG_I32, BW_MAX_P);
  cw_debug_field("bw.tile", V.order_tile, CW_DBG_I32, BW_MAX_P);
  cw_debug_field("bw.kept", V.kept, CW_DBG_I32, BW_MAX_P);
  cw_debug_field("bw.placed", V.placed, CW_DBG_I32, BW_MAX_P);
  cw_debug_u32("bw.hash", &V.hash);
  cw_debug_i32("bw.decisions", &V.decisions);
  cw_debug_i32("bw.undos", &V.undos);
  cw_debug_i32("bw.pointer_picks", &V.pointer_picks);
  cw_debug_i32("bw.pad_moves", &V.pad_moves);
  cw_debug_i32("bw.cpu_moves", &V.cpu_moves);
  cw_debug_i32("bw.matches", &V.matches);
  cw_debug_i32("bw.games_done", &V.games_done);
  cw_debug_i32("bw.winner", &V.winner);
  cw_debug_i32("bw.help", &V.help);
  cw_debug_i32("bw.target", &V.target);
  cw_debug_i32("bw.target_kind", &V.target_kind);
  cw_debug_field("bw.target_px", V.target_px, CW_DBG_I32, 2);
  cw_debug_i32("bw.ntargets", &V.ntargets);
  cw_debug_i32("bw.cursor", &V.cursor);
  cw_debug_field("bw.tkind", V.tkind, CW_DBG_I32, LY_TARGETS);
  cw_debug_field("bw.tval", V.tval, CW_DBG_I32, LY_TARGETS);
  cw_debug_field("bw.tpx", V.tpx, CW_DBG_I32, LY_TARGETS * 2);
  cw_debug_field("bw.pad_kinds", V.pad_kinds, CW_DBG_I32, BW_MV_KINDS);
  cw_debug_field("bw.pointer_kinds", V.pointer_kinds, CW_DBG_I32, BW_MV_KINDS);
  cw_debug_i32("bw.last_kind", &V.last_kind);
  cw_debug_i32("bw.kinds_used", &V.kinds_used);
  cw_debug_i32("bw.tiles_landed", &V.tiles_landed);
  cw_debug_i32("bw.crew_moved", &V.crew_moved);
  cw_debug_i32("bw.ghost_shown", &V.ghost_shown);
  cw_debug_i32("bw.belt_empty", &V.belt_empty); /* frames the market belt stood open with the market empty (it folds shut) */
  cw_debug_i32("bw.machines_running", &V.machines_running);
  cw_debug_i32("bw.focus_shown", &V.focus_shown);
  cw_debug_i32("bw.sounds", &V.sounds);
  cw_debug_i32("bw.sound_kinds", &V.sound_kinds);
  cw_debug_i32("bw.replaying", &V.replaying);
  cw_debug_i32("bw.replay_done", &V.replay_done);
  cw_debug_i32("bw.replay_match", &V.replay_match);
  cw_debug_i32("bw.replay_hash_match", &V.replay_hash_match);
  cw_debug_command("replay", "replay: replay the match from its start out of its own recording, then compare (bw.replay_match)", cmd_replay);
}

static void fixed_update(void *user, double dt) {
  (void)user, (void)dt;
  if (!cw_shell_update()) return;
  if (V.fresh) { V.fresh = false; return; } /* the start tick is not recorded: play begins at the next */
  if (V.replaying && !cw_input_replay_active()) {
    V.replay_match = (uint32_t)bk_match_hash(V.g.match) == V.want_hash;
    V.replay_hash_match = cw_input_replay_hash() == V.want_input;
    V.replaying = 0;
    V.replay_done = 1;
    cw_info("bottleworks replay: state %s, input hash %s", V.replay_match ? "same" : "DIFFERENT", V.replay_hash_match ? "same" : "DIFFERENT");
  }
  cw_view3d view;
  if (cw_canvas_views3d(V.tree, &view, 1) == 1)
    for (int p = 0; p < BW_MAX_P; p++) cw_cursors_set_view(bk_select_cursors(V.g.sel), p, &view);
  bw_game_tick(&V.g);
  if (bk_match_over(V.g.match) && V.g.over_ticks > 300) {
#ifdef BOTTLEWORKS_AUTO
    start(V.g.players, NULL); /* the next match */
#else
    for (int p = 0; p < V.g.players; p++)
      if (!bw_game_is_cpu(&V.g, p) && cw_action_just_pressed(p, V.g.ok)) { start(V.g.players, NULL); break; }
#endif
  }
  const bw_state *s = bw_game_state(&V.g); /* (after a restart: the old match is freed) */
  V.players = s->players, V.phase = s->phase, V.round = s->round, V.turn = bk_match_turn(V.g.match), V.price = s->price, V.nmarket = s->nmarket;
  for (int p = 0; p < BW_MAX_P; p++) {
    bool in = p < s->players;
    int b = 0, st = 0, pw = 0;
    if (in) bw_meters(s, p, s->p[p].run_mask, &b, &st, &pw, NULL);
    V.cash[p] = in ? s->p[p].cash : 0, V.bottle[p] = b, V.store[p] = st, V.power[p] = pw;
    V.free_crew[p] = in ? bw_free_crew(s, p) : 0, V.temps[p] = in ? s->p[p].temps : 0, V.order_tile[p] = in ? s->p[p].tile : 0;
    V.kept[p] = V.placed[p] = 0;
    for (int k = 0; in && k < BW_KEEP; k++) V.kept[p] += s->p[p].kept[k] >= 0;
    for (int k = 0; in && k < BW_BAYS; k++) V.placed[p] += s->p[p].bay[k] >= 0;
  }
  V.hash = (uint32_t)bk_match_hash(V.g.match);
  V.decisions = V.g.decisions, V.undos = V.g.undos, V.pointer_picks = V.g.pointer_picks, V.pad_moves = V.g.pad_moves;
  V.cpu_moves = V.g.cpu_moves, V.matches = V.g.matches, V.games_done = V.g.games_done;
  V.winner = bw_winner(s);
  V.help = V.g.help_open;
  V.last_kind = V.g.last_kind;
  V.kinds_used = 0;
  for (int k = 1; k < BW_MV_KINDS; k++) {
    V.pad_kinds[k] = V.g.pad_kinds[k], V.pointer_kinds[k] = V.g.pointer_kinds[k];
    V.kinds_used += V.g.pad_kinds[k] + V.g.pointer_kinds[k] > 0;
  }
  V.target = V.cursor = V.turn >= 0 ? bk_select_target(V.g.sel, V.turn) : -1;
  V.target_kind = bw_target_kind(&V.g, V.target);
  V.ntargets = 0;
  for (int t = 0; t < LY_TARGETS; t++) {
    V.tkind[t] = bw_target_kind(&V.g, t);
    V.tval[t] = V.tkind[t] ? (int32_t)lroundf(10.0f * bw_move_value(s, V.g.tmove[t])) : 0;
    V.ntargets += V.tkind[t] != 0;
    V.tpx[2 * t] = V.tpx[2 * t + 1] = -1;
    if (V.tkind[t] && V.turn >= 0) {
      cw_vec2 q = cw_cursors_screen(bk_select_cursors(V.g.sel), V.turn, t);
      V.tpx[2 * t] = (int32_t)lroundf(q.x), V.tpx[2 * t + 1] = (int32_t)lroundf(q.y);
    }
  }
  if (V.target >= 0) V.target_px[0] = V.tpx[2 * V.target], V.target_px[1] = V.tpx[2 * V.target + 1];
  V.playing = true;
}

static void update(void *user, double dt) {
  (void)user;
  if (!V.playing || !V.g.match) return;
  int turn = bk_match_turn(V.g.match);
  if (turn >= 0 && !bw_game_is_cpu(&V.g, turn) && !V.g.help_open) bk_select_pointer(V.g.sel, turn, V.tree);
  bw_view_update((float)dt);
  const bw_view_stats *st = bw_view_stats_get();
  V.tiles_landed = st->tiles_landed, V.crew_moved = st->crew_moved, V.ghost_shown = st->ghost_shown;
  V.machines_running = st->machines_running, V.focus_shown = st->focus_shown, V.belt_empty = st->belt_empty;
  V.sounds = bw_sound_count(), V.sound_kinds = bw_sound_kinds();
}

static void render(void *user, double alpha) {
  bk_prompt_pad(); /* a keyboard or mouse seat reads the pad's glyphs: the game binds no keys */
  (void)user, (void)alpha;
  static double last;
  double now = cw_time();
  float dt = last > 0 ? (float)(now - last) : 0;
  last = now;
  bool hud = !bk_hud_hidden() && cw_shell_hud_shown();
  if (V.playing && hud && (cw_shell_screen_now() == CW_SHELL_PLAY || cw_shell_screen_now() == CW_SHELL_PAUSE)) {
    cw_r2d_begin(&(cw_r2d_pass_desc){ 0 });
    bw_view_hud(dt, V.g.help_open, BW_SEAT_NAMES);
    cw_r2d_end();
  }
  cw_shell_draw();
}

cw_app_desc cw_main(int argc, char **argv) {
  (void)argc, (void)argv;
  static cw_app_desc base = { .title = "Bottleworks", .width = 1280, .height = 720, .init = init, .fixed_update = fixed_update,
                              .update = update, .render = render, .debug = true };
  base.save = cw_shell_save_region();
  base.save_size = cw_shell_save_region_size();
  return cw_scene_app("main.cwscene", &base);
}
