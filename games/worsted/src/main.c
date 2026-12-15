/* Worsted: build mills, works, potteries, collieries, ironworks and breweries across the West Riding of Yorkshire, join
 * them by canal and then by railway, and sell to the outside markets over two eras. Two to four players, people or CPUs,
 * at one table, every hand face up (rules.h has the rules). rules.c is pure, game.c runs the match, view.c and hud.c
 * draw it.
 *
 *   worsted        the game
 *   worsted_auto   CPUs on every seat, match after match (cart-smoke runs it)
 *
 * Test switches (cw_test_env): WORSTED_SEATS=p,c1 (bk_lobby_test_start: p a pad, h a hot seat, c0..c2 a CPU),
 * WORSTED_SEED=<n>, WORSTED_FAST=1 (CPUs without pauses), WORSTED_TEST_HIDE=<kind> (the table never offers that kind of
 * move to a person: the every-move test's control), WORSTED_HELP=0 (no how-to-play card at the start),
 * WORSTED_TEST_MUTE=1 (no sound is played: the sound check's control), WORSTED_TEST_FOOT=<n> (the bottom band's lines
 * padded to n characters: the layout check), WORSTED_TEST_NO_ANISO=1 (the board and the table without anisotropic
 * filtering), BK_TEST_FACE_FLAT=1 (card and tile faces without their mipmapped copy: bk_card.c), BK_NO_HUD=1 (the launcher art: the table alone). Debug command `replay`:
 * replay the match so far from its own input recording and compare the state (wo.replay_match) and the input hash
 * (wo.replay_hash_match). */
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
  wo_game g;
  cw_tree *tree;
  cw_node world, cam;
  bool playing, fresh, started_by_env;
  uint64_t start_seed;
  int32_t players, era, round, phase, turn, acts, decisions, undos, pointer_picks, pad_moves, cpu_moves, matches, games_done, winner, help;
  int32_t vp[WO_MAX_P], money[WO_MAX_P], income[WO_MAX_P], hand[WO_MAX_P], tiles[WO_MAX_P], flipped[WO_MAX_P], links[WO_MAX_P];
  int32_t target, target_kind, target_px[2], ntargets, cursor, last_kind, kinds_used, deck, coal_mkt, iron_mkt;
  int32_t tkind[LY_TARGETS], tval[LY_TARGETS], tpx[LY_TARGETS * 2], tbonus[LY_TARGETS], tplace[LY_TARGETS * 2];
  int32_t pad_kinds[WO_KINDS], pointer_kinds[WO_KINDS];
  int32_t buildings_landed, links_landed, ghost_shown, smoke_puffs, label_overlaps, focus_shown, cards_shown, sounds, sound_kinds;
  float foot[WO_FOOT_FIELDS];
  uint32_t hash;
  int32_t replaying, replay_done, replay_match, replay_hash_match;
  uint32_t want_hash, want_input;
  uint8_t *recording;
  size_t recording_len;
} V;

static bool fast_mode(void) {
#ifdef WORSTED_AUTO
  return true;
#else
  const char *f = cw_test_env("WORSTED_FAST");
  return f && f[0] == '1';
#endif
}

static void start(int players, void *user) {
  (void)players, (void)user;
  const char *sd = cw_test_env("WORSTED_SEED");
  V.start_seed = sd ? strtoull(sd, NULL, 10) : 2026u + (uint64_t)V.g.matches * 7919u + (uint64_t)cw_frame_index();
  wo_game_start(&V.g, V.start_seed, fast_mode());
  wo_view_start();
  V.fresh = true;
  V.replaying = V.replay_done = 0;
  cw_input_record_begin(); /* the whole match, CPU presses and pointer picks included */
}

static void pause_item(int index, void *user) {
  (void)user;
  if (index == 0) V.g.help_open = true;
}

