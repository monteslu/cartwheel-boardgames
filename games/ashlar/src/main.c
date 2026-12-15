/* Ashlar: lead a city-state through three ages, drafting cards from open hands to build a city and raise a wonder.
 * Two to four seats, people or CPUs, at one table; two play with a neutral third city (rules.h has the rules). rules.c is pure, game.c runs the match,
 * view.c and hud.c draw it.
 *
 *   ashlar        the game
 *   ashlar_auto   CPUs on every seat, match after match (cart-smoke runs it)
 *
 * Test switches (cw_test_env): ASHLAR_SEATS=p,c1,c1 (bk_lobby_test_start: p a pad, h a hot seat, c0..c2 a CPU; two
 * seats play the neutral-city game, one seat is filled with two Normal CPUs), ASHLAR_SEED=<n>, ASHLAR_FAST=1 (CPUs without pauses), ASHLAR_NEWCOMER=1
 * (a person's cursor starts on a kind of move not made yet), ASHLAR_TEST_HIDE=<kind> (the table never offers a person
 * that kind of move: the every-move test's control), ASHLAR_HELP=0 (no how-to-play card at the start),
 * ASHLAR_TEST_MUTE=1 (no sound: the sound check's control), ASHLAR_PAUSE_AT=<age>:<pick> (play stops there: the art's moments), ASHLAR_ONE_MATCH=1 (the self-playing cart stops after one
 * game), BK_NO_HUD=1 (the launcher art: the table alone). Debug command `replay`: replay the match so far from its own
 * input recording and compare the state (as.replay_match) and the input hash (as.replay_hash_match). */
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
  as_game g;
  cw_tree *tree;
  cw_node world, cam;
  bool playing, fresh, started_by_env;
  uint64_t start_seed;
  int32_t players, people, neutral, neutral_turn, t_build, phase, age, pick, turn, first, score[AS_MAX_P], coins[AS_MAX_P], stages[AS_MAX_P], shields[AS_MAX_P], city[AS_MAX_P],
      civ[AS_MAX_P], hand[AS_MAX_P], decisions, undos, pointer_picks, pad_moves, cpu_moves, matches, games_done, winner, help, target,
      target_kind, ntargets, last_kind, kinds_used, kinds_missing, banner, first_over, sounds, sound_kinds;
  int32_t slot_kinds[AS_HAND_CAP], tkind[LY_TARGETS], tpx[LY_TARGETS * 2], pad_kinds[AS_KINDS_N], pointer_kinds[AS_KINDS_N];
  int32_t seat_scale[AS_MAX_P], seat_cover;
  int32_t cards_landed, stages_landed, ghost_shown, coins_flown, battles_shown, lifted_px_w, small_px_w;
  uint32_t hash;
  int32_t replaying, replay_done, replay_match, replay_hash_match;
  uint32_t want_hash, want_input;
  uint8_t *recording;
  size_t recording_len;
} V;

static bool fast_mode(void) {
#ifdef ASHLAR_AUTO
  return true;
#else
  const char *f = cw_test_env("ASHLAR_FAST");
  return f && f[0] == '1';
#endif
}

static void start(int players, void *user) {
  (void)players, (void)user;
  const char *sd = cw_test_env("ASHLAR_SEED");
  V.start_seed = sd ? strtoull(sd, NULL, 10) + (uint64_t)V.g.matches * 7919u : 2026u + (uint64_t)V.g.matches * 7919u + (uint64_t)cw_frame_index();
  as_game_start(&V.g, V.start_seed, fast_mode());
  as_view_start();
  V.fresh = true;
  V.replaying = V.replay_done = 0;
  cw_input_record_begin(); /* the whole match, CPU presses and pointer picks included */
}

static void pause_item(int index, void *user) {
  (void)user;
  if (index == 0) V.g.help_open = true;
}

static const char *const CREDIT_LINES[] = {
  "A card-drafting game of city-states and wonders for two to four players, people or computer players.",
  "Code, rules and all art: this repository (MIT). The cards, icons and table are drawn and built by code in games/ashlar/src, the wonders "
  "are our own models made in Blender (games/ashlar/models/wonders.blend), and the sounds are made by games/ashlar/src/sound.c.",
  "One change from the original: every hand lies face up, and the picks of a round go one seat at a time.",
  "Two players play the original's two-player variant: a neutral third city between them, played each round by whoever holds its marker.",
  "Font: Fira Sans (the engine's built-in sans), SIL Open Font License 1.1.",
  NULL,
};
static const bk_credits CREDITS = { .title = "Ashlar", .inspired_by = "Inspired by 7 Wonders (Antoine Bauza)", .lines = CREDIT_LINES };

static void how_to_play(cw_vec2 canvas, void *user) {
  (void)user;
  as_view_help_page(canvas);
}

