/* Cinder Run: two to four crews of three cars race down a black-sand road through the ash badlands, one board
 * section at a time, while the road falls away behind them (rules.h). People on pads, hot seats or CPUs at three
 * levels, one shared screen.
 *
 *   cinderrun        the game
 *   cinderrun_auto   CPU crews only, match after match, short beats (cart-smoke and the CPU-only gates)
 *
 * Test switches (cw_test_env): CINDERRUN_SEATS=p,c1 (bk_lobby_test_start: p a pad, h a hot seat, c0..c2 a CPU),
 * CINDERRUN_SEED=<n>, CINDERRUN_FAST=1 (short beats), CINDERRUN_IDLE=<seconds> (a person's turn left alone this long
 * is played by a stand-in CPU; 0 never; default 45), CINDERRUN_TEST_LINEUP and CINDERRUN_TEST_CLOSE (view.c: the car
 * checks and close-ups), CINDERRUN_TEST_HIDE=<kind> (a control: that kind of move is never
 * offered: die car straight veer fire hold rock pass), BK_NO_HUD=1 (art frames). Debug command `replay`: replay the
 * match so far from its own input recording and compare the state (cr.replay_match) and the input hash. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "boardkit/bk_contrast.h"
#include "boardkit/bk_rules.h"
#include "boardkit/bk_view.h"
#include "cartwheel/debug.h"
#include "cartwheel/pick3d.h"
#include "cartwheel/platform.h"
#include "cartwheel/prompt.h"
#include "cartwheel/render3d.h"
#include "cartwheel/scene_file.h"
#include "cartwheel/ui.h"
#include "game.h"
#include "sound.h"
#include "tips.h"
#include "view.h"

/* the crew panels' content scale (1 at four crews) and their share of the screen (crew_panels) */
static float seat_scale, seat_cover;

static const char *const SEAT_NAMES[CR_MAX_TEAMS] = { "Ember", "Tide", "Sage", "Brass" };
static const char *const KIND_NAME[3] = { "Dart", "Hammer", "Sting" };
/* each kind's role in a word under its name below the crew panels' icons (the tooltips name it in full: tips.c) */
static const char *const KIND_ROLE_SHORT[3] = { "fast", "ram", "gun" };
/* how big each kind's icon is drawn against the panel's slot: size tells them apart after shape */
static const float ICON_K[3] = { 0.72f, 1.0f, 0.86f };
static const char *const KIND_WORD[CR_K_COUNT] = { "", "die", "car", "straight", "veer", "fire", "hold", "rock", "pass" };

static struct {
  cr_game g;
  cw_tree *tree;
  cw_node world, cam;
  bool playing, fresh, started_by_env, fast, help, help_at_start;
  uint64_t start_seed;
  bk_counter shown[CR_MAX_TEAMS];
  /* debug */
  int32_t phase, turn, round, points[CR_MAX_TEAMS], decisions, cpu_moves, pad_moves, pointer_picks, standin_turns, undos,
      games_done, winner, busy, cursor, teams, target_px[2 * CR_TARGETS], target_kind[CR_TARGETS], kinds_used,
      pad_kinds[CR_K_COUNT], pointer_kinds[CR_K_COUNT], last_kind, homes, wrecked, lost, scrolls, items, explosions,
      rumbles, ghosts, help_open, over, rams, shots, boulders, wins[CR_MAX_TEAMS + 1], drive[4], running[CR_MAX_TEAMS], rocks, pick, shown_scrolls;
  uint32_t hash;
  int32_t replaying, replay_done, replay_match, replay_hash_match;
  uint32_t want_hash, want_input;
  uint8_t *recording;
  size_t recording_len;
} M;

/* ── shell ── */
static void start(int players, void *user) {
  (void)players, (void)user;
  const char *sd = cw_test_env("CINDERRUN_SEED");
#ifdef CINDERRUN_AUTOPILOT
  M.fast = true;
#else
  M.fast = cw_test_env("CINDERRUN_FAST") && strcmp(cw_test_env("CINDERRUN_FAST"), "0");
#endif
  M.g.fast = M.fast;
  M.start_seed = sd ? strtoull(sd, NULL, 10) : 2026u + (uint64_t)M.g.games_done * 7919u + (uint64_t)cw_frame_index();
  cr_game_start(&M.g, M.start_seed);
  const char *idle = cw_test_env("CINDERRUN_IDLE");
  if (idle) M.g.idle_limit = atoi(idle) * 60;
  const char *hide = cw_test_env("CINDERRUN_TEST_HIDE");
  M.g.hide_kind = CR_K_NONE;
  if (hide)
    for (int k = 1; k < CR_K_COUNT; k++)
      if (!strcmp(hide, KIND_WORD[k])) M.g.hide_kind = k;
  view_reset(&M.g);
  for (int t = 0; t < CR_MAX_TEAMS; t++) bk_counter_init(&M.shown[t], 0);
  M.fresh = true;
  M.replaying = M.replay_done = 0;
  bool person = false;
  for (int s = 0; s < M.g.teams; s++) person |= !cr_game_is_cpu(&M.g, s);
  M.help = M.help_at_start = person && M.g.games_done == 0;
  cw_input_record_begin(); /* the whole match, CPU presses and pointer picks included */
}

