/* Wealdmark (codename wealdmark): lay land tiles into one growing landscape and stand wardens on its lanes, towns,
 * chapels and meadows. Two to four seats on one screen: people on pads, people passing a pad, or the computer at
 * Easy, Normal or Hard; one person alone plays a Normal computer. How to play and Credits are pages on the title; the
 * credits page names the game it is inspired by (the only place it is named).
 *
 * src/rules.c is the game (pure, a bk_game), src/tiles.c the tile kinds, src/game.c the match (seats, the choices, the
 * cursor), src/view.c and src/art.c the landscape and the HUD, this file the shell and the frame.
 *
 * Test switches (cw_test_env):
 *   WEALDMARK_SEATS=c2,p,...  skip the menus (read in the shell's menu tick, bk_title): p a person on a pad, h a hot seat,
 *                             c0..c2 a computer at that level (the self-playing cart wealdmark_auto seats c2,c1,c1,c0 itself)
 *   WEALDMARK_SEED=n          the game seed (default: a new one each match; the self-playing cart: 1)
 *   WEALDMARK_FAST=1          short waits between steps
 *   WEALDMARK_NEWCOMER=1      a test player on seat 1 who uses only what the screen offers (=lost: never chooses); with
 *                             no seats switch it starts itself against a Normal computer
 *   BK_NO_HUD=1               the table alone (the launcher art's key frames)
 * The debug request `replay` replays the match from its own input recording and compares (game.replay_match). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "boardkit/bk_shell.h"
#include "cartwheel/debug.h"
#include "cartwheel/input.h"
#include "cartwheel/pick3d.h"
#include "cartwheel/platform.h"
#include "cartwheel/prompt.h"
#include "cartwheel/render2d.h"
#include "cartwheel/render3d.h"
#include "cartwheel/scene_file.h"
#include "cartwheel/shell.h"
#include "cartwheel/ui.h"
#include "game.h"
#include "view.h"

typedef struct save_data {
  uint8_t seen_help;
  uint8_t pad[3];
  uint32_t matches;
} save_data;

static struct {
  mg_game g;
  bool started_by_env, fresh, in_match;
  int seats_cpu[BK_MAX_SEATS];
  int players;
  uint64_t seed;
  bool fast;
  int over_ticks;
  int32_t replaying, replay_done, replay_match, replay_hash_match;
  uint64_t want_state;
  uint32_t want_input;
  uint8_t *recording;
  size_t recording_len;
  int32_t turn, phase, over, score[BK_MAX_SEATS], hand[BK_MAX_SEATS], cpu_moves, moves, help, plen, busy, ticks, players_dbg, matches_done,
      pointer_picks, undos, winners, tiles_moving, ghosts, wardens_shown, over_frame, person_kinds[6], person_wardens, cursor, nplaced,
      discards, bag_left, standing;
  uint32_t state_hash;
  int32_t ntargets, target_px[2 * 64], target_code[64], target_turns[64];
} M;

/* the newcomer test player (see newcomer_tick) */
static struct {
  int mode, wait, hops, dir, last, sought, want;
  bool tried_turn, tried_back, decided;
  unsigned tried_kinds; /* warden places it has stood on, a bit per WM_SEG_* */
  cw_rng rng;
  int32_t moves;
} NB;

static void newcomer_reset(void) {
  const char *nb = cw_test_env("WEALDMARK_NEWCOMER");
  int mode = nb && *nb ? (strcmp(nb, "lost") == 0 ? 2 : 1) : 0;
  memset(&NB, 0, sizeof NB);
  NB.mode = mode;
  cw_rng_seed(&NB.rng, 77);
  NB.hops = 2;
  NB.last = -2;
  NB.want = -1;
}

