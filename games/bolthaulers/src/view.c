/* Bolt Haulers: layout and painted faces (view.h). Every face is drawn here in code: tiles icon first, route cards
 * with their name, a big symbol and big numbers; the long words go to the focus panel (main.c). */
#include "view.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "boardkit/bk_card.h"
#include "cartwheel/ui.h"

/* ── layout ── */

t3_vec3 bh_board_pos(int players, int seat) {
  float span = players >= 4 ? 4.75f : 5.4f;
  return (t3_vec3){ ((float)seat - (float)(players - 1) * 0.5f) * span, 0, 2.55f };
}
t3_vec3 bh_cell_pos(int players, int seat, int cell) {
  t3_vec3 b = bh_board_pos(players, seat);
  return (t3_vec3){ b.x + (float)(cell % BH_W - 3) * BH_CELL, 0, b.z + (float)(cell / BH_W - 2) * BH_CELL };
}
float bh_yard_scale(void) { return 1.4f; }
t3_vec3 bh_yard_pos(int slot) { return (t3_vec3){ ((float)slot - 3.5f) * 1.05f, 0, -0.95f }; }
t3_vec3 bh_track_pos(int space) {
  if (space < 0) space = 0;
  if (space >= BH_TRACK) space = BH_TRACK - 1;
  return (t3_vec3){ -9.75f + 0.5f * (float)space, 0, -3.05f };
}
t3_vec3 bh_card_pos(void) { return (t3_vec3){ 0, 0, -1.25f }; }
t3_vec3 bh_opt_pos(int i, int n) { return (t3_vec3){ ((float)i - (float)(n - 1) * 0.5f) * 1.7f, 0, 0.62f }; }
t3_vec3 bh_plaque_pos(int players, int seat, int which) {
  t3_vec3 b = bh_board_pos(players, seat);
  static const float DX[3] = { 0, -1.35f, 1.35f };
  return (t3_vec3){ b.x + DX[which], 0, b.z - 2.0f };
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
    snprintf(lines[n++], 96, "%d rocks, each down a line rolled on two dice.", c->nshots);
    char l[96] = "";
    for (int i = 0; i < c->nshots; i++) {
      char w[40];
      snprintf(w, sizeof w, "%s%s from %s", i ? ", " : "", c->shot[i] & BH_SHOT_BIG ? "boulder" : "pebble", SIDE_WORD[c->shot[i] & 3]);
      strncat(l, w, sizeof l - strlen(l) - 1);
    }
    snprintf(lines[n++], 96, "%s", l);
    snprintf(lines[n++], 96, "Pebbles glance off smooth sides; deflectors stop them.");
    snprintf(lines[n++], 96, "Boulders: only a cannon on that line stops them.");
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

static void numbered(cw_font f, int icon, int value, cw_vec2 at, float s, cw_color ink) {
  bh_icon(icon, (cw_vec2){ at.x, at.y + s * 0.5f }, s, ink);
  char num[8];
  snprintf(num, sizeof num, "%d", value);
  cw_text_style st = { .size = s * 1.1f, .color = ink, .fixed_size = true, .own_backdrop = true };
  cw_r2d_text(f, num, (cw_vec2){ at.x + s * 0.65f, at.y - s * 0.08f }, &st);
}

static void arrow_from(int side, cw_vec2 c, float s, bool big, cw_color ink) {
  /* a rock coming in from a side toward the centre: an arrow pointing inward and a rock at its tail */
  static const float DX[4] = { 0, 1, 0, -1 }, DY[4] = { -1, 0, 1, 0 };
  cw_vec2 tail = { c.x + DX[side] * s * 0.9f, c.y + DY[side] * s * 0.9f };
  cw_vec2 tip = { c.x + DX[side] * s * 0.25f, c.y + DY[side] * s * 0.25f };
  cw_r2d_line(tail, tip, s * 0.09f, ink);
  cw_vec2 n = { -DY[side], DX[side] };
  cw_vec2 back = { tip.x + DX[side] * s * 0.22f, tip.y + DY[side] * s * 0.22f };
  cw_vec2 p[3] = { tip, { back.x + n.x * s * 0.16f, back.y + n.y * s * 0.16f }, { back.x - n.x * s * 0.16f, back.y - n.y * s * 0.16f } };
  cw_r2d_polygon(p, 3, ink);
  cw_r2d_circle(tail, big ? s * 0.26f : s * 0.14f, 18, cw_hex(0x3a332cff));
  cw_r2d_circle_lines(tail, big ? s * 0.26f : s * 0.14f, s * 0.04f, 18, ink);
}

static void card_face(int id, float w, float h) {
  const bh_card *c = &bh_cards[id];
  cw_font f = cw_ui_font_sans();
  cw_color paper = cw_hex(0xefe6d2ff), ink = cw_hex(0x221c16ff), band = card_color(c->type);
  cw_r2d_rect(cw_rect_make(0, 0, w, h), paper);
  cw_r2d_rect(cw_rect_make(0, 0, w, h * 0.26f), band);
  cw_r2d_rect_lines(cw_rect_make(w * 0.02f, w * 0.02f, w * 0.96f, h - w * 0.04f), w * 0.012f, band);
  cw_text_style ts = { .size = h * 0.15f, .color = paper, .fixed_size = true, .own_backdrop = true };
  cw_text_metrics m = cw_font_measure(f, c->name, &ts);
  cw_r2d_text(f, c->name, (cw_vec2){ (w - m.width) * 0.5f, h * 0.045f }, &ts);
  float s = h * 0.2f;
  cw_vec2 mid = { w * 0.27f, h * 0.62f };
  switch (c->type) {
  case BH_C_CLEAR:
    for (int i = 0; i < 3; i++) flame((cw_vec2){ mid.x - s + (float)i * s, mid.y }, s * 0.9f, cw_hex(0xd1702aff));
    cw_r2d_line((cw_vec2){ w * 0.5f, h * 0.62f }, (cw_vec2){ w * 0.88f, h * 0.62f }, s * 0.16f, ink);
    { cw_vec2 p[3] = { { w * 0.92f, h * 0.62f }, { w * 0.85f, h * 0.62f - s * 0.3f }, { w * 0.85f, h * 0.62f + s * 0.3f } }; cw_r2d_polygon(p, 3, ink); }
    break;
  case BH_C_ROCKS: {
    cw_r2d_rect(cw_rect_make(mid.x - s * 0.5f, mid.y - s * 0.5f, s, s), cw_hex(0x8a8f96ff));
    for (int i = 0; i < c->nshots; i++) {
      cw_vec2 at = { w * (0.12f + 0.21f * (float)i) + w * 0.4f * 0, h * 0.62f };
      (void)at;
    }
    for (int i = 0; i < c->nshots; i++) {
      float x = w * 0.5f + (float)i * w * 0.12f;
      arrow_from(c->shot[i] & 3, (cw_vec2){ x, h * 0.62f }, s * 0.75f, c->shot[i] & BH_SHOT_BIG, ink);
    }
    arrow_from(BH_N, mid, s * 1.2f, true, ink);
    break;
  }
  case BH_C_RAIDERS:
  case BH_C_PRESS:
    bh_icon(BH_ICON_FIRE, mid, s * 1.6f, band);
    numbered(f, BH_ICON_FIRE, c->strength, (cw_vec2){ w * 0.5f, h * 0.34f }, s * 0.8f, ink);
    numbered(f, BH_ICON_COIN, c->reward, (cw_vec2){ w * 0.5f, h * 0.56f }, s * 0.8f, ink);
    if (c->type == BH_C_PRESS) numbered(f, BH_ICON_CREW, -c->penalty, (cw_vec2){ w * 0.5f, h * 0.76f }, s * 0.8f, ink);
    else numbered(f, BH_ICON_DAYS, -c->days, (cw_vec2){ w * 0.5f, h * 0.76f }, s * 0.8f, ink);
    break;
  case BH_C_DEPOT:
  case BH_C_HULK:
    bh_icon(c->type == BH_C_DEPOT ? BH_ICON_CARGO : BH_ICON_COIN, mid, s * 1.5f, band);
    numbered(f, BH_ICON_CREW, c->strength, (cw_vec2){ w * 0.5f, h * 0.36f }, s * 0.8f, ink);
    if (c->type == BH_C_HULK) numbered(f, BH_ICON_COIN, c->reward, (cw_vec2){ w * 0.5f, h * 0.56f }, s * 0.8f, ink);
    else
      for (int k = 0, x = 0; k < BH_GOODS; k++)
        for (int n = 0; n < c->goods[0][k]; n++, x++) crate((cw_vec2){ w * 0.55f + (float)x * s * 0.8f, h * 0.6f }, s * 0.7f, bh_good_color(k), ink);
    numbered(f, BH_ICON_DAYS, -c->days, (cw_vec2){ w * 0.5f, h * 0.76f }, s * 0.8f, ink);
    break;
  case BH_C_MOONS:
    for (int i = 0; i < c->nmoons; i++) {
      float y = h * 0.36f + (float)i * h * 0.15f;
      cw_r2d_circle((cw_vec2){ w * 0.12f, y + s * 0.3f }, s * 0.32f, 24, cw_hex(0x9fb3c8ff));
      for (int k = BH_GOODS - 1, x = 0; k >= 0; k--)
        for (int n = 0; n < c->goods[i][k]; n++, x++) crate((cw_vec2){ w * 0.24f + (float)x * s * 0.6f, y + s * 0.3f }, s * 0.55f, bh_good_color(k), ink);
    }
    numbered(f, BH_ICON_DAYS, -c->days, (cw_vec2){ w * 0.66f, h * 0.5f }, s * 0.9f, ink);
    break;
  case BH_C_FOG:
    for (int i = 0; i < 4; i++) cw_r2d_circle((cw_vec2){ mid.x - s + (float)i * s * 0.6f, mid.y + (i & 1 ? s * 0.2f : 0) }, s * 0.55f, 24, cw_rgba(0.55f, 0.6f, 0.68f, 0.8f));
    bh_icon(BH_ICON_CLAMP, (cw_vec2){ w * 0.62f, h * 0.62f }, s * 1.1f, cw_hex(0xd8b04aff));
    numbered(f, BH_ICON_DAYS, -1, (cw_vec2){ w * 0.74f, h * 0.52f }, s * 0.8f, ink);
    break;
  case BH_C_FEVER:
    person((cw_vec2){ mid.x - s * 0.4f, mid.y }, s * 1.2f, band);
    person((cw_vec2){ mid.x + s * 0.4f, mid.y }, s * 1.2f, band);
    numbered(f, BH_ICON_CREW, -1, (cw_vec2){ w * 0.6f, h * 0.52f }, s * 0.9f, ink);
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

void bh_paint(int face, cw_vec2 px, void *user) {
  (void)user;
  if (face >= BK_FACE_BACK) card_back(px.x, px.y);
  else if (face >= BH_FACE_PLAQUE) {
    cw_r2d_rect(cw_rect_make(0, 0, px.x, px.y), cw_hex(0x2a2622ff));
    cw_r2d_rect_lines(cw_rect_make(px.y * 0.06f, px.y * 0.06f, px.x - px.y * 0.12f, px.y * 0.88f), px.y * 0.06f, cw_hex(0xd8b04aff));
  } else if (face >= BH_FACE_CARD) card_face(face - BH_FACE_CARD, px.x, px.y);
  else tile_face(face, px.x, px.y);
}
