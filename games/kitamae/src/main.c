/* Kitamae: send porters along the old roads and boats along the coasts of Edo-period Japan, build trading houses in
 * real towns and play a hand of cards whose patrons score at the end. Two to four players, people or CPUs, at one table
 * (rules.h has the rules). rules.c is pure, game.c runs the match, view.c and hud.c draw it.
 *
 *   kitamae        the game
 *   kitamae_auto   CPUs on every seat, match after match (cart-smoke runs it)
 *
 * Test switches (cw_test_env): KITAMAE_SEATS=p,c1 (bk_lobby_test_start: p a pad, h a hot seat, c0..c2 a CPU),
 * KITAMAE_SEED=<n>, KITAMAE_FAST=1 (CPUs without pauses), KITAMAE_TEST_HIDE=<kind> (the table never offers that
 * kind of move: the every-move test's control), KITAMAE_HELP=0 (no how-to-play card at the start), KITAMAE_TEST_MUTE=1 (no sound is played: the
 * sound check's control), KITAMAE_TEST_FOOT=<n> (the bottom band's event and turn lines padded to n characters: the
 * layout check), BK_NO_HUD=1 (the launcher art: the table alone). Debug command
 * `replay`: replay the match so far from its own input recording and compare the state (ki.replay_match) and the
 * input hash (ki.replay_hash_match). */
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
  ki_game g;
  cw_tree *tree;
  cw_node world, cam;
  bool playing, fresh, started_by_env;
  uint64_t start_seed;
  int32_t phase, turns, turn, mp, score[KI_MAX_P], money[KI_MAX_P], decisions, undos, pointer_picks, pad_moves, cpu_moves, matches,
      games_done, winner, help, target, target_kind, target_px[2], players, ntargets, cursor, last_kind, kinds_used;
  int32_t tkind[LY_TARGETS], tval[LY_TARGETS], tpx[LY_TARGETS * 2], ttype[LY_TARGETS];
  int32_t pad_kinds[KI_KINDS], pointer_kinds[KI_KINDS], houses[KI_MAX_P], board[KI_MAX_P], hand[KI_MAX_P], goods[KI_MAX_P * KI_GOODS];
  int32_t travellers_landed, houses_landed, cards_landed, seals_turned, ghost_shown, label_overlaps, focus_shown, sounds, sound_kinds;
  int32_t lifted, market[KI_MARKET], deck, end_by, hand_n;
  float foot[KI_FOOT_FIELDS];
  uint32_t hash;
  int32_t replaying, replay_done, replay_match, replay_hash_match;
  uint32_t want_hash, want_input;
  uint8_t *recording;
  size_t recording_len;
} V;

static bool fast_mode(void) {
#ifdef KITAMAE_AUTO
  return true;
#else
  const char *f = cw_test_env("KITAMAE_FAST");
  return f && f[0] == '1';
#endif
}

static void start(int players, void *user) {
  (void)players, (void)user;
  const char *sd = cw_test_env("KITAMAE_SEED");
  V.start_seed = sd ? strtoull(sd, NULL, 10) : 2026u + (uint64_t)V.g.matches * 7919u + (uint64_t)cw_frame_index();
  ki_game_start(&V.g, V.start_seed, fast_mode());
  ki_view_start();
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
  "Code, rules, the map, the cards and all art: this repository (MIT). The map is laid out by games/kitamae/tools/gen-map.mjs and painted by "
  "games/kitamae/tools/make-textures.mjs; the travellers, houses, castle and cards are built and drawn by code in games/kitamae/src, and the sounds are made by "
  "games/kitamae/src/sound.c.",
  "Coastlines: Natural Earth (public domain). Town places: public facts.",
  "Font: Fira Sans (the engine's built-in sans), SIL Open Font License 1.1.",
  NULL,
};
static const bk_credits CREDITS = { .title = "Kitamae", .inspired_by = "Inspired by Concordia (Mac Gerdts)", .lines = CREDIT_LINES };

static void how_to_play(cw_vec2 canvas, void *user) {
  (void)user;
  ki_view_help_page(canvas);
}

