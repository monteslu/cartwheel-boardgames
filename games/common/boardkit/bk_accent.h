#ifndef BK_ACCENT_H
#define BK_ACCENT_H
#include "bk_view.h"

/* Local, short-lived marks. The game chooses the trigger and position.
 * No random stream, simulation clock, input or camera state is modified. */
typedef enum {
  BK_GLINT,
  BK_PRISM,
  BK_TILE,
  BK_LEAF,
  BK_STONE,
  BK_POLLEN,
  BK_RIPPLE,
  BK_PULSE,
  BK_TIDE,
  BK_EMBER,
  BK_STEAM,
  BK_POWER,
  BK_GRAIN,
  BK_SNOW,
  BK_BOLT,
  BK_SEAL,
  BK_FIZZ,
  BK_MASON,
  BK_PAINT,
  BK_THREAD,
  BK_RAIL,
  BK_SAIL,
  BK_COIN,
  BK_CLASH,
  BK_DISK,
  BK_BEAD,
  BK_SUN
} bk_motif;
void bk_accent(bk_motif kind, cw_vec2 p, float progress, int seed);
void bk_gain(const bk_deltas *ds, bk_motif kind);

typedef struct {
  t3_vec3 at;
  double born;
  bk_motif kind;
  int id;
} bk_mark;
typedef struct {
  int count, serial;
  bk_mark marks[12];
} bk_marks;
void bk_mark_add(bk_marks *m, bk_motif kind, t3_vec3 at);
void bk_marks_draw(bk_marks *m, cw_node camera);
bool bk_accents_enabled(void);
void bk_accent_count(void);
void bk_accent_register(void);
#endif
