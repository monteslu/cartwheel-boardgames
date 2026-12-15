/* Sevenfold Vale: reshape a river valley of seven lands into your folk's home and build on it. Two to four players,
 * people or CPUs, at one table (rules.h has the rules). rules.c is pure, game.c runs the match, view.c and hud.c
 * draw it.
 *
 *   sevenfoldvale        the game
 *   sevenfoldvale_auto   CPUs on every seat, match after match (cart-smoke runs it)
 *
 * Test switches (cw_test_env): SEVENFOLDVALE_SEATS=p,c1 (bk_lobby_test_start: p a pad, h a hot seat, c0..c2 a CPU),
 * SEVENFOLDVALE_SEED=<n>, SEVENFOLDVALE_FAST=1 (CPUs without pauses), SEVENFOLDVALE_NEWCOMER=1 (the cursor starts on a
 * kind of move the seat has not made yet), SEVENFOLDVALE_CLEAN=1 (no HUD: the launcher art), SEVENFOLDVALE_LINEUP=1..4 (the
 * building types side by side, the match held still: view.c; sv.lineup_* say where), SEVENFOLDVALE_TEST_ONE_MODEL=1 and
 * SEVENFOLDVALE_TEST_LIFT=<m> (controls for the building checks). Debug command `replay`:
 * replay the match so far from its own input recording and compare the state (sv.replay_match) and the input hash
 * (sv.replay_hash_match). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/debug.h"
#include "cartwheel/pick3d.h"
#include "cartwheel/platform.h"
#include "cartwheel/prompt.h"
#include "cartwheel/render3d.h"
#include "cartwheel/scene_file.h"
#include "cartwheel/ui.h"
#include "game.h"
#include "layout.h"
#include "sound.h"
#include "view.h"

static const char *const SEAT_NAMES[SV_MAX_PLAYERS] = { "Amber", "Teal", "Ivory", "Plum" };

static struct {
  sv_game g;
  cw_tree *tree;
  cw_node world, cam;
  bool playing, fresh, started_by_env;
  uint64_t start_seed;
  int32_t phase, round, turn, vp[SV_MAX_PLAYERS], decisions, undos, pointer_picks, pad_moves, cpu_moves, matches, games_done,
      winner, help, target, target_px[2], players, ntargets, nopts, over;
  int32_t pad_kinds[SV_MV_KINDS], pointer_kinds[SV_MV_KINDS];
  int32_t target_code[SV_TARGETS], tpx[SV_TARGETS * 2];
  int32_t kinds_missing, first_over, reshapes_shown, buildings_landed, ghost_shown, tokens_flown, cost_shown;
  int32_t grounded_checked, ground_gap_um;
  int32_t lineup_n, lineup_hex[SV_LINEUP], lineup_kind[SV_LINEUP], lineup_seat[SV_LINEUP], lineup_px[SV_LINEUP * 2], canvas[2];
  uint32_t hash;
  int32_t replaying, replay_done, replay_match, replay_hash_match;
  uint32_t want_hash, want_input;
  uint8_t *recording;
  size_t recording_len;
} V;

/* what the sounds last saw (update): a change since is a sound */
static struct { int turn, round, target, over; int32_t decisions, undos; bool synced; } A;

static bool env_on(const char *name) {
  const char *f = cw_test_env(name);
  return f && f[0] == '1';
}
static bool fast_mode(void) {
#ifdef SEVENFOLDVALE_AUTO
  return true;
#else
  return env_on("SEVENFOLDVALE_FAST");
#endif
}

static void start(int players, void *user) {
  (void)players, (void)user;
  const char *sd = cw_test_env("SEVENFOLDVALE_SEED");
  V.start_seed = sd ? strtoull(sd, NULL, 10) : 2026u + (uint64_t)V.g.matches * 7919u + (uint64_t)cw_frame_index();
  sv_game_start(&V.g, V.start_seed, fast_mode());
  V.g.newcomer = env_on("SEVENFOLDVALE_NEWCOMER");
  sv_view_start();
  A.synced = false;
  V.fresh = true;
  V.replaying = V.replay_done = 0;
  cw_input_record_begin(); /* the whole match, CPU presses and pointer picks included */
}

static void pause_item(int index, void *user) {
  (void)user;
  if (index == 0) V.g.help_open = true;
}

