/* Cupola art tests (src/art.c), headless, no GPU: every model builds, its triangle count (and the island's total in a
 * full scene), the ground lookup agrees with the island mesh it describes, and nothing floats: every plant, rock and
 * prop has the lowest ring of its model at or under the drawn ground all round its footprint, and is not swallowed by
 * it. Controls that must fail: the same check on a tree lifted 0.25 m, and on a bush sunk 0.8 m.
 *
 *   cupola_test_art                 the checks
 *   cupola_test_art --obj <dir>     also writes each model as a binary glTF with vertex colours (for a contact sheet)
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "art.h"

static int fails = 0;
#define CHECK(cond, ...)                                                                                       \
  do {                                                                                                         \
    if (!(cond)) {                                                                                             \
      fails++;                                                                                                 \
      fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__);                                                     \
      fprintf(stderr, __VA_ARGS__);                                                                            \
      fprintf(stderr, "\n");                                                                                   \
    }                                                                                                          \
  } while (0)
#define CONTROL(cond, what)                                                                                    \
  do {                                                                                                         \
    if (cond) printf("CONTROL %s: caught\n", what);                                                            \
    else { fails++; fprintf(stderr, "FAIL control %s\n", what); }                                              \
  } while (0)

static const char *KIND[ART_KINDS] = { "olive", "cypress", "pine", "shrub", "broom", "rock", "slab", "blocks", "jars" };

static int tris(const t3_geometry *g) { return g->index ? g->index->count / 3 : 0; }
static const float *pos(const t3_geometry *g, int *n) {
  const t3_attribute *a = g->attributes[T3_ATTR_POSITION];
  *n = a->count;
  return a->array;
}

static void place(const art_prop *p, float y, const float *v, float o[3]);
/* a model as a binary glTF: positions, vertex colours (COLOR_0, which a white material multiplies), indices */
static void put32(FILE *f, uint32_t v) { fwrite(&v, 4, 1, f); }
static void write_glb(const char *dir, const char *name, const float *p, const float *c, int n, const uint32_t *ix, int ni) {
  char path[1024];
  snprintf(path, sizeof path, "%s/%s.glb", dir, name);
  FILE *f = fopen(path, "wb");
  if (!f) { fprintf(stderr, "FAIL cannot write %s\n", path); exit(1); }
  float lo[3] = { 1e9f, 1e9f, 1e9f }, hi[3] = { -1e9f, -1e9f, -1e9f };
  for (int i = 0; i < n; i++)
    for (int k = 0; k < 3; k++) lo[k] = fminf(lo[k], p[i * 3 + k]), hi[k] = fmaxf(hi[k], p[i * 3 + k]);
  uint32_t vb = (uint32_t)n * 12, ib = (uint32_t)ni * 4, total = vb * 2 + ib;
  char json[2048];
  int jl = snprintf(json, sizeof json,
    "{\"asset\":{\"version\":\"2.0\"},\"scene\":0,\"scenes\":[{\"nodes\":[0]}],\"nodes\":[{\"mesh\":0,\"name\":\"%s\"}],"
    "\"materials\":[{\"pbrMetallicRoughness\":{\"baseColorFactor\":[1,1,1,1],\"metallicFactor\":0,\"roughnessFactor\":0.8}}],"
    "\"meshes\":[{\"primitives\":[{\"attributes\":{\"POSITION\":0,\"COLOR_0\":1},\"indices\":2,\"material\":0}]}],"
    "\"buffers\":[{\"byteLength\":%u}],"
    "\"bufferViews\":[{\"buffer\":0,\"byteOffset\":0,\"byteLength\":%u},{\"buffer\":0,\"byteOffset\":%u,\"byteLength\":%u},{\"buffer\":0,\"byteOffset\":%u,\"byteLength\":%u}],"
    "\"accessors\":[{\"bufferView\":0,\"componentType\":5126,\"count\":%d,\"type\":\"VEC3\",\"min\":[%g,%g,%g],\"max\":[%g,%g,%g]},"
    "{\"bufferView\":1,\"componentType\":5126,\"count\":%d,\"type\":\"VEC3\"},{\"bufferView\":2,\"componentType\":5125,\"count\":%d,\"type\":\"SCALAR\"}]}",
    name, total, vb, vb, vb, vb * 2, ib, n, lo[0], lo[1], lo[2], hi[0], hi[1], hi[2], n, ni);
  while (jl % 4) json[jl++] = 0x20;
  put32(f, 0x46546C67), put32(f, 2), put32(f, 12 + 8 + (uint32_t)jl + 8 + total);
  put32(f, (uint32_t)jl), put32(f, 0x4E4F534A);
  fwrite(json, 1, (size_t)jl, f);
  put32(f, total), put32(f, 0x004E4942);
  fwrite(p, 4, (size_t)n * 3, f);
  fwrite(c, 4, (size_t)n * 3, f);
  fwrite(ix, 4, (size_t)ni, f);
  fclose(f);
}
/* the whole scene in one model (--obj): the scenery, every prop placed, a few towers and builders on the terrace */
static struct { float *p, *c; uint32_t *ix; int n, ni, cn, ci; } SC;
static void scene_add(const t3_geometry *g, float x, float y, float z, float yaw, float scale) {
  int n;
  const float *p = pos(g, &n), *c = g->attributes[T3_ATTR_COLOR]->array;
  int ni = g->index->count;
  const uint32_t *ix = g->index->array;
  if (SC.n + n > SC.cn) { SC.cn = (SC.n + n) * 2; SC.p = realloc(SC.p, sizeof(float) * 3 * (size_t)SC.cn); SC.c = realloc(SC.c, sizeof(float) * 3 * (size_t)SC.cn); }
  if (SC.ni + ni > SC.ci) { SC.ci = (SC.ni + ni) * 2; SC.ix = realloc(SC.ix, sizeof(uint32_t) * (size_t)SC.ci); }
  if (!SC.p || !SC.c || !SC.ix) { fprintf(stderr, "FAIL out of memory\n"); exit(1); }
  art_prop pl = { 0, x, z, yaw, scale };
  for (int i = 0; i < n; i++) {
    float w[3];
    place(&pl, y, p + i * 3, w);
    memcpy(SC.p + (SC.n + i) * 3, w, sizeof w);
    memcpy(SC.c + (SC.n + i) * 3, c + i * 3, sizeof(float) * 3);
  }
  for (int i = 0; i < ni; i++) SC.ix[SC.ni + i] = ix[i] + (uint32_t)SC.n;
  SC.n += n, SC.ni += ni;
}
static void write_obj(const char *dir, const char *name, const t3_geometry *g) {
  if (!dir) return;
  int n;
  const float *p = pos(g, &n);
  write_glb(dir, name, p, g->attributes[T3_ATTR_COLOR]->array, n, g->index->array, g->index->count);
}

