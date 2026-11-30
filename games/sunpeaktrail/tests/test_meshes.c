/* Sunpeak Trail's map meshes, headless (no GPU, no window): every route built from models/sunpeaktrail.glb as the game
 * builds it, with its triangles per mesh, its scenery pieces, and the grounding check (no piece stands above the ground
 * under any vertex of its foot). CONTROL that must fail: every piece lifted a little (the test key's lift).
 *
 *   sunpeaktrail_test_meshes <games/sunpeaktrail/assets/models/sunpeaktrail.glb>   (exit 0 when every check holds) */
#include <stdio.h>
#include <stdlib.h>

#include "maps.h"
#include "meshes.h"

static int failed;
static void check(int ok, const char *what) {
  printf("%s %s\n", ok ? "ok  " : "FAIL", what);
  if (!ok) failed++;
}

int main(int argc, char **argv) {
  if (argc < 2) { fprintf(stderr, "usage: sunpeaktrail_test_meshes <sunpeaktrail.glb>\n"); return 2; }
  FILE *f = fopen(argv[1], "rb");
  if (!f) { fprintf(stderr, "cannot open %s\n", argv[1]); return 2; }
  fseek(f, 0, SEEK_END);
  long len = ftell(f);
  fseek(f, 0, SEEK_SET);
  char *data = malloc((size_t)len);
  if (fread(data, 1, (size_t)len, f) != (size_t)len) { fprintf(stderr, "short read\n"); return 2; }
  fclose(f);
  t3_gltf *gl = t3_gltf_parse(data, (size_t)len, NULL, NULL);
  if (!gl) { fprintf(stderr, "not a glTF: %s\n", argv[1]); return 2; }
  sp_maps_build();
  sp_models_use(gl);
  char line[256];
  t3_geometry *pawn = sp_explorer_geometry(0xd9573f);
  snprintf(line, sizeof line, "an explorer: %d triangles", pawn->attributes[T3_ATTR_POSITION]->count / 3);
  check(pawn->attributes[T3_ATTR_POSITION]->count > 300, line);
  /* the explorer wears its seat's colour: the vertices that change with it */
  t3_geometry *blue = sp_explorer_geometry(0x3f7fe0);
  const float *ca = (const float *)pawn->attributes[T3_ATTR_COLOR]->array, *cb = (const float *)blue->attributes[T3_ATTR_COLOR]->array;
  int nv = pawn->attributes[T3_ATTR_POSITION]->count, differ = 0;
  for (int i = 0; i < nv; i++) differ += ca[i * 3] != cb[i * 3] || ca[i * 3 + 2] != cb[i * 3 + 2];
  snprintf(line, sizeof line, "the explorer's colour: %d of %d vertices take the seat's colour", differ, nv);
  check(differ > nv / 4, line);
  t3_release(pawn), t3_release(blue);
  for (int map = 0; map < SP_NMAPS; map++) {
    sp_built b;
    sp_terrain_meshes(&b, map, 0);
    int tris = (b.ground.n + b.water.n + b.props.n + b.glow.n) / 3, bt = 0;
    for (int i = 0; i < SP_MAX_BLOCKS; i++) bt += b.barrier[i].n / 3;
    printf("info route %d (%s): %d triangles (ground %d, water %d, scenery %d, glow %d, barriers %d), %d pieces\n", map,
           sp_map_get(map)->name, tris + bt, b.ground.n / 3, b.water.n / 3, b.props.n / 3, b.glow.n / 3, bt, b.nprops);
    for (int i = 0; i < b.floating && i < SP_FLOAT_LOG; i++)
      printf("     floats: %s at %.2f %.2f %.2f\n", sp_model_name((int)b.float_log[i * 4]), (double)b.float_log[i * 4 + 1],
             (double)b.float_log[i * 4 + 2], (double)b.float_log[i * 4 + 3]);
    snprintf(line, sizeof line, "route %d: nothing floats (%d of %d pieces)", map, b.floating, b.nprops);
    check(b.nprops > 100 && b.floating == 0, line);
    snprintf(line, sizeof line, "route %d: the terrace's sun and the camp fires glow (%d unlit triangles)", map, b.glow.n / 3);
    check(b.glow.n > 0, line);
    sp_built_free(&b);
    sp_terrain_meshes(&b, map, 1);
    snprintf(line, sizeof line, "CONTROL route %d: lifted pieces float (%d of %d)", map, b.floating, b.nprops);
    check(b.floating > b.nprops / 2, line);
    sp_built_free(&b);
  }
  printf("%s\n", failed ? "FAIL sunpeaktrail meshes" : "ok   sunpeaktrail meshes");
  return failed ? 1 : 0;
}