/* the menus tick: the self-playing cart starts three CPUs when no switch did (frame 3: a host env request is in) */
static void menu_update(cw_shell_screen screen, void *user) {
  (void)user;
#ifdef KITAMAE_AUTO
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
  .test_env = "KITAMAE_SEATS", .credits = &CREDITS, .how_to_play = how_to_play, .menu_update = menu_update };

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
  ki_game_start(&V.g, V.start_seed, fast_mode());
  ki_view_start();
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
  cw_shell_desc d = { .title = "Kitamae", .subtitle = "roads and sea lanes of Edo-period Japan", .start = start,
                      .pause_items = { "How to play" }, .pause_item = pause_item };
  cw_color cols[KI_MAX_P];
  for (int p = 0; p < KI_MAX_P; p++) cols[p] = cw_hex((KI_SEAT_RGB[p] << 8) | 0xff);
  bk_lobby_desc(&d, KI_MAX_P, KI_SEAT_NAMES, cols);
  bk_title_desc(&d, &TITLE);
  cw_shell_init(&d);
  V.tree = cw_scene_app_tree();
  V.world = cw_node_get(cw_tree_root(V.tree), "World");
  V.cam = cw_node_get(V.world, "Camera");
  ki_game_init(&V.g, V.world);
  ki_view_init(V.tree, V.world, V.cam, &V.g);
  ki_tips_init();
  cw_node_set(V.cam, "cull_layers", cw_val_int(3));
  cw_debug_i32("ki.players", &V.players);
  cw_debug_i32("ki.phase", &V.phase);
  cw_debug_i32("ki.turns", &V.turns);
  cw_debug_i32("ki.turn", &V.turn);
  cw_debug_i32("ki.mp", &V.mp);
  cw_debug_i32("ki.lifted", &V.lifted);
  cw_debug_i32("ki.deck", &V.deck);
  cw_debug_i32("ki.end_by", &V.end_by);
  cw_debug_i32("ki.hand_n", &V.hand_n);
  cw_debug_field("ki.score", V.score, CW_DBG_I32, KI_MAX_P);
  cw_debug_field("ki.money", V.money, CW_DBG_I32, KI_MAX_P);
  cw_debug_field("ki.houses", V.houses, CW_DBG_I32, KI_MAX_P);
  cw_debug_field("ki.board", V.board, CW_DBG_I32, KI_MAX_P);
  cw_debug_field("ki.hand", V.hand, CW_DBG_I32, KI_MAX_P);
  cw_debug_field("ki.goods", V.goods, CW_DBG_I32, KI_MAX_P * KI_GOODS);
  cw_debug_field("ki.market", V.market, CW_DBG_I32, KI_MARKET);
  cw_debug_u32("ki.hash", &V.hash);
  cw_debug_i32("ki.decisions", &V.decisions);
  cw_debug_i32("ki.undos", &V.undos);
  cw_debug_i32("ki.pointer_picks", &V.pointer_picks);
  cw_debug_i32("ki.pad_moves", &V.pad_moves);
  cw_debug_i32("ki.cpu_moves", &V.cpu_moves);
  cw_debug_i32("ki.matches", &V.matches);
  cw_debug_i32("ki.games_done", &V.games_done);
  cw_debug_i32("ki.winner", &V.winner);
  cw_debug_i32("ki.help", &V.help);
  cw_debug_i32("ki.target", &V.target);
  cw_debug_i32("ki.target_kind", &V.target_kind);
  cw_debug_field("ki.target_px", V.target_px, CW_DBG_I32, 2);
  cw_debug_i32("ki.ntargets", &V.ntargets);
  cw_debug_i32("ki.cursor", &V.cursor);
  cw_debug_field("ki.tkind", V.tkind, CW_DBG_I32, LY_TARGETS);
  cw_debug_field("ki.tval", V.tval, CW_DBG_I32, LY_TARGETS);
  cw_debug_field("ki.ttype", V.ttype, CW_DBG_I32, LY_TARGETS);
  cw_debug_field("ki.tpx", V.tpx, CW_DBG_I32, LY_TARGETS * 2);
  cw_debug_field("ki.pad_kinds", V.pad_kinds, CW_DBG_I32, KI_KINDS);
  cw_debug_field("ki.pointer_kinds", V.pointer_kinds, CW_DBG_I32, KI_KINDS);
  cw_debug_i32("ki.last_kind", &V.last_kind);
  cw_debug_i32("ki.kinds_used", &V.kinds_used);
  cw_debug_i32("ki.travellers_landed", &V.travellers_landed);
  cw_debug_i32("ki.houses_landed", &V.houses_landed);
  cw_debug_i32("ki.cards_landed", &V.cards_landed);
  cw_debug_i32("ki.seals_turned", &V.seals_turned);
  cw_debug_i32("ki.ghost_shown", &V.ghost_shown);
  cw_debug_i32("ki.focus_shown", &V.focus_shown);
  cw_debug_i32("ki.label_overlaps", &V.label_overlaps);
  cw_debug_i32("ki.sounds", &V.sounds);
  cw_debug_i32("ki.sound_kinds", &V.sound_kinds);
  cw_debug_field("ki.foot", V.foot, CW_DBG_F32, KI_FOOT_FIELDS);
  cw_debug_i32("ki.replaying", &V.replaying);
  cw_debug_i32("ki.replay_done", &V.replay_done);
  cw_debug_i32("ki.replay_match", &V.replay_match);
  cw_debug_i32("ki.replay_hash_match", &V.replay_hash_match);
  cw_debug_command("replay", "replay: replay the match from its start out of its own recording, then compare (ki.replay_match)", cmd_replay);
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
    cw_info("kitamae replay: state %s, input hash %s", V.replay_match ? "same" : "DIFFERENT", V.replay_hash_match ? "same" : "DIFFERENT");
  }
  cw_view3d view;
  if (cw_canvas_views3d(V.tree, &view, 1) == 1)
    for (int p = 0; p < KI_MAX_P; p++) cw_cursors_set_view(bk_select_cursors(V.g.sel), p, &view);
  ki_game_tick(&V.g);
  if (bk_match_over(V.g.match) && V.g.over_ticks > 300) {
#ifdef KITAMAE_AUTO
    start(V.g.players, NULL); /* the next match */
#else
    for (int p = 0; p < V.g.players; p++)
      if (!ki_game_is_cpu(&V.g, p) && cw_action_just_pressed(p, V.g.ok)) { start(V.g.players, NULL); break; }
#endif
  }
  const ki_state *s = ki_game_state(&V.g); /* (after a restart: the old match is freed) */
  V.players = s->players, V.phase = s->phase, V.turns = s->turns, V.turn = bk_match_turn(V.g.match), V.mp = s->mp, V.lifted = s->lifted;
  V.deck = ki_deck_left(s), V.end_by = s->end_by, V.hand_n = V.g.hand_n;
  for (int k = 0; k < KI_MARKET; k++) V.market[k] = s->market[k];
  for (int p = 0; p < KI_MAX_P; p++) {
    bool in = p < s->players;
    int8_t ids[KI_NCARD];
    V.score[p] = in ? ki_final_score(s, p) : 0;
    V.money[p] = in ? s->p[p].money : 0;
    V.houses[p] = in ? s->p[p].houses : 0;
    V.board[p] = in ? ki_on_board(s, p) : 0;
    V.hand[p] = in ? ki_hand(s, p, ids) : 0;
    for (int g = 0; g < KI_GOODS; g++) V.goods[p * KI_GOODS + g] = in ? s->p[p].goods[g] : 0;
  }
  V.hash = (uint32_t)bk_match_hash(V.g.match);
  V.decisions = V.g.decisions, V.undos = V.g.undos, V.pointer_picks = V.g.pointer_picks, V.pad_moves = V.g.pad_moves;
  V.cpu_moves = V.g.cpu_moves, V.matches = V.g.matches, V.games_done = V.g.games_done;
  V.winner = ki_winner(s);
  V.help = V.g.help_open;
  V.last_kind = V.g.last_kind;
  V.kinds_used = 0;
  for (int k = 1; k < KI_KINDS; k++) {
    V.pad_kinds[k] = V.g.pad_kinds[k], V.pointer_kinds[k] = V.g.pointer_kinds[k];
    V.kinds_used += V.g.pad_kinds[k] + V.g.pointer_kinds[k] > 0;
  }
  V.target = V.cursor = V.turn >= 0 ? bk_select_target(V.g.sel, V.turn) : -1;
  V.target_kind = ki_target_kind(&V.g, V.target);
  V.ntargets = 0;
  for (int t = 0; t < LY_TARGETS; t++) {
    V.tkind[t] = ki_target_kind(&V.g, t);
    V.tval[t] = V.tkind[t] ? (int32_t)lroundf(10.0f * ki_move_value(s, V.g.tmove[t])) : 0;
    V.ntargets += V.tkind[t] != 0;
    V.ttype[t] = V.tkind[t] == KI_MV_PLAY ? KI_CARD[ki_mv_a(V.g.tmove[t])].type : V.tkind[t] == KI_MV_CARD ? KI_CARD[s->market[ki_mv_a(V.g.tmove[t])]].type : -1;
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
  if (turn >= 0 && !ki_game_is_cpu(&V.g, turn) && !V.g.help_open) bk_select_pointer(V.g.sel, turn, V.tree);
  ki_view_update((float)dt);
  const ki_view_stats *st = ki_view_stats_get();
  V.travellers_landed = st->travellers_landed, V.houses_landed = st->houses_landed, V.cards_landed = st->cards_landed;
  V.seals_turned = st->seals_turned, V.ghost_shown = st->ghost_shown, V.label_overlaps = st->label_overlaps, V.focus_shown = st->focus_shown;
  V.sounds = ki_sound_count(), V.sound_kinds = ki_sound_kinds();
  memcpy(V.foot, KV.foot, sizeof V.foot);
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
    ki_view_hud(dt, V.g.help_open, KI_SEAT_NAMES);
    ki_tips_frame(dt, V.g.help_open || cw_shell_screen_now() != CW_SHELL_PLAY);
    cw_r2d_end();
  }
  cw_shell_draw();
}

cw_app_desc cw_main(int argc, char **argv) {
  (void)argc, (void)argv;
  static cw_app_desc base = { .title = "Kitamae", .width = 1280, .height = 720, .init = init, .fixed_update = fixed_update,
                              .update = update, .render = render, .debug = true };
  base.save = cw_shell_save_region();
  base.save_size = cw_shell_save_region_size();
  return cw_scene_app("main.cwscene", &base);
}
