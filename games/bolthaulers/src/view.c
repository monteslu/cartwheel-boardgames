/* Bolt Haulers: layout and painted faces (view.h). Every face is drawn here in code: tiles icon first, route cards
 * with their name, a big symbol and big numbers; the long words go to the focus panel (main.c). */
#include "view.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "boardkit/bk_card.h"
#include "boardkit/bk_view.h"
#include "cartwheel/ui.h"

/* ── layout ── */

/* the boards' row: each board (4.5 by 3.3) with its seat panel under it (about 1 deep at the table camera), the back
 * edge under the plaques. Four seats sit closer (the camera is further back for them); three keep the gap their
 * panels need, across the width three boards fill. Two seats' panels stand beside their boards' outer edges instead
 * (bh_seat_panel_beside), so the boards take the depth the panels used, down to the screen's foot. */
bool bh_seat_panel_beside(int players) { return players == 2; }
#define BOARD_W (BH_W * BH_CELL + 0.3f)
#define BOARD_D (BH_H * BH_CELL + 0.3f)
#define SEAT_D (BOARD_D + 1.03f)
typedef struct board_area { float x, z, s; } board_area;
static board_area board_at(int players, int seat) {
  static board_area cache[5][4];
  static bool done[5];
  if (players < 1 || players > 4 || seat < 0 || seat >= players) return (board_area){ 0, 2.55f, 1 };
  if (!done[players]) {
    bool four = players >= 4;
    float gap = four ? 0.25f : 0.9f, w = 3 * BOARD_W + 2 * gap;
    if (four) w = 4 * BOARD_W + 3 * gap;
    bool beside = bh_seat_panel_beside(players);
    bk_seat_layout L = { .space = { -0.5f * w, 2.55f - BOARD_D * 0.5f, w, beside ? 4.3f : 4.65f }, .w = BOARD_W, .h = beside ? BOARD_D : SEAT_D, .gap = gap,
                         .max_scale = four ? 1 : 0,
                         .arrange = BK_SEATS_ROW, .align_x = 0.5f, .align_y = 0 };
    bk_seat_area a[4];
    bk_seat_areas(&L, players, a);
    float span = four ? 4.75f : 5.4f;
    for (int i = 0; i < players; i++) {
      /* the boards keep their spacing (a hull per third of the row); only their size changes */
      float s = a[i].scale < 1 ? 1 : a[i].scale, x = ((float)i - (float)(players - 1) * 0.5f) * span;
      if (players == 2) x = ((float)i - 0.5f) * (BOARD_W * s + gap);
      cache[players][i] = (board_area){ x, L.space.y + BOARD_D * 0.5f * s, s };
    }
    done[players] = true;
  }
  return cache[players][seat];
}
t3_vec3 bh_board_pos(int players, int seat) {
  board_area b = board_at(players, seat);
  return (t3_vec3){ b.x, 0, b.z };
}
float bh_board_scale(int players, int seat) { return board_at(players, seat).s; }
t3_vec3 bh_cell_pos(int players, int seat, int cell) {
  board_area b = board_at(players, seat);
  return (t3_vec3){ b.x + (float)(cell % BH_W - 3) * BH_CELL * b.s, 0, b.z + (float)(cell / BH_W - 2) * BH_CELL * b.s };
}
float bh_yard_scale(void) { return 1.4f; }
t3_vec3 bh_yard_pos(int slot) { return (t3_vec3){ ((float)slot - 3.5f) * 1.05f, 0, -0.95f }; }
t3_vec3 bh_track_pos(int space) {
  if (space < 0) space = 0;
  if (space >= BH_TRACK) space = BH_TRACK - 1;
  return (t3_vec3){ -9.75f + 0.5f * (float)space, 0, -3.05f };
}
t3_vec3 bh_card_pos(void) { return (t3_vec3){ 0, 0, -1.25f }; }
t3_vec3 bh_opt_pos(int i, int n) { return (t3_vec3){ ((float)i - (float)(n - 1) * 0.5f) * 2.45f, 0, 0.6f }; }
t3_vec3 bh_plaque_pos(int players, int seat, int which) {
  t3_vec3 b = bh_board_pos(players, seat);
  static const float DX[3] = { 0, -1.35f, 1.35f };
  return (t3_vec3){ b.x + DX[which], 0, b.z - BOARD_D * 0.5f * bh_board_scale(players, seat) - 0.35f }; /* above the board's back edge */
}

/* ── colours ── */

cw_color bh_kind_color(int kind) {
  static const uint32_t C[BH_KINDS] = {
    0x2b3d63ff, /* cockpit: navy */
    0x2f7f86ff, /* bunk: teal */
    0xc4612aff, /* thruster: orange */
    0xd1702aff, /* twin thruster */
    0x9c2f35ff, /* cannon: red */
    0xb0333aff, /* twin cannon */
    0x5c4a9aff, /* deflector: violet */
    0x3f8a3fff, /* battery: green */
    0x8a6a3eff, /* hold: tan */
    0x6b6f74ff, /* girder: grey */
  };
  return cw_hex(C[kind < 0 || kind >= BH_KINDS ? BH_K_GIRDER : kind]);
}
cw_color bh_good_color(int good) {
  static const uint32_t C[BH_GOODS] = { 0x8f9aa6ff, 0xe0c341ff, 0x3f9ad6ff, 0xc23a8cff }; /* ore, grain, fuel, relics */
  return cw_hex(C[good & 3]);
}
const char *bh_kind_name(int kind) {
  static const char *const N[BH_KINDS] = { "Cockpit", "Bunk", "Thruster", "Twin thruster", "Cannon", "Twin cannon",
                                           "Deflector", "Battery", "Cargo hold", "Girder" };
  return kind >= 0 && kind < BH_KINDS ? N[kind] : "";
}

