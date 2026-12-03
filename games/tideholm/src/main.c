/* Tideholm: settle a windswept island of hexes, three or four players, people or CPUs, at one table, every hand
 * face up (rules.h has the rules). rules.c is pure, game.c runs the match, view.c and hud.c draw it.
 *
 *   tideholm        the game
 *   tideholm_auto   CPUs on every seat, match after match (cart-smoke runs it)
 *
 * Test switches (cw_test_env): TIDEHOLM_SEATS=p,c1,c1 (bk_lobby_test_start: p a pad, h a hot seat, c0..c2 a CPU; fewer
 * than three seats are filled with Normal CPUs), TIDEHOLM_SEED=<n>, TIDEHOLM_FAST=1 (CPUs without pauses),
 * TIDEHOLM_MAP=classic|wild|outer|cross|saltwaste|scattered (the island or sea map; skips the setup card where people choose it), TIDEHOLM_NEWCOMER=1 (the cursor starts on a kind of move the seat has not made yet), BK_NO_HUD=1 (no HUD: the
 * launcher art). Debug command `replay`: replay the match so far from its own input recording and compare the state
 * (th.replay_match) and the input hash (th.replay_hash_match). */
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
#include "shore.h"
#include "sound.h"
#include "view.h"

static const char *const SEAT_NAMES[TH_MAX_PLAYERS] = { "Maren", "Tavish", "Nessa", "Calder" };
const char *const *TH_SEAT_NAMES = SEAT_NAMES;

static struct {
  th_game g;
  cw_tree *tree;
  cw_node world, cam;
  bool playing, fresh, started_by_env;
  uint64_t start_seed;
  int start_map, island_seen;
  bool start_setup;
  int32_t map_now, setup_now, map_picks;
  int32_t phase, turn, owner, vp[TH_MAX_PLAYERS], cards[TH_MAX_PLAYERS], decisions, undos, pointer_picks, pad_moves, cpu_moves, matches,
      games_done, winner, help, target, target_px[2], players, ntargets, nopts, over, trade_open, ui_presses, offers_cpu, offers_people;
  int32_t pad_kinds[TH_MV_KINDS], pointer_kinds[TH_MV_KINDS];
  int32_t target_code[TH_TARGETS], tpx[TH_TARGETS * 2];
  int32_t kinds_missing, first_over, buildings_landed, ghost_shown, dice_thrown, cards_flown, cost_shown, offer_shown, turns;
  uint32_t hash;
  int32_t pieces[7], roofs, roof_px[48], ships[4];
  int32_t replaying, replay_done, replay_match, replay_hash_match;
  uint32_t want_hash, want_input;
  uint8_t *recording;
  size_t recording_len;
} V;

static struct { int turn, target, over, result; int32_t decisions, undos, ui; bool synced; } A;

static bool env_on(const char *name) {
  const char *f = cw_test_env(name);
  return f && f[0] == '1';
}
static bool fast_mode(void) {
#ifdef TIDEHOLM_AUTO
  return true;
#else
  return env_on("TIDEHOLM_FAST");
#endif
}

static void start(int players, void *user) {
  (void)players, (void)user;
  const char *sd = cw_test_env("TIDEHOLM_SEED");
  V.start_seed = sd ? strtoull(sd, NULL, 10) : 2026u + (uint64_t)V.g.matches * 7919u + (uint64_t)cw_frame_index();
  /* the island: TIDEHOLM_MAP=classic|wild skips the setup card; otherwise people choose on it (Classic first) */
  const char *mp = cw_test_env("TIDEHOLM_MAP");
  V.start_map = TH_MAP_DEFAULT;
  if (mp) {
    V.start_map = -1;
    for (int m = 0; m < TH_MAPS; m++)
      if (!strcmp(mp, TH_MAP_DEFS[m].key)) V.start_map = m;
    if (V.start_map < 0) CW_FATAL("tideholm: TIDEHOLM_MAP=%s is no map (classic, wild, outer, cross, saltwaste, scattered)", mp);
  }
#ifdef TIDEHOLM_AUTO
  V.start_setup = false;
#else
  V.start_setup = !mp;
#endif
  th_game_start(&V.g, V.start_seed, fast_mode(), V.start_map, V.start_setup);
  V.g.newcomer = env_on("TIDEHOLM_NEWCOMER");
  th_view_start();
  V.island_seen = V.g.island_ver;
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
  "A game of settling and trading for three or four players, people or computer players, every hand face up.",
  "Code, rules, the island, the pieces and all art: this repository (MIT). The island is dealt anew each game by "
  "games/tideholm/src/rules.c; the land, pieces, tokens and plaques are drawn by code in games/tideholm/src, and the sounds "
  "are made by games/tideholm/src/sound.c. The ships are our own Blender models (games/tideholm/models/tideholm-ships.blend).",
  "Font: Fira Sans (the engine's built-in sans), SIL Open Font License 1.1.",
  NULL,
};
static const bk_credits CREDITS = { .title = "Tideholm", .inspired_by = "Inspired by Catan and its Seafarers expansion", .lines = CREDIT_LINES };

