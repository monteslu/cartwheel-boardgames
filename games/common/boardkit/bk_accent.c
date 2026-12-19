#include "bk_accent.h"
#include "cartwheel/debug.h"
#include "cartwheel/pick3d.h"
#include "cartwheel/platform.h"
#include "cartwheel/render3d.h"
#include <math.h>

static int32_t drawn;
void bk_accent_count(void) {
  if (drawn < INT32_MAX)
    drawn++;
}
bool bk_accents_enabled(void) { return !cw_test_env("BK_NO_ACCENTS"); }
void bk_accent_register(void) { cw_debug_i32("bk.accents", &drawn); }

static cw_vec2 polar(cw_vec2 p, float a, float r) { return (cw_vec2){p.x + cosf(a) * r, p.y + sinf(a) * r}; }
static void stroke(cw_vec2 p, float a, float r, float w, cw_color c) { cw_r2d_line(p, polar(p, a, r), w, c); }
static void star(cw_vec2 p, float r, float a, cw_color c) {
  cw_color glow = c;
  glow.a *= .19f;
  cw_r2d_circle(p, r * .52f, 12, glow);
  for (int j = 0; j < 4; j++) {
    float b = a + j * 1.57079633f;
    stroke(p, b, r * (j % 2 ? .73f : 1), r * .105f, c);
    stroke(p, b, r * .35f, r * .22f, c);
  }
  cw_r2d_circle(p, r * .13f, 8, c);
}

/* A single smooth envelope even when a batch of components arrives together.
 * Keep an open centre for the piece, its pips and the score type. */