void bh_tile_help(int design, char *buf, int cap) {
  const bh_design *d = &bh_designs[design];
  switch (d->kind) {
  case BH_K_COCKPIT: snprintf(buf, (size_t)cap, "Cockpit: two crew. Lose it and your hauler is out of the run."); break;
  case BH_K_CABIN: snprintf(buf, (size_t)cap, "Bunk: two crew. Depots and hulks need hands."); break;
  case BH_K_ENGINE: snprintf(buf, (size_t)cap, "Thruster: 1 thrust on clear lanes. The nozzle faces back and needs open space."); break;
  case BH_K_ENGINE2: snprintf(buf, (size_t)cap, "Twin thruster: 2 thrust for one battery charge."); break;
  case BH_K_CANNON: snprintf(buf, (size_t)cap, "Cannon: 1 firepower forward, half sideways. Shoots boulders on its line."); break;
  case BH_K_CANNON2: snprintf(buf, (size_t)cap, "Twin cannon: 2 firepower forward (1 sideways) for one charge."); break;
  case BH_K_SHIELD: snprintf(buf, (size_t)cap, "Deflector: for one charge, pebbles bounce off the two sides it faces."); break;
  case BH_K_BATTERY: snprintf(buf, (size_t)cap, "Battery: %d charges for twin modules and deflectors.", d->cap); break;
  case BH_K_HOLD: snprintf(buf, (size_t)cap, "Cargo hold: %d crates. Cargo sells at payday.", d->cap); break;
  default: snprintf(buf, (size_t)cap, "Girder: joins tiles together, nothing more."); break;
  }
}

static const char *const SIDE_WORD[4] = { "the front", "the right", "the back", "the left" };

int bh_card_help(int card, char lines[4][96]) {
  const bh_card *c = &bh_cards[card];
  int n = 0;
  switch (c->type) {
  case BH_C_CLEAR:
    snprintf(lines[n++], 96, "Every hauler moves ahead by its thrust.");
    snprintf(lines[n++], 96, "Twin thrusters add 2 for a charge each.");
    snprintf(lines[n++], 96, "No thrust at all: out of the run.");
    break;
  case BH_C_ROCKS: {
    snprintf(lines[n++], 96, "%d rocks, each down a line rolled on two dice:", c->nshots);
    char l[96] = "";
    for (int i = 0; i < c->nshots; i++) {
      char w[40];
      snprintf(w, sizeof w, "%s%s from %s", i ? ", " : "", c->shot[i] & BH_SHOT_BIG ? "boulder" : "pebble", SIDE_WORD[c->shot[i] & 3]);
      strncat(l, w, sizeof l - strlen(l) - 1);
    }
    snprintf(lines[n++], 96, "%s", l);
    snprintf(lines[n++], 96, "Pebbles glance off smooth sides. Boulders stop only for a cannon on their line.");
    break;
  }
  case BH_C_RAIDERS:
    snprintf(lines[n++], 96, "Raiders with firepower %d, met in flight order.", c->strength);
    snprintf(lines[n++], 96, "Beat them: take %d credits and lose %d day%s.", c->reward, c->days, c->days == 1 ? "" : "s");
    snprintf(lines[n++], 96, "Lose to them: %d shot%s from the front.", c->nshots, c->nshots == 1 ? "" : "s");
    break;
  case BH_C_PRESS:
    snprintf(lines[n++], 96, "A press gang with firepower %d, met in flight order.", c->strength);
    snprintf(lines[n++], 96, "Beat them: take %d credits and lose %d day%s.", c->reward, c->days, c->days == 1 ? "" : "s");
    snprintf(lines[n++], 96, "Lose to them: they take %d crew.", c->penalty);
    break;
  case BH_C_DEPOT:
    snprintf(lines[n++], 96, "The first crew with %d hands may strip it for cargo.", c->strength);
    snprintf(lines[n++], 96, "It costs %d day%s.", c->days, c->days == 1 ? "" : "s");
    break;
  case BH_C_HULK:
    snprintf(lines[n++], 96, "The first crew with more than %d hands may trade", c->strength);
    snprintf(lines[n++], 96, "%d crew for %d credits, losing %d day%s.", c->strength, c->reward, c->days, c->days == 1 ? "" : "s");
    break;
  case BH_C_MOONS:
    snprintf(lines[n++], 96, "In flight order, each crew may land on a free moon");
    snprintf(lines[n++], 96, "and load its cargo. Every crew that lands loses %d day%s.", c->days, c->days == 1 ? "" : "s");
    break;
  case BH_C_FOG: snprintf(lines[n++], 96, "Every hauler loses a day for each open clamp."); break;
  case BH_C_FEVER:
    snprintf(lines[n++], 96, "Every crewed module bolted to another crewed module");
    snprintf(lines[n++], 96, "loses one crew.");
    break;
  default: break;
  }
  return n;
}