static void new_match(void) {
  newcomer_reset();
  save_data *sv = cw_shell_game_save();
  mg_start(&M.g, M.players, M.seats_cpu, M.seed, M.fast, view_logic_camera());
  view_start(&M.g);
  bool any_person = false;
  for (int i = 0; i < M.players; i++) any_person |= M.seats_cpu[i] < 0;
  M.g.help = any_person && sv && !sv->seen_help && !cw_test_env("WEALDMARK_SEATS") && !NB.mode;
  if (sv && any_person) {
    sv->seen_help = 1;
    sv->matches++;
    cw_shell_save_commit();
  }
  M.fresh = true;
  M.in_match = true;
  M.over_ticks = 0;
  cw_input_record_begin();
}

static uint64_t fresh_seed(void) {
  const char *e = cw_test_env("WEALDMARK_SEED");
  if (e && *e) return strtoull(e, NULL, 10);
#ifdef WEALDMARK_AUTOPILOT
  return 1;
#else
  save_data *sv = cw_shell_game_save();
  return bk_seed_mix((uint64_t)(cw_time() * 1e6), sv ? sv->matches : 0);
#endif
}

static void start(int players, void *user) {
  (void)user;
  int n = players > BK_MAX_SEATS ? BK_MAX_SEATS : players < 1 ? 1 : players;
  for (int i = 0; i < BK_MAX_SEATS; i++) {
    cw_shell_cpu_level lv;
    M.seats_cpu[i] = i < n && cw_shell_seat_cpu(i, &lv) ? (int)lv : -1;
  }
  if (n < 2) M.seats_cpu[n++] = CW_SHELL_CPU_NORMAL; /* one person alone plays a Normal computer */
  M.players = n;
  M.seed = fresh_seed();
  const char *f = cw_test_env("WEALDMARK_FAST");
  M.fast = f && *f == '1';
#ifdef WEALDMARK_AUTOPILOT
  M.fast = true;
#endif
  new_match();
}

static void quit(void *user) {
  (void)user;
  M.in_match = false;
}

static void pause_item(int index, void *user) {
  (void)user;
  if (index == 0) M.g.help = true;
}

static void cmd_replay(int argc, const char **argv, cw_reply *r) {
  (void)argc, (void)argv;
  if (cw_shell_screen_now() != CW_SHELL_PLAY || !cw_input_recording_active()) {
    cw_reply_error(r, "replay needs a match in play (it replays the match from its start)");
    return;
  }
  M.want_state = bk_match_hash(M.g.match);
  cw_input_record_end();
  M.want_input = cw_input_record_hash();
  size_t len = 0;
  const uint8_t *d = cw_input_recording(&len);
  cw_free(M.recording);
  M.recording = cw_alloc(len ? len : 1, CW_MEM_GAME);
  memcpy(M.recording, d, len);
  M.recording_len = len;
  uint32_t ticks = cw_input_record_ticks();
  mg_start(&M.g, M.players, M.seats_cpu, M.seed, M.fast, view_logic_camera());
  view_start(&M.g);
  newcomer_reset();
  if (!cw_input_replay_begin(M.recording, M.recording_len)) {
    cw_reply_error(r, "the recording did not load");
    return;
  }
  M.replaying = 1;
  M.replay_done = M.replay_match = M.replay_hash_match = 0;
  cw_reply_printf(r, "{\"ticks\":%u,\"bytes\":%zu,\"input\":%u}", ticks, len, M.want_input);
}

static const char *const SEAT_NAMES[BK_MAX_SEATS] = { "Alder", "Briar", "Corrie", "Delph" };

static const char *const CREDIT_LINES[] = { "Design, code and art: Luis Montes", "Every tile, town and tree is drawn by the game's own code",
                                            "The wardens are our own models, made in Blender (games/wealdmark/models/wardens.blend)",
                                            "Made with cartwheel-engine and three.c (MIT)", NULL };
static const bk_credits CREDITS = { .title = "Wealdmark", .inspired_by = "Inspired by Carcassonne", .lines = CREDIT_LINES };

static void how_to_play(cw_vec2 canvas, void *user) {
  (void)user;
  view_help_page(canvas);
}