static void menu_update(cw_shell_screen screen, void *user) {
  (void)user;
#ifdef ASHLAR_AUTO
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
  .surface = { -0.0035f, 0.75f, -1.5f, 0.011f },
  .test_env = "ASHLAR_SEATS", .credits = &CREDITS, .how_to_play = how_to_play, .menu_update = menu_update };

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
  as_game_start(&V.g, V.start_seed, fast_mode());
  as_view_start();
  if (!cw_input_replay_begin(V.recording, V.recording_len)) {
    cw_reply_error(r, "the recording did not load");
    return;
  }
  V.replaying = 1;
  V.replay_done = V.replay_match = V.replay_hash_match = 0;
  cw_reply_printf(r, "{\"bytes\":%zu,\"state\":%u,\"input\":%u}", len, V.want_hash, V.want_input);
}

#define DBG_I(n, f) cw_debug_i32("as." n, &V.f)
#define DBG_A(n, f, k) cw_debug_field("as." n, V.f, CW_DBG_I32, k)

static void init(void *user) {
  (void)user;
  cw_shell_desc d = { .title = "Ashlar", .subtitle = "city-states, open hands and wonders over three ages", .start = start,
                      .pause_items = { "How to play" }, .pause_item = pause_item };
  cw_color cols[AS_MAX_P];
  for (int p = 0; p < AS_MAX_P; p++) cols[p] = cw_hex((AS_SEAT_RGB[p] << 8) | 0xff);
  bk_lobby_desc(&d, AS_MAX_P, AS_SEAT_NAMES, cols);
  bk_title_desc(&d, &TITLE);
  cw_shell_init(&d);
  V.tree = cw_scene_app_tree();
  V.world = cw_node_get(cw_tree_root(V.tree), "World");
  V.cam = cw_node_get(V.world, "Camera");
  cw_node3d_look_at(V.cam, (t3_vec3){ 0, 0, 0.9f }, (t3_vec3){ 0, 1, 0 });
  as_game_init(&V.g, V.world);
  as_view_init(V.tree, V.world, V.cam, &V.g);
  DBG_I("players", players), DBG_I("people", people), DBG_I("neutral", neutral), DBG_I("neutral_turn", neutral_turn), DBG_I("t_build", t_build);
  DBG_I("phase", phase), DBG_I("age", age), DBG_I("pick", pick), DBG_I("turn", turn), DBG_I("first", first);
  DBG_A("score", score, AS_MAX_P), DBG_A("coins", coins, AS_MAX_P), DBG_A("stages", stages, AS_MAX_P), DBG_A("shields", shields, AS_MAX_P);
  DBG_A("city", city, AS_MAX_P), DBG_A("civ", civ, AS_MAX_P), DBG_A("hand", hand, AS_MAX_P);
  cw_debug_u32("as.hash", &V.hash);
  DBG_I("decisions", decisions), DBG_I("undos", undos), DBG_I("pointer_picks", pointer_picks), DBG_I("pad_moves", pad_moves);
  DBG_I("cpu_moves", cpu_moves), DBG_I("matches", matches), DBG_I("games_done", games_done), DBG_I("winner", winner), DBG_I("help", help);
  DBG_I("target", target), DBG_I("target_kind", target_kind), DBG_I("ntargets", ntargets), DBG_I("last_kind", last_kind);
  DBG_I("kinds_used", kinds_used), DBG_I("kinds_missing", kinds_missing), DBG_I("banner", banner), DBG_I("first_over", first_over), DBG_I("sounds", sounds), DBG_I("sound_kinds", sound_kinds);
  DBG_A("tkind", tkind, LY_TARGETS), DBG_A("slot_kinds", slot_kinds, AS_HAND_CAP), DBG_A("tpx", tpx, LY_TARGETS * 2), DBG_A("pad_kinds", pad_kinds, AS_KINDS_N);
  DBG_A("pointer_kinds", pointer_kinds, AS_KINDS_N);
  DBG_I("cards_landed", cards_landed), DBG_I("stages_landed", stages_landed), DBG_I("ghost_shown", ghost_shown);
  DBG_I("coins_flown", coins_flown), DBG_I("battles_shown", battles_shown), DBG_I("lifted_px_w", lifted_px_w), DBG_I("small_px_w", small_px_w);
  cw_debug_field("bk.seat_scale", V.seat_scale, CW_DBG_I32, AS_MAX_P); /* each seat's tableau scale, x1000 */
  cw_debug_i32("bk.seat_cover", &V.seat_cover);                        /* the screen share the seats' mats cover, per mille */
  DBG_I("replaying", replaying), DBG_I("replay_done", replay_done), DBG_I("replay_match", replay_match), DBG_I("replay_hash_match", replay_hash_match);
  cw_debug_command("replay", "replay: replay the match from its start out of its own recording, then compare (as.replay_match)", cmd_replay);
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
    cw_info("ashlar replay: state %s, input hash %s", V.replay_match ? "same" : "DIFFERENT", V.replay_hash_match ? "same" : "DIFFERENT");
  }
  cw_view3d view;
  if (cw_canvas_views3d(V.tree, &view, 1) == 1)
    for (int p = 0; p < AS_MAX_P; p++) cw_cursors_set_view(bk_select_cursors(V.g.sel), p, &view);
  as_game_tick(&V.g);
  if (bk_match_over(V.g.match) && V.first_over == 0) V.first_over = (int32_t)cw_frame_index();
  if (bk_match_over(V.g.match) && V.g.over_ticks > 360) {
#ifdef ASHLAR_AUTO
    const char *one = cw_test_env("ASHLAR_ONE_MATCH");
    if (!(one && one[0] == '1')) start(V.g.players, NULL); /* the next match */
#else
    for (int p = 0; p < V.g.players; p++)
      if (!as_game_is_cpu(&V.g, p) && cw_action_just_pressed(p, V.g.ok)) { start(V.g.players, NULL); break; }
#endif
  }
  const as_state *s = as_game_state(&V.g);
  V.people = s->people, V.neutral = s->neutral, V.neutral_turn = (s->phase == AS_PH_PICK || s->phase == AS_PH_ACT) && as_neutral_turn(s);
  V.t_build = LY_T_BUILD;
  V.players = s->players, V.phase = s->phase, V.age = s->age, V.pick = s->pick, V.turn = bk_match_turn(V.g.match), V.first = s->first;
  for (int p = 0; p < AS_MAX_P; p++) {
    bool in = p < s->players;
    V.score[p] = in ? as_score(s, p).total : 0;
    V.coins[p] = in ? s->p[p].coins : 0;
    V.stages[p] = in ? s->p[p].stages : 0;
    V.shields[p] = in ? as_shields(s, p) : 0;
    V.city[p] = in ? s->p[p].city_n : 0;
    V.civ[p] = in ? s->p[p].civ : -1;
    V.hand[p] = in ? s->p[p].hand_n : 0;
  }
  V.hash = (uint32_t)bk_match_hash(V.g.match);
  V.decisions = V.g.decisions, V.undos = V.g.undos, V.pointer_picks = V.g.pointer_picks, V.pad_moves = V.g.pad_moves;
  V.cpu_moves = V.g.cpu_moves, V.matches = V.g.matches, V.games_done = V.g.games_done;
  V.winner = as_winner(s);
  V.help = V.g.help_open;
  V.last_kind = V.g.last_kind;
  V.kinds_used = V.kinds_missing = 0;
  for (int k = 1; k < AS_KINDS_N; k++) {
    V.pad_kinds[k] = V.g.pad_kinds[k], V.pointer_kinds[k] = V.g.pointer_kinds[k];
    if (k >= AS_KINDS_3P && s->neutral < 0) continue; /* the neutral city's kinds exist at two players only */
    V.kinds_used += V.g.pad_kinds[k] + V.g.pointer_kinds[k] > 0;
    V.kinds_missing += V.g.pad_kinds[k] + V.g.pointer_kinds[k] == 0;
  }
  for (int i = 0; i < AS_HAND_CAP; i++)
    V.slot_kinds[i] = V.turn >= 0 && s->phase == AS_PH_PICK && i < s->p[V.turn].hand_n ? (int32_t)as_card_kinds(s, i) : 0;
  V.target = V.turn >= 0 ? bk_select_target(V.g.sel, V.turn) : -1;
  V.target_kind = as_target_kind(&V.g, V.target);
  V.ntargets = 0;
  for (int t = 0; t < LY_TARGETS; t++) {
    V.tkind[t] = as_target_kind(&V.g, t);
    V.ntargets += V.tkind[t] != 0;
    V.tpx[2 * t] = V.tpx[2 * t + 1] = -1;
    if (V.tkind[t] && V.turn >= 0) {
      cw_vec2 q = cw_cursors_screen(bk_select_cursors(V.g.sel), V.turn, t);
      V.tpx[2 * t] = (int32_t)lroundf(q.x), V.tpx[2 * t + 1] = (int32_t)lroundf(q.y);
    }
  }
  V.playing = true;
}