void bk_accent(bk_motif k, cw_vec2 p, float t, int seed) {
  if (!bk_accents_enabled() || !(t > 0 && t < 1))
    return;
  cw_vec2 size = cw_r2d_canvas_size();
  float u = size.y / 1080.f;
  if (!(p.x > 0 && p.y > 0 && p.x < size.x && p.y < size.y && u > 0))
    return;
  bk_accent_count();
  float a = sinf(3.14159265f * t), e = t * (2 - t);
  float phase = (seed % 113) * 2.39996323f;
  cw_color gold = {1, .77f, .28f, .94f * a}, ice = {.67f, .95f, 1, .91f * a}, ivory = {1, .96f, .81f, .95f * a};
  switch (k) {
  case BK_GLINT:
  case BK_PRISM:
  case BK_TILE:
  case BK_SUN: {
    float tilt = sinf(phase);
    cw_vec2 q = {p.x + u * (25 * t - 12 + 4 * tilt), p.y - u * (9 + 5 * a + 3 * cosf(phase))};
    if (k == BK_PRISM) {
      for (int i = 0; i < 3; i++) {
        cw_color c = i == 0 ? ice : i == 1 ? gold : (cw_color){1, .43f, .62f, .8f * a};
        stroke(q, -1.1f + .26f * i, u * (10 + 19 * a), 2 * u, c);
      }
    }
    if (k == BK_TILE) {
      stroke(q, 2.2f, 18 * u, 2.8f * u, ice);
      stroke((cw_vec2){q.x + 5 * u, q.y}, 2.2f, 12 * u, 1.4f * u, ivory);
    }
    if (k == BK_SUN)
      for (int i = 0; i < 9; i++) {
        float b = i * 6.2831853f / 9;
        stroke(polar(p, b, 18 * u), b, 12 * u * a, 2 * u, gold);
      }
    star(q, u * (6 + (16 + 3 * tilt) * a), .18f + .52f * t + .29f * tilt, k == BK_PRISM ? ice : ivory);
    if (k == BK_GLINT)
      star(polar(p, .28f, 14 * u), 9 * u * a, 1 - t, gold);
    return;
  }
  case BK_DISK:
  case BK_RIPPLE:
  case BK_TIDE:
  case BK_PULSE:
  case BK_BEAD: {
    cw_color c = k == BK_DISK ? ivory : k == BK_BEAD ? gold : ice;
    int n = k == BK_DISK ? 1 : 2;
    for (int j = 0; j < n; j++) {
      float r = u * (10 + (k == BK_BEAD ? 15 : 33) * e + 8 * j);
      if (k == BK_PULSE || k == BK_DISK || k == BK_BEAD)
        cw_r2d_circle_lines(p, r, 2 * u, 32, c);
      else
        for (int i = 0; i < 26; i++) {
          float b = i * .24166f + .2f * t;
          if (sinf(3 * b + phase + j) < -.55f)
            continue;
          cw_r2d_line((cw_vec2){p.x + r * cosf(b), p.y + .47f * r * sinf(b)},
                      (cw_vec2){p.x + r * cosf(b + .245f), p.y + .47f * r * sinf(b + .245f)}, 1.85f * u, c);
        }
      c.a *= .56f;
    }
    if (k == BK_TIDE)
      for (int i = 0; i < 5; i++)
        cw_r2d_circle(polar(p, phase + i * 2.4f, u * (16 + 27 * t)), 2.2f * u, 7, ivory);
    return;
  }
  default:
    break;
  }
  for (int i = 0; i < 6; i++) {
    float b = phase + i * 2.39996323f, f = .5f + .5f * sinf(b * 3.7f + i);
    float side = (i & 1) ? 1 : -1, r = u * (.65f + .55f * f);
    cw_vec2 q = polar(p, b, u * (18 + (17 + 12 * f) * e));
    cw_vec2 up = {p.x + side * (19 + 6 * i + 4 * sinf(5 * t + b)) * u, p.y - u * (6 + (28 + 22 * f) * t)};
    cw_color c = (i & 1) ? ivory : gold;
    switch (k) {
    case BK_COIN:
    case BK_SEAL: {
      if (i >= 4)
        break;
      q.y -= 17 * u * a;
      float w = r * (1.5f + 4 * fabsf(cosf(b + t * 5)));
      cw_color rim = k == BK_SEAL ? (cw_color){.79f, .16f, .09f, a} : gold;
      cw_r2d_line((cw_vec2){q.x, q.y - 4 * r}, (cw_vec2){q.x, q.y + 4 * r}, 2 * w, rim);
      stroke(q, -1.18f, 4 * r, 1.6f * r, ivory);
      break;
    }
    case BK_FIZZ:
    case BK_STEAM:
    case BK_EMBER: {
      if (k == BK_FIZZ) {
        cw_r2d_circle_lines(up, (2.5f + 3 * t) * r, 1.5f * u, 12, ice);
        cw_r2d_circle(polar(up, -2, 3 * r), 1.25f * u, 6, ivory);
      } else if (k == BK_STEAM) {
        c = (cw_color){.84f, .91f, .94f, .37f * a};
        cw_r2d_circle(up, (3 + 10 * t) * r, 16, c);
      } else {
        c = (cw_color){1, .33f + .55f * f, .09f, .96f * a};
        stroke(up, -1.7f + .38f * sinf(b + 5 * t), 7 * r, 3 * r, c);
      }
      break;
    }
    case BK_SNOW:
      for (int j = 0; j < 6; j++)
        stroke(up, b + j * 1.0472f + t, 6 * r, 1.6f * u, ice);
      break;
    case BK_LEAF:
    case BK_GRAIN:
    case BK_POLLEN:
    case BK_PAINT: {
      if (k == BK_PAINT)
        c = i % 3 == 0 ? (cw_color){1, .32f, .19f, a} : i % 3 == 1 ? ice : gold;
      else if (k == BK_LEAF)
        c = i % 2 ? (cw_color){.53f, .85f, .27f, a} : gold;
      q.y += u * t * t * 13;
      if (k == BK_PAINT || k == BK_POLLEN)
        cw_r2d_circle(q, (k == BK_PAINT ? 4 : 2.6f) * r, 9, c);
      else {
        float turn = b + 3 * t;
        stroke(q, turn, 9 * r, 4 * r, c);
        stroke(q, turn + .48f, 6 * r, 1.5f * r, ivory);
      }
      break;
    }
    case BK_RAIL:
    case BK_THREAD: {
      if (i > 1)
        break;
      cw_vec2 last = p;
      for (int j = 1; j <= 12; j++) {
        float l = j / 12.f;
        cw_vec2 v = {p.x + side * (18 + 40 * e) * l * u, p.y + u * (k == BK_THREAD ? 6 * sinf(9 * l + b + t * 3) : 0)};
        if (j > 4)
          cw_r2d_line(last, v, 2 * u, k == BK_THREAD ? ivory : gold);
        if (k == BK_RAIL && j > 4 && j % 2 == 0)
          stroke(v, 1.57f, 5 * u, 2 * u, ivory);
        last = v;
      }
      if (k == BK_RAIL)
        star(last, 9 * u * a, .5f, gold);
      break;
    }
    case BK_BOLT:
    case BK_CLASH:
    case BK_POWER:
      if (k == BK_POWER) {
        cw_vec2 m = polar(q, b + .56f, 9 * r);
        cw_r2d_line(q, m, 2 * u, ice);
        stroke(m, b - .6f, 10 * r, 2 * u, ivory);
      } else
        stroke(q, b, (k == BK_BOLT ? 15 : 10) * r, 2.5f * u, k == BK_CLASH ? ivory : c);
      break;
    case BK_STONE:
    case BK_MASON:
      q.y = p.y + .52f * (q.y - p.y) + 9 * t * t * u;
      c.a *= .71f;
      stroke(q, b + 3 * t, 6 * r, 4 * r, c);
      break;
    case BK_SAIL:
      q = up;
      stroke(q, -.6f, 6 * r, 2 * u, ivory);
      stroke(q, -2.54f, 6 * r, 2 * u, ivory);
      break;
    default:
      break;
    }
  }
}

void bk_gain(const bk_deltas *ds, bk_motif kind) {
  for (int i = 0; i < BK_DELTAS_MAX; i++) {
    const bk_delta *d = &ds->d[i];
    if (d->live && d->value > 0)
      bk_accent(kind, d->at, d->age / ds->life, i + d->value);
  }
}

void bk_mark_add(bk_marks *m, bk_motif kind, t3_vec3 at) {
  if (m->count >= 12)
    return;
  m->serial = (m->serial + 1) % 113;
  m->marks[m->count++] = (bk_mark){at, cw_time(), kind, m->serial};
}
void bk_marks_draw(bk_marks *m, cw_node camera) {
  cw_vec2 s = cw_r2d_canvas_size();
  int keep = 0;
  for (int i = 0; i < m->count; i++) {
    bk_mark x = m->marks[i];
    float age = (float)(cw_time() - x.born);
    if (age >= .62f)
      continue;
    m->marks[keep++] = x;
    cw_vec2 p = cw_camera3d_world_to_screen(camera, (cw_rect){0, 0, s.x, s.y}, x.at, NULL);
    bk_accent(x.kind, p, age / .62f, x.id);
  }
  m->count = keep;
}
