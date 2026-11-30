/* First Hearth: where things sit on the table (world units, y up, the camera looks from +z). The village board's
 * painted regions in tools/make-textures.mjs use the same numbers. */
#ifndef FIRSTHEARTH_LAYOUT_H
#define FIRSTHEARTH_LAYOUT_H

#include <math.h>
#include <stdbool.h>

#include "boardkit/bk_view.h"
#include "rules.h"
#include "three.h"

#define LY_BOARD_X0 (-9.0f)
#define LY_BOARD_X1 9.0f
#define LY_BOARD_Z0 (-6.0f)
#define LY_BOARD_Z1 4.0f
#define LY_BOARD_Y 0.22f   /* the board's top */
#define LY_MAT_Z 6.9f      /* the player mats' centre line */
#define LY_MAT_W 4.3f
#define LY_MAT_D 3.7f
#define LY_MAT_Y 0.03f
#define LY_CARD_W 1.44f
#define LY_CARD_D 2.0f

/* each site's centre and half extents on the board (x, z, hx, hz) */
static const float LY_SITE[TR_NSITES][4] = {
  { -5.6f, 0.0f, 3.0f, 1.55f },  /* hunting grounds */
  { -6.3f, -3.7f, 2.4f, 1.6f },  /* forest */
  { -2.1f, -3.8f, 1.8f, 1.45f }, /* clay bank */
  { 2.1f, -3.8f, 1.8f, 1.45f },  /* quarry */
  { 6.3f, -3.7f, 2.4f, 1.6f },   /* river */
  { -1.55f, 0.0f, 1.25f, 1.25f },/* hearth */
  { 1.55f, 0.0f, 1.25f, 1.25f }, /* garden */
  { 5.5f, 0.0f, 1.9f, 1.3f },    /* tool bench */
  { -7.3f, 2.85f, 0.8f, 1.1f },  /* cards */
  { -5.3f, 2.85f, 0.8f, 1.1f },
  { -3.3f, 2.85f, 0.8f, 1.1f },
  { -1.3f, 2.85f, 0.8f, 1.1f },
  { 1.5f, 2.85f, 0.95f, 0.95f }, /* building piles */
  { 3.6f, 2.85f, 0.95f, 0.95f },
  { 5.7f, 2.85f, 0.95f, 0.95f },
  { 7.8f, 2.85f, 0.95f, 0.95f },
};

static inline t3_vec3 ly_site(int site) { return (t3_vec3){ LY_SITE[site][0], LY_BOARD_Y, LY_SITE[site][1] }; }

/* where kin number k (0..) of a seat stands at a site: a row per seat at the gathering sites, a little group
 * elsewhere (cards and piles: beside the card or the hut) */
static inline t3_vec3 ly_kin_at_site(int site, int seat, int k, int players) {
  const float *r = LY_SITE[site];
  if (site <= TR_S_GOLD) {
    float rows = (float)players, dz = fminf(0.42f, r[3] * 1.5f / rows);
    float z = r[1] + ((float)seat - (rows - 1) * 0.5f) * dz;
    int per = site == TR_S_HUNT ? 10 : 7;
    float dx = fminf(0.34f, r[2] * 1.6f / (float)per);
    float x = r[0] + ((float)k - (float)(per - 1) * 0.5f) * dx;
    return (t3_vec3){ x, LY_BOARD_Y, z + (k & 1) * 0.06f };
  }
  if (site <= TR_S_TOOL) return (t3_vec3){ r[0] - 0.55f + (float)k * 0.38f, LY_BOARD_Y, r[1] + 0.55f };
  if (site <= TR_S_CARD3) return (t3_vec3){ r[0] + 0.55f, LY_BOARD_Y, r[1] - 0.95f };
  return (t3_vec3){ r[0] + 0.7f, LY_BOARD_Y, r[1] - 0.7f };
}

/* the seats' mats: in a row along the near edge. At four seats the row fills the table's width and each seat's held
 * cards fan past its mat's front edge; with two or three seats each mat (and everything on it) grows into the room the
 * missing mats used (bk_seat_areas), as far as the depth above the prompt line lets it, and the held cards stand in a
 * column at the mat's right instead (the depth that row took goes to the mat). Two seats (the camera a little closer,
 * as it always was) stand apart at the table's two sides, clear of the prompt line in the middle, so they can reach
 * further down the screen. */