/* ── icons (HUD and faces) ── */

static void flame(cw_vec2 c, float s, cw_color col) {
  cw_vec2 p[3] = { { c.x - s * 0.5f, c.y - s * 0.3f }, { c.x + s * 0.5f, c.y - s * 0.3f }, { c.x, c.y + s * 0.6f } };
  cw_r2d_polygon(p, 3, col);
  cw_vec2 q[3] = { { c.x - s * 0.25f, c.y - s * 0.3f }, { c.x + s * 0.25f, c.y - s * 0.3f }, { c.x, c.y + s * 0.25f } };
  cw_r2d_polygon(q, 3, cw_hex(0xffe08aff));
}
static void person(cw_vec2 c, float s, cw_color col) {
  cw_r2d_circle((cw_vec2){ c.x, c.y - s * 0.28f }, s * 0.22f, 20, col);
  cw_r2d_round_rect(cw_rect_make(c.x - s * 0.3f, c.y - s * 0.02f, s * 0.6f, s * 0.45f), s * 0.15f, 6, col);
}
static void crate(cw_vec2 c, float s, cw_color col, cw_color ink) {
  cw_r2d_rect(cw_rect_make(c.x - s * 0.4f, c.y - s * 0.4f, s * 0.8f, s * 0.8f), col);
  cw_r2d_rect_lines(cw_rect_make(c.x - s * 0.4f, c.y - s * 0.4f, s * 0.8f, s * 0.8f), s * 0.08f, ink);
  cw_r2d_line((cw_vec2){ c.x - s * 0.4f, c.y - s * 0.4f }, (cw_vec2){ c.x + s * 0.4f, c.y + s * 0.4f }, s * 0.07f, ink);
}
static void bolt_icon(cw_vec2 c, float s, cw_color col) {
  cw_vec2 p[6] = { { c.x + s * 0.1f, c.y - s * 0.5f }, { c.x - s * 0.3f, c.y + s * 0.08f }, { c.x - s * 0.02f, c.y + s * 0.08f },
                   { c.x - s * 0.12f, c.y + s * 0.5f }, { c.x + s * 0.3f, c.y - s * 0.1f }, { c.x + s * 0.02f, c.y - s * 0.1f } };
  cw_r2d_polygon(p, 3, col);
  cw_vec2 q[3] = { p[3], p[4], p[5] };
  cw_r2d_polygon(q, 3, col);
  cw_vec2 r[4] = { p[1], p[2], p[4], p[5] };
  cw_r2d_polygon(r, 4, col);
}

void bh_icon(int which, cw_vec2 at, float s, cw_color c) {
  switch (which) {
  case BH_ICON_THRUST: flame(at, s, c); break;
  case BH_ICON_FIRE:
    cw_r2d_rect(cw_rect_make(at.x - s * 0.12f, at.y - s * 0.5f, s * 0.24f, s * 0.7f), c);
    cw_r2d_round_rect(cw_rect_make(at.x - s * 0.32f, at.y + s * 0.1f, s * 0.64f, s * 0.38f), s * 0.1f, 6, c);
    break;
  case BH_ICON_CREW: person(at, s, c); break;
  case BH_ICON_CARGO: crate(at, s, c, cw_rgba(0, 0, 0, 0.6f)); break;
  case BH_ICON_CLAMP:
    cw_r2d_rect(cw_rect_make(at.x - s * 0.45f, at.y - s * 0.15f, s * 0.9f, s * 0.3f), c);
    cw_r2d_circle((cw_vec2){ at.x - s * 0.25f, at.y }, s * 0.08f, 10, cw_rgba(0, 0, 0, 0.7f));
    cw_r2d_circle((cw_vec2){ at.x + s * 0.25f, at.y }, s * 0.08f, 10, cw_rgba(0, 0, 0, 0.7f));
    break;
  case BH_ICON_COIN:
    cw_r2d_circle(at, s * 0.45f, 28, c);
    cw_r2d_circle_lines(at, s * 0.33f, s * 0.07f, 28, cw_rgba(0, 0, 0, 0.35f));
    break;
  case BH_ICON_DAYS:
    cw_r2d_circle_lines(at, s * 0.42f, s * 0.1f, 28, c);
    cw_r2d_line(at, (cw_vec2){ at.x, at.y - s * 0.28f }, s * 0.09f, c);
    cw_r2d_line(at, (cw_vec2){ at.x + s * 0.2f, at.y }, s * 0.09f, c);
    break;
  default: bolt_icon(at, s, c); break;
  }
}

/* ── tile faces ── */

static void rivet(cw_vec2 c, float r) {
  cw_r2d_circle(c, r, 12, cw_hex(0x2a2520ff));
  cw_r2d_circle((cw_vec2){ c.x - r * 0.25f, c.y - r * 0.25f }, r * 0.5f, 10, cw_hex(0xb9ad94ff));
}