static const char *const CREDIT_LINES[] = {
  "A game of land and building for two to four players, people or computer players.",
  "Code, rules, the valley map, the folks and all art: this repository (MIT). The map comes from "
  "games/sevenfoldvale/tools/gen-map.mjs; the land, boards and tiles are drawn by code in games/sevenfoldvale/src, the buildings are "
  "our own models made in Blender (games/sevenfoldvale/models/buildings.blend), and the "
  "sounds are made by games/sevenfoldvale/src/sound.c.",
  "Font: Fira Sans (the engine's built-in sans), SIL Open Font License 1.1.",
  NULL,
};
static const bk_credits CREDITS = { .title = "Sevenfold Vale", .inspired_by = "Inspired by Terra Mystica", .lines = CREDIT_LINES };

static void how_to_play(cw_vec2 canvas, void *user) {
  (void)user;
  sv_view_help_page(canvas);
}

/* the menus tick (bk_title, after the kit reads SEVENFOLDVALE_SEATS): the self-playing cart starts three CPUs when no
 * switch did. Frame 3: a host env request (sent at frame 2) is in by then. */
static void menu_update(cw_shell_screen screen, void *user) {
  (void)user;
#ifdef SEVENFOLDVALE_AUTO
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
  .surface = { -0.271f, 1.1f, 1.45f, 0.022f },
  .test_env = "SEVENFOLDVALE_SEATS", .credits = &CREDITS, .how_to_play = how_to_play,
                                .menu_update = menu_update };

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
  sv_game_start(&V.g, V.start_seed, fast_mode());
  V.g.newcomer = env_on("SEVENFOLDVALE_NEWCOMER");
  sv_view_start();
  A.synced = false;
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
  cw_shell_desc d = { .title = "Sevenfold Vale", .subtitle = "reshape the land, raise your folk's home", .start = start,
                      .pause_items = { "How to play" }, .pause_item = pause_item };
  cw_color cols[SV_MAX_PLAYERS];
  for (int i = 0; i < SV_MAX_PLAYERS; i++) cols[i] = cw_hex((SV_SEAT_RGB[i] << 8) | 0xff);
  bk_lobby_desc(&d, SV_MAX_PLAYERS, SEAT_NAMES, cols);
  bk_title_desc(&d, &TITLE);
  cw_shell_init(&d);
  V.tree = cw_scene_app_tree();
  V.world = cw_node_get(cw_tree_root(V.tree), "World");
  V.cam = cw_node_get(V.world, "Camera");
  sv_game_init(&V.g, V.world);
  sv_view_init(V.tree, V.world, V.cam, &V.g);
  cw_node_set(V.cam, "cull_layers", cw_val_int(3));
  cw_debug_i32("sv.players", &V.players);
  cw_debug_f32("bk.seat_scale", &sv_seat_scale);
  cw_debug_f32("bk.seat_cover", &sv_seat_cover);
  cw_debug_i32("sv.phase", &V.phase);
  cw_debug_i32("sv.round", &V.round);
  cw_debug_i32("sv.turn", &V.turn);
  cw_debug_i32("sv.over", &V.over);
  cw_debug_field("sv.vp", V.vp, CW_DBG_I32, SV_MAX_PLAYERS);
  cw_debug_u32("sv.hash", &V.hash);
  cw_debug_i32("sv.decisions", &V.decisions);
  cw_debug_i32("sv.undos", &V.undos);
  cw_debug_i32("sv.pointer_picks", &V.pointer_picks);
  cw_debug_i32("sv.pad_moves", &V.pad_moves);
  cw_debug_i32("sv.cpu_moves", &V.cpu_moves);
  cw_debug_field("sv.pad_kinds", V.pad_kinds, CW_DBG_I32, SV_MV_KINDS);
  cw_debug_field("sv.pointer_kinds", V.pointer_kinds, CW_DBG_I32, SV_MV_KINDS);
  cw_debug_i32("sv.kinds_missing", &V.kinds_missing);
  cw_debug_i32("sv.first_over", &V.first_over);
  cw_debug_i32("sv.matches", &V.matches);
  cw_debug_i32("sv.games_done", &V.games_done);
  cw_debug_i32("sv.winner", &V.winner);
  cw_debug_i32("sv.help", &V.help);
  cw_debug_i32("sv.target", &V.target);
  cw_debug_field("sv.target_px", V.target_px, CW_DBG_I32, 2);
  cw_debug_i32("sv.ntargets", &V.ntargets);
  cw_debug_i32("sv.nopts", &V.nopts);
  cw_debug_field("sv.target_code", V.target_code, CW_DBG_I32, SV_TARGETS);
  cw_debug_field("sv.tpx", V.tpx, CW_DBG_I32, SV_TARGETS * 2);
  cw_debug_i32("sv.reshapes_shown", &V.reshapes_shown);
  cw_debug_i32("sv.buildings_landed", &V.buildings_landed);
  cw_debug_i32("sv.ghost_shown", &V.ghost_shown);
  cw_debug_i32("sv.tokens_flown", &V.tokens_flown);
  cw_debug_i32("sv.cost_shown", &V.cost_shown);
  cw_debug_i32("sv.grounded_checked", &V.grounded_checked);
  cw_debug_i32("sv.ground_gap_um", &V.ground_gap_um);
  cw_debug_i32("sv.lineup_n", &V.lineup_n);
  cw_debug_field("sv.lineup_hex", V.lineup_hex, CW_DBG_I32, SV_LINEUP);
  cw_debug_field("sv.lineup_kind", V.lineup_kind, CW_DBG_I32, SV_LINEUP);
  cw_debug_field("sv.lineup_seat", V.lineup_seat, CW_DBG_I32, SV_LINEUP);
  cw_debug_field("sv.lineup_px", V.lineup_px, CW_DBG_I32, SV_LINEUP * 2);
  cw_debug_field("sv.canvas", V.canvas, CW_DBG_I32, 2);
  cw_debug_i32("sv.replaying", &V.replaying);
  cw_debug_i32("sv.replay_done", &V.replay_done);
  cw_debug_i32("sv.replay_match", &V.replay_match);
  cw_debug_i32("sv.replay_hash_match", &V.replay_hash_match);
  cw_debug_command("replay", "replay: replay the match from its start out of its own recording, then compare (sv.replay_match)", cmd_replay);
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
    cw_info("sevenfoldvale replay: state %s, input hash %s", V.replay_match ? "same" : "DIFFERENT", V.replay_hash_match ? "same" : "DIFFERENT");
  }
  cw_view3d view;
  if (cw_canvas_views3d(V.tree, &view, 1) == 1)
    for (int p = 0; p < SV_MAX_PLAYERS; p++) cw_cursors_set_view(bk_select_cursors(V.g.sel), p, &view);
  int nl = sv_view_lineup(V.lineup_hex, V.lineup_kind, V.lineup_seat, SV_LINEUP);
  if (!nl) sv_game_tick(&V.g); /* the lineup holds the match still */
  V.lineup_n = nl;
  if (nl && cw_canvas_views3d(V.tree, &view, 1) == 1) { /* where each lineup hex's centre is on the canvas */
    const sv_state *s0 = sv_game_state(&V.g);
    V.canvas[0] = (int32_t)lroundf(view.rect.w), V.canvas[1] = (int32_t)lroundf(view.rect.h);
    for (int i = 0; i < nl; i++) {
      cw_vec2 q = cw_camera3d_world_to_screen(view.camera, view.rect, sv_hex_at(V.lineup_hex[i], sv_ground(s0->terrain[V.lineup_hex[i]])), NULL);
      V.lineup_px[2 * i] = (int32_t)lroundf(q.x), V.lineup_px[2 * i + 1] = (int32_t)lroundf(q.y);
    }
  }
  const sv_state *s = sv_game_state(&V.g);
  if (bk_match_over(V.g.match) && V.g.over_ticks > 360) {
#ifdef SEVENFOLDVALE_AUTO
    start(V.g.players, NULL); /* the next match */
#else
    for (int p = 0; p < V.g.players; p++)
      if (!sv_game_is_cpu(&V.g, p) && cw_action_just_pressed(p, V.g.ok)) { start(V.g.players, NULL); break; }
#endif
  }
  V.players = s->players, V.phase = s->phase, V.round = s->round, V.turn = bk_match_turn(V.g.match);
  V.over = bk_match_over(V.g.match);
  for (int p = 0; p < SV_MAX_PLAYERS; p++) V.vp[p] = p < s->players ? s->p[p].vp : 0;
  V.hash = (uint32_t)bk_match_hash(V.g.match);
  V.decisions = V.g.decisions, V.undos = V.g.undos, V.pointer_picks = V.g.pointer_picks, V.pad_moves = V.g.pad_moves;
  V.cpu_moves = V.g.cpu_moves, V.matches = V.g.matches, V.games_done = V.g.games_done;
  memcpy(V.pad_kinds, V.g.pad_kinds, sizeof V.pad_kinds);
  memcpy(V.pointer_kinds, V.g.pointer_kinds, sizeof V.pointer_kinds);
  V.kinds_missing = 0; /* kinds of move no person has made since the cart started, on the pad or with the pointer */
  for (int k = 1; k < SV_MV_KINDS; k++) V.kinds_missing += V.g.kinds_ever[k] == 0;
  if (!V.first_over && V.g.games_done) V.first_over = (int32_t)cw_frame_index(); /* the frame the first game ended (gate budgets) */
  V.winner = sv_winner(s);
  V.help = V.g.help_open;
  V.nopts = V.g.nopts;
  V.target = V.turn >= 0 ? bk_select_target(V.g.sel, V.turn) : -1;
  if (V.target >= 0) {
    cw_vec2 q = cw_cursors_screen(bk_select_cursors(V.g.sel), V.turn, V.target);
    V.target_px[0] = (int32_t)lroundf(q.x), V.target_px[1] = (int32_t)lroundf(q.y);
  }
  /* every target on now: its move (kind * 1000 + a, or -1 off) and where it sits on the canvas, for the tests */
  V.ntargets = 0;
  for (int t = 0; t < SV_TARGETS; t++) {
    bk_move m = V.g.tmove[t];
    V.target_code[t] = m == BK_MOVE_NONE ? -1 : sv_mv_kind(m) * 1000 + sv_mv_a(m);
    V.ntargets += m != BK_MOVE_NONE;
    cw_vec2 q = m != BK_MOVE_NONE && V.turn >= 0 ? cw_cursors_screen(bk_select_cursors(V.g.sel), V.turn < 0 ? 0 : V.turn, t) : cw_v2(-1, -1);
    V.tpx[2 * t] = (int32_t)lroundf(q.x), V.tpx[2 * t + 1] = (int32_t)lroundf(q.y);
  }
  V.playing = true;
}