/* the menus' tick (bk_title, after the kit read WEALDMARK_SEATS; it runs while the scene app's tree is paused): the
 * newcomer alone starts itself against a Normal computer, the self-playing cart four computers. Frame 4: a host's env
 * request (sent at frame 2) is in by then. */
static void menu_update(cw_shell_screen screen, void *user) {
  (void)user;
  if (M.started_by_env || screen != CW_SHELL_TITLE || cw_frame_index() < 4) return;
  if (bk_lobby_started_by_test()) { M.started_by_env = true; return; }
  const char *nb = cw_test_env("WEALDMARK_NEWCOMER");
  if (nb && *nb) {
    static const int SEATS[2] = { CW_SHELL_SEAT_PAD, CW_SHELL_CPU_NORMAL };
    M.started_by_env = true;
    cw_shell_start_seats(2, SEATS);
    return;
  }
#ifdef WEALDMARK_AUTOPILOT
  M.started_by_env = true;
  static const int AUTO[4] = { CW_SHELL_CPU_HARD, CW_SHELL_CPU_NORMAL, CW_SHELL_CPU_NORMAL, CW_SHELL_CPU_EASY };
  cw_shell_start_seats(4, AUTO);
#endif
}

static const bk_title TITLE = {
  .surface = { 0, 0.8f, 0.85f, 0.022f },
  .test_env = "WEALDMARK_SEATS", .credits = &CREDITS, .how_to_play = how_to_play, .menu_update = menu_update };

static void init(void *user) {
  (void)user;
  cw_shell_desc d = { 0 };
  cw_color seat_colors[BK_MAX_SEATS];
  for (int s = 0; s < BK_MAX_SEATS; s++) seat_colors[s] = wm_seat_color(s);
  bk_lobby_desc(&d, BK_MAX_SEATS, SEAT_NAMES, seat_colors);
  d.title = "Wealdmark";
  d.subtitle = "a landscape, tile by tile";
  d.start = start;
  d.quit = quit;
  d.game_save_size = sizeof(save_data);
  d.pause_items[0] = "How to play";
  d.pause_item = pause_item;
  d.accent = cw_rgba(0.55f, 0.78f, 0.35f, 1);
  bk_title_desc(&d, &TITLE);
  cw_shell_init(&d);
  mg_actions_init(&M.g);
  view_init(cw_scene_app_tree());
  tips_init();
  cw_debug_i32("game.turn", &M.turn);
  cw_debug_i32("game.phase", &M.phase);
  cw_debug_i32("game.over", &M.over);
  cw_debug_field("game.score", M.score, CW_DBG_I32, BK_MAX_SEATS);
  cw_debug_field("game.hand", M.hand, CW_DBG_I32, BK_MAX_SEATS);
  cw_debug_i32("game.cpu_moves", &M.cpu_moves);
  cw_debug_i32("game.moves", &M.moves);
  cw_debug_i32("game.help", &M.help);
  cw_debug_i32("game.plen", &M.plen);
  cw_debug_i32("game.busy", &M.busy);
  cw_debug_i32("game.ticks", &M.ticks);
  cw_debug_i32("game.players", &M.players_dbg);
  cw_debug_f32("bk.seat_scale", &view_seat_scale);
  cw_debug_f32("bk.seat_cover", &view_seat_cover);
  cw_debug_field("game.person_kinds", M.person_kinds, CW_DBG_I32, 6);
  cw_debug_i32("game.person_wardens", &M.person_wardens);
  cw_debug_i32("game.cursor", &M.cursor);
  cw_debug_i32("game.matches_done", &M.matches_done);
  cw_debug_i32("game.over_frame", &M.over_frame);
  cw_debug_i32("game.pointer_picks", &M.pointer_picks);
  cw_debug_i32("game.undos", &M.undos);
  cw_debug_i32("game.winners", &M.winners);
  cw_debug_i32("game.tiles_moving", &M.tiles_moving);
  cw_debug_i32("game.ghosts", &M.ghosts);
  cw_debug_i32("game.wardens_shown", &M.wardens_shown);
  cw_debug_i32("game.standing", &M.standing);
  cw_debug_i32("game.nplaced", &M.nplaced);
  cw_debug_i32("game.discards", &M.discards);
  cw_debug_i32("game.bag_left", &M.bag_left);
  cw_debug_i32("game.ntargets", &M.ntargets);
  cw_debug_field("game.target_px", M.target_px, CW_DBG_I32, 128);
  cw_debug_field("game.target_code", M.target_code, CW_DBG_I32, 64);
  cw_debug_field("game.target_turns", M.target_turns, CW_DBG_I32, 64);
  cw_debug_i32("game.newcomer_moves", &NB.moves);
  cw_debug_u32("game.state_hash", &M.state_hash);
  cw_debug_i32("game.replaying", &M.replaying);
  cw_debug_i32("game.replay_done", &M.replay_done);
  cw_debug_i32("game.replay_match", &M.replay_match);
  cw_debug_i32("game.replay_hash_match", &M.replay_hash_match);
  cw_debug_command("replay", "replay: replay the match from its start out of its own recording, then compare (game.replay_match)", cmd_replay);
}

