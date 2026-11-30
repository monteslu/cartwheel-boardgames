/* Larchmere: where everything lies. See layout.h. */
#include "layout.h"

#include "boardkit/bk_view.h"

void ly_table_make(ly_table *t, int players) {
  t->players = players;
  float top = -12.2f, bottom = 0.4f;
  float left = -LY_SIDE - LY_BOARD_W, right = LY_SIDE;
  /* clockwise from the top left: left top, right top, right bottom, left bottom (three seats: the left column holds
   * seat 0 alone; two: one a side). Each side's boards share their column (bk_seat_areas): two stacked fill it at
   * four seats' size, a board alone grows into the room the missing one leaves, out toward the screen's edge and as
   * tall as that width allows, kept against the middle column */
  int side_of[BK_MAX_SEATS], nside[2] = { 0, 0 }, at[BK_MAX_SEATS];
  for (int s = 0; s < players && s < BK_MAX_SEATS; s++) {
    side_of[s] = (s == 0 || s == 3) ? 0 : 1;
    t->scale[s] = 1;
  }
  for (int k = 0; k < 2; k++) /* each column top to bottom in seat order */
    for (int s = 0; s < players && s < BK_MAX_SEATS; s++)
      if (side_of[s] == k) at[s] = nside[k]++;
  const float colh = bottom + LY_BOARD_H - top;
  for (int k = 0; k < 2; k++) {
    if (!nside[k]) continue;
    bk_seat_layout L = { .space = { 0, top, LY_SEAT_EDGE - LY_SIDE - 0.2f, colh + 0.001f }, .w = LY_BOARD_W, .h = LY_BOARD_H,
                         .gap = bottom - top - LY_BOARD_H, .arrange = BK_SEATS_COLUMN, .align_x = 0, .align_y = 0.5f };
    bk_seat_area r[BK_MAX_SEATS];
    bk_seat_areas(&L, nside[k], r);
    for (int s = 0; s < players && s < BK_MAX_SEATS; s++) {
      if (side_of[s] != k) continue;
      t->scale[s] = r[at[s]].scale;
      t->board[s] = (ly_point){ k == 0 ? -LY_SIDE - r[at[s]].r.x - r[at[s]].r.w : LY_SIDE + r[at[s]].r.x, r[at[s]].r.y };
    }
  }
  t->min_x = left - 0.4f;
  t->max_x = right + LY_BOARD_W + 0.4f;
  t->min_z = top - 0.3f;
  t->max_z = bottom + LY_BOARD_H + 0.3f;
}

ly_point ly_on_board(const ly_table *t, int seat, float x, float z) {
  return (ly_point){ t->board[seat].x + x * t->scale[seat], t->board[seat].z + z * t->scale[seat] };
}

ly_point ly_space(const ly_table *t, int seat, int space) {
  const lm_space *sp = &lm_map[space];
  return ly_on_board(t, seat, 0.55f + LY_HEX_W * 0.5f + (float)sp->x * LY_HEX_W * 0.5f, LY_PLATE_H + 1.0f + 1.5f * (float)sp->row);
}

ly_point ly_store(const ly_table *t, int seat, int slot) { return ly_on_board(t, seat, 1.5f + 1.85f * (float)slot, 10.75f); }
ly_point ly_cellar(const ly_table *t, int seat, int number0) { return ly_on_board(t, seat, 7.1f + 1.3f * (float)number0, 10.75f); }
ly_point ly_workers(const ly_table *t, int seat) { return ly_on_board(t, seat, 11.3f, 0.78f); }
ly_point ly_silver(const ly_table *t, int seat) { return ly_on_board(t, seat, 13.75f, 0.78f); }
ly_point ly_plate(const ly_table *t, int seat) { return ly_on_board(t, seat, 0.5f, 0.78f); }

ly_point ly_stall(int depot) { return (ly_point){ depot % 2 ? 2.9f : -3.1f, -6.6f + 4.55f * (float)(depot / 2) }; }
ly_point ly_stall_slot(int depot, int slot) {
  ly_point c = ly_stall(depot);
  return (ly_point){ c.x + 0.55f + (slot % 2 ? 0.95f : -0.95f), c.z + (slot / 2 ? 0.86f : -0.86f) };
}
ly_point ly_stall_badge(int depot) { ly_point c = ly_stall(depot); return (ly_point){ c.x - 2.0f, c.z - 0.86f }; }
ly_point ly_quay(int depot) { ly_point c = ly_stall(depot); return (ly_point){ c.x - 2.0f, c.z + 0.9f }; }
ly_point ly_market(int slot) { return (ly_point){ -3.0f + 2.0f * (float)slot, 6.7f }; }
ly_point ly_die(int die) { return (ly_point){ -3.3f + 1.9f * (float)die, 10.25f }; }
ly_point ly_sign(void) { return (ly_point){ 3.4f, 10.0f }; }
ly_point ly_track(void) { return (ly_point){ 0, -11.05f }; }
