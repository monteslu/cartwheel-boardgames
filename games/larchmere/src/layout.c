/* Larchmere: where everything lies. See layout.h. */
#include "layout.h"

void ly_table_make(ly_table *t, int players) {
  t->players = players;
  float top = -12.2f, bottom = 0.4f, mid = -LY_BOARD_H * 0.5f;
  float left = -LY_SIDE - LY_BOARD_W, right = LY_SIDE;
  /* clockwise from the top left: left top, right top, right bottom, left bottom */
  if (players == 2) {
    t->board[0] = (ly_point){ left, mid };
    t->board[1] = (ly_point){ right, mid };
  } else {
    t->board[0] = (ly_point){ left, top };
    t->board[1] = (ly_point){ right, top };
    t->board[2] = (ly_point){ right, bottom };
    t->board[3] = (ly_point){ left, bottom };
  }
  t->min_x = left - 0.4f;
  t->max_x = right + LY_BOARD_W + 0.4f;
  t->min_z = top - 0.3f;
  t->max_z = bottom + LY_BOARD_H + 0.3f;
}

ly_point ly_on_board(const ly_table *t, int seat, float x, float z) { return (ly_point){ t->board[seat].x + x, t->board[seat].z + z }; }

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
