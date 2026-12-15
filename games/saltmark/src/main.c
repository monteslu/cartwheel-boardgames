/* Saltmark: send traders along the trade routes of the North Sea and the Baltic, claim them for offices and
 * abilities, and join the towns into the widest network. Two to four players, people or CPUs, at one table (rules.h
 * has the rules). rules.c is pure, game.c runs the match, view.c and hud.c draw it.
 *
 *   saltmark        the game
 *   saltmark_auto   CPUs on every seat, match after match (cart-smoke runs it)
 *
 * Test switches (cw_test_env): SALTMARK_SEATS=p,c1 (bk_lobby_test_start: p a pad, h a hot seat, c0..c2 a CPU),
 * SALTMARK_SEED=<n>, SALTMARK_FAST=1 (CPUs without pauses), SALTMARK_TEST_HIDE=<kind> (the table never offers that
 * kind of move: the every-move test's control), SALTMARK_HELP=0 (no how-to-play card at the start), SALTMARK_TEST_MUTE=1 (no sound is played: the
 * sound check's control), SALTMARK_TEST_FOOT=<n> (the bottom band's event and turn lines padded to n characters: the
 * layout check), BK_NO_HUD=1 (the launcher art: the table alone). Debug command
 * `replay`: replay the match so far from its own input recording and compare the state (sm.replay_match) and the
 * input hash (sm.replay_hash_match). */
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
#include "view_internal.h"

static struct {
  sm_game g;
  cw_tree *tree;
  cw_node world, cam;
  bool playing, fresh, started_by_env;
  uint64_t start_seed;
  int32_t phase, round, turn, acts, score[SM_MAX_P], points[SM_MAX_P], decisions, undos, pointer_picks, pad_moves, cpu_moves, matches,
      games_done, winner, help, target, target_kind, target_px[2], players, ntargets, cursor, last_kind, kinds_used;
  int32_t tkind[LY_TARGETS], tval[LY_TARGETS], tpx[LY_TARGETS * 2];
  int32_t pad_kinds[SM_KINDS], pointer_kinds[SM_KINDS], supply[SM_MAX_P], board[SM_MAX_P], offices[SM_MAX_P], ab[SM_MAX_P * SM_ABILITIES];
  int32_t traders_landed, offices_landed, claims_shown, ghost_shown, pushes_shown, label_overlaps, sounds, sound_kinds;
  float foot[SM_FOOT_FIELDS];
  uint32_t hash;
  int32_t replaying, replay_done, replay_match, replay_hash_match;
  uint32_t want_hash, want_input;
  uint8_t *recording;
  size_t recording_len;
} V;

static bool fast_mode(void) {
#ifdef SALTMARK_AUTO
  return true;
#else
  const char *f = cw_test_env("SALTMARK_FAST");
  return f && f[0] == '1';
#endif
}

static void start(int players, void *user) {
  (void)players, (void)user;
  const char *sd = cw_test_env("SALTMARK_SEED");
  V.start_seed = sd ? strtoull(sd, NULL, 10) : 2026u + (uint64_t)V.g.matches * 7919u + (uint64_t)cw_frame_index();
  sm_game_start(&V.g, V.start_seed, fast_mode());
  sm_view_start();
  V.fresh = true;
  V.replaying = V.replay_done = 0;
  cw_input_record_begin(); /* the whole match, CPU presses and pointer picks included */
}

static void pause_item(int index, void *user) {
  (void)user;
  if (index == 0) V.g.help_open = true;
}

static const char *const CREDIT_LINES[] = {
  "A trading game for two to four players, people or computer players.",
  "Code, rules, the board and all art: this repository (MIT). The board is made by games/saltmark/tools/gen-map.mjs and painted by "
  "games/saltmark/tools/make-textures.mjs; the towns, traders and offices are built by code in games/saltmark/src, and the sounds are made by "
  "games/saltmark/src/sound.c.",
  "Coastlines: Natural Earth (public domain).",
  "Font: Fira Sans (the engine's built-in sans), SIL Open Font License 1.1.",
  NULL,
};
static const bk_credits CREDITS = { .title = "Saltmark", .inspired_by = "Inspired by Hansa Teutonica (Andreas Steding)", .lines = CREDIT_LINES };

static void how_to_play(cw_vec2 canvas, void *user) {
  (void)user;
  sm_view_help_page(canvas);
}

