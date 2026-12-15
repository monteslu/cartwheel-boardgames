/* Atlas March: raise armies, roll the dice and march across a map of the real world. Two to four players, people or
 * CPUs, at one table (rules.h has the rules). rules.c is pure, game.c runs the match, view.c and hud.c draw it.
 *
 *   atlasmarch        the game
 *   atlasmarch_auto   CPUs on every seat, match after match (cart-smoke runs it)
 *
 * Test switches (cw_test_env): ATLASMARCH_SEATS=p,c1 (bk_lobby_test_start: p a pad, h a hot seat, c0..c2 a CPU),
 * ATLASMARCH_SEED=<n>, ATLASMARCH_FAST=1 (CPUs without pauses), ATLASMARCH_GOAL=1 (a table of CPUs plays capitals),
 * ATLASMARCH_TEST_HIDE=<kind> (the table never offers that kind of move to a person: the every-move test's control),
 * ATLASMARCH_HELP=0 (no how-to-play card at the start), ATLASMARCH_ONCE=1 (one match: no next one after the end), ATLASMARCH_TEST_MUTE=1 (no sound is played: the sound check's
 * control), BK_NO_HUD=1 (the launcher art: the table alone). Debug command `replay`: replay the match so far from its
 * own input recording and compare the state (am.replay_match) and the input hash (am.replay_hash_match). */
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
  am_game g;
  cw_tree *tree;
  cw_node world, cam;
  bool playing, fresh, started_by_env;
  uint64_t start_seed;
  int32_t phase, round, turn, goal, decisions, undos, pointer_picks, pad_moves, cpu_moves, matches, games_done, winner, help, stage, steps,
      target, target_kind, target_px[2], players, ntargets, cursor, last_kind, kinds_used, pending, sets, took, sug;
  int32_t tkind[LY_TARGETS], tpx[LY_TARGETS * 2], targ[LY_TARGETS];
  int32_t pad_kinds[AM_KINDS], pointer_kinds[AM_KINDS], regions[AM_MAX_P], troops[AM_MAX_P], cards[AM_MAX_P], out[AM_MAX_P];
  int32_t owner[AM_NTERR], tr[AM_NTERR], pick[LY_HAND], overlap_pair[2];
  int32_t troops_landed, dice_thrown, takes_shown, ghost_shown, marches_shown, label_overlaps, sounds, sound_kinds, plaques, hand;
  float foot[AM_FOOT_FIELDS];
  uint32_t hash;
  int32_t replaying, replay_done, replay_match, replay_hash_match;
  uint32_t want_hash, want_input;
  uint8_t *recording;
  size_t recording_len;
} V;

static bool fast_mode(void) {
#ifdef ATLASMARCH_AUTO
  return true;
#else
  const char *f = cw_test_env("ATLASMARCH_FAST");
  return f && f[0] == '1';
#endif
}

static void start(int players, void *user) {
  (void)players, (void)user;
  const char *sd = cw_test_env("ATLASMARCH_SEED");
  V.start_seed = sd ? strtoull(sd, NULL, 10) : 2026u + (uint64_t)V.g.matches * 7919u + (uint64_t)cw_frame_index();
  am_game_start(&V.g, V.start_seed, fast_mode());
  am_view_start();
  V.fresh = true;
  V.replaying = V.replay_done = 0;
  cw_input_record_begin(); /* the whole match, CPU presses and pointer picks included */
}

static void pause_item(int index, void *user) {
  (void)user;
  if (index == 0) V.g.help_open = true;
}

static const char *const CREDIT_LINES[] = {
  "A war for the world for two to four players, people or computer players.",
  "Code, rules, the map and all art: this repository (MIT). The map is cut into regions by games/atlasmarch/tools/gen-map.mjs and "
  "painted by games/atlasmarch/tools/make-textures.mjs; the armies, dice and cards are built by code in games/atlasmarch/src, and the "
  "sounds are made by games/atlasmarch/src/sound.c.",
  "Coastlines and countries: Natural Earth (public domain).",
  "Font: Fira Sans (the engine's built-in sans), SIL Open Font License 1.1.",
  NULL,
};
static const bk_credits CREDITS = { .title = "Atlas March", .inspired_by = "Inspired by Risk (Albert Lamorisse)", .lines = CREDIT_LINES };

static void how_to_play(cw_vec2 canvas, void *user) {
  (void)user;
  am_view_help_page(canvas);
}