static const char *const CREDIT_LINES[] = {
  "An original racing board game for two to four crews.",
  "Game, code, rules and art: Luis Montes (MIT). The road, the cars, the hazards and every texture are made in code",
  "at load (games/cinderrun/src); there are no image or audio files in the cart.",
  "The mesh builder (src/geo.c) comes from the same author's pinball in even-more-cartwheel-examples (MIT).",
  "Built on cartwheel-engine and three.c (MIT), which carry three.js's MIT licence for the generated programs.",
  "Font: Fira Sans (the engine's built-in sans), SIL Open Font License 1.1.",
  NULL,
};
static const bk_credits CREDITS = { .title = "Cinder Run", .inspired_by = "Inspired by Thunder Road: Vendetta", .lines = CREDIT_LINES };

static const char *const HOW[] = {
  "Race your three cars down the ash road: a quick Dart, a Hammer that rams hard, a Sting with a gun.",
  "Each turn roll three dice. Choose a die, then a car, then a way: veer left, straight on or veer right.",
  "Drive into a car to ram it, veer into one to shove it aside, or off the road's edge to wreck it.",
  "Boulders and wrecks stop you with a hit. Ash spins you to a stop. Lava burns as you pass.",
  "After driving, your Sting may fire at a car in range: 4 or 5 hits once, 6 hits twice.",
  "The road falls away behind the leaders: cars left on the last section are lost. Cars at the back drive two rows further.",
  "Points: 10, 8, 6, 5, 4, 3 for crossing the line in order, 3 for each rival car you wreck, 5 for the last crew standing.",
  "A crew with no car left on the road rolls boulders down from the ridge: a car that hits one gives it a point.",
};

static void how_card(cw_vec2 sz, bool prompt) {
  cw_font f = cw_ui_font_sans();
  float u = sz.y / 54.0f;
  float w = sz.x * 0.78f, h = u * 28.0f, x = (sz.x - w) * 0.5f, y = sz.y * 0.13f;
  cw_r2d_rect(cw_rect_make(x, y, w, h), cw_rgba(0.08f, 0.065f, 0.055f, 0.95f));
  cw_r2d_rect(cw_rect_make(x, y, w, u * 0.3f), cw_rgba(0.95f, 0.45f, 0.12f, 1));
  cw_color ink = cw_rgba(0.96f, 0.92f, 0.85f, 1);
  cw_text_style ts = { .size = u * 2.0f, .color = ink, .wrap_width = w, .align = CW_ALIGN_CENTER };
  cw_r2d_text(f, "How to play", cw_v2(x, y + u * 0.9f), &ts);
  for (int i = 0; i < 8; i++) {
    cw_text_style ls = { .size = u * 1.12f, .color = ink, .wrap_width = w - u * 3, .align = CW_ALIGN_LEFT };
    cw_r2d_text(f, HOW[i], cw_v2(x + u * 1.5f, y + u * (4.4f + 2.45f * (float)i)), &ls);
  }
  cw_prompt_text(f, "Rest the cursor or the pointer on anything to read it;   {look} look closer", -1, cw_v2(sz.x * 0.5f, y + u * 24.0f), u * 1.12f, ink, CW_ALIGN_CENTER);
  if (prompt) cw_prompt_text(f, "{ok} start the race", -1, cw_v2(sz.x * 0.5f, y + h - u * 1.9f), u * 1.2f, cw_rgba(1, 0.8f, 0.5f, 1), CW_ALIGN_CENTER);
}
static void how_to_play(cw_vec2 sz, void *user) { (void)user; how_card(sz, false); }

/* the self-playing cart starts four CPUs from the title (unless the test switch seated the match) */
static void menu_update(cw_shell_screen screen, void *user) {
  (void)user;
#ifdef CINDERRUN_AUTOPILOT
  if (screen == CW_SHELL_TITLE && !M.started_by_env && !bk_lobby_started_by_test() && cw_frame_index() >= 1) {
    static const int cpu[4] = { 1, 2, 0, 1 };
    cw_shell_start_seats(4, cpu);
    M.started_by_env = true;
  }
#else
  (void)screen;
#endif
}

static const bk_title TITLE = { .test_env = "CINDERRUN_SEATS", .credits = &CREDITS, .how_to_play = how_to_play, .menu_update = menu_update };

static void cmd_replay(int argc, const char **argv, cw_reply *r) {
  (void)argc, (void)argv;
  if (cw_shell_screen_now() != CW_SHELL_PLAY || !cw_input_recording_active()) {
    cw_reply_error(r, "replay needs a match in play");
    return;
  }
  M.want_hash = (uint32_t)bk_match_hash(M.g.match);
  cw_input_record_end();
  M.want_input = cw_input_record_hash();
  size_t len = 0;
  const uint8_t *d = cw_input_recording(&len);
  free(M.recording);
  M.recording = malloc(len ? len : 1);
  memcpy(M.recording, d, len);
  M.recording_len = len;
  int32_t idle = M.g.idle_limit, hide = M.g.hide_kind;
  cr_game_start(&M.g, M.start_seed); /* the match from its start; the recording drives it */
  M.g.idle_limit = idle, M.g.hide_kind = hide;
  M.help = M.help_at_start; /* the how-to card as the match began: the press that closed it replays as that */
  view_reset(&M.g);
  if (!cw_input_replay_begin(M.recording, M.recording_len)) {
    cw_reply_error(r, "the recording did not load");
    return;
  }
  M.replaying = 1;
  M.replay_done = M.replay_match = M.replay_hash_match = 0;
  cw_reply_printf(r, "{\"bytes\":%zu,\"state\":%u,\"input\":%u}", len, M.want_hash, M.want_input);
}

