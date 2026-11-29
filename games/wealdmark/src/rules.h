/* Wealdmark: the rules, pure and headless.
 *
 * Two to four players build one landscape from 72 square land tiles. On a turn a player draws a tile (the one
 * random thing in the game, shown to everyone), turns it and lays it beside the tiles already down so that every
 * edge it touches matches: meadow to meadow, lane to lane, town to town. A tile that fits nowhere is set aside and
 * another drawn. Then the player may stand one of their seven wardens on a lane, a town, a chapel or a meadow of
 * that tile, as long as nobody stands on that lane, town or meadow yet (counting everything it already joins).
 *
 * A lane is finished when both ends stop (at a town, a chapel, a crossing or a lane's end); a town when its wall
 * closes all the way round; a chapel when all eight tiles around it are down. A finished one scores at once and
 * its wardens come home: a lane 1 a tile, a town 2 a tile and 2 a banner, a chapel 9. Whoever has the most
 * wardens on it takes the points; a tie shares them in full. When the last tile is down, the unfinished ones score
 * too (lane 1 a tile, town 1 a tile and 1 a banner, chapel 1 plus 1 a neighbour), and each meadow gives 3 for
 * every finished town it touches to whoever leads it. Most points wins; a tie is a shared win.
 *
 * The state is flat and fixed size. The draw is a chance node (turn() == BK_CHANCE) with outcomes(): each kind
 * left, weighted by how many are left, so nobody (the computer included) knows the next tile.
 *
 * Moves (bk_move_pack fields): kind first.
 *   WM_MV_PLACE   x, y, turn (0..3 quarters clockwise)
 *   WM_MV_WARDEN  segment of the tile just laid (WM_NO_WARDEN: none)
 *   WM_MV_DRAW    (chance) the kind drawn */
#ifndef WEALDMARK_RULES_H
#define WEALDMARK_RULES_H

#include <stdbool.h>
#include <stdint.h>

#include "boardkit/bk_game.h"
#include "tiles.h"

#define WM_GW 31
#define WM_CELLS (WM_GW * WM_GW)
#define WM_GSEG (WM_TILE_TOTAL * WM_SEGMAX)
#define WM_WARDENS 7
#define WM_MAX_ON_TABLE (BK_MAX_SEATS * WM_WARDENS)
#define WM_NO_WARDEN 0xfe

enum { WM_PHASE_DRAW = 0, WM_PHASE_PLACE, WM_PHASE_WARDEN, WM_PHASE_OVER };
enum { WM_MV_PLACE = 0, WM_MV_WARDEN = 1, WM_MV_DRAW = 9 };
/* what points were for (the results' columns) */
enum { WM_PTS_LANE = 0, WM_PTS_TOWN, WM_PTS_CHAPEL, WM_PTS_MEADOW, WM_PTS_KINDS };

typedef struct wm_state {
  uint8_t players;
  uint8_t phase;
  uint8_t turn;          /* the seat to move (place and warden) */
  uint8_t cur;           /* the kind drawn, 0xff none */
  uint8_t last;          /* the tile laid this turn (placement number), 0xff none */
  uint8_t nplaced;
  uint8_t discards;      /* tiles that fitted nowhere */
  uint8_t nwarden;       /* wardens standing on the table */
  uint8_t minx, maxx, miny, maxy; /* the tiles' extent */
  uint8_t bag[WM_KINDS];
  uint8_t hand[BK_MAX_SEATS];
  uint8_t pad0[1];
  int16_t score[BK_MAX_SEATS];
  int16_t got[BK_MAX_SEATS][WM_PTS_KINDS]; /* points by what scored them */
  int16_t end_got[BK_MAX_SEATS];          /* points from the end of the game */
  uint16_t moves_played;
  uint8_t grid[WM_CELLS];                 /* placement number + 1, 0 empty */
  uint8_t tk[WM_TILE_TOTAL], tr[WM_TILE_TOTAL], tx[WM_TILE_TOTAL], ty[WM_TILE_TOTAL];
  uint16_t parent[WM_GSEG];
  uint8_t open[WM_GSEG];                  /* at a root: lane or town edges still open */
  uint8_t wk[WM_MAX_ON_TABLE], ws[WM_MAX_ON_TABLE], wo[WM_MAX_ON_TABLE]; /* standing wardens: tile, segment, owner */
} wm_state;

static inline bk_move wm_move(int kind, int a, int b, int c) { return bk_move_pack(kind, a, b, c, 0, 0, 0, 0); }
static inline int wm_mv_kind(bk_move m) { return bk_move_field(m, 0); }
static inline int wm_mv_a(bk_move m) { return bk_move_field(m, 1); }
static inline int wm_mv_b(bk_move m) { return bk_move_field(m, 2); }
static inline int wm_mv_c(bk_move m) { return bk_move_field(m, 3); }

/* a new game for 2..4 players: the opening tile in the middle, the rest in the bag; phase DRAW */
void wm_init(wm_state *s, int players);
void wm_game(bk_game *g, int players);

int wm_moves(const wm_state *s, bk_move *out, int cap);
void wm_apply(wm_state *s, bk_move m);
int wm_turn(const wm_state *s);
bool wm_terminal(const wm_state *s);
int wm_outcomes(const wm_state *s, bk_move *out, uint32_t *weight, int cap);
void wm_evaluate(const wm_state *s, float score[BK_MAX_SEATS]);
uint64_t wm_hash(const wm_state *s);

int wm_bag_left(const wm_state *s);
/* can kind k turned rot lie at (x, y) */
bool wm_fits(const wm_state *s, int k, int rot, int x, int y);
/* the global segment (tile number * WM_SEGMAX + segment) and its root */
int wm_find(const wm_state *s, int gseg);
/* segment seg of tile number t, as kind k's segment (its type, anchor...) */
const wm_seg *wm_tile_seg(const wm_state *s, int t, int seg);
/* the tile point a segment's warden stands on, in table cells (x + u, y + v) */
void wm_seg_point(const wm_state *s, int t, int seg, float *x, float *y);
/* who stands on the feature of global segment g: wardens per seat; returns the total */
int wm_owners(const wm_state *s, int g, int count[BK_MAX_SEATS]);
/* a chapel's tiles around it that are down (0..8) */
int wm_chapel_neighbours(const wm_state *s, int t);

/* one feature: what it is, how big, whether it is finished, what it is worth now, who leads it */
typedef struct wm_feature {
  int root;
  int type;        /* WM_SEG_* */
  int tiles, banners;
  bool done;
  int value;       /* the points it gives now: finished, or as the game's end would score it */
  int done_value;  /* what it gives when finished (towns and lanes; a chapel 9; a meadow its value) */
  int owners[BK_MAX_SEATS];
  unsigned leaders; /* seats with the most wardens on it (0: nobody stands on it) */
  int towns;       /* meadow: finished towns it touches */
} wm_feature;
/* the feature of tile t's segment seg */
void wm_feature_of(const wm_state *s, int t, int seg, wm_feature *out);
/* the features tile t would finish if the turn ended now (lanes, towns, chapels around it), each once; returns the
 * count (<= cap) */
int wm_finished_by(const wm_state *s, int t, wm_feature *out, int cap);
/* winners when over: a bit per seat with the top score */
unsigned wm_winners(const wm_state *s);
void wm_move_label(const wm_state *s, bk_move m, char *buf, int cap);
const char *wm_seg_word(int type); /* "lane", "town", "meadow", "chapel" */

#endif