/* a clamp on edge d: a brass plate with two bolts; a smooth edge: a dark rim */
static void edge(float w, float h, int d, int clamp) {
  float t = w * 0.12f, L = w * 0.42f;
  cw_rect r;
  switch (d) {
  case BH_N: r = cw_rect_make((w - L) * 0.5f, 0, L, t); break;
  case BH_E: r = cw_rect_make(w - t, (h - L) * 0.5f, t, L); break;
  case BH_S: r = cw_rect_make((w - L) * 0.5f, h - t, L, t); break;
  default: r = cw_rect_make(0, (h - L) * 0.5f, t, L); break;
  }
  if (!clamp) return;
  cw_r2d_rect(r, cw_hex(0xd8b04aff));
  cw_r2d_rect_lines(r, w * 0.012f, cw_hex(0x5a4416ff));
  bool horiz = d == BH_N || d == BH_S;
  for (int k = 0; k < 2; k++) {
    float f = k ? 0.75f : 0.25f;
    cw_vec2 c = horiz ? (cw_vec2){ r.x + r.w * f, r.y + r.h * 0.5f } : (cw_vec2){ r.x + r.w * 0.5f, r.y + r.h * f };
    rivet(c, t * 0.22f);
  }
}

static void tile_face(int design, float w, float h) {
  const bh_design *d = &bh_designs[design];
  cw_color base = bh_kind_color(d->kind);
  cw_r2d_rect(cw_rect_make(0, 0, w, h), cw_hex(0x1c1a19ff));
  cw_rect plate = cw_rect_make(w * 0.06f, h * 0.06f, w * 0.88f, h * 0.88f);
  cw_r2d_round_rect(plate, w * 0.06f, 8, base);
  /* worn panel lines: matte, quiet */
  cw_r2d_round_rect_lines(cw_rect_make(w * 0.14f, h * 0.14f, w * 0.72f, h * 0.72f), w * 0.04f, w * 0.012f, 8, cw_rgba(0, 0, 0, 0.22f));
  for (int i = 0; i < 4; i++) {
    float x = i & 1 ? w * 0.82f : w * 0.18f, y = i & 2 ? h * 0.82f : h * 0.18f;
    rivet((cw_vec2){ x, y }, w * 0.025f);
  }
  cw_vec2 c = { w * 0.5f, h * 0.5f };
  float s = w * 0.42f;
  cw_color ink = cw_hex(0xf3ead6ff), dark = cw_rgba(0, 0, 0, 0.55f);
  switch (d->kind) {
  case BH_K_COCKPIT:
    cw_r2d_circle(c, s * 0.62f, 40, cw_hex(0x16223cff));
    cw_r2d_circle(c, s * 0.5f, 40, cw_hex(0x6fb7d8ff));
    cw_r2d_circle((cw_vec2){ c.x - s * 0.16f, c.y - s * 0.16f }, s * 0.14f, 20, cw_hex(0xd8f0ffff));
    break;
  case BH_K_CABIN:
    person((cw_vec2){ c.x - s * 0.3f, c.y }, s * 0.8f, ink);
    person((cw_vec2){ c.x + s * 0.3f, c.y }, s * 0.8f, ink);
    break;
  case BH_K_ENGINE: flame((cw_vec2){ c.x, c.y + s * 0.1f }, s * 1.1f, ink); break;
  case BH_K_ENGINE2:
    flame((cw_vec2){ c.x - s * 0.32f, c.y + s * 0.1f }, s * 0.8f, ink);
    flame((cw_vec2){ c.x + s * 0.32f, c.y + s * 0.1f }, s * 0.8f, ink);
    break;
  case BH_K_CANNON:
  case BH_K_CANNON2: {
    int n = d->kind == BH_K_CANNON2 ? 2 : 1;
    for (int i = 0; i < n; i++) {
      float x = c.x + (n == 2 ? (i ? 0.28f : -0.28f) * s : 0);
      cw_r2d_rect(cw_rect_make(x - s * 0.11f, h * 0.06f, s * 0.22f, c.y - h * 0.02f), ink);
    }
    cw_r2d_round_rect(cw_rect_make(c.x - s * 0.55f, c.y, s * 1.1f, s * 0.55f), s * 0.14f, 8, ink);
    cw_r2d_round_rect(cw_rect_make(c.x - s * 0.4f, c.y + s * 0.12f, s * 0.8f, s * 0.3f), s * 0.1f, 8, dark);
    break;
  }
  case BH_K_SHIELD:
    /* an arc round the top right corner: the two sides it covers */
    cw_r2d_arc((cw_vec2){ c.x - s * 0.3f, c.y + s * 0.3f }, s * 0.75f, s * 1.0f, -(float)M_PI * 0.5f, 0, 24, ink);
    cw_r2d_circle((cw_vec2){ c.x - s * 0.3f, c.y + s * 0.3f }, s * 0.28f, 24, ink);
    break;
  case BH_K_BATTERY:
    for (int i = 0; i < d->cap; i++) {
      float y = c.y - s * 0.55f + (float)i * s * (d->cap == 3 ? 0.42f : 0.6f);
      cw_r2d_round_rect(cw_rect_make(c.x - s * 0.5f, y, s * 1.0f, s * (d->cap == 3 ? 0.3f : 0.42f)), s * 0.08f, 6, ink);
      cw_r2d_rect(cw_rect_make(c.x + s * 0.5f, y + s * 0.08f, s * 0.1f, s * (d->cap == 3 ? 0.14f : 0.26f)), ink);
    }
    break;
  case BH_K_HOLD:
    for (int i = 0; i < d->cap; i++) {
      float x = c.x + ((float)i - (float)(d->cap - 1) * 0.5f) * s * 0.62f;
      cw_r2d_rect_lines(cw_rect_make(x - s * 0.27f, c.y - s * 0.27f, s * 0.54f, s * 0.54f), s * 0.07f, ink);
    }
    break;
  default:
    cw_r2d_line((cw_vec2){ c.x - s * 0.6f, c.y - s * 0.6f }, (cw_vec2){ c.x + s * 0.6f, c.y + s * 0.6f }, s * 0.16f, ink);
    cw_r2d_line((cw_vec2){ c.x + s * 0.6f, c.y - s * 0.6f }, (cw_vec2){ c.x - s * 0.6f, c.y + s * 0.6f }, s * 0.16f, ink);
    break;
  }
  for (int e = 0; e < 4; e++) edge(w, h, e, d->side[e] != BH_SMOOTH);
}

