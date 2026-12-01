/* Vinewright: the table's layout. See layout.h. */
#include "layout.h"

static ly_point P(float x, float z) { return (ly_point){ x, z }; }

void ly_table_make(ly_table *t, int players) {
  t->players = players;
  float top = -LY_BOARD_H * 0.5f;
  for (int i = 0; i < BK_MAX_SEATS; i++) t->sc[i] = 1.0f;
  if (players <= 2) { /* the room two more estates would take goes to these two */
    float s = 1.3f;
    t->sc[0] = t->sc[1] = s;
    t->est[0] = P(-LY_SIDE - LY_EST_W * s, -LY_EST_H * s * 0.5f);
    t->est[1] = P(LY_SIDE, -LY_EST_H * s * 0.5f);
  } else if (players == 3) { /* the left side holds one estate, larger */
    float s = 1.3f;
    t->sc[0] = s;
    t->est[0] = P(-LY_SIDE - LY_EST_W * s, -LY_EST_H * s * 0.5f);
    t->est[1] = P(LY_SIDE, top);
    t->est[2] = P(LY_SIDE, top + LY_EST_H + 0.6f);
  } else {
    t->est[0] = P(-LY_SIDE - LY_EST_W, top);
    t->est[1] = P(LY_SIDE, top);
    t->est[2] = P(LY_SIDE, top + LY_EST_H + 0.6f);
    t->est[3] = P(-LY_SIDE - LY_EST_W, top + LY_EST_H + 0.6f);
  }
  t->min_x = 1e9f, t->max_x = -1e9f;
  for (int i = 0; i < (players < 2 ? 2 : players); i++) {
    if (t->est[i].x < t->min_x) t->min_x = t->est[i].x;
    if (t->est[i].x + LY_EST_W * t->sc[i] > t->max_x) t->max_x = t->est[i].x + LY_EST_W * t->sc[i];
  }
  t->min_z = top;
  t->max_z = -top;
}

float ly_est_scale(const ly_table *t, int seat) { return t->sc[seat]; }
ly_point ly_on_est(const ly_table *t, int seat, float x, float z) { float s = t->sc[seat]; return P(t->est[seat].x + x * s, t->est[seat].z + z * s); }

ly_point ly_dawn(int row) { return P(-9.3f + 3.1f * (float)row, -12.5f); }

static float col_centre(int action) { return action < VW_SUMMER_ACTIONS ? -5.6f : 5.6f; }
static float row_z(int action) { int r = action < VW_SUMMER_ACTIONS ? action : action - VW_SUMMER_ACTIONS; return -8.6f + LY_ROW_H * (float)r; }

ly_point ly_plaque(int a) { return P(col_centre(a) - 2.65f, row_z(a)); }
ly_point ly_spot(int a, int place) { return P(col_centre(a) + 0.75f + 1.55f * (float)place, row_z(a)); }

ly_point ly_board_px(ly_point p, float w, float h) { return P(w * (0.5f + p.x / LY_BOARD_W), h * (0.5f + (p.z - LY_BOARD_CARD_Z) / LY_BOARD_CARD_D)); }
float ly_board_px_per_unit(float h) { return h / LY_BOARD_CARD_D; }

ly_point ly_deck(int d) {
  static const float X[VW_DECKS] = { -8.9f, -6.1f, 6.1f, 8.9f };
  return P(X[d], 11.6f);
}
ly_point ly_pass(void) { return P(0, 11.8f); }

ly_point ly_tray(int i, int n) {
  int per = n <= 4 ? n : n <= 12 ? 4 : 6;
  int rows = (n + per - 1) / per, r = i / per, c = i % per;
  int inrow = r == rows - 1 ? n - r * per : per;
  float sp = per == 6 ? 3.2f : 4.2f;
  return P(((float)c - (float)(inrow - 1) * 0.5f) * sp, -1.0f + ((float)r - (float)(rows - 1) * 0.5f) * 3.0f);
}

ly_point ly_field(const ly_table *t, int seat, int f) { return ly_on_est(t, seat, 0.35f + LY_FIELD_W * 0.5f + (float)f * (LY_FIELD_W + 0.3f), 0.35f + LY_FIELD_H * 0.5f); }

ly_point ly_vine(const ly_table *t, int seat, int f, int i, int n) {
  ly_point c = ly_field(t, seat, f);
  float s = t->sc[seat];
  int rows = n <= 2 ? 1 : (n + 1) / 2, r = i / 2;
  float row_h = 3.8f / (float)rows;
  bool alone = n % 2 == 1 && i == n - 1; /* an odd last vine stands in the middle of its row */
  return P(c.x + s * (alone ? 0.0f : i % 2 ? 1.1f : -1.1f), c.z + s * (-1.5f + row_h * ((float)r + 0.5f)));
}

ly_point ly_grape(const ly_table *t, int seat, int colour, int i) { return ly_on_est(t, seat, 15.55f + 1.0f * (float)i, 0.85f + 1.05f * (float)colour); }
ly_point ly_wine(const ly_table *t, int seat, int kind, int i) { return ly_on_est(t, seat, 15.55f + 1.0f * (float)i, 2.95f + 0.82f * (float)kind); }
ly_point ly_struct(const ly_table *t, int seat, int st) { return ly_on_est(t, seat, 1.4f + 2.6f * (float)st, 6.75f); }
ly_point ly_worker(const ly_table *t, int seat, int i) { return ly_on_est(t, seat, i < 5 ? 0.8f + 1.0f * (float)i : 5.9f, 8.55f); }
ly_point ly_coins(const ly_table *t, int seat) { return ly_on_est(t, seat, 7.55f, 8.55f); }

float ly_card_scale(int n) { return n > 8 ? 0.7f : 1.0f; }

ly_point ly_card(const ly_table *t, int seat, int i, int n) {
  /* up to eight cards in a row; more in two rows of smaller cards */
  float sc = ly_card_scale(n), w = LY_CARD_W * sc;
  int per = n > 8 ? (n + 1) / 2 : n, row = n > 8 ? i / per : 0, col = n > 8 ? i % per : i;
  float span = LY_EST_W - 1.2f, step = w + 0.12f;
  if (per > 1 && step * (float)(per - 1) > span - w) step = (span - w) / (float)(per - 1);
  float z = n > 8 ? 10.6f + (float)row * (LY_CARD_H * sc + 0.15f) : 11.75f;
  return ly_on_est(t, seat, 0.6f + w * 0.5f + step * (float)col, z);
}

ly_point ly_plate(const ly_table *t, int seat) { return ly_on_est(t, seat, 9.0f, 8.0f); }