/* a placement's world position of a model vertex */
static void place(const art_prop *p, float y, const float *v, float o[3]) {
  float c = cosf(p->yaw), s = sinf(p->yaw);
  o[0] = p->x + (v[0] * c + v[2] * s) * p->scale;
  o[2] = p->z + (-v[0] * s + v[2] * c) * p->scale;
  o[1] = y + v[1] * p->scale;
}

/* grounded: every vertex of the model's lowest ring (within 2 cm of its lowest point) at or under the ground at its
 * own x z; and the foot not more than `bury` under the ground at the middle. Returns the worst gap (> 0: floats). */
static float gap_of(const art_prop *p, const t3_geometry *g, float lift, float *buried) {
  int n;
  const float *v = pos(g, &n);
  float lo = 1e9f;
  for (int i = 0; i < n; i++) lo = fminf(lo, v[i * 3 + 1]);
  float y = art_prop_y(p) + lift, worst = -1e9f;
  for (int i = 0; i < n; i++) {
    if (v[i * 3 + 1] > lo + 0.02f) continue;
    float w[3];
    place(p, y, v + i * 3, w);
    worst = fmaxf(worst, w[1] - art_ground_y(w[0], w[2]));
  }
  *buried = art_ground_y(p->x, p->z) - y;
  return worst;
}

