/* Smalti: the table layout. See layout.h. */
#include "layout.h"

#include <string.h>

#include "boardkit/bk_view.h"

/* two seats: the trays and the centre pool share a band across the top and the two boards stand side by side under it,
 * each grown to LY_TWO_SCALE (the box keeps the screen's shape, so the camera comes closer than for a row of boards
 * either side of a middle column) */
static void two_seats(ly_table *t, int trays) {
  const float s = LY_TWO_SCALE, gap = 0.8f, bw = LY_BOARD_W * s, bh = LY_BOARD_H * s, band = 6.9f, top = -(band + 0.6f + bh) * 0.5f;
  for (int i = 0; i < 2; i++) {
    t->scale[i] = s;
    t->board[i] = (ly_point){ i ? gap * 0.5f : -gap * 0.5f - bw, top + band + 0.6f };
  }
  /* the trays in rows of up to three on the band's left half, the pool on its right */
  static const int ROWS5[] = { 3, 2 }, ROWS7[] = { 4, 3 }, ROWS9[] = { 5, 4 };
  const int *rows = trays == 5 ? ROWS5 : trays == 7 ? ROWS7 : ROWS9;
  const float step = 2.75f, cx = -bw * 0.5f, cz = top + band * 0.5f;
  int k = 0;
  for (int r = 0; r < 2; r++)
    for (int c = 0; c < rows[r]; c++) t->tray[k++] = (ly_point){ cx + (c - (rows[r] - 1) * 0.5f) * step, cz + (r - 0.5f) * step };
  t->pool_w = 9.0f;
  t->pool_h = band;
  t->pool = (ly_point){ bw * 0.5f, cz };
  t->marker_home = (ly_point){ t->pool.x, cz - 2.9f };
  t->bag = (ly_point){ 0, top - 8.0f };
  t->runner = (ly_point){ 0, cz };
  t->runner_w = 90.0f;
  t->runner_d = band + 0.8f;
  t->min_x = -bw - gap * 0.5f - 0.3f;
  t->max_x = bw + gap * 0.5f + 0.3f;
  t->min_z = top - 0.3f;
  t->max_z = -top + 0.3f;
}

/* three seats: two over two, as four seats stand but every board grown to LY_THREE_SCALE: two boards across the top, the
 * third under the first, and the trays and the pool side by side in the fourth place (under a short runner). The box
 * is as wide as four seats' and a little taller, so the camera stands about where it does for four and the trays and
 * pool keep their size on screen while the boards grow. */
static void three_seats(ly_table *t, int trays) {
  const float s = LY_THREE_SCALE, gap = 0.8f, bw = LY_BOARD_W * s, bh = LY_BOARD_H * s, edge = 16.5f, top = -(2 * bh + gap) * 0.5f;
  for (int i = 0; i < 3; i++) t->scale[i] = s;
  t->board[0] = (ly_point){ -edge, top };
  t->board[1] = (ly_point){ edge - bw, top };
  t->board[2] = (ly_point){ -edge, top + bh + gap };
  /* the trays in three rows (rows of up to three), then the pool, in the room right of the third board */
  static const int ROWS5[] = { 2, 1, 2 }, ROWS7[] = { 2, 3, 2 }, ROWS9[] = { 3, 3, 3 };
  const int *rows = trays == 5 ? ROWS5 : trays == 7 ? ROWS7 : ROWS9;
  const float step = 2.75f, left = -edge + bw + gap, cz = top + bh + gap + bh * 0.5f, cx = left + 0.2f + LY_TRAY_R + step;
  int k = 0;
  for (int r = 0; r < 3; r++)
    for (int c = 0; c < rows[r]; c++) t->tray[k++] = (ly_point){ cx + (c - (rows[r] - 1) * 0.5f) * step, cz + (r - 1) * step };
  t->pool_w = 9.0f;
  t->pool_h = 6.9f;
  t->pool = (ly_point){ edge - t->pool_w * 0.5f, cz };
  t->marker_home = (ly_point){ t->pool.x, cz - 2.9f };
  t->bag = (ly_point){ t->pool.x * 0.5f, top - 8.0f };
  t->runner = (ly_point){ (left - 0.3f + edge + 0.3f) * 0.5f, cz };
  t->runner_w = edge + 0.3f - (left - 0.3f);
  t->runner_d = bh + 0.4f;
  t->min_x = -edge - 0.3f;
  t->max_x = edge + 0.3f;
  t->min_z = top - 0.3f;
  t->max_z = -top + 0.3f;
}