static void debug_fields(void) {
  const wm_state *s = mg_state(&M.g);
  M.turn = M.g.turn;
  M.phase = s->phase;
  if (M.g.over && !M.over) { M.matches_done++; if (!M.over_frame) M.over_frame = (int32_t)cw_frame_index(); } /* the first match's end */
  M.over = M.g.over;
  for (int i = 0; i < BK_MAX_SEATS; i++) {
    M.score[i] = i < s->players ? s->score[i] : 0;
    M.hand[i] = i < s->players ? s->hand[i] : 0;
  }
  M.cpu_moves = M.g.cpu_moves;
  M.moves = s->moves_played;
  M.help = M.g.help;
  M.plen = M.g.plen;
  M.busy = mg_busy(&M.g);
  M.ticks = M.g.ticks;
  M.players_dbg = M.g.players;
  M.pointer_picks = M.g.pointer_picks;
  M.undos = M.g.undos;
  memcpy(M.person_kinds, M.g.person_kinds, sizeof M.person_kinds);
  M.person_wardens = M.g.person_wardens;
  M.cursor = mg_cursor_id(&M.g);
  M.nplaced = s->nplaced;
  M.discards = s->discards;
  M.bag_left = wm_bag_left(s);
  M.standing = s->nwarden;
  M.winners = s->phase == WM_PHASE_OVER ? (int32_t)wm_winners(s) : -1;
  M.state_hash = (uint32_t)bk_match_hash(M.g.match);
  M.ntargets = M.g.ntargets < 64 ? M.g.ntargets : 64;
  for (int i = 0; i < 64; i++) {
    cw_vec2 q = i < M.ntargets ? cw_cursors_screen(bk_select_cursors(M.g.sel), M.g.turn, i) : (cw_vec2){ -1, -1 };
    M.target_px[2 * i] = (int32_t)(q.x + 0.5f), M.target_px[2 * i + 1] = (int32_t)(q.y + 0.5f);
    M.target_code[i] = i < M.ntargets ? M.g.target[i] : -1;
    int tc = M.target_code[i];
    M.target_turns[i] = tc >= 0 && tg_kind(tc) == TG_CELL ? __builtin_popcount(mg_turns_at(&M.g, tg_index(tc) % WM_GW, tg_index(tc) / WM_GW)) : 0;
  }
}

/* WEALDMARK_NEWCOMER=1: a test player on seat 1 who knows only what the screen shows: the lit squares, the turn marks,
 * the rings on a tile just laid and the chips beside it, and the prompt's words. It hops a few times along the lit
 * choices and chooses, again and again. It is curious once about each thing the prompt offers: turning a tile with
 * the turn buttons, each kind of place a warden can stand (lane, town, meadow, chapel), and taking a tile back; it
 * often keeps its wardens home when it has few left. =lost hops but never chooses (the control). Its presses go in
 * as seat 1's actions, recorded like a pad's. */