static void update(void *user, double dt) {
  (void)user;
  if (!V.playing || !V.g.match) return;
  int turn = bk_match_turn(V.g.match);
  if (turn >= 0 && !as_game_is_cpu(&V.g, turn) && !V.g.help_open) bk_select_pointer(V.g.sel, turn, V.tree);
  as_view_update((float)dt);
  const as_view_stats *st = as_view_stats_get();
  V.cards_landed = st->cards_landed, V.stages_landed = st->stages_landed, V.ghost_shown = st->ghost_shown;
  V.coins_flown = st->coins_flown, V.battles_shown = st->battles_shown, V.lifted_px_w = st->lifted_px_w, V.small_px_w = st->small_px_w;
  for (int p = 0; p < AS_MAX_P; p++) V.seat_scale[p] = st->seat_scale[p];
  V.seat_cover = st->seat_cover;
  V.sounds = as_sound_count(), V.sound_kinds = as_sound_kinds();
  V.banner = AV.banner_t > 0;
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
    as_view_hud(dt, V.g.help_open);
    cw_r2d_end();
  }
  cw_shell_draw();
}

cw_app_desc cw_main(int argc, char **argv) {
  (void)argc, (void)argv;
  static cw_app_desc base = { .title = "Ashlar", .width = 1280, .height = 720, .init = init, .fixed_update = fixed_update,
                              .update = update, .render = render, .debug = true };
  base.save = cw_shell_save_region();
  base.save_size = cw_shell_save_region_size();
  return cw_scene_app("main.cwscene", &base);
}
