/* Ashlar's wonder monuments (monument.h). Colours are sRGB and become vertex colours (geom.h). */
#include "monument.h"

#include <math.h>

#include "cartwheel/core.h"
#include "geom.h"

static t3_vec3 v3(float x, float y, float z) { return (t3_vec3){ x, y, z }; }

#define MARBLE 0xe9e2d2
#define SAND 0xd6c49c
#define STONE 0xb8ab94
#define DARK 0x6a5a48
#define BRONZE 0xb27a3c
#define GOLD 0xe2b23e
#define TERRA 0xb8653c
#define LEAF 0x4f8a36
#define LEAF2 0x3a6e2a
#define BARK 0x6b4a2a

static void columns(as_gb *b, float hx, float hz, int nx, float y0, float y1, float r, uint32_t c) {
  for (int i = 0; i < nx; i++) {
    float x = nx == 1 ? 0 : -hx + 2 * hx * (float)i / (float)(nx - 1);
    as_gb_cyl(b, v3(x, y0, -hz), v3(x, y1, -hz), r, 10, c);
    as_gb_cyl(b, v3(x, y0, hz), v3(x, y1, hz), r, 10, c);
  }
}

static void tree(as_gb *b, float x, float z, float y, float h) {
  as_gb_cyl(b, v3(x, y, z), v3(x, y + h * 0.4f, z), h * 0.06f, 6, BARK);
  as_gb_cone(b, v3(x, y + h * 0.25f, z), h * 0.26f, h * 0.75f, 8, LEAF2);
}

static float TOP[7][3];