static void newcomer_tick(void) {
  if (!NB.mode || !M.in_match || !M.g.match || M.g.over || mg_seat_is_cpu(&M.g, 0)) { if (NB.mode) cw_input_set_actions(0, NULL, 0); return; }
  cw_action_value v[1];
  int n = 0;
  static const int DIRS[4] = { A_RIGHT, A_DOWN, A_LEFT, A_UP };
  const wm_state *s = mg_state(&M.g);
  if (M.g.turn == 0 && !mg_busy(&M.g) && !M.g.help && M.g.ntargets) {
    int id = mg_cursor_id(&M.g);
    if (NB.wait == 1 && id == NB.last) NB.dir = (NB.dir + 1) % 4; /* a hop that went nowhere: the next way round */
    if (NB.wait > 0) { NB.wait--; cw_input_set_actions(0, NULL, 0); return; }
    /* at the start of a warden choice: what it is curious about */
    if (s->phase == WM_PHASE_WARDEN && !NB.decided) {
      NB.decided = true;
      NB.sought = 0;
      NB.want = -1;
      if (!NB.tried_back && s->nplaced >= 8 && NB.mode == 1) { NB.want = 100; } /* take the tile back once */
      else if (s->hand[0] > 0) {
        static const int ORDER[4] = { WM_SEG_TOWN, WM_SEG_LANE, WM_SEG_MEADOW, WM_SEG_CHAPEL };
        for (int k = 0; k < 4 && NB.want < 0; k++) {
          if (NB.tried_kinds >> ORDER[k] & 1) continue;
          for (int i = 0; i < M.g.ntargets; i++)
            if (tg_kind(M.g.target[i]) == TG_SEG && wm_tile_seg(s, s->last, tg_index(M.g.target[i]))->type == ORDER[k]) NB.want = ORDER[k];
        }
        if (NB.want < 0 && s->hand[0] > 3 && cw_rng_int(&NB.rng, 0, 2) == 0) NB.want = 50; /* any lit ring */
      }
    }
    if (s->phase != WM_PHASE_WARDEN) NB.decided = false;
    bool on_want = false;
    if (id >= 0 && s->phase == WM_PHASE_WARDEN) {
      if (NB.want == 100) on_want = true;
      else if (NB.want == 50) on_want = tg_kind(id) == TG_SEG;
      else if (NB.want >= 0) on_want = tg_kind(id) == TG_SEG && wm_tile_seg(s, s->last, tg_index(id))->type == NB.want;
      else on_want = tg_kind(id) == TG_HOME;
    }
    if (s->phase == WM_PHASE_WARDEN && NB.want == 100 && NB.mode == 1) {
      v[n++] = (cw_action_value){ M.g.act[A_BACK], 1 }; /* the prompt offers taking the tile back */
      NB.tried_back = true, NB.decided = false, NB.want = -1, NB.wait = 8;
    } else if (s->phase == WM_PHASE_WARDEN && (!on_want || NB.mode == 2)) {
      v[n++] = (cw_action_value){ M.g.act[DIRS[NB.dir]], 1 };
      NB.last = id;
      NB.wait = 6;
      if (++NB.sought > 30) NB.want = -1; /* not found: keep the wardens home this time */
    } else if (s->phase == WM_PHASE_PLACE && (NB.hops > 0 || NB.mode == 2 || (id >= 0 && tg_kind(id) == TG_BACK))) {
      v[n++] = (cw_action_value){ M.g.act[DIRS[NB.dir]], 1 };
      if (NB.hops > 0) NB.hops--;
      NB.last = id;
      NB.wait = 6;
    } else if (s->phase == WM_PHASE_PLACE && M.g.plen == 0 && !NB.tried_turn && id >= 0 && tg_kind(id) == TG_CELL &&
               __builtin_popcount(mg_turns_at(&M.g, tg_index(id) % WM_GW, tg_index(id) / WM_GW)) > 1) {
      v[n++] = (cw_action_value){ M.g.act[A_TURN_R], 1 }; /* the prompt offers turning the tile */
      NB.tried_turn = true;
      NB.wait = 8;
    } else {
      if (s->phase == WM_PHASE_WARDEN && id >= 0 && tg_kind(id) == TG_SEG) NB.tried_kinds |= 1u << wm_tile_seg(s, s->last, tg_index(id))->type;
      v[n++] = (cw_action_value){ M.g.act[A_OK], 1 };
      NB.last = -2;
      NB.moves++;
      NB.hops = cw_rng_int(&NB.rng, 0, 3);
      NB.wait = 8;
    }
  }
  cw_input_set_actions(0, v, n);
}

