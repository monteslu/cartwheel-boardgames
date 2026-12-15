#pragma once
#include "bk_card.h"

/* Shared saddle leather face. Draw into a card target once so the seam and
 * the grain follow the mat as its seat changes size. */
static inline void bk_leather(cw_vec2 size, cw_color hide) {
  float w = size.x, h = size.y;
  cw_r2d_rect(cw_rect_make(0, 0, w, h), hide);
  uint32_t seed = 931;
  for (int i = 0; i < 6500; i++) {
    seed = seed * 1664525u + 1013904223u;
    float x = (seed >> 16) * (w / 65536.f), y = (seed & 65535) * (h / 65536.f);
    float d = 1 + (seed % 4);
    cw_r2d_rect(cw_rect_make(x, y, d, 2), cw_rgba(0.05f, 0.02f, 0, 0.17f));
    cw_r2d_rect(cw_rect_make(x, y+2, d, 1), cw_rgba(1, 0.76f, 0.47f, 0.07f));
  }
  for (int i = 0; i < 6; i++) {
    float inset = 2 + 2*i;
    cw_r2d_round_rect_lines(cw_rect_make(inset, inset, w-2*inset, h-2*inset), 6, 2, 6,
                            cw_rgba(0.04f, 0.01f, 0, 0.55f - i*0.09f));
  }
  cw_r2d_round_rect_lines(cw_rect_make(9, 9, w-18, h-18), 6, 4, 6, cw_rgba(0.03f, 0, 0, 0.65f));
  cw_color flax = cw_rgba(0.88f, 0.66f, 0.38f, 0.88f);
  for (int side = 0; side < 2; side++) {
    for (float x = 15; x < w-18; x += 9)
      cw_r2d_rect(cw_rect_make(x, side ? h-10 : 8, 6, 2), flax);
    for (float y = 15; y < h-18; y += 9)
      cw_r2d_rect(cw_rect_make(side ? w-10 : 8, y, 2, 6), flax);
  }
}
