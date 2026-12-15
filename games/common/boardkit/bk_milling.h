#pragma once
#include "three.h"
#include <math.h>
#include <stdint.h>

/* The same 24 vertices as a flat-shaded box. At each corner three tangent
 * points (one per face in X,Y,Z order) carry the face normals across the
 * rounded edge. The index groups close six faces, twelve bevels and eight
 * corners. */
enum { BK_BODY_VERTS = 24, BK_BODY_INDICES = 132 };
static inline void bk_mill_box(float *pos, float *nor, float *col, uint32_t *idx, uint32_t base,
                               t3_vec3 centre, t3_vec3 half, float yaw, t3_color paint) {
  static const uint8_t indices[BK_BODY_INDICES] = {
    0, 18, 6, 0, 12, 18,
    3, 9, 21, 3, 21, 15,
    1, 16, 13, 1, 4, 16,
    7, 19, 22, 7, 22, 10,
    2, 11, 5, 2, 8, 11,
    14, 17, 23, 14, 23, 20,
    1, 2, 5, 1, 5, 4,
    7, 11, 8, 7, 10, 11,
    13, 17, 14, 13, 16, 17,
    19, 20, 23, 19, 23, 22,
    2, 0, 6, 2, 6, 8,
    5, 9, 3, 5, 11, 9,
    14, 18, 12, 14, 20, 18,
    17, 15, 21, 17, 21, 23,
    0, 1, 13, 0, 13, 12,
    3, 16, 4, 3, 15, 16,
    6, 19, 7, 6, 18, 19,
    9, 10, 22, 9, 22, 21,
    0, 2, 1,
    3, 4, 5,
    6, 7, 8,
    9, 11, 10,
    12, 13, 14,
    15, 17, 16,
    18, 20, 19,
    21, 22, 23
  };
  float r = fminf(0.022f, 0.15f * fminf(half.x, fminf(half.y, half.z)));
  float cs = cosf(yaw), sn = sinf(yaw);
  for (int i = 0; i < 8; i++) {
    float sx = i & 1 ? 1 : -1, sy = i & 2 ? 1 : -1, sz = i & 4 ? 1 : -1;
    for (int j = 0; j < 3; j++, pos += 3, nor += 3, col += 3) {
      float x = sx * (half.x - r), y = sy * (half.y - r), z = sz * (half.z - r);
      nor[0] = j == 0 ? cs*sx : j == 2 ? sn*sz : 0;
      nor[1] = j == 1 ? sy : 0;
      nor[2] = j == 0 ? -sn*sx : j == 2 ? cs*sz : 0;
      pos[0] = centre.x + x*cs + z*sn + r*nor[0];
      pos[1] = centre.y + y + r*nor[1];
      pos[2] = centre.z - x*sn + z*cs + r*nor[2];
      float shade = j == 1 ? (sy > 0 ? 1 : 0.33f) : (sy > 0 ? 0.94f : 0.68f);
      col[0] = paint.r * shade;
      col[1] = paint.g * shade;
      col[2] = paint.b * shade;
    }
  }
  for (int i = 0; i < BK_BODY_INDICES; i++) idx[i] = base + indices[i];
}