void ly_table_make(ly_table *t, int players, int trays) {
  memset(t, 0, sizeof *t);
  t->players = players;
  t->trays = trays;
  const float side = 4.9f; /* half the middle column's width, boards beyond it */
  /* seats in play order round the table, clockwise: four: left top, right top, right bottom, left bottom; three and
   * two: their own layouts (three_seats, two_seats). Each side's boards share their column (bk_seat_areas) */
  if (players == 2) {
    two_seats(t, trays);
    return;
  }
  if (players == 3) {
    three_seats(t, trays);
    return;
  }
  int side_of[BK_MAX_SEATS], nside[2] = { 0, 0 }, at[BK_MAX_SEATS];
  for (int s = 0; s < players; s++) {
    bool left = players == 2 ? s == 0 : players == 3 ? s != 1 : (s == 0 || s == 3);
    side_of[s] = left ? 0 : 1;
  }
  /* each column top to bottom in seat order (the left column: 0 over 3, or 0 over 2) */
  for (int k = 0; k < 2; k++)
    for (int s = 0; s < players; s++)
      if (side_of[s] == k) at[s] = nside[k]++;
  for (int k = 0; k < 2; k++) {
    if (!nside[k]) continue;
    const float colh = 2 * LY_BOARD_H + 0.6f;
    bk_seat_layout L = { .space = { 0, -colh * 0.5f, LY_SEAT_EDGE - side - 0.3f, colh + 0.001f }, .w = LY_BOARD_W, .h = LY_BOARD_H,
                         .gap = 0.6f, .arrange = BK_SEATS_COLUMN, .align_x = 0, .align_y = 0.5f };
    bk_seat_area a[BK_MAX_SEATS];
    bk_seat_areas(&L, nside[k], a);
    for (int s = 0; s < players; s++) {
      if (side_of[s] != k) continue;
      bk_seat_area *r = &a[at[s]];
      t->scale[s] = r->scale;
      /* the left column mirrors the right: its boards end at the middle column */
      t->board[s] = (ly_point){ k == 0 ? -side - r->r.x - r->r.w : side + r->r.x, r->r.y };
    }
  }
  /* trays: rows of up to three, centred, at the top of the middle column */
  static const int ROWS5[] = { 3, 2 }, ROWS7[] = { 2, 3, 2 }, ROWS9[] = { 3, 3, 3 };
  const int *rows = trays == 5 ? ROWS5 : trays == 7 ? ROWS7 : ROWS9;
  int nrows = trays == 5 ? 2 : 3;
  const float step = 2.75f;
  float z0 = -7.1f + (3 - nrows) * step * 0.5f;
  int k = 0;
  for (int r = 0; r < nrows; r++)
    for (int c = 0; c < rows[r]; c++) t->tray[k++] = (ly_point){ (c - (rows[r] - 1) * 0.5f) * step, z0 + r * step };
  t->pool = (ly_point){ 0, 3.85f };
  t->pool_w = 9.0f;
  t->pool_h = 6.9f;
  t->marker_home = (ly_point){ 0, 0.95f };
  t->bag = (ly_point){ 0, -14.0f };
  t->runner = (ly_point){ 0, 0 };
  t->runner_w = 10.2f;
  t->runner_d = 60.0f;
  t->min_x = -side - LY_BOARD_W - 0.3f;
  t->max_x = side + LY_BOARD_W + 0.3f;
  t->min_z = -LY_BOARD_H - 0.6f;
  t->max_z = LY_BOARD_H + 0.6f;
}

static ly_point on_board(const ly_table *t, int seat, float x, float z) {
  return (ly_point){ t->board[seat].x + x * t->scale[seat], t->board[seat].z + z * t->scale[seat] };
}

ly_point ly_line_cell(const ly_table *t, int seat, int row, int k) {
  return on_board(t, seat, LY_MARGIN + 4 - k + 0.5f, LY_MARGIN + row + 0.5f);
}
ly_point ly_wall_cell(const ly_table *t, int seat, int row, int col) {
  return on_board(t, seat, LY_MARGIN + 5 + LY_GAP + col + 0.5f, LY_MARGIN + row + 0.5f);
}
ly_point ly_floor_cell(const ly_table *t, int seat, int i) {
  return on_board(t, seat, LY_MARGIN + i * LY_STRIP_STEP + 0.5f, LY_STRIP_Y + 0.5f);
}
ly_point ly_line_centre(const ly_table *t, int seat, int row) {
  return on_board(t, seat, LY_MARGIN + 5 - (row + 1) * 0.5f, LY_MARGIN + row + 0.5f);
}
ly_point ly_floor_centre(const ly_table *t, int seat) {
  return on_board(t, seat, LY_MARGIN + 3 * LY_STRIP_STEP + 0.5f, LY_STRIP_Y + 0.5f);
}
ly_point ly_tray_slot(const ly_table *t, int tray, int i) {
  ly_point c = t->tray[tray];
  float d = 0.46f;
  return (ly_point){ c.x + ((i & 1) ? d : -d), c.z + ((i & 2) ? d : -d) };
}
ly_point ly_pool_slot(const ly_table *t, int colour, int i, int *layer) {
  if (layer) *layer = i / LY_POOL_SLOTS;
  int k = i % LY_POOL_SLOTS;
  return (ly_point){ t->pool.x + (k - (LY_POOL_SLOTS - 1) * 0.5f) * 1.0f + (i / LY_POOL_SLOTS) * 0.12f,
                     t->pool.z - 1.8f + colour * 1.12f };
}
ly_point ly_plate(const ly_table *t, int seat) { return on_board(t, seat, LY_MARGIN + 1.6f, LY_MARGIN + 0.85f); }