static void how_to_play(cw_vec2 canvas, void *user) {
  (void)user;
  th_view_help_page(canvas);
}

/* the menus tick (bk_title, after the kit reads TIDEHOLM_SEATS): the self-playing cart starts three CPUs when no switch
 * did. Frame 3: a host env request (sent at frame 2) is in by then. */
static void menu_update(cw_shell_screen screen, void *user) {
  (void)user;
#ifdef TIDEHOLM_AUTO
  if (screen == CW_SHELL_TITLE && !V.started_by_env && !bk_lobby_started_by_test() && cw_frame_index() >= 3) {
    static const int cpu[3] = { 1, 2, 0 };
    cw_shell_start_seats(3, cpu);
    V.started_by_env = true;
  }
#else
  (void)screen;
#endif
}

static const bk_title TITLE = { .test_env = "TIDEHOLM_SEATS", .credits = &CREDITS, .how_to_play = how_to_play, .menu_update = menu_update };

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
  th_game_start(&V.g, V.start_seed, fast_mode(), V.start_map, V.start_setup);
  V.g.newcomer = env_on("TIDEHOLM_NEWCOMER");
  th_view_start();
  V.island_seen = V.g.island_ver;
  A.synced = false;
  if (!cw_input_replay_begin(V.recording, V.recording_len)) {
    cw_reply_error(r, "the recording did not load");
    return;
  }
  V.replaying = 1;
  V.replay_done = V.replay_match = V.replay_hash_match = 0;
  cw_reply_printf(r, "{\"bytes\":%zu,\"state\":%u,\"input\":%u}", len, V.want_hash, V.want_input);
}

/* `shipcheck [lift]`: the ships and the pirate on the water (th_view_ship_check) into th.ships */
static void cmd_shipcheck(int argc, const char **argv, cw_reply *r) {
  float nudge = argc > 1 ? (float)atof(argv[1]) : 0;
  th_view_ship_check(nudge, V.ships);
  cw_reply_printf(r, "{\"ships\":%d,\"place_mm\":%d,\"float_mm\":%d,\"pirate_float_mm\":%d}", V.ships[0], V.ships[1], V.ships[2], V.ships[3]);
}

/* `piececheck [nudge]`: the pieces against the rules' geometry (th_view_piece_check) into th.pieces */
static void cmd_piececheck(int argc, const char **argv, cw_reply *r) {
  float nudge = argc > 1 ? (float)atof(argv[1]) : 0;
  th_view_piece_check(nudge, V.pieces);
  cw_reply_printf(r, "{\"paths\":%d,\"buildings\":%d,\"pos_mm\":%d,\"yaw_cdeg\":%d,\"tilt_cdeg\":%d,\"token_gap_mm\":%d,\"path_gap_mm\":%d}", V.pieces[0],
                  V.pieces[1], V.pieces[2], V.pieces[3], V.pieces[4], V.pieces[5], V.pieces[6]);
}