/* the menus tick: the self-playing cart starts three CPUs when no switch did (frame 3: a host env request is in) */
static void menu_update(cw_shell_screen screen, void *user) {
  (void)user;
#ifdef ATLASMARCH_AUTO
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
  .test_env = "ATLASMARCH_SEATS", .credits = &CREDITS, .how_to_play = how_to_play, .menu_update = menu_update };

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
  am_game_start(&V.g, V.start_seed, fast_mode());
  am_view_start();
  if (!cw_input_replay_begin(V.recording, V.recording_len)) {
    cw_reply_error(r, "the recording did not load");
    return;
  }
  V.replaying = 1;
  V.replay_done = V.replay_match = V.replay_hash_match = 0;
  cw_reply_printf(r, "{\"bytes\":%zu,\"state\":%u,\"input\":%u}", len, V.want_hash, V.want_input);
}

#define DBG_I(name, field) cw_debug_i32("am." name, &V.field)
#define DBG_A(name, field, n) cw_debug_field("am." name, V.field, CW_DBG_I32, n)
static void init(void *user) {
  (void)user;
  cw_shell_desc d = { .title = "Atlas March", .subtitle = "a war for the world", .start = start, .pause_items = { "How to play" },
                      .pause_item = pause_item };
  cw_color cols[AM_MAX_P];
  for (int p = 0; p < AM_MAX_P; p++) cols[p] = cw_hex((AM_SEAT_RGB[p] << 8) | 0xff);
  bk_lobby_desc(&d, AM_MAX_P, AM_SEAT_NAMES, cols);
  bk_title_desc(&d, &TITLE);
  cw_shell_init(&d);
  V.tree = cw_scene_app_tree();
  V.world = cw_node_get(cw_tree_root(V.tree), "World");
  V.cam = cw_node_get(V.world, "Camera");
  am_game_init(&V.g, V.world);
  am_view_init(V.tree, V.world, V.cam, &V.g);
  am_tips_init();
  cw_node_set(V.cam, "cull_layers", cw_val_int(3));
  DBG_I("players", players), DBG_I("phase", phase), DBG_I("round", round), DBG_I("turn", turn), DBG_I("goal", goal);
  DBG_I("decisions", decisions), DBG_I("undos", undos), DBG_I("pointer_picks", pointer_picks), DBG_I("pad_moves", pad_moves);
  DBG_I("cpu_moves", cpu_moves), DBG_I("matches", matches), DBG_I("games_done", games_done), DBG_I("winner", winner), DBG_I("help", help);
  DBG_I("stage", stage), DBG_I("steps", steps), DBG_I("target", target), DBG_I("target_kind", target_kind), DBG_A("target_px", target_px, 2);
  DBG_I("ntargets", ntargets), DBG_I("cursor", cursor), DBG_I("last_kind", last_kind), DBG_I("kinds_used", kinds_used);
  DBG_I("pending", pending), DBG_I("sets", sets), DBG_I("took", took), DBG_I("sug", sug);
  DBG_A("tkind", tkind, LY_TARGETS), DBG_A("targ", targ, LY_TARGETS), DBG_A("tpx", tpx, LY_TARGETS * 2);
  DBG_A("pad_kinds", pad_kinds, AM_KINDS), DBG_A("pointer_kinds", pointer_kinds, AM_KINDS);
  DBG_A("regions", regions, AM_MAX_P), DBG_A("troops", troops, AM_MAX_P), DBG_A("cards", cards, AM_MAX_P), DBG_A("out", out, AM_MAX_P);
  DBG_A("owner", owner, AM_NTERR), DBG_A("tr", tr, AM_NTERR), DBG_A("pick", pick, LY_HAND), DBG_A("overlap_pair", overlap_pair, 2);
  DBG_I("troops_landed", troops_landed), DBG_I("dice_thrown", dice_thrown), DBG_I("takes_shown", takes_shown), DBG_I("ghost_shown", ghost_shown);
  DBG_I("marches_shown", marches_shown), DBG_I("label_overlaps", label_overlaps), DBG_I("sounds", sounds), DBG_I("sound_kinds", sound_kinds);
  DBG_I("plaques", plaques), DBG_I("hand", hand);
  cw_debug_field("am.foot", V.foot, CW_DBG_F32, AM_FOOT_FIELDS);
  cw_debug_u32("am.hash", &V.hash);
  DBG_I("replaying", replaying), DBG_I("replay_done", replay_done), DBG_I("replay_match", replay_match), DBG_I("replay_hash_match", replay_hash_match);
  cw_debug_command("replay", "replay: replay the match from its start out of its own recording, then compare (am.replay_match)", cmd_replay);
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
    cw_info("atlasmarch replay: state %s, input hash %s", V.replay_match ? "same" : "DIFFERENT", V.replay_hash_match ? "same" : "DIFFERENT");
  }
  cw_view3d view;
  if (cw_canvas_views3d(V.tree, &view, 1) == 1)
    for (int p = 0; p < AM_MAX_P; p++) cw_cursors_set_view(bk_select_cursors(V.g.sel), p, &view);
  am_game_tick(&V.g);
  if (bk_match_over(V.g.match) && V.g.over_ticks > 300) {
#ifdef ATLASMARCH_AUTO
    const char *once = cw_test_env("ATLASMARCH_ONCE"); /* 1: one match only (the gates' frame budgets) */
    if (!(once && once[0] == '1')) start(V.g.players, NULL); /* the next match */
#else
    const char *once = cw_test_env("ATLASMARCH_ONCE"); /* 1: one match only (the gates' frame budgets) */
    for (int p = 0; p < V.g.players && !(once && once[0] == '1'); p++)
      if (!am_game_is_cpu(&V.g, p) && cw_action_just_pressed(p, V.g.ok)) { start(V.g.players, NULL); break; }
#endif
  }
  const am_state *s = am_game_state(&V.g);
  V.players = s->players, V.phase = s->phase, V.round = s->round, V.turn = bk_match_turn(V.g.match), V.goal = s->goal;
  V.pending = s->pending, V.sets = s->sets_traded, V.took = s->took;
  for (int p = 0; p < AM_MAX_P; p++) {
    bool in = p < s->players;
    V.regions[p] = in ? am_regions_of(s, p) : 0;
    V.troops[p] = in ? am_troops_of(s, p) : 0;
    V.cards[p] = in ? am_hand_count(s->hand[p]) : 0;
    V.out[p] = in ? s->out[p] : 0;
  }
  for (int t = 0; t < AM_NTERR; t++) V.owner[t] = s->owner[t], V.tr[t] = s->troops[t];
  V.hash = (uint32_t)bk_match_hash(V.g.match);
  V.decisions = V.g.decisions, V.undos = V.g.undos, V.pointer_picks = V.g.pointer_picks, V.pad_moves = V.g.pad_moves;
  V.cpu_moves = V.g.cpu_moves, V.matches = V.g.matches, V.games_done = V.g.games_done, V.steps = V.g.steps;
  V.winner = s->winner;
  V.help = V.g.help_open;
  V.stage = V.g.stage;
  V.last_kind = V.g.last_kind;
  V.kinds_used = 0;
  for (int k = 1; k < AM_KINDS; k++) {
    V.pad_kinds[k] = V.g.pad_kinds[k], V.pointer_kinds[k] = V.g.pointer_kinds[k];
    V.kinds_used += V.g.pad_kinds[k] + V.g.pointer_kinds[k] > 0;
  }
  V.target = V.cursor = V.turn >= 0 ? bk_select_target(V.g.sel, V.turn) : -1;
  V.target_kind = am_target_kind(&V.g, V.target);
  V.ntargets = 0;
  V.plaques = V.g.btn_n;
  V.hand = 0;
  for (int i = 0; i < LY_HAND; i++) {
    V.hand += V.g.hand_card[i] >= 0;
    V.pick[i] = V.g.hand_card[i] >= 0 && ((V.g.picked >> V.g.hand_card[i]) & 1u);
  }
  for (int t = 0; t < LY_TARGETS; t++) {
    V.tkind[t] = am_target_kind(&V.g, t);
    V.targ[t] = V.g.act[t].type == A_NONE ? -1 : t >= LY_T_BTN0 ? V.g.btn_role[t - LY_T_BTN0] : V.g.act[t].arg;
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
  if (turn >= 0 && !am_game_is_cpu(&V.g, turn) && !V.g.help_open) bk_select_pointer(V.g.sel, turn, V.tree);
  am_view_update((float)dt);
  const am_view_stats *st = am_view_stats_get();
  V.troops_landed = st->troops_landed, V.dice_thrown = st->dice_thrown, V.takes_shown = st->takes_shown;
  V.ghost_shown = st->ghost_shown, V.marches_shown = st->marches_shown, V.label_overlaps = st->label_overlaps;
  V.overlap_pair[0] = st->overlap_pair[0], V.overlap_pair[1] = st->overlap_pair[1];
  V.sounds = am_sound_count(), V.sound_kinds = am_sound_kinds();
  memcpy(V.foot, AV.foot, sizeof V.foot);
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
    am_view_hud(dt, V.g.help_open, AM_SEAT_NAMES);
    cw_r2d_end();
  }
  cw_shell_draw();
}

cw_app_desc cw_main(int argc, char **argv) {
  (void)argc, (void)argv;
  static cw_app_desc base = { .title = "Atlas March", .width = 1280, .height = 720, .init = init, .fixed_update = fixed_update,
                              .update = update, .render = render, .debug = true };
  base.save = cw_shell_save_region();
  base.save_size = cw_shell_save_region_size();
  return cw_scene_app("main.cwscene", &base);
}