#define LY_ROOM_W4 18.25f    /* the four-seat row's width */
#define LY_ROOM_W 22.0f      /* fewer seats: the table's width the screen shows at the mats' depth */
#define LY_ROOM_Z0 5.05f     /* the mats' back edge: clear of the board and the line under it */
#define LY_ROOM_D 4.4f       /* to the prompt line at the screen's foot, at the table camera */
#define LY_ROOM_D4 4.7f      /* four seats: the mats and the card row past them, as before */
#define LY_COL_W 1.05f       /* two or three seats: the held cards' column right of a mat */
#define LY_ROOM2_X 3.4f      /* two seats: each side's room from here out (the prompt line between them) */
#define LY_ROOM2_W 7.2f
#define LY_ROOM2_D 4.45f     /* to the screen's foot at the two-seat camera */
static inline bool ly_cards_beside(int players) { return players < 4; }
typedef struct ly_seat_t { float x, z, s; } ly_seat_t;
static inline ly_seat_t ly_seat(int seat, int players) {
  static ly_seat_t cache[5][4];
  static bool done[5];
  if (players < 1 || players > 4 || seat < 0 || seat >= players) return (ly_seat_t){ 0, LY_MAT_Z, 1 };
  if (!done[players]) {
    bool side = ly_cards_beside(players);
    bk_seat_layout L = { .space = { -0.5f * (side ? LY_ROOM_W : LY_ROOM_W4), LY_ROOM_Z0, side ? LY_ROOM_W : LY_ROOM_W4, side ? LY_ROOM_D : LY_ROOM_D4 }, .w = LY_MAT_W + (side ? LY_COL_W : 0),
                         .h = side ? LY_MAT_D : LY_ROOM_D4, .gap = 0.35f, .arrange = BK_SEATS_ROW, .align_x = 0.5f, .align_y = 0 };
    bk_seat_area a[4];
    if (players == 2) /* a side each: the left seat leans toward the middle from the left, the right one from the right */
      for (int i = 0; i < 2; i++) {
        L.space = (bk_rect){ i ? LY_ROOM2_X : -LY_ROOM2_X - LY_ROOM2_W, LY_ROOM_Z0, LY_ROOM2_W, LY_ROOM2_D };
        L.align_x = i ? 0.0f : 1.0f;
        bk_seat_areas(&L, 1, &a[i]);
      }
    else
      bk_seat_areas(&L, players, a);
    for (int i = 0; i < players; i++)
      cache[players][i] = (ly_seat_t){ a[i].r.x + LY_MAT_W * 0.5f * a[i].scale, a[i].r.y + LY_MAT_D * 0.5f * a[i].scale, a[i].scale };
    done[players] = true;
  }
  return cache[players][seat];
}
/* the seat areas' corners (table x, z) for the cover check: x0, z0, x1, z1 */
static inline void ly_seat_rect(int seat, int players, float *r) {
  ly_seat_t m = ly_seat(seat, players);
  bool side = ly_cards_beside(players);
  r[0] = m.x - LY_MAT_W * 0.5f * m.s, r[1] = m.z - LY_MAT_D * 0.5f * m.s;
  r[2] = m.x + (LY_MAT_W * 0.5f + (side ? LY_COL_W : 0)) * m.s, r[3] = m.z + (side ? LY_MAT_D * 0.5f : LY_ROOM_D4 - LY_MAT_D * 0.5f) * m.s;
}
static inline float ly_seat_scale(int seat, int players) { return ly_seat(seat, players).s; }
/* a point on a seat's mat: dx, dz from its centre at four-seat size */
static inline t3_vec3 ly_on_mat(int seat, int players, float dx, float dz) {
  ly_seat_t m = ly_seat(seat, players);
  return (t3_vec3){ m.x + dx * m.s, LY_MAT_Y + 0.02f, m.z + dz * m.s };
}
static inline float ly_mat_x(int seat, int players) { return ly_seat(seat, players).x; }
static inline t3_vec3 ly_mat(int seat, int players) { return (t3_vec3){ ly_mat_x(seat, players), LY_MAT_Y, ly_seat(seat, players).z }; }
/* a kin at home: a row along the back of the mat */
static inline t3_vec3 ly_kin_home(int seat, int k, int players) { return ly_on_mat(seat, players, -1.75f + (float)k * 0.39f, -1.3f); }
/* goods piles on the mat: food, wood, clay, stone, gold left to right */
static inline t3_vec3 ly_goods(int seat, int res, int players) { return ly_on_mat(seat, players, -1.6f + (float)res * 0.8f, -0.25f); }
static inline t3_vec3 ly_tool(int seat, int i, int players) { return ly_on_mat(seat, players, -1.65f + (float)i * 0.5f, 0.75f); }
/* the field track: 0..10 along the front edge */
static inline t3_vec3 ly_field(int seat, int level, int players) { return ly_on_mat(seat, players, -1.9f + (float)level * 0.38f, 1.45f); }
/* built huts: a block at the mat's right */
static inline t3_vec3 ly_hut(int seat, int i, int players) {
  return ly_on_mat(seat, players, 0.2f + (float)(i % 5) * 0.4f, 0.78f + (float)(i / 5) * 0.4f);
}
/* card i of the count a seat holds: a fanned row just past the mat's front edge (four seats), or a column fanned down
 * beside the mat's right edge (two or three) */
#define LY_HELD_SCALE 0.6f
static inline t3_vec3 ly_held_card(int seat, int i, int count, int players) {
  t3_vec3 p;
  if (ly_cards_beside(players)) {
    float ch = LY_CARD_D * LY_HELD_SCALE, room = LY_MAT_D - ch, step = count > 1 ? room / (float)(count - 1) : 0;
    if (step > 0.45f) step = 0.45f;
    p = ly_on_mat(seat, players, LY_MAT_W * 0.5f + 0.12f + LY_CARD_W * LY_HELD_SCALE * 0.5f, -LY_MAT_D * 0.5f + ch * 0.5f + (float)i * step);
  } else
    p = ly_on_mat(seat, players, -1.75f + (float)i * 0.26f, 2.25f);
  p.y = LY_MAT_Y + 0.01f + (float)i * 0.004f;
  return p;
}
/* a piece's scale where it stands: the mat's scale on a mat, 1 on the board, eased between */
static inline float ly_scale_at(t3_vec3 p, int seat, int players) {
  float t = (p.z - (LY_BOARD_Z1 + 0.3f)) / 0.9f;
  t = t < 0 ? 0 : t > 1 ? 1 : t;
  return 1 + (ly_seat_scale(seat, players) - 1) * t;
}

#endif