static void init(void *user) {
  (void)user;
  cw_shell_desc d = { .title = "Cinder Run", .subtitle = "three cars, one road, and it falls away behind you", .start = start };
  bk_lobby_desc(&d, CR_MAX_TEAMS, SEAT_NAMES, NULL);
  bk_title_desc(&d, &TITLE);
  cw_shell_init(&d);
  cr_game_init(&M.g);
  cr_tips_init(); /* after the game's own actions: adds look */
  M.tree = cw_scene_app_tree();
  M.world = cw_node_get(cw_tree_root(M.tree), "World");
  M.cam = cw_node_get(M.world, "Camera");
  cw_node3d_look_at(M.cam, (t3_vec3){ 0, 0, 0.2f }, (t3_vec3){ 0, 1, 0 });
  view_init(M.tree, M.world, M.cam);
  cw_cursors_set_nodes(bk_select_cursors(M.g.sel), view_target_nodes(), CR_TARGETS);
  cw_debug_i32("cr.phase", &M.phase);
  cw_debug_i32("cr.turn", &M.turn);
  cw_debug_i32("cr.round", &M.round);
  cw_debug_i32("cr.teams", &M.teams);
  cw_debug_f32("bk.seat_scale", &seat_scale);
  cw_debug_f32("bk.seat_cover", &seat_cover);
  cw_debug_field("cr.points", M.points, CW_DBG_I32, CR_MAX_TEAMS);
  cw_debug_u32("cr.hash", &M.hash);
  cw_debug_i32("cr.decisions", &M.decisions);
  cw_debug_i32("cr.cpu_moves", &M.cpu_moves);
  cw_debug_i32("cr.pad_moves", &M.pad_moves);
  cw_debug_i32("cr.pointer_picks", &M.pointer_picks);
  cw_debug_i32("cr.standin_turns", &M.standin_turns);
  cw_debug_i32("cr.undos", &M.undos);
  cw_debug_i32("cr.games_done", &M.games_done);
  cw_debug_field("cr.wins", M.wins, CW_DBG_I32, CR_MAX_TEAMS + 1);
  cw_debug_i32("cr.winner", &M.winner);
  cw_debug_i32("cr.over", &M.over);
  cw_debug_i32("cr.busy", &M.busy);
  cw_debug_i32("cr.help", &M.help_open);
  cw_debug_i32("cr.cursor", &M.cursor);
  cw_debug_field("cr.target_px", M.target_px, CW_DBG_I32, 2 * CR_TARGETS);
  cw_debug_field("cr.target_kind", M.target_kind, CW_DBG_I32, CR_TARGETS);
  cw_debug_i32("cr.kinds_used", &M.kinds_used);
  cw_debug_field("cr.pad_kinds", M.pad_kinds, CW_DBG_I32, CR_K_COUNT);
  cw_debug_field("cr.pointer_kinds", M.pointer_kinds, CW_DBG_I32, CR_K_COUNT);
  cw_debug_i32("cr.last_kind", &M.last_kind);
  cw_debug_i32("cr.homes", &M.homes);
  cw_debug_i32("cr.wrecked", &M.wrecked);
  cw_debug_i32("cr.lost", &M.lost);
  cw_debug_i32("cr.scrolls", &M.scrolls);
  cw_debug_i32("cr.items", &M.items);
  cw_debug_i32("cr.explosions", &M.explosions);
  cw_debug_i32("cr.rumbles", &M.rumbles);
  cw_debug_i32("cr.ghosts", &M.ghosts);
  cw_debug_i32("cr.rams", &M.rams);
  cw_debug_i32("cr.shots", &M.shots);
  cw_debug_i32("cr.boulders", &M.boulders);
  cw_debug_field("cr.drive", M.drive, CW_DBG_I32, 4);
  cw_debug_field("cr.running", M.running, CW_DBG_I32, CR_MAX_TEAMS);
  cw_debug_i32("cr.rocks", &M.rocks);
  cw_debug_i32("cr.pick", &M.pick);
  cw_debug_i32("cr.shown_scrolls", &M.shown_scrolls);
  cw_debug_i32("cr.replaying", &M.replaying);
  cw_debug_i32("cr.replay_done", &M.replay_done);
  cw_debug_i32("cr.replay_match", &M.replay_match);
  cw_debug_i32("cr.replay_hash_match", &M.replay_hash_match);
  cw_debug_command("replay", "replay: replay the match from its start out of its own recording, then compare (cr.replay_match)", cmd_replay);
}