/* ── route cards ── */

static cw_color card_color(int type) {
  static const uint32_t C[BH_CTYPES] = { 0x2f6f8fff, 0x6a5a4aff, 0x8f2f2fff, 0x7a3f6aff, 0x4f6a3aff, 0x4a5a6aff, 0x3a5f8aff, 0x5a6a7aff, 0x7a6a2aff };
  return cw_hex(C[type]);
}

static void big_number(cw_font f, int icon, int value, cw_vec2 at, float s, cw_color ink, cw_color ic) {
  bh_icon(icon, (cw_vec2){ at.x + s * 0.45f, at.y + s * 0.55f }, s, ic);
  char num[8];
  snprintf(num, sizeof num, "%d", value);
  cw_text_style st = { .size = s * 1.25f, .color = ink, .fixed_size = true, .own_backdrop = true };
  cw_r2d_text(f, num, (cw_vec2){ at.x + s * 1.15f, at.y - s * 0.12f }, &st);
}

/* a hull seen from above, for the rock cards: rocks come in at it from the sides they name */
static void hull_target(cw_vec2 c, float s) {
  cw_r2d_round_rect(cw_rect_make(c.x - s * 0.55f, c.y - s * 0.4f, s * 1.1f, s * 0.8f), s * 0.12f, 10, cw_hex(0x5a6370ff));
  for (int i = 0; i < 3; i++)
    for (int j = 0; j < 2; j++)
      cw_r2d_rect(cw_rect_make(c.x - s * 0.5f + (float)i * s * 0.35f, c.y - s * 0.35f + (float)j * s * 0.37f, s * 0.3f, s * 0.32f), cw_hex(0x7d8794ff));
}

static void rock_arrow(int side, int k, int nk, cw_vec2 c, float s, bool big, cw_color ink) {
  static const float DX[4] = { 0, 1, 0, -1 }, DY[4] = { -1, 0, 1, 0 };
  float off = ((float)k - (float)(nk - 1) * 0.5f) * s * 0.34f; /* several from one side sit side by side */
  cw_vec2 n = { -DY[side], DX[side] };
  float reach = side == BH_N || side == BH_S ? 0.42f : 0.58f;
  cw_vec2 tip = { c.x + DX[side] * s * reach + n.x * off, c.y + DY[side] * s * reach + n.y * off };
  cw_vec2 tail = { tip.x + DX[side] * s * 0.42f, tip.y + DY[side] * s * 0.42f };
  cw_r2d_line(tail, tip, s * 0.06f, ink);
  cw_vec2 back = { tip.x + DX[side] * s * 0.14f, tip.y + DY[side] * s * 0.14f };
  cw_vec2 p[3] = { tip, { back.x + n.x * s * 0.1f, back.y + n.y * s * 0.1f }, { back.x - n.x * s * 0.1f, back.y - n.y * s * 0.1f } };
  cw_r2d_polygon(p, 3, ink);
  float r = big ? s * 0.16f : s * 0.09f;
  cw_r2d_circle(tail, r, 20, cw_hex(0x4a3f35ff));
  cw_r2d_circle((cw_vec2){ tail.x - r * 0.3f, tail.y - r * 0.3f }, r * 0.45f, 14, cw_hex(0x7a6a58ff));
}