static void build(as_gb *b, int civ, int st) {
  switch (civ) {
  case 0: /* Corvessa: the Bronze Sentinel, a giant on a stepped pedestal */
    if (st == 0) {
      as_gb_box(b, v3(0, 0.14f, 0), v3(0.95f, 0.14f, 0.95f), 0, STONE);
      as_gb_box(b, v3(0, 0.46f, 0), v3(0.62f, 0.18f, 0.62f), 0, MARBLE);
      as_gb_box(b, v3(0, 0.66f, 0), v3(0.68f, 0.03f, 0.68f), 0, SAND);
    } else if (st == 1) { /* legs, hips and chest in bronze */
      as_gb_box(b, v3(-0.15f, 1.0f, 0), v3(0.09f, 0.31f, 0.09f), 0, BRONZE);
      as_gb_box(b, v3(0.15f, 1.0f, 0), v3(0.09f, 0.31f, 0.09f), 0, BRONZE);
      as_gb_box(b, v3(0, 1.36f, 0), v3(0.26f, 0.07f, 0.13f), 0, 0x8a5a2a);
      as_gb_box(b, v3(0, 1.66f, 0), v3(0.27f, 0.24f, 0.15f), 0, BRONZE);
    } else { /* the head with its crown of rays, one arm down, one raising a torch */
      as_gb_cyl(b, v3(0, 1.9f, 0), v3(0, 2.0f, 0), 0.07f, 8, BRONZE);
      as_gb_box(b, v3(0, 2.1f, 0), v3(0.11f, 0.12f, 0.11f), 0, BRONZE);
      for (int k = 0; k < 5; k++) {
        float an = -0.9f + 0.45f * (float)k;
        as_gb_cone(b, v3(sinf(an) * 0.1f, 2.2f, 0), 0.03f, 0.14f, 4, GOLD);
      }
      as_gb_cyl(b, v3(0.27f, 1.84f, 0), v3(0.42f, 2.42f, 0), 0.065f, 8, BRONZE);
      as_gb_cyl(b, v3(-0.27f, 1.84f, 0), v3(-0.34f, 1.36f, 0.04f), 0.065f, 8, BRONZE);
      as_gb_cyl(b, v3(0.42f, 2.42f, 0), v3(0.43f, 2.55f, 0), 0.05f, 8, 0x6a4a2a);
      as_gb_cone(b, v3(0.43f, 2.55f, 0), 0.09f, 0.2f, 8, 0xf08a28);
    }
    break;
  case 1: /* Phaleris: the Harbour Beacon, a tower in three tiers with a fire on top */
    if (st == 0) {
      as_gb_box(b, v3(0, 0.08f, 0), v3(0.95f, 0.08f, 0.95f), 0, STONE);
      as_gb_box(b, v3(0, 0.6f, 0), v3(0.62f, 0.45f, 0.62f), 0, MARBLE);
      for (int k = 0; k < 3; k++) as_gb_box(b, v3(0, 0.36f + 0.24f * (float)k, 0.625f), v3(0.08f, 0.06f, 0.01f), 0, DARK);
    } else if (st == 1) {
      as_gb_prism(b, v3(0, 0, 0), 0.5f, 8, 0.39f, 1.05f, 1.75f, SAND, MARBLE);
      as_gb_prism(b, v3(0, 0, 0), 0.56f, 8, 0.39f, 1.73f, 1.8f, SAND, SAND);
    } else {
      as_gb_cyl(b, v3(0, 1.8f, 0), v3(0, 2.25f, 0), 0.3f, 14, MARBLE);
      columns(b, 0.18f, 0.18f, 2, 2.25f, 2.5f, 0.04f, MARBLE);
      as_gb_dome(b, v3(0, 2.5f, 0), 0.32f, 0.2f, 14, SAND);
      as_gb_cone(b, v3(0, 2.3f, 0), 0.14f, 0.3f, 8, 0xf08a28);
      as_gb_cone(b, v3(0, 2.68f, 0), 0.06f, 0.2f, 8, GOLD);
    }
    break;
  case 2: /* Ithenne: the Moon Temple, steps, a colonnade, a roof */
    if (st == 0) {
      for (int k = 0; k < 3; k++) as_gb_box(b, v3(0, 0.08f + 0.16f * (float)k, 0), v3(1.0f - 0.1f * (float)k, 0.08f, 0.82f - 0.1f * (float)k), 0, k == 2 ? MARBLE : STONE);
    } else if (st == 1) {
      columns(b, 0.66f, 0.48f, 5, 0.48f, 1.28f, 0.075f, MARBLE);
      as_gb_box(b, v3(0, 0.88f, 0), v3(0.4f, 0.4f, 0.3f), 0, SAND);
    } else {
      as_gb_box(b, v3(0, 1.34f, 0), v3(0.8f, 0.07f, 0.6f), 0, MARBLE);
      as_gb_gable(b, v3(0, 0, 0), 0.82f, 0.62f, 1.41f, 1.78f, 0, SAND);
      as_gb_cyl(b, v3(0, 1.78f, -0.0f), v3(0, 1.98f, 0), 0.05f, 8, GOLD);
      as_gb_dome(b, v3(0, 1.98f, 0), 0.1f, 0.12f, 10, 0xf4ecc8);
    }
    break;
  case 3: /* Ushkar: the Hanging Terraces, three clay terraces planted with trees */
    if (st == 0) {
      as_gb_box(b, v3(0, 0.25f, 0), v3(1.0f, 0.25f, 1.0f), 0, TERRA);
      as_gb_box(b, v3(0, 0.52f, 0), v3(1.0f, 0.03f, 1.0f), 0, LEAF);
      for (int k = 0; k < 4; k++) tree(b, -0.82f + 0.55f * (float)k, 0.84f, 0.55f, 0.36f);
    } else if (st == 1) {
      as_gb_box(b, v3(0, 0.8f, -0.1f), v3(0.72f, 0.25f, 0.68f), 0, 0xc87048);
      as_gb_box(b, v3(0, 1.07f, -0.1f), v3(0.72f, 0.03f, 0.68f), 0, LEAF);
      for (int k = 0; k < 3; k++) tree(b, -0.5f + 0.5f * (float)k, 0.5f, 1.1f, 0.34f);
    } else {
      as_gb_box(b, v3(0, 1.32f, -0.2f), v3(0.42f, 0.22f, 0.4f), 0, 0xd27a50);
      as_gb_box(b, v3(0, 1.56f, -0.2f), v3(0.42f, 0.03f, 0.4f), 0, LEAF);
      tree(b, -0.2f, -0.25f, 1.58f, 0.6f);
      tree(b, 0.18f, -0.1f, 1.58f, 0.5f);
      as_gb_dome(b, v3(0.1f, 1.59f, 0.1f), 0.14f, 0.12f, 10, 0x6aa84a);
    }
    break;
  case 4: /* Tavros: the Grove of Oaths, a ring of stones round a great tree */
    if (st == 0) {
      as_gb_prism(b, v3(0, 0, 0), 1.05f, 16, 0, 0, 0.12f, 0x8f9a6a, STONE);
      as_gb_ring(b, v3(0, 0, 0), 0.7f, 0.95f, 16, 0, 0.125f, 0x9a8f78);
    } else if (st == 1) {
      for (int k = 0; k < 8; k++) {
        float a = (float)k / 8.0f * 6.2831853f;
        as_gb_box(b, v3(cosf(a) * 0.82f, 0.48f, sinf(a) * 0.82f), v3(0.1f, 0.36f, 0.07f), -a, STONE);
      }
      for (int k = 0; k < 8; k += 2) {
        float a = ((float)k + 0.5f) / 8.0f * 6.2831853f;
        as_gb_box(b, v3(cosf(a) * 0.82f, 0.88f, sinf(a) * 0.82f), v3(0.36f, 0.05f, 0.08f), -a - 1.5708f, STONE);
      }
    } else {
      as_gb_cyl(b, v3(0, 0.12f, 0), v3(0, 1.3f, 0), 0.14f, 10, BARK);
      as_gb_dome(b, v3(0, 1.1f, 0), 0.7f, 0.55f, 14, LEAF2);
      as_gb_dome(b, v3(0.2f, 1.45f, 0.1f), 0.48f, 0.5f, 12, LEAF);
      as_gb_dome(b, v3(-0.25f, 1.4f, -0.1f), 0.42f, 0.45f, 12, 0x5a9a40);
    }
    break;
  case 5: /* Mellos: the Tomb of Kings, a podium, a colonnade, a stepped roof */
    if (st == 0) {
      as_gb_box(b, v3(0, 0.3f, 0), v3(0.95f, 0.3f, 0.95f), 0, STONE);
      as_gb_box(b, v3(0, 0.62f, 0), v3(0.98f, 0.03f, 0.98f), 0, MARBLE);
    } else if (st == 1) {
      as_gb_box(b, v3(0, 0.95f, 0), v3(0.58f, 0.3f, 0.58f), 0, SAND);
      columns(b, 0.72f, 0.72f, 4, 0.65f, 1.25f, 0.06f, MARBLE);
      for (int k = 1; k < 3; k++) {
        float z = -0.72f + 0.48f * (float)k;
        as_gb_cyl(b, v3(-0.72f, 0.65f, z), v3(-0.72f, 1.25f, z), 0.06f, 10, MARBLE);
        as_gb_cyl(b, v3(0.72f, 0.65f, z), v3(0.72f, 1.25f, z), 0.06f, 10, MARBLE);
      }
      as_gb_box(b, v3(0, 1.29f, 0), v3(0.8f, 0.04f, 0.8f), 0, MARBLE);
    } else {
      for (int k = 0; k < 4; k++) as_gb_box(b, v3(0, 1.38f + 0.1f * (float)k, 0), v3(0.7f - 0.15f * (float)k, 0.05f, 0.7f - 0.15f * (float)k), 0, SAND);
      as_gb_box(b, v3(0, 1.84f, 0), v3(0.16f, 0.06f, 0.1f), 0, GOLD);
      as_gb_box(b, v3(0, 1.96f, 0), v3(0.05f, 0.08f, 0.04f), 0, GOLD);
    }
    break;
  default: /* Khemra: the Great Stair, a stepped pyramid with a golden cap */
    if (st == 0) {
      as_gb_prism(b, v3(0, 0, 0), 1.38f, 4, 0.7854f, 0, 0.32f, SAND, STONE);
      as_gb_prism(b, v3(0, 0, 0), 1.15f, 4, 0.7854f, 0.32f, 0.62f, SAND, STONE);
    } else if (st == 1) {
      as_gb_prism(b, v3(0, 0, 0), 0.92f, 4, 0.7854f, 0.62f, 0.92f, SAND, STONE);
      as_gb_prism(b, v3(0, 0, 0), 0.7f, 4, 0.7854f, 0.92f, 1.22f, SAND, STONE);
    } else {
      as_gb_prism(b, v3(0, 0, 0), 0.48f, 4, 0.7854f, 1.22f, 1.5f, SAND, STONE);
      as_gb_cone(b, v3(0, 1.5f, 0), 0.34f, 0.4f, 4, GOLD);
    }
    break;
  }
}