static void publish(void) {
  const cr_state *s = cr_game_state(&M.g);
  M.phase = s->phase, M.round = s->round, M.teams = s->teams;
  M.turn = bk_match_over(M.g.match) ? -1 : bk_match_turn(M.g.match);
  for (int t = 0; t < CR_MAX_TEAMS; t++) M.points[t] = t < s->teams ? s->points[t] : 0;
  M.hash = (uint32_t)bk_match_hash(M.g.match);
  M.decisions = M.g.decisions, M.cpu_moves = M.g.cpu_moves, M.pad_moves = M.g.pad_moves, M.pointer_picks = M.g.pointer_picks;
  M.standin_turns = M.g.standin_turns, M.undos = M.g.undos, M.games_done = M.g.games_done;
  for (int i = 0; i <= CR_MAX_TEAMS; i++) M.wins[i] = M.g.wins[i];
  M.winner = cr_winner(s), M.over = bk_match_over(M.g.match);
  M.busy = M.g.busy, M.help_open = M.help;
  M.cursor = M.turn >= 0 ? bk_select_target(M.g.sel, M.turn) : -1;
  for (int t = 0; t < CR_TARGETS; t++) M.target_kind[t] = cr_game_target_on(&M.g, t) ? cr_game_target_kind(&M.g, t) : 0;
  M.kinds_used = M.g.kinds_used, M.last_kind = M.g.last_kind;
  for (int k = 0; k < CR_K_COUNT; k++) M.pad_kinds[k] = M.g.pad_kinds[k], M.pointer_kinds[k] = M.g.pointer_kinds[k];
  M.homes = M.wrecked = M.lost = 0;
  for (int c = 0; c < s->teams * CR_CARS_PER; c++)
    M.homes += s->car[c].state == CR_HOME, M.wrecked += s->car[c].state == CR_WRECKED, M.lost += s->car[c].state == CR_LOST;
  M.scrolls = s->scrolls;
  M.drive[0] = s->drive.car, M.drive[1] = s->drive.steer, M.drive[2] = s->drive.n, M.drive[3] = s->drive.bump;
  for (int t = 0; t < CR_MAX_TEAMS; t++) M.running[t] = t < s->teams ? cr_running(s, t) : 0;
  M.rocks = 0, M.pick = s->pick_car;
  for (int r = 0; r < CR_ROWS; r++)
    for (int l = 0; l < CR_LANES; l++) M.rocks += CR_TKIND(s->terrain[r][l]) == CR_T_ROCK;
  const cr_view_stats *vs = view_stats();
  M.items = vs->items, M.explosions = vs->explosions, M.rumbles = vs->rumbles, M.ghosts = vs->ghosts, M.rams = vs->rams;
  M.shots = vs->shots, M.boulders = vs->boulders, M.shown_scrolls = vs->scrolls;
}

static void fixed_update(void *user, double dt) {
  (void)user, (void)dt;
  if (!cw_shell_update()) return;
  if (M.fresh) { M.fresh = false; return; } /* the start tick is not recorded: play begins at the next */
  if (M.replaying && !cw_input_replay_active()) {
    M.replay_match = (uint32_t)bk_match_hash(M.g.match) == M.want_hash;
    M.replay_hash_match = cw_input_replay_hash() == M.want_input;
    M.replaying = 0;
    M.replay_done = 1;
    cw_info("cinderrun replay: state %s, input hash %s", M.replay_match ? "same" : "DIFFERENT", M.replay_hash_match ? "same" : "DIFFERENT");
  }
  /* the how-to card at the first match: any person's confirm closes it (and is not a move) */
  bool card = M.help;
  if (M.help) {
    for (int s = 0; s < M.g.teams; s++)
      if (!cr_game_is_cpu(&M.g, s) && cw_action_just_pressed(s, M.g.ok)) M.help = false;
    cw_pointer pt = cw_input_pointer();
    if (pt.pressed) M.help = false;
    if (!M.help) M.g.idle_t = 0;
  }
  /* the cursors read directions and taps on the camera's picture (set in the tick, before the CPUs walk their cursors) */
  view_place_targets(&M.g);
  cw_view3d view;
  if (cw_canvas_views3d(M.tree, &view, 1) == 1) {
    for (int p = 0; p < M.g.teams; p++) cw_cursors_set_view(bk_select_cursors(M.g.sel), p, &view);
    for (int t = 0; t < CR_TARGETS; t++) {
      cw_vec2 q = cw_cursors_screen(bk_select_cursors(M.g.sel), 0, t);
      M.target_px[2 * t] = (int32_t)lroundf(q.x), M.target_px[2 * t + 1] = (int32_t)lroundf(q.y);
    }
  }
  view_tick(&M.g);
  /* CPUs play under the card; a person's turn waits for it (the press that closes it is not a move), and when nobody
   * closes it the card goes after the idle time, so the stand-in can play that turn */
  if (card && !bk_match_over(M.g.match) && !cr_game_is_cpu(&M.g, bk_match_turn(M.g.match))) {
    bool busy = M.g.busy;
    M.g.busy = true;
    if (M.help && M.g.idle_limit > 0 && ++M.g.idle_t >= M.g.idle_limit) M.help = false, M.g.idle_t = 0;
    cr_game_tick(&M.g);
    M.g.busy = busy;
  } else cr_game_tick(&M.g);
  if (bk_match_over(M.g.match) && M.g.over_ticks > (M.fast ? 150 : 300) && !M.g.busy) {
#ifdef CINDERRUN_AUTOPILOT
    if (!bk_lobby_started_by_test()) start(M.g.teams, NULL); /* the next race (a test's seats race once: the table holds still) */
#else
    for (int p = 0; p < M.g.teams; p++)
      if (!cr_game_is_cpu(&M.g, p) && cw_action_just_pressed(p, M.g.ok)) { start(M.g.teams, NULL); break; }
#endif
  }
  publish();
  M.playing = true;
}