static void card_face(int id, float w, float h) {
  const bh_card *c = &bh_cards[id];
  cw_font f = cw_ui_font_sans();
  cw_color paper = cw_hex(0xefe6d2ff), ink = cw_hex(0x221c16ff), band = card_color(c->type);
  cw_r2d_rect(cw_rect_make(0, 0, w, h), paper);
  cw_r2d_rect(cw_rect_make(0, 0, w, h * 0.27f), band);
  cw_r2d_rect_lines(cw_rect_make(w * 0.015f, w * 0.015f, w * 0.97f, h - w * 0.03f), w * 0.012f, band);
  cw_text_style ts = { .size = h * 0.18f, .color = paper, .fixed_size = true, .own_backdrop = true };
  cw_text_metrics m = cw_font_measure(f, c->name, &ts);
  cw_r2d_text(f, c->name, cw_v2((w - m.width) * 0.5f, h * 0.035f), &ts);
  float top = h * 0.3f, bh = h - top - h * 0.05f; /* the body */
  float s = bh * 0.3f;                              /* a big number's size */
  cw_vec2 art = { w * 0.3f, top + bh * 0.5f };      /* the picture's centre (left), numbers on the right */
  float nx = w * 0.6f;
  switch (c->type) {
  case BH_C_CLEAR:
    for (int i = 0; i < 3; i++) flame((cw_vec2){ art.x - bh * 0.42f + (float)i * bh * 0.42f, art.y }, bh * 0.5f, cw_hex(0xd1702aff));
    cw_r2d_line((cw_vec2){ nx - w * 0.04f, art.y }, (cw_vec2){ w * 0.88f, art.y }, bh * 0.08f, ink);
    { cw_vec2 p[3] = { { w * 0.95f, art.y }, { w * 0.86f, art.y - bh * 0.18f }, { w * 0.86f, art.y + bh * 0.18f } }; cw_r2d_polygon(p, 3, ink); }
    break;
  case BH_C_ROCKS: {
    cw_vec2 hc = { w * 0.5f, art.y };
    hull_target(hc, bh * 0.9f);
    int per[4] = { 0 }, seen[4] = { 0 };
    for (int i = 0; i < c->nshots; i++) per[c->shot[i] & 3]++;
    for (int i = 0; i < c->nshots; i++) {
      int sd = c->shot[i] & 3;
      rock_arrow(sd, seen[sd]++, per[sd], hc, bh * 0.9f, c->shot[i] & BH_SHOT_BIG, ink);
    }
    break;
  }
  case BH_C_RAIDERS:
  case BH_C_PRESS:
    bh_icon(c->type == BH_C_RAIDERS ? BH_ICON_FIRE : BH_ICON_CREW, art, bh * 0.75f, band);
    big_number(f, BH_ICON_FIRE, c->strength, (cw_vec2){ nx, top + bh * 0.02f }, s, ink, ink);
    big_number(f, BH_ICON_COIN, c->reward, (cw_vec2){ nx, top + bh * 0.35f }, s, ink, cw_hex(0xc8962aff));
    if (c->type == BH_C_PRESS) big_number(f, BH_ICON_CREW, -c->penalty, (cw_vec2){ nx, top + bh * 0.68f }, s, ink, ink);
    else big_number(f, BH_ICON_DAYS, -c->days, (cw_vec2){ nx, top + bh * 0.68f }, s, ink, ink);
    break;
  case BH_C_DEPOT:
  case BH_C_HULK:
    if (c->type == BH_C_DEPOT) {
      int x = 0;
      for (int k = 0; k < BH_GOODS; k++)
        for (int n = 0; n < c->goods[0][k]; n++, x++) crate((cw_vec2){ art.x - bh * 0.25f + (float)x * bh * 0.5f, art.y }, bh * 0.45f, bh_good_color(k), ink);
    } else bh_icon(BH_ICON_COIN, art, bh * 0.7f, cw_hex(0xc8962aff));
    big_number(f, BH_ICON_CREW, c->strength, (cw_vec2){ nx, top + bh * 0.02f }, s, ink, ink);
    if (c->type == BH_C_HULK) big_number(f, BH_ICON_COIN, c->reward, (cw_vec2){ nx, top + bh * 0.35f }, s, ink, cw_hex(0xc8962aff));
    big_number(f, BH_ICON_DAYS, -c->days, (cw_vec2){ nx, top + bh * 0.68f }, s, ink, ink);
    break;
  case BH_C_MOONS: {
    float rowh = bh / (float)c->nmoons, r = rowh * 0.36f;
    for (int i = 0; i < c->nmoons; i++) {
      float y = top + rowh * ((float)i + 0.5f);
      cw_r2d_circle((cw_vec2){ w * 0.08f, y }, r, 28, cw_hex(0x7f95b0ff));
      cw_r2d_circle((cw_vec2){ w * 0.08f - r * 0.3f, y - r * 0.3f }, r * 0.35f, 16, cw_hex(0xa9bdd4ff));
      for (int k = BH_GOODS - 1, x = 0; k >= 0; k--)
        for (int n = 0; n < c->goods[i][k]; n++, x++) crate((cw_vec2){ w * 0.17f + r + (float)x * rowh * 0.8f, y }, rowh * 0.7f, bh_good_color(k), ink);
    }
    big_number(f, BH_ICON_DAYS, -c->days, (cw_vec2){ nx + w * 0.08f, top + bh * 0.33f }, s * 1.1f, ink, ink);
    break;
  }
  case BH_C_FOG:
    for (int i = 0; i < 5; i++) cw_r2d_circle((cw_vec2){ art.x - bh * 0.5f + (float)i * bh * 0.25f, art.y + (i & 1 ? bh * 0.1f : -bh * 0.05f) }, bh * 0.28f, 28, cw_rgba(0.55f, 0.6f, 0.68f, 0.85f));
    bh_icon(BH_ICON_CLAMP, (cw_vec2){ nx + s * 0.5f, top + bh * 0.25f }, s * 1.4f, cw_hex(0xb08a2aff));
    big_number(f, BH_ICON_DAYS, -1, (cw_vec2){ nx, top + bh * 0.5f }, s, ink, ink);
    break;
  case BH_C_FEVER:
    person((cw_vec2){ art.x - bh * 0.22f, art.y }, bh * 0.6f, band);
    person((cw_vec2){ art.x + bh * 0.22f, art.y }, bh * 0.6f, band);
    big_number(f, BH_ICON_CREW, -1, (cw_vec2){ nx, top + bh * 0.33f }, s * 1.1f, ink, ink);
    break;
  default: break;
  }
}