static const float HEIGHT[7][3] = {
  { 0.69f, 1.9f, 2.75f }, { 1.05f, 1.8f, 2.9f }, { 0.48f, 1.28f, 1.98f }, { 0.55f, 1.1f, 2.2f },
  { 0.13f, 0.93f, 2.0f }, { 0.65f, 1.33f, 2.04f }, { 0.62f, 1.22f, 1.9f },
};
float as_wonder_stage_top(int civ, int stage) { (void)TOP; return HEIGHT[civ][stage]; }

t3_geometry *as_wonder_stage(int civ, int stage) {
  if (civ < 0 || civ > 6 || stage < 0 || stage > 2) CW_FATAL("ashlar: no wonder stage %d of %d", stage, civ);
  as_gb *b = as_gb_new();
  build(b, civ, stage);
  t3_geometry *g = as_gb_geometry(b);
  as_gb_free(b);
  return g;
}

t3_geometry *as_plinth(void) {
  as_gb *b = as_gb_new();
  as_gb_box(b, v3(0, -0.09f, 0), v3(1.3f, 0.09f, 1.3f), 0, 0x4a4440);
  as_gb_box(b, v3(0, -0.02f, 0), v3(1.22f, 0.02f, 1.22f), 0, 0x5e5650);
  as_gb_ring(b, v3(0, 0, 0), 1.1f, 1.16f, 4, 0.7854f, 0.002f, 0xa88a4a);
  t3_geometry *g = as_gb_geometry(b);
  as_gb_free(b);
  return g;
}