static const char *const CREDIT_LINES[] = {
  "An economic game of the industrial West Riding for two to four players, people or computer players.",
  "Code, rules, the board and all art: this repository (MIT). The board is laid out by games/worsted/tools/gen-map.mjs from the real "
  "places, waterways and early railways of the West Riding and painted by games/worsted/tools/make-textures.mjs; the mills, works, "
  "kilns, pits, furnaces, breweries, boats and trains are built by code in games/worsted/src, and the sounds are made by games/worsted/src/sound.c.",
  "Font: Fira Sans (the engine's built-in sans), SIL Open Font License 1.1.",
  NULL,
};
static const bk_credits CREDITS = { .title = "Worsted", .inspired_by = "Inspired by Brass: Birmingham (Gavan Brown, Matt Tolman, Martin Wallace)", .lines = CREDIT_LINES };

static void how_to_play(cw_vec2 canvas, void *user) {
  (void)user;
  wo_view_help_page(canvas);
}

/* the menus tick: the self-playing cart starts three CPUs when no switch did (frame 3: a host env request is in) */
static void menu_update(cw_shell_screen screen, void *user) {
  (void)user;
#ifdef WORSTED_AUTO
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
  .test_env = "WORSTED_SEATS", .credits = &CREDITS, .how_to_play = how_to_play, .menu_update = menu_update };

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
  wo_game_start(&V.g, V.start_seed, fast_mode());
  wo_view_start();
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
  cw_shell_desc d = { .title = "Worsted", .subtitle = "mills, canals and railways of the West Riding", .start = start,
                      .pause_items = { "How to play" }, .pause_item = pause_item };
  cw_color cols[WO_MAX_P];
  for (int p = 0; p < WO_MAX_P; p++) cols[p] = cw_hex((WO_SEAT_RGB[p] << 8) | 0xff);
  bk_lobby_desc(&d, WO_MAX_P, WO_SEAT_NAMES, cols);
  bk_title_desc(&d, &TITLE);
  cw_shell_init(&d);
  V.tree = cw_scene_app_tree();
  V.world = cw_node_get(cw_tree_root(V.tree), "World");
  V.cam = cw_node_get(V.world, "Camera");
  wo_game_init(&V.g, V.world);
  wo_view_init(V.tree, V.world, V.cam, &V.g);
  wo_tips_init();
  cw_node_set(V.cam, "cull_layers", cw_val_int(3));
  cw_debug_i32("wo.players", &V.players);
  cw_debug_i32("wo.era", &V.era);
  cw_debug_i32("wo.round", &V.round);
  cw_debug_i32("wo.phase", &V.phase);
  cw_debug_i32("wo.turn", &V.turn);
  cw_debug_i32("wo.acts", &V.acts);
  cw_debug_field("wo.vp", V.vp, CW_DBG_I32, WO_MAX_P);
  cw_debug_field("wo.money", V.money, CW_DBG_I32, WO_MAX_P);
  cw_debug_field("wo.income", V.income, CW_DBG_I32, WO_MAX_P);
  cw_debug_field("wo.hand", V.hand, CW_DBG_I32, WO_MAX_P);
  cw_debug_field("wo.tiles", V.tiles, CW_DBG_I32, WO_MAX_P);
  cw_debug_field("wo.flipped", V.flipped, CW_DBG_I32, WO_MAX_P);
  cw_debug_field("wo.links", V.links, CW_DBG_I32, WO_MAX_P);
  cw_debug_i32("wo.deck", &V.deck);
  cw_debug_i32("wo.coal_mkt", &V.coal_mkt);
  cw_debug_i32("wo.iron_mkt", &V.iron_mkt);
  cw_debug_u32("wo.hash", &V.hash);
  cw_debug_i32("wo.decisions", &V.decisions);
  cw_debug_i32("wo.undos", &V.undos);
  cw_debug_i32("wo.pointer_picks", &V.pointer_picks);
  cw_debug_i32("wo.pad_moves", &V.pad_moves);
  cw_debug_i32("wo.cpu_moves", &V.cpu_moves);
  cw_debug_i32("wo.matches", &V.matches);
  cw_debug_i32("wo.games_done", &V.games_done);
  cw_debug_i32("wo.winner", &V.winner);
  cw_debug_i32("wo.help", &V.help);
  cw_debug_i32("wo.target", &V.target);
  cw_debug_i32("wo.target_kind", &V.target_kind);
  cw_debug_field("wo.target_px", V.target_px, CW_DBG_I32, 2);
  cw_debug_i32("wo.ntargets", &V.ntargets);
  cw_debug_i32("wo.cursor", &V.cursor);
  cw_debug_field("wo.tkind", V.tkind, CW_DBG_I32, LY_TARGETS);
  cw_debug_field("wo.tval", V.tval, CW_DBG_I32, LY_TARGETS);
  cw_debug_field("wo.tpx", V.tpx, CW_DBG_I32, LY_TARGETS * 2);
  cw_debug_field("wo.tbonus", V.tbonus, CW_DBG_I32, LY_TARGETS);
  cw_debug_field("wo.tplace", V.tplace, CW_DBG_I32, LY_TARGETS * 2);
  cw_debug_field("wo.pad_kinds", V.pad_kinds, CW_DBG_I32, WO_KINDS);
  cw_debug_field("wo.pointer_kinds", V.pointer_kinds, CW_DBG_I32, WO_KINDS);
  cw_debug_i32("wo.last_kind", &V.last_kind);
  cw_debug_i32("wo.kinds_used", &V.kinds_used);
  cw_debug_i32("wo.buildings_landed", &V.buildings_landed);
  cw_debug_i32("wo.links_landed", &V.links_landed);
  cw_debug_i32("wo.ghost_shown", &V.ghost_shown);
  cw_debug_i32("wo.smoke_puffs", &V.smoke_puffs);
  cw_debug_i32("wo.label_overlaps", &V.label_overlaps);
  cw_debug_i32("wo.focus_shown", &V.focus_shown);
  cw_debug_i32("wo.cards_shown", &V.cards_shown);
  cw_debug_i32("wo.sounds", &V.sounds);
  cw_debug_i32("wo.sound_kinds", &V.sound_kinds);
  cw_debug_field("wo.foot", V.foot, CW_DBG_F32, WO_FOOT_FIELDS);
  cw_debug_i32("wo.replaying", &V.replaying);
  cw_debug_i32("wo.replay_done", &V.replay_done);
  cw_debug_i32("wo.replay_match", &V.replay_match);
  cw_debug_i32("wo.replay_hash_match", &V.replay_hash_match);
  cw_debug_command("replay", "replay: replay the match from its start out of its own recording, then compare (wo.replay_match)", cmd_replay);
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
    cw_info("worsted replay: state %s, input hash %s", V.replay_match ? "same" : "DIFFERENT", V.replay_hash_match ? "same" : "DIFFERENT");
  }
  cw_view3d view;
  if (cw_canvas_views3d(V.tree, &view, 1) == 1)
    for (int p = 0; p < WO_MAX_P; p++) cw_cursors_set_view(bk_select_cursors(V.g.sel), p, &view);
  wo_game_tick(&V.g);
  if (bk_match_over(V.g.match) && V.g.over_ticks > 300) {
#ifdef WORSTED_AUTO
    start(V.g.players, NULL); /* the next match */
#else
    for (int p = 0; p < V.g.players; p++)
      if (!wo_game_is_cpu(&V.g, p) && cw_action_just_pressed(p, V.g.ok)) { start(V.g.players, NULL); break; }
#endif
  }
  const wo_state *s = wo_game_state(&V.g); /* (after a restart: the old match is freed) */
  V.players = s->players, V.era = s->era, V.round = s->round, V.phase = s->phase, V.acts = s->acts;
  V.turn = bk_match_over(V.g.match) ? -1 : bk_match_turn(V.g.match);
  for (int p = 0; p < WO_MAX_P; p++) {
    bool in = p < s->players;
    V.vp[p] = in ? s->p[p].vp : 0;
    V.money[p] = in ? s->p[p].money : 0;
    V.income[p] = in ? wo_income_level(s->p[p].inc) : 0;
    V.hand[p] = in ? wo_hand_count(s, p) : 0;
    V.tiles[p] = V.flipped[p] = V.links[p] = 0;
  }
  for (int k = 0; k < WO_NSLOT; k++)
    if (s->slot_owner[k] >= 0) V.tiles[s->slot_owner[k]]++, V.flipped[s->slot_owner[k]] += s->slot_flip[k];
  for (int l = 0; l < WO_NLINE; l++)
    if (s->link[l] >= 0) V.links[s->link[l]]++;
  V.deck = wo_deck_count(s), V.coal_mkt = s->coal_mkt, V.iron_mkt = s->iron_mkt;
  V.hash = (uint32_t)bk_match_hash(V.g.match);
  V.decisions = V.g.decisions, V.undos = V.g.undos, V.pointer_picks = V.g.pointer_picks, V.pad_moves = V.g.pad_moves;
  V.cpu_moves = V.g.cpu_moves, V.matches = V.g.matches, V.games_done = V.g.games_done;
  V.winner = wo_winner(s);
  V.help = V.g.help_open;
  V.last_kind = V.g.last_kind;
  V.kinds_used = 0;
  for (int k = 1; k < WO_KINDS; k++) {
    V.pad_kinds[k] = V.g.pad_kinds[k], V.pointer_kinds[k] = V.g.pointer_kinds[k];
    V.kinds_used += V.g.pad_kinds[k] + V.g.pointer_kinds[k] > 0;
  }
  V.target = V.cursor = V.turn >= 0 ? bk_select_target(V.g.sel, V.turn) : -1;
  V.target_kind = wo_target_kind(&V.g, V.target);
  V.ntargets = 0;
  /* the table's rating of each lit choice, worked out once per layout (it applies each move) */
  static int32_t rated_for = -2;
  static uint32_t rated_hash;
  bool rate = rated_for != V.g.targets_for || rated_hash != V.hash;
  rated_for = V.g.targets_for, rated_hash = V.hash;
  for (int t = 0; t < LY_TARGETS; t++) {
    V.tkind[t] = wo_target_kind(&V.g, t);
    if (rate) V.tval[t] = V.tkind[t] && V.turn >= 0 ? (int32_t)lroundf(10.0f * wo_move_value(s, V.g.tmove[t])) : 0;
    V.ntargets += V.tkind[t] != 0;
    V.tpx[2 * t] = V.tpx[2 * t + 1] = -1;
    /* what a lit market pays for its barrel, as its label on the board says (-1: not a market) */
    V.tbonus[t] = V.tkind[t] == WO_MV_MARKET ? WO_PLACES[WO_MSLOT_PLACE[wo_mv_a(V.g.tmove[t])]].bonus : -1;
    /* the place a lit choice stands at, as its name on the board says (a line: both ends; -1: none) */
    V.tplace[2 * t] = V.tplace[2 * t + 1] = -1;
    if (V.tkind[t]) {
      int a = wo_mv_a(V.g.tmove[t]);
      switch (V.tkind[t]) {
      case WO_MV_BUILD:
      case WO_MV_SELL: V.tplace[2 * t] = WO_SLOT_PLACE[a]; break;
      case WO_MV_LINK: V.tplace[2 * t] = WO_LINES[a].a, V.tplace[2 * t + 1] = WO_LINES[a].b; break;
      case WO_MV_MARKET: V.tplace[2 * t] = WO_MSLOT_PLACE[a]; break;
      default: break;
      }
    }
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
  int turn = bk_match_over(V.g.match) ? -1 : bk_match_turn(V.g.match);
  if (turn >= 0 && !wo_game_is_cpu(&V.g, turn) && !V.g.help_open) bk_select_pointer(V.g.sel, turn, V.tree);
  wo_view_update((float)dt);
  const wo_view_stats *st = wo_view_stats_get();
  V.buildings_landed = st->buildings_landed, V.links_landed = st->links_landed, V.ghost_shown = st->ghost_shown;
  V.smoke_puffs = st->smoke_puffs, V.label_overlaps = st->label_overlaps, V.focus_shown = st->focus_shown, V.cards_shown = st->cards_shown;
  V.sounds = wo_sound_count(), V.sound_kinds = wo_sound_kinds();
  memcpy(V.foot, WV.foot, sizeof V.foot);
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
    wo_view_hud(dt, V.g.help_open);
    cw_r2d_end();
  }
  cw_shell_draw();
}

cw_app_desc cw_main(int argc, char **argv) {
  (void)argc, (void)argv;
  static cw_app_desc base = { .title = "Worsted", .width = 1280, .height = 720, .init = init, .fixed_update = fixed_update,
                              .update = update, .render = render, .debug = true };
  base.save = cw_shell_save_region();
  base.save_size = cw_shell_save_region_size();
  return cw_scene_app("main.cwscene", &base);
}