static void card_back(float w, float h) {
  cw_r2d_rect(cw_rect_make(0, 0, w, h), cw_hex(0x232a33ff));
  for (int i = 0; i < 9; i++) cw_r2d_line((cw_vec2){ (float)i * w / 8, 0 }, (cw_vec2){ (float)i * w / 8 - h * 0.4f, h }, w * 0.012f, cw_hex(0x2f3945ff));
  cw_r2d_rect_lines(cw_rect_make(w * 0.04f, w * 0.04f, w * 0.92f, h - w * 0.08f), w * 0.02f, cw_hex(0xd8b04aff));
  bolt_icon((cw_vec2){ w * 0.5f, h * 0.5f }, h * 0.45f, cw_hex(0xd8b04aff));
}

/* ── the setting: the dock deck, the route lane through space, the starfield beyond ── */

static uint32_t rnd(uint32_t *s) { *s = *s * 1664525u + 1013904223u; return *s >> 8; }
static float frand(uint32_t *s) { return (float)rnd(s) / 16777216.0f; }

static void glow_spot(cw_vec2 c, float r, cw_color col, int rings) {
  for (int i = rings; i >= 1; i--) {
    float f = (float)i / (float)rings;
    cw_r2d_circle(c, r * f, 48, (cw_color){ col.r, col.g, col.b, col.a * (1 - f) * 0.5f + 0.02f });
  }
}

/* The sky and the lane are painted opaque: every colour mixed here against the known background, never alpha over
 * alpha, so the faces come out the same in every host's render target (blending many faint layers did not). */
static cw_color mix(cw_color bg, cw_color c, float t) { return (cw_color){ bg.r + (c.r - bg.r) * t, bg.g + (c.g - bg.g) * t, bg.b + (c.b - bg.b) * t, 1 }; }
static void glow_solid(cw_vec2 c, float r, cw_color col, cw_color bg, float peak, int rings) {
  for (int i = rings; i >= 1; i--) {
    float f = (float)i / (float)rings;
    cw_r2d_circle(c, r * f, 48, mix(bg, col, peak * (1 - f) * (1 - f) + 0.02f));
  }
}
static void stars_on(float w, float h, int n, uint32_t seed, cw_color bg) {
  for (int i = 0; i < n; i++) {
    float x = frand(&seed) * w, y = frand(&seed) * h, b = frand(&seed);
    float r = 0.8f + b * b * 2.2f;
    cw_color c = b > 0.85f ? cw_rgba(1.0f, 0.88f, 0.7f, 1) : b > 0.6f ? cw_rgba(0.75f, 0.85f, 1.0f, 1) : cw_rgba(0.9f, 0.92f, 1.0f, 1);
    cw_r2d_circle((cw_vec2){ x, y }, r, 8, mix(bg, c, 0.35f + b * 0.6f));
  }
}
static void nebula_on(float w, float h, uint32_t seed, cw_color bg) {
  static const uint32_t C[4] = { 0x3b2a6bff, 0x1f4a6aff, 0x6a2a4aff, 0x2a5a5aff };
  for (int i = 0; i < 9; i++) {
    cw_color c = cw_hex(C[rnd(&seed) % 4]);
    /* the draws one after another: as arguments their order is the compiler's, so the native build and the cart placed
     * the nebulae differently */
    float jx = frand(&seed), jy = frand(&seed), jr = frand(&seed);
    glow_solid((cw_vec2){ w * ((float)i + 0.5f) / 9.0f + (jx - 0.5f) * w * 0.05f, h * (0.3f + jy * 0.4f) }, h * (0.3f + jr * 0.3f), c, bg, 0.7f, 10);
  }
}

static void starfield(float w, float h) {
  cw_color bg = cw_hex(0x05070dff);
  cw_r2d_rect(cw_rect_make(0, 0, w, h), bg);
  nebula_on(w, h, 99, bg);
  stars_on(w, h, 900, 7, bg);
  /* a ringed planet low on the horizon, and a distant moon */
  cw_vec2 p = { w * 0.78f, h * 0.62f };
  glow_solid(p, h * 0.42f, cw_rgba(0.85f, 0.55f, 0.3f, 1), bg, 0.45f, 12);
  cw_r2d_circle(p, h * 0.2f, 64, cw_hex(0xb4703aff));
  cw_r2d_arc(p, h * 0.14f, h * 0.2f, -2.4f, 0.8f, 40, cw_hex(0x8a4e26ff));
  cw_r2d_circle((cw_vec2){ p.x - h * 0.06f, p.y - h * 0.06f }, h * 0.08f, 40, cw_hex(0xc8884eff));
  cw_vec2 r0 = { p.x - h * 0.36f, p.y + h * 0.05f }, r1 = { p.x + h * 0.36f, p.y - h * 0.05f };
  cw_r2d_line(r0, r1, h * 0.022f, cw_hex(0xd8bc94ff));
  cw_r2d_circle((cw_vec2){ w * 0.16f, h * 0.35f }, h * 0.05f, 40, cw_hex(0x9aa7b8ff));
  cw_r2d_circle((cw_vec2){ w * 0.16f + h * 0.015f, h * 0.35f - h * 0.012f }, h * 0.042f, 40, cw_hex(0xc4cfdcff));
}