static void init(void *user) {
  (void)user;
  cw_shell_desc d = { .title = "Tideholm", .subtitle = "settle the island, trade with open hands", .start = start,
                      .pause_items = { "How to play" }, .pause_item = pause_item };
  cw_color cols[TH_MAX_PLAYERS];
  for (int i = 0; i < TH_MAX_PLAYERS; i++) cols[i] = cw_hex((TH_SEAT_RGB[i] << 8) | 0xff);
  bk_lobby_desc(&d, TH_MAX_PLAYERS, SEAT_NAMES, cols);
  bk_title_desc(&d, &TITLE);
  cw_shell_init(&d);
  V.tree = cw_scene_app_tree();
  V.world = cw_node_get(cw_tree_root(V.tree), "World");
  V.cam = cw_node_get(V.world, "Camera");
  th_game_init(&V.g, V.world);
  th_view_init(V.tree, V.world, V.cam, &V.g);
  cw_node_set(V.cam, "cull_layers", cw_val_int(3));
  cw_debug_i32("th.players", &V.players);
  cw_debug_i32("th.phase", &V.phase);
  cw_debug_i32("th.turn", &V.turn);
  cw_debug_i32("th.owner", &V.owner);
  cw_debug_i32("th.turns", &V.turns);
  cw_debug_i32("th.over", &V.over);
  cw_debug_field("th.vp", V.vp, CW_DBG_I32, TH_MAX_PLAYERS);
  cw_debug_field("th.cards", V.cards, CW_DBG_I32, TH_MAX_PLAYERS);
  cw_debug_u32("th.hash", &V.hash);
  cw_debug_i32("th.decisions", &V.decisions);
  cw_debug_i32("th.undos", &V.undos);
  cw_debug_i32("th.pointer_picks", &V.pointer_picks);
  cw_debug_i32("th.pad_moves", &V.pad_moves);
  cw_debug_i32("th.cpu_moves", &V.cpu_moves);
  cw_debug_field("th.pad_kinds", V.pad_kinds, CW_DBG_I32, TH_MV_KINDS);
  cw_debug_field("th.pointer_kinds", V.pointer_kinds, CW_DBG_I32, TH_MV_KINDS);
  cw_debug_i32("th.kinds_missing", &V.kinds_missing);
  cw_debug_i32("th.first_over", &V.first_over);
  cw_debug_i32("th.matches", &V.matches);
  cw_debug_i32("th.games_done", &V.games_done);
  cw_debug_i32("th.winner", &V.winner);
  cw_debug_i32("th.help", &V.help);
  cw_debug_i32("th.target", &V.target);
  cw_debug_field("th.target_px", V.target_px, CW_DBG_I32, 2);
  cw_debug_i32("th.ntargets", &V.ntargets);
  cw_debug_i32("th.nopts", &V.nopts);
  cw_debug_i32("th.trade_open", &V.trade_open);
  cw_debug_i32("th.map", &V.map_now);
  cw_debug_i32("th.setup", &V.setup_now);
  cw_debug_i32("th.map_picks", &V.map_picks);
  cw_debug_i32("th.ui_presses", &V.ui_presses);
  cw_debug_i32("th.offers_cpu", &V.offers_cpu);
  cw_debug_i32("th.offers_people", &V.offers_people);
  cw_debug_field("th.target_code", V.target_code, CW_DBG_I32, TH_TARGETS);
  cw_debug_field("th.tpx", V.tpx, CW_DBG_I32, TH_TARGETS * 2);
  cw_debug_i32("th.buildings_landed", &V.buildings_landed);
  cw_debug_i32("th.ghost_shown", &V.ghost_shown);
  cw_debug_i32("th.dice_thrown", &V.dice_thrown);
  cw_debug_i32("th.cards_flown", &V.cards_flown);
  cw_debug_i32("th.cost_shown", &V.cost_shown);
  cw_debug_i32("th.offer_shown", &V.offer_shown);
  cw_debug_i32("th.replaying", &V.replaying);
  cw_debug_i32("th.replay_done", &V.replay_done);
  cw_debug_i32("th.replay_match", &V.replay_match);
  cw_debug_i32("th.replay_hash_match", &V.replay_hash_match);
  cw_debug_field("th.pieces", V.pieces, CW_DBG_I32, 7);
  cw_debug_i32("th.roofs", &V.roofs);
  cw_debug_field("th.roof_px", V.roof_px, CW_DBG_I32, 48);
  cw_debug_command("piececheck", "piececheck [nudge]: paths on their sides, buildings clear of tokens and paths (th.pieces; nudge moves the first path, the control)", cmd_piececheck);
  cw_debug_field("th.ships", V.ships, CW_DBG_I32, 4);
  cw_debug_command("shipcheck", "shipcheck [lift]: ships at their places riding the water, the pirate too (th.ships; lift raises the first ship, the control)", cmd_shipcheck);
  cw_debug_command("replay", "replay: replay the match from its start out of its own recording, then compare (th.replay_match)", cmd_replay);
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
    cw_info("tideholm replay: state %s, input hash %s", V.replay_match ? "same" : "DIFFERENT", V.replay_hash_match ? "same" : "DIFFERENT");
  }
  cw_view3d view;
  if (cw_canvas_views3d(V.tree, &view, 1) == 1)
    for (int p = 0; p < TH_MAX_PLAYERS; p++) cw_cursors_set_view(bk_select_cursors(V.g.sel), p, &view);
  th_game_tick(&V.g);
  th_shore_tick((float)dt); /* the waterlines ride the fixed clock with the waves */
  const th_state *s = th_game_state(&V.g);
  if (bk_match_over(V.g.match) && V.g.over_ticks > 360) {
#ifdef TIDEHOLM_AUTO
    start(V.g.players, NULL); /* the next match */
#else
    for (int p = 0; p < V.g.players; p++)
      if (!th_game_is_cpu(&V.g, p) && cw_action_just_pressed(p, V.g.ok)) { start(V.g.players, NULL); break; }
#endif
  }
  s = th_game_state(&V.g);
  V.players = s->players, V.phase = s->phase, V.turn = bk_match_turn(V.g.match), V.owner = s->turn, V.turns = s->turns;
  V.over = bk_match_over(V.g.match);
  for (int p = 0; p < TH_MAX_PLAYERS; p++) V.vp[p] = p < s->players ? th_points(s, p) : 0, V.cards[p] = p < s->players ? th_cards(s, p) : 0;
  V.hash = (uint32_t)bk_match_hash(V.g.match);
  V.decisions = V.g.decisions, V.undos = V.g.undos, V.pointer_picks = V.g.pointer_picks, V.pad_moves = V.g.pad_moves;
  V.cpu_moves = V.g.cpu_moves, V.matches = V.g.matches, V.games_done = V.g.games_done;
  V.map_now = V.g.map, V.setup_now = V.g.setup_open, V.map_picks = V.g.map_picks;
  V.trade_open = V.g.trade_open, V.ui_presses = V.g.ui_presses, V.offers_cpu = V.g.offers_cpu, V.offers_people = V.g.offers_cpu_to_people;
  memcpy(V.pad_kinds, V.g.pad_kinds, sizeof V.pad_kinds);
  memcpy(V.pointer_kinds, V.g.pointer_kinds, sizeof V.pointer_kinds);
  V.kinds_missing = 0; /* kinds of move no person has made since the cart started, on the pad or with the pointer */
  for (int k = 1; k < TH_MV_KINDS; k++) V.kinds_missing += V.g.kinds_ever[k] == 0 && th_kind_in_play(s, k); /* ships, sails and the pirate only count on a sea map */
  if (!V.first_over && V.g.games_done) V.first_over = (int32_t)cw_frame_index(); /* the frame the first game ended (gate budgets) */
  V.winner = s->winner;
  V.help = V.g.help_open;
  V.nopts = V.g.nopts;
  V.target = V.turn >= 0 ? bk_select_target(V.g.sel, V.turn) : -1;
  if (V.target >= 0) {
    cw_vec2 q = cw_cursors_screen(bk_select_cursors(V.g.sel), V.turn, V.target);
    V.target_px[0] = (int32_t)lroundf(q.x), V.target_px[1] = (int32_t)lroundf(q.y);
  }
  /* every target shown now: its move (kind * 1000 + a; -1 off; a dimmed plaque -2) and where it sits on the canvas */
  V.ntargets = 0;
  for (int t = 0; t < TH_TARGETS; t++) {
    bk_move m = V.g.tmove[t];
    bool on = m != BK_MOVE_NONE && V.g.ton[t];
    V.target_code[t] = m == BK_MOVE_NONE ? -1 : !on ? -2 : th_mv_kind(m) * 1000 + th_mv_a(m);
    V.ntargets += on;
    cw_vec2 q = on && V.turn >= 0 ? cw_cursors_screen(bk_select_cursors(V.g.sel), V.turn, t) : cw_v2(-1, -1);
    V.tpx[2 * t] = (int32_t)lroundf(q.x), V.tpx[2 * t + 1] = (int32_t)lroundf(q.y);
  }
  V.playing = true;
}