static void update(void *user, double dt) {
  (void)user;
  if (!M.playing || !M.g.match) return;
  /* the cursor's clicks: a hop, a choice, a choice taken back */
  static int32_t last_cursor = -1, last_decisions, last_undos;
  if (M.cursor != last_cursor && M.cursor >= 0 && last_cursor >= 0 && M.decisions == last_decisions) sound_play(CR_SND_MOVE, 0);
  if (M.decisions > last_decisions) sound_play(CR_SND_PICK, 0);
  if (M.undos > last_undos) sound_play(CR_SND_BACK, 0);
  last_cursor = M.cursor, last_decisions = M.decisions, last_undos = M.undos;
  int turn = bk_match_over(M.g.match) ? -1 : bk_match_turn(M.g.match);
  if (turn >= 0 && !cr_game_is_cpu(&M.g, turn)) bk_select_pointer(M.g.sel, turn, M.tree);
  bk_select_update(M.g.sel, (float)dt);
  view_frame(&M.g, (float)dt);
  const cr_state *s = view_shown();
  for (int t = 0; t < CR_MAX_TEAMS; t++) {
    if (t < s->teams && s->points[t] != M.shown[t].target) bk_counter_set(&M.shown[t], s->points[t]);
    bk_counter_update(&M.shown[t], (float)dt);
  }
}

/* ── the HUD ── */
static void text_c(cw_font f, const char *s, float cx, float y, float size, cw_color c, float outline) {
  cw_text_style st = { .size = size, .color = c, .outline_width = outline };
  cw_text_metrics m = cw_font_measure(f, s, &st);
  cw_r2d_text(f, s, cw_v2(cx - m.width * 0.5f, y), &st);
}
static void text_l(cw_font f, const char *s, float x, float y, float size, cw_color c) {
  cw_text_style st = { .size = size, .color = c };
  cw_r2d_text(f, s, cw_v2(x, y), &st);
}
static float text_w(cw_font f, const char *s, float size) {
  cw_text_style st = { .size = size };
  return cw_font_measure(f, s, &st).width;
}

/* a computer's level, the smaller word after a team's name ("" for a person) */
static const char *seat_level(int t) {
  const bk_seat *st = &M.g.seat[t];
  return st->kind == BK_SEAT_CPU ? cw_shell_cpu_level_label((cw_shell_cpu_level)st->level) : "";
}

/* a car in profile, facing right, w wide at (x, y) the top-left (h = w / 2 tall), shaped as its model: the Dart a low
 * wedge with a rear wing on a fat rear wheel, the Hammer a tall cab and an armoured box on three axles behind a ram
 * plough, the Sting a pickup with a twin gun on a turret in its bed */
void cr_car_icon(int kind, float x, float y, float w, cw_color body, cw_color dark) {
  float h = w * 0.5f;
#define P(px, py) cw_v2(x + w * (px), y + h * (py))
  if (kind == CR_DART) {
    cw_vec2 wedge[5] = { P(0.02f, 0.42f), P(0.5f, 0.5f), P(1.0f, 0.74f), P(0.98f, 0.84f), P(0.02f, 0.84f) };
    cw_r2d_polygon(wedge, 5, body);
    cw_r2d_circle(P(0.46f, 0.47f), w * 0.09f, 16, dark);                         /* the canopy */
    cw_r2d_rect(cw_rect_make(x, y + h * 0.18f, w * 0.26f, h * 0.1f), body);      /* the wing */
    cw_r2d_rect(cw_rect_make(x + w * 0.09f, y + h * 0.24f, w * 0.04f, h * 0.22f), dark);
    cw_r2d_circle(P(0.2f, 0.8f), w * 0.15f, 18, dark);
    cw_r2d_circle(P(0.8f, 0.84f), w * 0.11f, 18, dark);
  } else if (kind == CR_HAMMER) {
    cw_r2d_rect(cw_rect_make(x, y + h * 0.2f, w * 0.4f, h * 0.56f), body);       /* the armoured box */
    cw_r2d_rect(cw_rect_make(x + w * 0.4f, y + h * 0.04f, w * 0.2f, h * 0.72f), body); /* the cab */
    cw_r2d_rect(cw_rect_make(x + w * 0.47f, y + h * 0.14f, w * 0.1f, h * 0.12f), dark);
    cw_r2d_rect(cw_rect_make(x + w * 0.6f, y + h * 0.34f, w * 0.24f, h * 0.42f), body); /* the nose */
    cw_r2d_rect(cw_rect_make(x + w * 0.385f, y - h * 0.08f, w * 0.03f, h * 0.4f), dark); /* the stack */
    cw_vec2 ram[4] = { P(0.84f, 0.3f), P(0.9f, 0.3f), P(1.0f, 0.9f), P(0.84f, 0.9f) };
    cw_r2d_polygon(ram, 4, dark);
    for (int i = 0; i < 3; i++) cw_r2d_circle(P(i == 2 ? 0.7f : 0.11f + 0.19f * (float)i, 0.8f), w * 0.11f, 18, dark);
  } else {
    cw_r2d_rect(cw_rect_make(x, y + h * 0.44f, w, h * 0.32f), body);             /* the bed and the hood */
    cw_vec2 cab[4] = { P(0.48f, 0.44f), P(0.52f, 0.16f), P(0.72f, 0.16f), P(0.78f, 0.44f) };
    cw_r2d_polygon(cab, 4, body);
    cw_r2d_rect(cw_rect_make(x + w * 0.56f, y + h * 0.22f, w * 0.12f, h * 0.14f), dark);
    cw_r2d_rect(cw_rect_make(x + w * 0.16f, y + h * 0.06f, w * 0.2f, h * 0.3f), body); /* the turret */
    cw_r2d_rect(cw_rect_make(x + w * 0.22f, y + h * 0.36f, w * 0.08f, h * 0.1f), dark);
    cw_r2d_rect(cw_rect_make(x + w * 0.34f, y + h * 0.1f, w * 0.52f, h * 0.06f), dark); /* the guns */
    cw_r2d_rect(cw_rect_make(x + w * 0.34f, y + h * 0.2f, w * 0.48f, h * 0.05f), dark);
    cw_r2d_circle(P(0.2f, 0.8f), w * 0.12f, 18, dark);
    cw_r2d_circle(P(0.8f, 0.8f), w * 0.12f, 18, dark);
  }
#undef P
}