/* the match's sounds: the cursor, confirms, take-backs, a person's turn, a new round and the end (view.c has the
 * table's own: landings, reshapes, tokens, points) */
static void sounds(void) {
  const sv_state *s = sv_game_state(&V.g);
  int turn = bk_match_turn(V.g.match), over = bk_match_over(V.g.match);
  int tg = turn >= 0 && !over ? bk_select_target(V.g.sel, turn) : -1;
  if (A.synced) {
    if (V.g.decisions > A.decisions) sv_sound_play(SV_SND_PICK, 0, sv_game_is_cpu(&V.g, A.turn) ? 0.94f : 1);
    else if (tg >= 0 && A.target >= 0 && tg != A.target && turn == A.turn) sv_sound_play(SV_SND_TICK, 0, 1);
    if (V.g.undos > A.undos) sv_sound_play(SV_SND_BACK, 0, 1);
    if (over && !A.over) sv_sound_play(SV_SND_END, 0, 1);
    else if (!over && s->round > A.round && s->round >= 1) sv_sound_play(SV_SND_ROUND, 0, 1);
    else if (!over && turn >= 0 && turn != A.turn && !sv_game_is_cpu(&V.g, turn)) sv_sound_play(SV_SND_TURN, 0, 1);
  }
  A.turn = turn, A.round = s->round, A.target = tg, A.over = over, A.decisions = V.g.decisions, A.undos = V.g.undos;
  A.synced = true;
}