/* the match's sounds: the cursor, confirms, take-backs, a person's turn, a trade and the end (view.c has the table's
 * own: pieces landing, dice, cards, the corsair, points) */
static void sounds(void) {
  const th_state *s = th_game_state(&V.g);
  int turn = bk_match_turn(V.g.match), over = bk_match_over(V.g.match);
  int tg = turn >= 0 && !over ? bk_select_target(V.g.sel, turn) : -1;
  if (A.synced) {
    if (V.g.decisions > A.decisions || V.g.ui_presses > A.ui) th_sound_play(TH_SND_PICK, 0, th_game_is_cpu(&V.g, A.turn) ? 0.94f : 1);
    else if (tg >= 0 && A.target >= 0 && tg != A.target && turn == A.turn) th_sound_play(TH_SND_TICK, 0, 1);
    if (V.g.undos > A.undos) th_sound_play(TH_SND_BACK, 0, 1);
    if (s->last_offer_result == 1 && A.result != 1) th_sound_play(TH_SND_TRADE, 0, 1);
    if (over && !A.over) th_sound_play(TH_SND_END, 0, 1);
    else if (!over && turn >= 0 && turn != A.turn && !th_game_is_cpu(&V.g, turn)) th_sound_play(TH_SND_TURN, 0, 1);
  }
  A.turn = turn, A.target = tg, A.over = over, A.decisions = V.g.decisions, A.undos = V.g.undos, A.ui = V.g.ui_presses;
  A.result = s->last_offer_result;
  A.synced = true;
}

