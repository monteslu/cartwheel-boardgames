/* Kilowatt Country: where things sit on the table (world units, y up, the camera looks from +z). The night map's
 * texture (tools/make-textures.mjs) covers the board's top face exactly; city spots come from kc_data.h. */
#ifndef KILOWATTCOUNTRY_LAYOUT_H
#define KILOWATTCOUNTRY_LAYOUT_H

#include <stdbool.h>

#include "boardkit/bk_view.h"
#include "rules.h"
#include "three.h"

#define LY_MAP_X0 (-6.75f)
#define LY_MAP_W 13.5f
#define LY_MAP_Z0 (-6.4f)
#define LY_MAP_D 9.0f
#define LY_BOARD_Y 0.18f
#define LY_CARD_W 1.15f
#define LY_CARD_D 1.6f
#define LY_FUEL_X0 7.45f
#define LY_FUEL_W 5.3f
#define LY_TRAY_Z 5.05f
#define LY_TRAY_W 5.0f
#define LY_TRAY_D 2.5f
#define LY_TRAY_Y 0.02f

static inline t3_vec3 ly_city(int c) {
  return (t3_vec3){ LY_MAP_X0 + kc_cities[c].x * LY_MAP_W, LY_BOARD_Y, LY_MAP_Z0 + kc_cities[c].z * LY_MAP_D };
}
/* a city's pieces (plinth, rooms, houses) at this scale: small enough that real cities close together stay apart */
#define LY_CITY_S 0.72f
/* a house's room in a city: three around the city's centre */
static inline t3_vec3 ly_room(int c, int k) {
  t3_vec3 p = ly_city(c);
  static const float dx[3] = { -0.21f * LY_CITY_S, 0.21f * LY_CITY_S, 0.0f }, dz[3] = { 0.12f * LY_CITY_S, 0.12f * LY_CITY_S, -0.23f * LY_CITY_S };
  return (t3_vec3){ p.x + dx[k], p.y + 0.06f, p.z + dz[k] };
}
/* the plant market: two rows of four on the left (in step 3 all six can be bought) */
static inline t3_vec3 ly_market(int slot) {
  return (t3_vec3){ -12.0f + (float)(slot % 4) * 1.3f, LY_BOARD_Y - 0.15f, -4.95f + (float)(slot / 4) * 2.45f };
}
static inline t3_vec3 ly_deck(void) { return (t3_vec3){ -12.0f, 0.03f, -0.1f }; }
/* set-aside plants (four at most): a row beside the deck, at LY_ASIDE_SCALE, large enough to read from the couch */
#define LY_ASIDE_SCALE 0.8f
static inline t3_vec3 ly_aside(int i) { return (t3_vec3){ -10.55f + (float)i * 0.98f, 0.03f, -0.1f }; }
/* a fuel cube's cell, slot 0 the cheapest: wood, oil, garbage, uranium rows top to bottom */
static inline float ly_fuel_row_z(int f) { return -5.45f + (float)f * 1.4f; }
static inline t3_vec3 ly_fuel_slot(int f, int j) {
  float x = f == KC_URANIUM ? LY_FUEL_X0 + 0.22f + (float)j * (LY_FUEL_W / 12.0f)
                            : LY_FUEL_X0 + 0.15f + (float)(j / 3) * (LY_FUEL_W / 8.0f) + (float)(j % 3) * 0.2f;
  return (t3_vec3){ x, 0.05f, ly_fuel_row_z(f) + 0.14f };
}
/* the centre of a price cell (labels) */
static inline t3_vec3 ly_fuel_cell(int f, int cell) {
  float w = f == KC_URANIUM ? LY_FUEL_W / 12.0f : LY_FUEL_W / 8.0f;
  return (t3_vec3){ LY_FUEL_X0 + (float)cell * w + w * 0.5f, 0.05f, ly_fuel_row_z(f) };
}
/* the players' trays along the near edge. At four seats the row fills the table's width; with fewer seats each tray
 * (its plant cards and the fuel on them too) grows into the room the missing trays used (bk_seat_areas): up to the
 * map's near edge and down to the prompt line, across the table's width the screen shows. */
#define LY_ROOM4_X0 (-10.525f) /* four seats: the row as it always was */
#define LY_ROOM4_Z0 3.8f
#define LY_ROOM_X0 (-10.525f)  /* fewer seats: the same width (the focus card stands left of it) */
#define LY_ROOM_Z0 3.0f        /* clear of the map's near edge (2.6) */
#define LY_ROOM_Z1 6.5f        /* the prompt line at the screen's foot */
typedef struct ly_seat_t { float x, z, s; } ly_seat_t;
static inline ly_seat_t ly_seat(int seat, int players) {
  static ly_seat_t cache[5][4];
  static bool done[5];
  if (players < 1 || players > 4 || seat < 0 || seat >= players) return (ly_seat_t){ 0, LY_TRAY_Z, 1 };
  if (!done[players]) {
    bool four = players >= 4;
    float x0 = four ? LY_ROOM4_X0 : LY_ROOM_X0, z0 = four ? LY_ROOM4_Z0 : LY_ROOM_Z0;
    bk_seat_layout L = { .space = { x0, z0, -2 * x0, LY_ROOM_Z1 - z0 }, .w = LY_TRAY_W, .h = LY_TRAY_D, .gap = 0.35f, .arrange = BK_SEATS_ROW,
                         .align_x = 0.5f, .align_y = 0 };
    bk_seat_area a[4];
    bk_seat_areas(&L, players, a);
    for (int i = 0; i < players; i++) cache[players][i] = (ly_seat_t){ a[i].r.x + a[i].r.w * 0.5f, a[i].r.y + a[i].r.h * 0.5f, a[i].scale };
    done[players] = true;
  }
  return cache[players][seat];
}
static inline float ly_tray_s(int seat, int players) { return ly_seat(seat, players).s; }
static inline float ly_tray_x(int seat, int players) { return ly_seat(seat, players).x; }
static inline float ly_tray_z(int seat, int players) { return ly_seat(seat, players).z; }
static inline t3_vec3 ly_tray(int seat, int players) { return (t3_vec3){ ly_tray_x(seat, players), LY_TRAY_Y, ly_tray_z(seat, players) }; }
static inline t3_vec3 ly_tray_card(int seat, int k, int players) {
  ly_seat_t m = ly_seat(seat, players);
  return (t3_vec3){ m.x + (-1.3f + (float)k * 1.3f) * m.s, LY_TRAY_Y + 0.03f, m.z - 0.15f * m.s };
}
/* fuel stored on a plant card (at its tray's scale s): a row along the card's near edge */
static inline t3_vec3 ly_card_fuel(t3_vec3 card, int i, float s) {
  return (t3_vec3){ card.x + (-0.45f + (float)(i % 4) * 0.3f) * s, card.y + 0.06f * s, card.z + (1.0f + (float)(i / 4) * 0.24f) * s };
}
/* a piece's scale where it stands: its tray's scale on the trays, 1 on the map, eased between */
static inline float ly_scale_at(t3_vec3 p, int seat, int players) {
  float t = (p.z - 2.6f) / 0.8f;
  t = t < 0 ? 0 : t > 1 ? 1 : t;
  return 1 + (ly_tray_s(seat, players) - 1) * t;
}

#endif