/* The crew panels share the strip above the road (down to the event banner): four side by side at the size they
 * always had; fewer crews grow into the strip's height (bk_seat_areas), names, points and cars with them. */
static float crew_areas(int n, cw_vec2 sz, bk_seat_area A[CR_MAX_TEAMS]) {
  float u0 = sz.y / 54.0f, pw0 = sz.x * 0.205f, gap = sz.x * 0.01f, top = u0 * 0.5f;
  bk_seat_layout L = { .space = { (sz.x - (4 * pw0 + 3 * gap)) * 0.5f, top, 4 * pw0 + 3 * gap, sz.y * 0.18f - top }, .w = pw0, .h = u0 * 7.1f, /* the icons, their names and roles under them */
                       .gap = gap, .arrange = BK_SEATS_ROW, .align_x = 0.5f };
  return bk_seat_areas(&L, n, A);
}
/* a crew's panel across the top (tips.c names it too) */
cw_rect cr_panel_rect(int t, int n, cw_vec2 sz) {
  bk_seat_area A[CR_MAX_TEAMS];
  if (n < 1 || n > CR_MAX_TEAMS || t < 0 || t >= n || crew_areas(n, sz, A) <= 0) return cw_rect_make(0, 0, 0, 0);
  return cw_rect_make(A[t].r.x, A[t].r.y, A[t].r.w, A[t].r.h);
}