static void hazard(cw_rect r, float stripe) {
  cw_r2d_push_clip(r);
  cw_r2d_rect(r, cw_hex(0x1b1a17ff));
  for (float x = r.x - r.h * 2; x < r.x + r.w + r.h; x += stripe * 2) {
    cw_vec2 p[4] = { { x, r.y + r.h }, { x + stripe, r.y + r.h }, { x + stripe + r.h, r.y }, { x + r.h, r.y } };
    cw_r2d_polygon(p, 4, cw_hex(0xc99a2eff));
  }
  cw_r2d_pop_clip();
}

static void deck(float w, float h) {
  /* steel floor plates, seams and rivets, worn paint and light pooling under the work lamps */
  cw_r2d_rect(cw_rect_make(0, 0, w, h), cw_hex(0x2a2e33ff));
  uint32_t s = 41;
  float pw = w / 12, ph = h / 6;
  for (int y = 0; y < 6; y++)
    for (int x = 0; x < 12; x++) {
      float t = frand(&s) * 0.06f;
      cw_r2d_rect(cw_rect_make(x * pw + 2, y * ph + 2, pw - 4, ph - 4), (cw_color){ 0.17f + t, 0.19f + t, 0.215f + t, 1 });
      for (int k = 0; k < 4; k++)
        cw_r2d_circle((cw_vec2){ x * pw + (k & 1 ? pw - 9 : 9), y * ph + (k & 2 ? ph - 9 : 9) }, 3.2f, 10, cw_hex(0x4a5058ff));
      for (int k = 0; k < 3; k++) { /* scuffs */
        float sx = x * pw + frand(&s) * pw, sy = y * ph + frand(&s) * ph;
        float dx = frand(&s) * 40 - 20, dy = frand(&s) * 8 - 4; /* in order (see nebula_on) */
        cw_r2d_line((cw_vec2){ sx, sy }, (cw_vec2){ sx + dx, sy + dy }, 1.5f, cw_rgba(0.6f, 0.62f, 0.65f, 0.12f));
      }
    }
  /* the berths: the near half of the deck, where the hulls are bolted together */
  glow_spot((cw_vec2){ w * 0.5f, h * 0.72f }, h * 0.6f, cw_rgba(1.0f, 0.78f, 0.45f, 0.16f), 14);
  hazard(cw_rect_make(0, h * 0.505f, w, h * 0.022f), h * 0.02f);
  hazard(cw_rect_make(0, h - h * 0.03f, w, h * 0.03f), h * 0.02f);
  /* the far half: the launch rail, a glow line running the deck's width */
  cw_r2d_rect(cw_rect_make(0, h * 0.06f, w, h * 0.006f), cw_rgba(0.3f, 0.8f, 0.9f, 0.55f));
  cw_r2d_rect(cw_rect_make(0, h * 0.24f, w, h * 0.006f), cw_rgba(0.3f, 0.8f, 0.9f, 0.35f));
}

static void lane(float w, float h) {
  /* the route: a strip of space with stars, a dotted course and a waypoint every space, every fifth a beacon */
  cw_color bg = cw_hex(0x070a14ff);
  cw_r2d_rect(cw_rect_make(0, 0, w, h), bg);
  stars_on(w, h, 260, 3, bg);
  cw_r2d_rect_lines(cw_rect_make(1, 1, w - 2, h - 2), h * 0.05f, cw_hex(0x5ab8d0ff));
  float step = w / 40.0f;
  for (int i = 0; i < 40; i++) {
    cw_vec2 c = { step * ((float)i + 0.5f), h * 0.5f };
    if (i % 5 == 0) {
      glow_solid(c, h * 0.42f, cw_rgba(0.95f, 0.75f, 0.35f, 1), bg, 0.8f, 6);
      cw_r2d_circle(c, h * 0.12f, 20, cw_hex(0xffd27aff));
    } else cw_r2d_circle(c, h * 0.08f, 16, cw_hex(0x8fd0f0ff));
    if (i < 39) cw_r2d_line((cw_vec2){ c.x + h * 0.14f, c.y }, (cw_vec2){ c.x + step - h * 0.14f, c.y }, h * 0.025f, cw_hex(0x2f5a70ff));
  }
}

void bh_paint(int face, cw_vec2 px, void *user) {
  (void)user;
  if (face >= BK_FACE_BACK) card_back(px.x, px.y);
  else if (face == BH_FACE_DECK) deck(px.x, px.y);
  else if (face == BH_FACE_LANE) lane(px.x, px.y);
  else if (face == BH_FACE_STARS) starfield(px.x, px.y);
  else if (face >= BH_FACE_PLAQUE) {
    cw_r2d_rect(cw_rect_make(0, 0, px.x, px.y), cw_hex(0x2a2622ff));
    cw_r2d_rect_lines(cw_rect_make(px.y * 0.06f, px.y * 0.06f, px.x - px.y * 0.12f, px.y * 0.88f), px.y * 0.06f, cw_hex(0xd8b04aff));
  } else if (face >= BH_FACE_CARD) card_face(face - BH_FACE_CARD, px.x, px.y);
  else tile_face(face, px.x, px.y);
}