static void fixed_update(void *user, double dt) {
  (void)user, (void)dt;
  newcomer_tick();
  if (!cw_shell_update()) return;
  if (!M.in_match || !M.g.match) return;
  if (M.fresh) { M.fresh = false; return; }
  if (M.replaying && !cw_input_replay_active()) {
    M.replay_match = bk_match_hash(M.g.match) == M.want_state;
    M.replay_hash_match = cw_input_replay_hash() == M.want_input;
    M.replaying = 0;
    M.replay_done = 1;
    cw_info("wealdmark replay: state %s, input hash %s", M.replay_match ? "same" : "DIFFERENT", M.replay_hash_match ? "same" : "DIFFERENT");
  }
  mg_tick(&M.g);
  if (M.g.over) {
    M.over_ticks++;
    bool again = false, title = false;
    for (int i = 0; i < M.g.players && M.over_ticks > 60; i++) {
      if (mg_seat_is_cpu(&M.g, i)) continue;
      again |= cw_action_just_pressed(i, M.g.act[A_OK]);
      title |= cw_action_just_pressed(i, M.g.act[A_BACK]);
    }
    bool all_cpu = true;
    for (int i = 0; i < M.g.players; i++) all_cpu &= mg_seat_is_cpu(&M.g, i);
    if (all_cpu && M.over_ticks > 600) again = true;
    if (again) {
      M.seed = M.seed + 1;
      debug_fields();
      new_match();
      return;
    } else if (title) {
      M.in_match = false;
      cw_shell_to_title();
    }
  }
  debug_fields();
}

static void render(void *user, double alpha) {
  bk_prompt_pad(); /* a keyboard or mouse seat reads the pad's glyphs: the game binds no keys */
  (void)user, (void)alpha;
  /* animation steps a fixed sixtieth a frame, never the wall clock: every host draws the same frame N */
  float dt = 1.0f / 60.0f;
  bool lineup = view_lineup(dt); /* (a test switch: every tile kind with wardens, in place of the view) */
  if (!lineup && (!M.in_match || !M.g.match)) view_attract(dt);
  if (!lineup && M.in_match && M.g.match) {
    if (cw_shell_screen_now() == CW_SHELL_PLAY) mg_pointer(&M.g, cw_scene_app_tree());
    view_frame(&M.g, dt);
    M.tiles_moving = view_tiles_moving();
    M.ghosts = view_ghosts_shown();
    M.wardens_shown = view_wardens_shown();
  }
  cw_r2d_begin(&(cw_r2d_pass_desc){ .clear = false });
  if (M.in_match && M.g.match && cw_shell_hud_shown() && !bk_hud_hidden()) view_hud(&M.g, dt);
  cw_r2d_end();
  cw_shell_draw();
}

cw_app_desc cw_main(int argc, char **argv) {
  (void)argc, (void)argv;
  static cw_app_desc base = { .title = "Wealdmark", .width = 1280, .height = 720, .init = init, .fixed_update = fixed_update,
                              .render = render, .debug = true, .touch_pointer = true };
  base.save = cw_shell_save_region();
  base.save_size = cw_shell_save_region_size();
  return cw_scene_app("main.cwscene", &base);
}