static void update(void *user, double dt) {
  (void)user;
  if (!V.playing || !V.g.match) return;
  int turn = bk_match_turn(V.g.match);
  if (turn >= 0 && !th_game_is_cpu(&V.g, turn) && !V.g.help_open) bk_select_pointer(V.g.sel, turn, V.tree);
  if (V.g.island_ver != V.island_seen) th_view_start(), V.island_seen = V.g.island_ver; /* a map chosen on the setup card */
  th_view_update((float)dt);
  sounds();
  const th_view_stats *st = th_view_stats_get();
  V.buildings_landed = st->buildings_landed, V.ghost_shown = st->ghost_shown, V.dice_thrown = st->dice_thrown;
  V.cards_flown = st->cards_flown, V.cost_shown = st->cost_shown, V.offer_shown = st->offer_shown;
  V.roofs = th_view_roof_points(V.roof_px, 16);
}

static void render(void *user, double alpha) {
  bk_prompt_pad(); /* a keyboard or mouse seat reads the pad's glyphs: the game binds no keys */
  (void)user, (void)alpha;
  static double last;
  double now = cw_time();
  float dt = last > 0 ? (float)(now - last) : 0;
  last = now;
  if (V.playing && !bk_hud_hidden() && (cw_shell_screen_now() == CW_SHELL_PLAY || cw_shell_screen_now() == CW_SHELL_PAUSE) && cw_shell_hud_shown()) {
    cw_r2d_begin(&(cw_r2d_pass_desc){ 0 });
    th_view_hud(dt, V.g.help_open);
    cw_r2d_end();
  }
  cw_shell_draw();
}

cw_app_desc cw_main(int argc, char **argv) {
  (void)argc, (void)argv;
  static cw_app_desc base = { .title = "Tideholm", .width = 1280, .height = 720, .init = init, .fixed_update = fixed_update,
                              .update = update, .render = render, .debug = true };
  base.save = cw_shell_save_region();
  base.save_size = cw_shell_save_region_size();
  return cw_scene_app("main.cwscene", &base);
}