/* the menus tick: the self-playing cart starts three CPUs when no switch did (frame 3: a host env request is in) */
static void menu_update(cw_shell_screen screen, void *user) {
  (void)user;
#ifdef SALTMARK_AUTO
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
  .surface = { 0, 0.8f, 0.28f, 0.016f },
  .test_env = "SALTMARK_SEATS", .credits = &CREDITS, .how_to_play = how_to_play, .menu_update = menu_update };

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
  sm_game_start(&V.g, V.start_seed, fast_mode());
  sm_view_start();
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
  cw_shell_desc d = { .title = "Saltmark", .subtitle = "trade routes of the North Sea and the Baltic", .start = start,
                      .pause_items = { "How to play" }, .pause_item = pause_item };
  cw_color cols[SM_MAX_P];
  for (int p = 0; p < SM_MAX_P; p++) cols[p] = cw_hex((SM_SEAT_RGB[p] << 8) | 0xff);
  bk_lobby_desc(&d, SM_MAX_P, SM_SEAT_NAMES, cols);
  bk_title_desc(&d, &TITLE);
  cw_shell_init(&d);
  V.tree = cw_scene_app_tree();
  V.world = cw_node_get(cw_tree_root(V.tree), "World");
  V.cam = cw_node_get(V.world, "Camera");
  sm_game_init(&V.g, V.world);
  sm_view_init(V.tree, V.world, V.cam, &V.g);
  cw_node_set(V.cam, "cull_layers", cw_val_int(3));
  cw_debug_i32("sm.players", &V.players);
  cw_debug_f32("bk.seat_scale", &sm_seat_scale);
  cw_debug_f32("bk.seat_cover", &sm_seat_cover);
  cw_debug_i32("sm.phase", &V.phase);
  cw_debug_i32("sm.round", &V.round);
  cw_debug_i32("sm.turn", &V.turn);
  cw_debug_i32("sm.acts", &V.acts);
  cw_debug_field("sm.score", V.score, CW_DBG_I32, SM_MAX_P);
  cw_debug_field("sm.points", V.points, CW_DBG_I32, SM_MAX_P);
  cw_debug_field("sm.supply", V.supply, CW_DBG_I32, SM_MAX_P);
  cw_debug_field("sm.board", V.board, CW_DBG_I32, SM_MAX_P);
  cw_debug_field("sm.offices", V.offices, CW_DBG_I32, SM_MAX_P);
  cw_debug_field("sm.ab", V.ab, CW_DBG_I32, SM_MAX_P * SM_ABILITIES);
  cw_debug_u32("sm.hash", &V.hash);
  cw_debug_i32("sm.decisions", &V.decisions);
  cw_debug_i32("sm.undos", &V.undos);
  cw_debug_i32("sm.pointer_picks", &V.pointer_picks);
  cw_debug_i32("sm.pad_moves", &V.pad_moves);
  cw_debug_i32("sm.cpu_moves", &V.cpu_moves);
  cw_debug_i32("sm.matches", &V.matches);
  cw_debug_i32("sm.games_done", &V.games_done);
  cw_debug_i32("sm.winner", &V.winner);
  cw_debug_i32("sm.help", &V.help);
  cw_debug_i32("sm.target", &V.target);
  cw_debug_i32("sm.target_kind", &V.target_kind);
  cw_debug_field("sm.target_px", V.target_px, CW_DBG_I32, 2);
  cw_debug_i32("sm.ntargets", &V.ntargets);
  cw_debug_i32("sm.cursor", &V.cursor);
  cw_debug_field("sm.tkind", V.tkind, CW_DBG_I32, LY_TARGETS);
  cw_debug_field("sm.tval", V.tval, CW_DBG_I32, LY_TARGETS);
  cw_debug_field("sm.tpx", V.tpx, CW_DBG_I32, LY_TARGETS * 2);
  cw_debug_field("sm.pad_kinds", V.pad_kinds, CW_DBG_I32, SM_KINDS);
  cw_debug_field("sm.pointer_kinds", V.pointer_kinds, CW_DBG_I32, SM_KINDS);
  cw_debug_i32("sm.last_kind", &V.last_kind);
  cw_debug_i32("sm.kinds_used", &V.kinds_used);
  cw_debug_i32("sm.traders_landed", &V.traders_landed);
  cw_debug_i32("sm.offices_landed", &V.offices_landed);
  cw_debug_i32("sm.claims_shown", &V.claims_shown);
  cw_debug_i32("sm.ghost_shown", &V.ghost_shown);
  cw_debug_i32("sm.pushes_shown", &V.pushes_shown);
  cw_debug_i32("sm.label_overlaps", &V.label_overlaps);
  cw_debug_i32("sm.sounds", &V.sounds);
  cw_debug_i32("sm.sound_kinds", &V.sound_kinds);
  cw_debug_field("sm.foot", V.foot, CW_DBG_F32, SM_FOOT_FIELDS);
  cw_debug_i32("sm.replaying", &V.replaying);
  cw_debug_i32("sm.replay_done", &V.replay_done);
  cw_debug_i32("sm.replay_match", &V.replay_match);
  cw_debug_i32("sm.replay_hash_match", &V.replay_hash_match);
  cw_debug_command("replay", "replay: replay the match from its start out of its own recording, then compare (sm.replay_match)", cmd_replay);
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
    cw_info("saltmark replay: state %s, input hash %s", V.replay_match ? "same" : "DIFFERENT", V.replay_hash_match ? "same" : "DIFFERENT");
  }
  cw_view3d view;
  if (cw_canvas_views3d(V.tree, &view, 1) == 1)
    for (int p = 0; p < SM_MAX_P; p++) cw_cursors_set_view(bk_select_cursors(V.g.sel), p, &view);
  sm_game_tick(&V.g);
  if (bk_match_over(V.g.match) && V.g.over_ticks > 300) {
#ifdef SALTMARK_AUTO
    start(V.g.players, NULL); /* the next match */
#else
    for (int p = 0; p < V.g.players; p++)
      if (!sm_game_is_cpu(&V.g, p) && cw_action_just_pressed(p, V.g.ok)) { start(V.g.players, NULL); break; }
#endif
  }
  const sm_state *s = sm_game_state(&V.g); /* (after a restart: the old match is freed) */
  V.players = s->players, V.phase = s->phase, V.round = s->round, V.turn = bk_match_turn(V.g.match), V.acts = s->acts;
  for (int p = 0; p < SM_MAX_P; p++) {
    bool in = p < s->players;
    V.score[p] = in ? sm_final_score(s, p) : 0;
    V.points[p] = in ? s->p[p].points : 0;
    V.supply[p] = in ? s->p[p].supply : 0;
    V.board[p] = in ? sm_traders_on_board(s, p) : 0;
    V.offices[p] = in ? sm_offices(s, p) : 0;
    for (int a = 0; a < SM_ABILITIES; a++) V.ab[p * SM_ABILITIES + a] = in ? s->p[p].ab[a] : 0;
  }
  V.hash = (uint32_t)bk_match_hash(V.g.match);
  V.decisions = V.g.decisions, V.undos = V.g.undos, V.pointer_picks = V.g.pointer_picks, V.pad_moves = V.g.pad_moves;
  V.cpu_moves = V.g.cpu_moves, V.matches = V.g.matches, V.games_done = V.g.games_done;
  V.winner = sm_winner(s);
  V.help = V.g.help_open;
  V.last_kind = V.g.last_kind;
  V.kinds_used = 0;
  for (int k = 1; k < SM_KINDS; k++) {
    V.pad_kinds[k] = V.g.pad_kinds[k], V.pointer_kinds[k] = V.g.pointer_kinds[k];
    V.kinds_used += V.g.pad_kinds[k] + V.g.pointer_kinds[k] > 0;
  }
  V.target = V.cursor = V.turn >= 0 ? bk_select_target(V.g.sel, V.turn) : -1;
  V.target_kind = sm_target_kind(&V.g, V.target);
  V.ntargets = 0;
  for (int t = 0; t < LY_TARGETS; t++) {
    V.tkind[t] = sm_target_kind(&V.g, t);
    V.tval[t] = V.tkind[t] ? (int32_t)lroundf(10.0f * sm_move_value(s, V.g.tmove[t])) : 0;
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
  if (turn >= 0 && !sm_game_is_cpu(&V.g, turn) && !V.g.help_open) bk_select_pointer(V.g.sel, turn, V.tree);
  sm_view_update((float)dt);
  const sm_view_stats *st = sm_view_stats_get();
  V.traders_landed = st->traders_landed, V.offices_landed = st->offices_landed, V.claims_shown = st->claims_shown;
  V.ghost_shown = st->ghost_shown, V.pushes_shown = st->pushes_shown, V.label_overlaps = st->label_overlaps;
  V.sounds = sm_sound_count(), V.sound_kinds = sm_sound_kinds();
  memcpy(V.foot, SV.foot, sizeof V.foot);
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
    sm_view_hud(dt, V.g.help_open, SM_SEAT_NAMES);
    cw_r2d_end();
  }
  cw_shell_draw();
}

cw_app_desc cw_main(int argc, char **argv) {
  (void)argc, (void)argv;
  static cw_app_desc base = { .title = "Saltmark", .width = 1280, .height = 720, .init = init, .fixed_update = fixed_update,
                              .update = update, .render = render, .debug = true };
  base.save = cw_shell_save_region();
  base.save_size = cw_shell_save_region_size();
  return cw_scene_app("main.cwscene", &base);
}