static void crew_panels(cw_vec2 sz, float u0, int turn) {
  cw_font f = cw_ui_font_sans();
  const cr_state *s = view_shown();
  int n = s->teams;
  bk_seat_area A[CR_MAX_TEAMS];
  seat_scale = crew_areas(n, sz, A);
  seat_cover = 0;
  for (int t = 0; t < n; t++) seat_cover += A[t].r.w * A[t].r.h / (sz.x * sz.y);
  for (int t = 0; t < n; t++) {
    float x = A[t].r.x, y0 = A[t].r.y, pw = A[t].r.w, h = A[t].r.h, u = u0 * A[t].scale;
    cw_color c = bk_seat_color(t);
    bool on = t == turn;
    cw_r2d_round_rect(cw_rect_make(x, y0, pw, h), u * 0.6f, 8, cw_rgba(0.07f, 0.05f, 0.045f, on ? 0.94f : 0.82f));
    if (on) cw_r2d_round_rect_lines(cw_rect_make(x, y0, pw, h), u * 0.6f, u * 0.16f, 8, c);
    cw_r2d_circle(cw_v2(x + u * 1.0f, y0 + u * 1.25f), u * 0.45f, 20, c);
    /* the panel is see-through over the lit table: the seat's ink is taken against the lighter ground it shows */
    text_l(f, SEAT_NAMES[t], x + u * 1.8f, y0 + u * 0.55f, u * 1.2f, bk_seat_ink(t, cw_rgba(0.24f, 0.18f, 0.14f, 1)));
    if (*seat_level(t))
      text_l(f, seat_level(t), x + u * 1.8f + text_w(f, SEAT_NAMES[t], u * 1.2f) + u * 0.5f, y0 + u * 0.7f, u * 0.95f, bk_seat_ink(t, cw_rgba(0.24f, 0.18f, 0.14f, 1)));
    char pts[16];
    snprintf(pts, sizeof pts, "%d", bk_counter_value(&M.shown[t]));
    cw_text_style big = { .size = u * 2.4f, .color = cw_rgba(1, 0.86f, 0.45f, 1) };
    float pwid = cw_font_measure(f, pts, &big).width;
    cw_r2d_text(f, pts, cw_v2(x + pw - pwid - u * 0.7f, y0 + u * 0.3f), &big);
    /* the three cars: an icon each, the hull left beside it, or what became of it */
    float cw = (pw - u * 1.2f) / 3.0f;
    for (int k = 0; k < CR_CARS_PER; k++) {
      const cr_car *car = &s->car[t * CR_CARS_PER + k];
      float cx = x + u * 0.6f + cw * (float)k, cy = y0 + u * 2.65f, iw = u * 2.6f;
      cw_color body = c, dark = cw_rgba(0.08f, 0.06f, 0.05f, 1);
      if (car->state == CR_WRECKED) body = cw_rgba(0.22f, 0.2f, 0.19f, 1);
      if (car->state == CR_LOST) body = cw_rgba(c.r, c.g, c.b, 0.3f), dark = cw_rgba(0.08f, 0.06f, 0.05f, 0.3f);
      float kw = iw * ICON_K[k];
      cr_car_icon(k, cx + iw - kw, cy + (iw - kw) * 0.5f, kw, body, dark);
      { /* its name, and its role under that */
        float a = car->state == CR_LOST ? 0.5f : 1;
        text_l(f, KIND_NAME[k], cx, cy + u * 1.5f, u * 1.1f, cw_rgba(0.93f, 0.9f, 0.84f, a));
        text_l(f, KIND_ROLE_SHORT[k], cx, cy + u * 2.55f, u * 1.1f, cw_rgba(0.78f, 0.74f, 0.68f, a));
      }
      float tx = cx + iw + u * 0.25f;
      if (car->state == CR_RUN) {
        char hp[8];
        snprintf(hp, sizeof hp, "%d", car->hull);
        text_l(f, hp, tx, cy - u * 0.05f, u * 1.35f, car->hull * 2 > cr_hull_max(k) ? cw_rgba(0.95f, 0.92f, 0.86f, 1) : cw_rgba(1, 0.5f, 0.2f, 1));
      } else if (car->state == CR_WRECKED) { /* a red cross over the burnt shell */
        cw_r2d_line(cw_v2(cx + iw * 0.15f, cy - u * 0.1f), cw_v2(cx + iw * 0.85f, cy + iw * 0.5f + u * 0.1f), u * 0.28f, cw_rgba(0.95f, 0.2f, 0.12f, 1));
        cw_r2d_line(cw_v2(cx + iw * 0.85f, cy - u * 0.1f), cw_v2(cx + iw * 0.15f, cy + iw * 0.5f + u * 0.1f), u * 0.28f, cw_rgba(0.95f, 0.2f, 0.12f, 1));
      } else if (car->state == CR_HOME) { /* a little chequered flag */
        for (int qy = 0; qy < 3; qy++)
          for (int qx = 0; qx < 3; qx++)
            cw_r2d_rect(cw_rect_make(tx + (float)qx * u * 0.35f, cy + u * 0.1f + (float)qy * u * 0.35f, u * 0.35f, u * 0.35f),
                        (qx + qy) & 1 ? cw_rgba(0.1f, 0.1f, 0.1f, 1) : cw_rgba(0.95f, 0.95f, 0.9f, 1));
      }
    }
  }
}