int main(int argc, char **argv) {
  const char *objdir = argc > 2 && !strcmp(argv[1], "--obj") ? argv[2] : NULL;
  /* every model, its triangles */
  t3_geometry *g;
  int scene = 0;
  for (int l = 1; l <= 3; l++) {
    char nm[16];
    snprintf(nm, sizeof nm, "level%d", l);
    g = art_level_geometry(l);
    printf("tris %-12s %7d\n", nm, tris(g));
    write_obj(objdir, nm, g);
    t3_release(g);
  }
  g = art_dome_geometry();
  printf("tris %-12s %7d\n", "dome", tris(g));
  write_obj(objdir, "dome", g);
  t3_release(g);
  const float rgb[3] = { 0.92f, 0.40f, 0.30f };
  g = art_builder_geometry(rgb);
  printf("tris %-12s %7d\n", "builder", tris(g));
  write_obj(objdir, "builder", g);
  t3_release(g);
  struct { const char *name; t3_geometry *(*fn)(void); } STATIC[] = {
    { "terrace", art_terrace_geometry }, { "island", art_island_geometry }, { "village", art_village_geometry }, { "scatter", art_scatter_geometry },
  };
  for (int i = 0; i < 4; i++) {
    g = STATIC[i].fn();
    printf("tris %-12s %7d\n", STATIC[i].name, tris(g));
    scene += tris(g);
    write_obj(objdir, STATIC[i].name, g);
    if (objdir) scene_add(g, 0, 0, 0, 0, 1);
    t3_release(g);
  }
  t3_geometry *pg[ART_KINDS][2];
  for (int k = 0; k < ART_KINDS; k++)
    for (int f = 0; f < 2; f++) {
      pg[k][f] = art_prop_geometry(k, f);
      char nm[32];
      snprintf(nm, sizeof nm, "%s%s", KIND[k], f ? "_far" : "");
      printf("tris %-12s %7d\n", nm, tris(pg[k][f]));
      write_obj(objdir, nm, pg[k][f]);
      CHECK(f == 0 || tris(pg[k][1]) <= tris(pg[k][0]), "%s: the far model has more triangles than the near one", KIND[k]);
    }
  const art_prop *props;
  int np = art_props(&props), counts[ART_KINDS] = { 0 };
  for (int i = 0; i < np; i++) {
    counts[props[i].kind]++;
    scene += tris(pg[props[i].kind][art_prop_far(&props[i])]);
  }
  if (objdir) {
    for (int i = 0; i < np; i++) scene_add(pg[props[i].kind][art_prop_far(&props[i])], props[i].x, art_prop_y(&props[i]), props[i].z, props[i].yaw, props[i].scale);
    /* towers: heights per space (4 = a cupola on 3), and four builders */
    static const int H[25] = { 0, 1, 0, 0, 2, 0, 2, 3, 0, 1, 1, 0, 4, 2, 0, 0, 1, 3, 1, 0, 0, 0, 0, 1, 0 };
    t3_geometry *lv[3] = { art_level_geometry(1), art_level_geometry(2), art_level_geometry(3) }, *dm = art_dome_geometry();
    for (int c = 0; c < 25; c++) {
      float x = (float)(c % 5) - 2, z = (float)(c / 5) - 2;
      for (int l = 0; l < 3 && l < H[c]; l++) scene_add(lv[l], x, ART_LEVEL_Y[l], z, 0, 1);
      if (H[c] == 4) scene_add(dm, x, ART_LEVEL_Y[3], z, 0, 1);
    }
    static const float BC[3][3] = { { 0.92f, 0.40f, 0.30f }, { 0.12f, 0.15f, 0.24f }, { 0.97f, 0.74f, 0.16f } };
    static const int BW[4][2] = { { 1, 0 }, { 13, 0 }, { 6, 1 }, { 21, 1 } };
    for (int i = 0; i < 4; i++) {
      t3_geometry *bg = art_builder_geometry(BC[BW[i][1]]);
      int c = BW[i][0];
      scene_add(bg, (float)(c % 5) - 2, ART_LEVEL_Y[H[c] > 3 ? 3 : H[c]], (float)(c / 5) - 2, 0.3f * (float)i, 1);
      t3_release(bg);
    }
    for (int l = 0; l < 3; l++) t3_release(lv[l]);
    t3_release(dm);
    write_glb(objdir, "scene", SC.p, SC.c, SC.n, SC.ix, SC.ni);
  }
  printf("props");
  for (int k = 0; k < ART_KINDS; k++) printf(" %s %d", KIND[k], counts[k]);
  printf(" (%d)\n", np);
  printf("tris scenery (terrace, island, village, scatter, every prop) %d\n", scene);
  for (int k = 0; k < ART_KINDS; k++) CHECK(counts[k] > 0, "no %s placed", KIND[k]);

  /* the ground lookup is the island mesh: at its own vertices, and between them, it lies on the mesh's triangles */
  g = art_island_geometry();
  {
    int n;
    const float *v = pos(g, &n);
    float worst = 0;
    int checked = 0;
    /* the polar grid comes first in the mesh (73 rings of 177); the walls and far islands after it */
    for (int i = 0; i < n && i < 73 * 177; i += 7) {
      float x = v[i * 3], z = v[i * 3 + 2];
      if (hypotf(x, z + 1) > 19.5f || v[i * 3 + 1] < -2.6f) continue;
      float e = fabsf(art_ground_y(x, z) - v[i * 3 + 1]);
      worst = fmaxf(worst, e);
      checked++;
    }
    /* and inside every grid triangle: at its middle the lookup gives the mean of its corners */
    const uint32_t *ix = g->index->array;
    for (int t = 0; t < 72 * 176 * 2; t += 3) {
      const float *a = v + ix[t * 3] * 3, *b = v + ix[t * 3 + 1] * 3, *c = v + ix[t * 3 + 2] * 3;
      float x = (a[0] + b[0] + c[0]) / 3, y = (a[1] + b[1] + c[1]) / 3, z = (a[2] + b[2] + c[2]) / 3;
      if (hypotf(x, z + 1) > 19.5f || y < -2.6f || hypotf(x, z + 1) < 0.05f) continue;
      worst = fmaxf(worst, fabsf(art_ground_y(x, z) - y));
      checked++;
    }
    printf("ground lookup: %d island vertices and triangle middles, worst %.5f m\n", checked, worst);
    CHECK(checked > 1000 && worst < 0.002f, "art_ground_y misses the island mesh by %.4f m", worst);
  }
  t3_release(g);

  /* nothing floats, nothing is swallowed */
  float worst_gap = -1, worst_bury = 0;
  int floating = 0;
  for (int i = 0; i < np; i++) {
    float bur, gap = gap_of(&props[i], pg[props[i].kind][art_prop_far(&props[i])], 0, &bur);
    worst_gap = fmaxf(worst_gap, gap), worst_bury = fmaxf(worst_bury, bur);
    if (gap > 0.002f || bur > 0.55f) {
      floating++;
      fprintf(stderr, "FAIL %s at (%.2f, %.2f): gap %.3f m, buried %.3f m\n", KIND[props[i].kind], props[i].x, props[i].z, gap, bur);
    }
  }
  printf("grounding: %d plants, rocks and props, worst gap %.4f m (<= 0 is under the ground), deepest foot %.3f m\n", np, worst_gap, worst_bury);
  CHECK(floating == 0, "%d placements float or are swallowed", floating);
  /* controls: a tree on a slope lifted 25 cm floats; a bush sunk 80 cm is swallowed */
  {
    int tree = -1, bush = -1;
    for (int i = 0; i < np && (tree < 0 || bush < 0); i++) {
      if (tree < 0 && props[i].kind == ART_OLIVE) tree = i;
      if (bush < 0 && props[i].kind == ART_SHRUB) bush = i;
    }
    float bur, gap = gap_of(&props[tree], pg[ART_OLIVE][art_prop_far(&props[tree])], 0.25f, &bur);
    CONTROL(gap > 0.002f, "a lifted olive floats");
    gap_of(&props[bush], pg[ART_SHRUB][art_prop_far(&props[bush])], -0.8f, &bur);
    CONTROL(bur > 0.55f, "a sunk bush is swallowed");
  }
  for (int k = 0; k < ART_KINDS; k++)
    for (int f = 0; f < 2; f++) t3_release(pg[k][f]);
  if (fails) {
    fprintf(stderr, "%d failures\n", fails);
    return 1;
  }
  printf("ok\n");
  return 0;
}