static void update(void *user, double dt) {
  (void)user;
  if (!V.playing || !V.g.match) return;
  int turn = bk_match_turn(V.g.match);
  if (turn >= 0 && !sv_game_is_cpu(&V.g, turn) && !V.g.help_open) bk_select_pointer(V.g.sel, turn, V.tree);
  sv_view_update((float)dt);
  sounds();
  const sv_view_stats *st = sv_view_stats_get();
  V.reshapes_shown = st->reshapes_shown, V.buildings_landed = st->buildings_landed, V.ghost_shown = st->ghost_shown;
  V.tokens_flown = st->tokens_flown, V.cost_shown = st->cost_shown;
  V.grounded_checked = st->grounded_checked, V.ground_gap_um = st->ground_gap_um;
}

static void render(void *user, double alpha) {
  bk_prompt_pad(); /* a keyboard or mouse seat reads the pad's glyphs: the game binds no keys */
  (void)user, (void)alpha;
  static double last;
  double now = cw_time();
  float dt = last > 0 ? (float)(now - last) : 0;
  last = now;
  if (V.playing && !env_on("SEVENFOLDVALE_CLEAN") && !bk_hud_hidden() &&
      (cw_shell_screen_now() == CW_SHELL_PLAY || cw_shell_screen_now() == CW_SHELL_PAUSE) && cw_shell_hud_shown()) {
    cw_r2d_begin(&(cw_r2d_pass_desc){ 0 });
    sv_view_hud(dt, V.g.help_open, SEAT_NAMES);
    cw_r2d_end();
  }
  cw_shell_draw();
}

cw_app_desc cw_main(int argc, char **argv) {
  (void)argc, (void)argv;
  static cw_app_desc base = { .title = "Sevenfold Vale", .width = 1280, .height = 720, .init = init, .fixed_update = fixed_update,
                              .update = update, .render = render, .debug = true };
  base.save = cw_shell_save_region();
  base.save_size = cw_shell_save_region_size();
  return cw_scene_app("main.cwscene", &base);
}