static void hud(cw_vec2 sz, float dt) {
  cw_font f = cw_ui_font_sans();
  float u = sz.y / 54.0f;
  const cr_state *s = cr_game_state(&M.g);
  int turn = bk_match_over(M.g.match) ? -1 : bk_match_turn(M.g.match);
  view_hud(&M.g, sz, dt);
  crew_panels(sz, u, M.g.busy ? -1 : turn);
  /* the road: how far along */
  {
    const cr_state *v = view_shown();
    char line[64];
    if (v->finish_laid) snprintf(line, sizeof line, "Round %d   the finish is laid", v->round + 1);
    else snprintf(line, sizeof line, "Round %d   %d more section%s to the finish", v->round + 1, CR_COURSE - v->placed, CR_COURSE - v->placed == 1 ? "" : "s");
    cw_text_style st = { .size = u * 1.15f, .color = cw_rgba(0.95f, 0.88f, 0.75f, 0.95f), .outline_width = 1.5f };
    cw_r2d_text(f, line, cw_v2(u * 0.8f, sz.y - u * 2.2f), &st);
  }
  /* the banner: the last thing that happened */
  float ba;
  const char *b = view_banner(&ba);
  if (b[0]) {
    float w = text_w(f, b, u * 1.5f) + u * 3;
    cw_r2d_rect(cw_rect_make((sz.x - w) * 0.5f, sz.y * 0.205f, w, u * 2.6f), cw_rgba(0.06f, 0.045f, 0.035f, 0.82f * ba));
    text_c(f, b, sz.x * 0.5f, sz.y * 0.205f + u * 0.45f, u * 1.5f, cw_rgba(1, 0.9f, 0.75f, ba), 0);
  }
  cw_color ink = cw_rgba(1, 0.96f, 0.9f, 1);
  cw_vec2 at = cw_v2(sz.x * 0.5f, sz.y - u * 2.4f);
  if (bk_match_over(M.g.match)) {
    if (M.g.busy) return;
    int w = cr_winner(s);
    float pw = sz.x * 0.42f, ph = u * (7.5f + 2.0f * (float)s->teams), px = (sz.x - pw) * 0.5f, py = sz.y * 0.3f;
    cw_r2d_rect(cw_rect_make(px, py, pw, ph), cw_rgba(0.06f, 0.05f, 0.04f, 0.94f));
    cw_r2d_rect(cw_rect_make(px, py, pw, u * 0.35f), w == CR_DRAW ? cw_rgba(0.8f, 0.75f, 0.6f, 1) : bk_seat_color(w));
    char line[80];
    if (w == CR_DRAW) snprintf(line, sizeof line, "A dead heat");
    else snprintf(line, sizeof line, "%s wins the run", SEAT_NAMES[w]);
    text_c(f, line, sz.x * 0.5f, py + u * 1.2f, u * 2.4f, w == CR_DRAW ? ink : bk_seat_color(w), 0);
    int order[CR_MAX_TEAMS];
    for (int i = 0; i < s->teams; i++) order[i] = i;
    for (int i = 0; i < s->teams; i++)
      for (int j = i + 1; j < s->teams; j++)
        if (s->points[order[j]] > s->points[order[i]]) { int x = order[i]; order[i] = order[j]; order[j] = x; }
    for (int i = 0; i < s->teams; i++) {
      int t = order[i];
      snprintf(line, sizeof line, "%s   %d points   %d car%s home, %d rival%s wrecked%s", SEAT_NAMES[t], s->points[t], s->home_n[t],
               s->home_n[t] == 1 ? "" : "s", s->wrecks[t], s->wrecks[t] == 1 ? "" : "s",
               s->last_standing == t ? ", last standing" : "");
      text_c(f, line, sz.x * 0.5f, py + u * (4.6f + 2.0f * (float)i), u * 1.25f, bk_seat_color(t), 0);
    }
    if (M.g.over_ticks > (M.fast ? 150 : 300)) cw_prompt_text(f, "{ok} race again", -1, cw_v2(sz.x * 0.5f, py + ph - u * 1.6f), u * 1.2f, ink, CW_ALIGN_CENTER);
    return;
  }
  if (M.g.busy || turn < 0) return;
  char line[96];
  if (cr_game_is_cpu(&M.g, turn) || M.g.standin_seat == turn) {
    snprintf(line, sizeof line, M.g.standin_seat == turn ? "%s stepped away: the computer drives this turn" : s->phase == CR_P_ROCK ? "%s is up on the ridge" : "%s is driving", SEAT_NAMES[turn]);
    cw_prompt_text(f, line, -1, at, u * 1.25f, ink, CW_ALIGN_CENTER);
    return;
  }
  /* what the choice under the cursor does: its tooltip (tips.c) */
  const char *p = s->phase == CR_P_DIE ? "{left|right} choose a die    {ok} drive with it" :
                  s->phase == CR_P_CAR ? "{left|right} choose a car    {ok} drive it    {back} undo" :
                  s->phase == CR_P_PATH ? "{up|down} choose the way    {ok} go    {back} undo" :
                  s->phase == CR_P_ATTACK ? "{left|right} choose a target or hold fire    {ok} confirm    {back} undo" :
                  s->phase == CR_P_ROCK ? "{left|right} choose a lane or pass    {ok} roll it down" : "";
  snprintf(line, sizeof line, "%s: %s", SEAT_NAMES[turn], p);
  cw_prompt_text(f, line, turn, at, u * 1.25f, ink, CW_ALIGN_CENTER);
}

static void render(void *user, double alpha) {
  bk_prompt_pad(); /* a keyboard or mouse seat reads the pad's glyphs: the game binds no keys */
  (void)user, (void)alpha;
  static double last;
  double now = cw_time();
  float dt = last > 0 ? (float)(now - last) : 0;
  last = now;
  cw_shell_screen sc = cw_shell_screen_now();
  if (M.playing && (sc == CW_SHELL_PLAY || sc == CW_SHELL_PAUSE) && cw_shell_hud_shown() && !bk_hud_hidden()) {
    cw_r2d_begin(&(cw_r2d_pass_desc){ 0 });
    cw_vec2 sz = cw_r2d_canvas_size();
    hud(sz, dt);
    if (bk_rules_begin(M.help)) how_card(sz, true), bk_rules_end(); /* the card grows out of its hint (bk_rules.h) */
    if (M.help || bk_match_over(M.g.match)) cr_tips_hide(dt); /* the card or the results cover the table */
    else cr_tips_draw(&M.g, dt);
    cw_r2d_end();
  }
  cw_shell_draw();
}

cw_app_desc cw_main(int argc, char **argv) {
  (void)argc, (void)argv;
  static cw_app_desc base = { .title = "Cinder Run", .width = 1280, .height = 720, .init = init, .fixed_update = fixed_update,
                              .update = update, .render = render, .debug = true };
  base.save = cw_shell_save_region();
  base.save_size = cw_shell_save_region_size();
  return cw_scene_app("main.cwscene", &base);
}
