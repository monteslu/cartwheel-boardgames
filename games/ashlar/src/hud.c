/* Ashlar HUD and painted faces (view_internal.h): card faces (icons and big numbers only: the words go in the band at
 * the foot), plaques, the seat panels, the age bar with the pick order, the band at the foot (what the card under the
 * cursor does and costs, the prompt, the last event), the battles after an age, the how-to-play card and the results.
 * Plain words for players; prompts name actions, never buttons. */
#include "boardkit/bk_accent.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "boardkit/bk_rules.h"
#include "boardkit/bk_card.h"
#include "cartwheel/debug.h"
#include "cartwheel/prompt.h"
#include "cartwheel/ui.h"
#include "geom.h"
#include "icons.h"
#include "view_internal.h"

static const char *const ROMAN[4] = { "", "I", "II", "III" };

/* ── card faces ──────────────────────────────────────────────────────── */
static int count_bits(unsigned m) {
  int n = 0;
  for (; m; m &= m - 1) n++;
  return n;
}

static void slash(cw_vec2 c, float s, cw_color col) { cw_r2d_line(cw_v2(c.x + s * 0.12f, c.y - s * 0.3f), cw_v2(c.x - s * 0.12f, c.y + s * 0.3f), s * 0.07f, col); }

/* A card face: the top band (what shows in a city column, where each card covers the one before up to its band) holds
 * the effect as ONE big icon and number where it can (two or three at most): three shields are a shield and 3, a trade
 * post an arrow, the kind of goods and its price; the full rule is in the card's tooltip and the band at the foot of
 * the screen. The body holds the cost, big; the foot a chain mark when an earlier card makes it free, and an arrow
 * when it makes a later one free. */
enum { IT_ICON, IT_NUM, IT_SLASH, IT_CHIP, IT_BOTH, IT_GRID };
typedef struct item { uint8_t type, id, n; } item;
#define AS_ITEMS 8

static int effect_items(int card, item *it) {
  const as_card *c = &AS_CARDS[card];
  const as_parsed *pc = as_card_parsed(card);
  int n = 0;
  if (pc->prod_mask) {
    int goods = count_bits(pc->prod_mask);
    if (goods == 1) {
      int g = AS_IC_RES0 + __builtin_ctz(pc->prod_mask);
      it[n++] = pc->prod_n > 1 ? (item){ IT_NUM, (uint8_t)g, pc->prod_n } : (item){ IT_ICON, (uint8_t)g, 0 };
    } else if (goods == 2)
      for (int r = 0; r < AS_RES; r++) {
        if (!(pc->prod_mask >> r & 1)) continue;
        if (n) it[n++] = (item){ IT_SLASH, 0, 0 };
        it[n++] = (item){ IT_ICON, (uint8_t)(AS_IC_RES0 + r), 0 };
      }
    else it[n++] = (item){ IT_GRID, pc->prod_mask, 0 }; /* one of three or four goods: the goods in a square */
    return n;
  }
  if (c->kind == AS_K_CIVIC) { it[n++] = (item){ IT_NUM, AS_IC_VP, c->vp }; return n; }
  if (c->kind == AS_K_MIL) { it[n++] = (item){ IT_NUM, AS_IC_SHIELD, c->shields }; return n; }
  if (c->kind == AS_K_SCI) { it[n++] = (item){ IT_ICON, (uint8_t)(AS_IC_SYM0 + c->sym - 1), 0 }; return n; }
  if (c->sym_wild) { it[n++] = (item){ IT_ICON, AS_IC_WILD, 0 }; return n; }
  if (c->trade) { /* which way, which goods, the price */
    bool craft = c->trade & AS_TR_CRAFT;
    if (craft) it[n++] = (item){ IT_BOTH, 0, 0 };
    else it[n++] = (item){ IT_ICON, (c->trade & AS_TR_RAW_L) ? AS_IC_ARROW_L : AS_IC_ARROW_R, 0 };
    it[n++] = (item){ IT_CHIP, craft ? AS_K_CRAFT : AS_K_RAW, 0 };
    it[n++] = (item){ IT_NUM, AS_IC_COIN, 1 };
    return n;
  }
  if (c->per_what) { /* the reward, then what it counts (and whose: both ways when the neighbours' count) */
    if (c->per_vp) it[n++] = (item){ IT_NUM, AS_IC_VP, c->per_vp };
    if (c->per_coin) it[n++] = (item){ IT_NUM, AS_IC_COIN, c->per_coin };
    it[n++] = (item){ IT_SLASH, 1, 0 };
    if (c->per_what & AS_W_STAGES) it[n++] = (item){ IT_ICON, AS_IC_STAGE, 0 };
    else if (c->per_what & AS_W_DEFEATS) it[n++] = (item){ IT_ICON, AS_IC_DEFEAT, 0 };
    else
      for (int k = 0; k < AS_KINDS; k++)
        if (c->per_what >> k & 1) it[n++] = (item){ IT_CHIP, (uint8_t)k, 0 };
    if (c->per_scope & AS_SCOPE_NEIGH) it[n++] = (item){ IT_BOTH, 0, 0 };
    return n;
  }
  if (c->coins) it[n++] = (item){ IT_NUM, AS_IC_COIN, c->coins };
  return n;
}

static float item_w(const item *t, float s) {
  switch (t->type) {
  case IT_SLASH: return s * (t->id == 1 ? 0.28f : 0.42f);
  case IT_CHIP: return s * 0.72f;
  case IT_BOTH: return s * 0.62f;
  case IT_ICON: return (t->id == AS_IC_ARROW_L || t->id == AS_IC_ARROW_R) ? s * 0.62f : s * 1.02f;
  case IT_GRID: return s * 1.1f;
  default: return (t->id == AS_IC_COIN || t->id == AS_IC_VP) ? s * 1.06f : s * 1.62f; /* an icon with its number beside */
  }
}

/* the effect along the band: as big as the band allows, shrunk to fit its width */
static void paint_effect(int card, float x0, float x1, float cy, float size) {
  item it[AS_ITEMS];
  int n = effect_items(card, it);
  float total = 0;
  for (int i = 0; i < n; i++) total += item_w(&it[i], size);
  float s = size * (total > x1 - x0 ? (x1 - x0) / total : 1.0f);
  total = 0;
  for (int i = 0; i < n; i++) total += item_w(&it[i], s);
  float x = (x0 + x1 - total) * 0.5f;
  cw_color ink = as_rgb(0x1f1712, 1);
  for (int i = 0; i < n; i++) {
    float w = item_w(&it[i], s);
    cw_vec2 c = cw_v2(x + w * 0.5f, cy);
    switch (it[i].type) {
    case IT_ICON: as_icon(it[i].id, c, s * 0.96f, 1); break;
    case IT_NUM:
      if (it[i].id == AS_IC_COIN || it[i].id == AS_IC_VP) as_icon_num(it[i].id, it[i].n, c, s, 1);
      else as_icon_num(it[i].id, it[i].n, cw_v2(x + s * 0.5f, cy), s * 0.96f, 1);
      break;
    case IT_CHIP: as_kind_chip(it[i].id, c, s * 0.96f, 1); break;
    case IT_BOTH: /* both neighbours: an arrow each way, one over the other */
      as_icon(AS_IC_ARROW_L, cw_v2(c.x, cy - s * 0.24f), s * 0.6f, 1);
      as_icon(AS_IC_ARROW_R, cw_v2(c.x, cy + s * 0.24f), s * 0.6f, 1);
      break;
    case IT_GRID: { /* one of these goods a turn: up to four in a square */
      int k = 0, m = count_bits(it[i].id);
      for (int r = 0; r < AS_RES; r++) {
        if (!(it[i].id >> r & 1)) continue;
        int row = k / 2, col = k % 2;
        float gx = c.x + (col - 0.5f) * s * 0.52f + (m == 3 && row == 1 ? s * 0.26f : 0), gy = cy + (row - 0.5f) * s * 0.5f;
        as_icon(AS_IC_RES0 + r, cw_v2(gx, gy), s * 0.48f, 1);
        k++;
      }
      break;
    }
    default:
      if (it[i].id == 1) cw_r2d_circle(c, s * 0.08f, 12, ink); /* "for each": a dot between the reward and the count */
      else slash(c, s, ink);
    }
    x += w;
  }
}

/* the cost, big, in the body: a row (or two) of goods, each with its count, and the coin */
static void paint_cost(int card, float w, float y0, float y1) {
  const as_parsed *pc = as_card_parsed(card);
  int groups = 0;
  for (int r = 0; r < AS_RES; r++) groups += pc->cost[r] > 0;
  groups += pc->coin_cost > 0;
  if (!groups) return;
  int rows = groups > 3 ? 2 : 1, per = (groups + rows - 1) / rows;
  float s = fminf(w * 0.86f / ((float)per * 1.45f), (y1 - y0) / ((float)rows * 1.15f));
  int i = 0;
  for (int r = 0; r <= AS_RES; r++) {
    int cnt = r < AS_RES ? pc->cost[r] : pc->coin_cost;
    if (!cnt) continue;
    int row = i / per, col = i % per, in_row = row == rows - 1 ? groups - per * (rows - 1) : per;
    float cx = w * 0.5f + ((float)col - (float)(in_row - 1) * 0.5f) * s * 1.45f, cy = y0 + (y1 - y0) * ((float)row + 0.5f) / (float)rows;
    if (r == AS_RES) as_icon_num(AS_IC_COIN, cnt, cw_v2(cx, cy), s, 1);
    else {
      as_icon(AS_IC_RES0 + r, cw_v2(cx - (cnt > 1 ? s * 0.2f : 0), cy), s, 1);
      if (cnt > 1) {
        char b[4];
        snprintf(b, sizeof b, "%d", cnt);
        as_text(cx + s * 0.5f, cy - s * 0.46f, s * 0.8f, cw_rgba(0.12f, 0.08f, 0.05f, 1), b, 1, s * 0.03f);
      }
    }
    i++;
  }
}

static bool leads_on(int card) {
  for (int c = 1; c < AS_CARD_TYPES; c++)
    if (AS_CARDS[c].from[0] == card || AS_CARDS[c].from[1] == card) return true;
  return false;
}

static void paint_card(int card, float w, float h) {
  const as_card *c = &AS_CARDS[card];
  cw_r2d_rect(cw_rect_make(0, 0, w, h), as_rgb(0x2a2018, 1));
  float m = w * 0.03f;
  cw_r2d_round_rect(cw_rect_make(m, m, w - 2 * m, h - 2 * m), w * 0.05f, 6, as_rgb(0xf3ead6, 1));
  /* the band: the kind's colour, the effect on a pale inset as big as the band allows (it is all a city column shows
   * of a card: LY_STRIP of its depth) */
  float band = h * 0.46f;
  cw_r2d_round_rect(cw_rect_make(m, m, w - 2 * m, band), w * 0.05f, 6, as_rgb(AS_KIND_RGB[c->kind], 1));
  cw_r2d_rect(cw_rect_make(m, band * 0.5f, w - 2 * m, band * 0.5f + m), as_rgb(AS_KIND_RGB[c->kind], 1));
  cw_r2d_round_rect(cw_rect_make(w * 0.05f, band * 0.08f, w * 0.9f, band * 0.88f), w * 0.05f, 6, as_rgb(0xfbf5e6, 1));
  paint_effect(card, w * 0.06f, w * 0.94f, band * 0.52f, band * 0.86f); /* as big as the inset holds */
  /* the body: the cost (empty: free) */
  float y0 = band + h * 0.05f, y1 = h * 0.83f;
  const as_parsed *pc = as_card_parsed(card);
  bool free = pc->coin_cost == 0;
  for (int r = 0; r < AS_RES; r++) free &= pc->cost[r] == 0;
  if (free) as_kind_chip(c->kind, cw_v2(w * 0.5f, (y0 + y1) * 0.5f), (y1 - y0) * 0.5f, 0.18f);
  else paint_cost(card, w, y0, y1);
  float fy = h * 0.9f;
  if (c->from[0]) {
    as_icon(AS_IC_CHAIN, cw_v2(w * 0.2f, fy), h * 0.1f, 1);
    as_kind_chip(AS_CARDS[c->from[0]].kind, cw_v2(w * 0.36f, fy), h * 0.09f, 1);
  }
  if (leads_on(card)) {
    as_icon(AS_IC_ARROW_R, cw_v2(w * 0.68f, fy), h * 0.07f, 1);
    as_icon(AS_IC_CHAIN, cw_v2(w * 0.82f, fy), h * 0.1f, 0.6f);
  }
}

static void paint_back(int age, float w, float h) {
  static const uint32_t COL[4] = { 0x5a3a1e, 0x6a3f1c, 0x2e3f6a, 0x4a2a5a };
  cw_r2d_rect(cw_rect_make(0, 0, w, h), as_rgb(COL[age & 3], 1));
  cw_r2d_round_rect_lines(cw_rect_make(w * 0.08f, w * 0.08f, w * 0.84f, h - w * 0.16f), w * 0.04f, w * 0.03f, 6, as_rgb(0xd8b870, 1));
  as_icon(AS_IC_STAGE, cw_v2(w * 0.5f, h * 0.42f), w * 0.5f, 0.9f);
  as_text(w * 0.5f, h * 0.62f, h * 0.16f, as_rgb(0xf0dca0, 1), ROMAN[age & 3], 1, 0);
}

static const char *const PLAQUE_WORDS[3] = { "Build", "Raise stage", "Sell for 3" };
static void paint_plaque(int k, bool lit, float w, float h) {
  cw_r2d_rect(cw_rect_make(0, 0, w, h), lit ? as_rgb(0x3b2617, 1) : as_rgb(0x34302c, 1));
  cw_r2d_round_rect_lines(cw_rect_make(h * 0.07f, h * 0.07f, w - h * 0.14f, h * 0.86f), h * 0.08f, h * 0.04f, 6,
                          lit ? as_rgb(0xd9b25a, 1) : as_rgb(0x6a645c, 1));
  float a = lit ? 1.0f : 0.35f;
  cw_vec2 ic = cw_v2(h * 0.62f, h * 0.5f);
  if (k == 0) as_kind_chip(AS_K_CIVIC, ic, h * 0.62f, a);
  else if (k == 1) as_icon(AS_IC_STAGE, ic, h * 0.62f, a);
  else as_icon_num(AS_IC_COIN, 3, ic, h * 0.62f, a);
  float size = h * 0.4f, room = w - h * 1.25f, tw = as_measure(size, PLAQUE_WORDS[k]);
  if (tw > room) size *= room / tw;
  as_text(h * 1.05f + room * 0.5f, h * 0.5f - size * 0.62f, size, lit ? as_rgb(0xf6e6b8, 1) : as_rgb(0x8a847c, 1), PLAQUE_WORDS[k], 1, 0);
}

void as_paint_face(int face, cw_vec2 px) {
  as_text_ground(0, NULL, 0); /* a card face keeps its own colours */
  bool dark_ground = face >= AS_FACE_PLAQUE && face < AS_FACE_BACK;
  as_rim was = dark_ground ? as_icon_rim(0xf2e6c8, 0.07f) : face >= AS_FACE_BACK ? as_icon_rim(0, 0) : as_icon_rim(0x1f1712, 0.06f);
  if (face >= AS_FACE_BACK) paint_back(face - AS_FACE_BACK, px.x, px.y);
  else if (face >= AS_FACE_PLAQUE_DIM) paint_plaque(face - AS_FACE_PLAQUE_DIM, false, px.x, px.y);
  else if (face >= AS_FACE_PLAQUE) paint_plaque(face - AS_FACE_PLAQUE, true, px.x, px.y);
  else if (face > 0 && face < AS_CARD_TYPES) paint_card(face, px.x, px.y);
  as_icon_rim(was.rgb, was.width);
}

/* ── words ───────────────────────────────────────────────────────────── */
static void goods_list(unsigned mask, const char *join, char *buf, size_t cap) {
  buf[0] = 0;
  int n = count_bits(mask), i = 0;
  for (int r = 0; r < AS_RES; r++)
    if (mask >> r & 1) {
      size_t l = strlen(buf);
      snprintf(buf + l, cap - l, "%s%s", i == 0 ? "" : i == n - 1 ? join : ", ", AS_RES_NAMES[r]);
      i++;
    }
}

static const char *what_words(unsigned what) {
  if (what & AS_W_STAGES) return "wonder stage";
  if (what & AS_W_DEFEATS) return "defeat";
  if (what == (AS_W_KIND(AS_K_RAW) | AS_W_KIND(AS_K_CRAFT) | AS_W_KIND(AS_K_GUILD))) return "raw goods, crafted goods and society card";
  static const char *const K[AS_KINDS] = { "raw goods card", "crafted goods card", "civic card", "trade card", "army card", "learning card", "society card" };
  for (int k = 0; k < AS_KINDS; k++)
    if (what == AS_W_KIND(k)) return K[k];
  return "card";
}
static const char *scope_words(int scope) {
  return scope == AS_SCOPE_SELF ? "in your city" : scope == AS_SCOPE_NEIGH ? "in your two neighbours' cities" : "in your city and your neighbours'";
}

void as_card_words(int card, char *buf, size_t cap) {
  const as_card *c = &AS_CARDS[card];
  const as_parsed *pc = as_card_parsed(card);
  char g[96];
  if (pc->prod_mask) {
    goods_list(pc->prod_mask, " or ", g, sizeof g);
    if (count_bits(pc->prod_mask) == 1) snprintf(buf, cap, "Makes %d %s every turn.%s", pc->prod_n, g, c->kind == AS_K_TRADE ? "" : " Neighbours may buy it.");
    else snprintf(buf, cap, "Makes 1 %s every turn.%s", g, c->kind == AS_K_TRADE ? " Only for you: neighbours cannot buy it." : " Neighbours may buy it.");
  } else if (c->kind == AS_K_CIVIC) snprintf(buf, cap, "Worth %d points.", c->vp);
  else if (c->kind == AS_K_MIL) snprintf(buf, cap, "%d shield%s for the battles with your neighbours at the end of each age.", c->shields, c->shields == 1 ? "" : "s");
  else if (c->kind == AS_K_SCI) snprintf(buf, cap, "A %s symbol for learning: each symbol's count squared, plus 7 for a full set.", AS_SYM_NAMES[c->sym - 1]);
  else if (c->sym_wild) snprintf(buf, cap, "Counts as any one learning symbol at the end, the one that scores most.");
  else if (c->trade & AS_TR_CRAFT) snprintf(buf, cap, "Buy Glass, Linen and Parchment from both neighbours for 1 coin.");
  else if (c->trade) snprintf(buf, cap, "Buy Timber, Stone, Clay and Ore from your %s neighbour for 1 coin.", (c->trade & AS_TR_RAW_L) ? "left" : "right");
  else if (c->per_what) {
    char a[96] = "", b[96] = "";
    if (c->per_coin) snprintf(a, sizeof a, "Take %d coin%s now", c->per_coin, c->per_coin == 1 ? "" : "s");
    if (c->per_vp) snprintf(b, sizeof b, "%s%d point%s at the end", c->per_coin ? "; " : "", c->per_vp, c->per_vp == 1 ? "" : "s");
    snprintf(buf, cap, "%s%s for each %s %s.", a, b, what_words(c->per_what), scope_words(c->per_scope));
  } else if (c->coins) snprintf(buf, cap, "Take %d coins now.", c->coins);
  else buf[0] = 0;
}

static const char *civ_name(const as_state *s, int p) { return s->p[p].civ >= 0 ? AS_CIV[s->p[p].civ].name : AS_SEAT_NAMES[p]; }
const char *as_civ_name(const as_state *s, int p) { return civ_name(s, p); }

void as_event_words(const as_state *s, char *buf, size_t cap) {
  int p = s->last_seat;
  const char *who = civ_name(s, p);
  char pay[128] = "";
  if (s->last_pay_l > 0 && s->last_pay_r > 0)
    snprintf(pay, sizeof pay, ", paying %s %d and %s %d", civ_name(s, as_left(s, p)), s->last_pay_l, civ_name(s, as_right(s, p)), s->last_pay_r);
  else if (s->last_pay_l > 0) snprintf(pay, sizeof pay, ", paying %s %d coin%s", civ_name(s, as_left(s, p)), s->last_pay_l, s->last_pay_l == 1 ? "" : "s");
  else if (s->last_pay_r > 0) snprintf(pay, sizeof pay, ", paying %s %d coin%s", civ_name(s, as_right(s, p)), s->last_pay_r, s->last_pay_r == 1 ? "" : "s");
  const char *name = AS_CARDS[s->last_card].name;
  switch (s->last_kind) {
  case AS_MV_BUILD:
    snprintf(buf, cap, "%s builds %s%s%s%s", who, name, s->last_free ? " free by its chain" : "", pay, s->last_gain > 0 ? " and takes coins" : "");
    break;
  case AS_MV_STAGE: snprintf(buf, cap, "%s raises stage %d of %s%s", who, s->last_stage + 1, AS_CIV[s->p[p].civ].wonder, pay); break;
  case AS_MV_SELL: snprintf(buf, cap, "%s sells %s for 3 coins", who, name); break;
  default: buf[0] = 0; break;
  }
}

/* how the seat to move would pay for a build or a stage, in words */
static void pay_words(const as_state *s, int p, const as_pay *pay, bool ok, bool free_chain, int chain_from, char *buf, size_t cap) {
  if (free_chain) { snprintf(buf, cap, "Free: you hold %s", AS_CARDS[chain_from].name); return; }
  if (!ok) { snprintf(buf, cap, "You cannot pay for it now"); return; }
  int coins = pay->to_l + pay->to_r + pay->coins;
  if (coins == 0) { snprintf(buf, cap, "You make every good it needs"); return; }
  char b[160] = "";
  if (pay->to_l) snprintf(b + strlen(b), sizeof b - strlen(b), "%d to %s", pay->to_l, civ_name(s, as_left(s, p)));
  if (pay->to_r) snprintf(b + strlen(b), sizeof b - strlen(b), "%s%d to %s", b[0] ? ", " : "", pay->to_r, civ_name(s, as_right(s, p)));
  if (pay->coins) snprintf(b + strlen(b), sizeof b - strlen(b), "%s%d to the bank", b[0] ? ", " : "", pay->coins);
  snprintf(buf, cap, "Costs %d coin%s: %s", coins, coins == 1 ? "" : "s", b);
}

static int chain_source_held(const as_state *s, int p, int card) {
  for (int k = 0; k < 2; k++)
    if (AS_CARDS[card].from[k] && as_has(s, p, AS_CARDS[card].from[k])) return AS_CARDS[card].from[k];
  return 0;
}

/* what building a card would cost the seat to move, in words (the foot and the tooltips say the same) */
void as_build_words(const as_state *s, int p, int card, char *buf, size_t cap) {
  as_pay pay;
  bool fr, for_n = as_neutral_turn(s) && p == s->cur;
  bool ok = as_can_build(s, p, card, &pay, &fr);
  if (as_has(s, p, card))
    snprintf(buf, cap, "Build: %s already %s one. Raise %s wonder with it or sell it", for_n ? "the neutral city" : "you", for_n ? "has" : "have", for_n ? "its" : "your");
  else {
    char b[160];
    pay_words(s, p, &pay, ok, fr, chain_source_held(s, p, card), b, sizeof b);
    snprintf(buf, cap, "Build: %s", b);
  }
}
/* what the next stage gives and costs */
void as_stage_gain(const as_stage *sg, char *buf, size_t cap) {
  if (sg->vp) snprintf(buf, cap, "%d points", sg->vp);
  else if (sg->shields) snprintf(buf, cap, "%d shields", sg->shields);
  else if (sg->coins) snprintf(buf, cap, "%d coins", sg->coins);
  else if (sg->power == AS_P_ANY_RAW) snprintf(buf, cap, "any raw good each turn");
  else if (sg->power == AS_P_SYM_WILD) snprintf(buf, cap, "a learning symbol of your choice");
  else if (sg->power == AS_P_TRADE_RAW) snprintf(buf, cap, "raw goods from both neighbours for 1 coin");
  else snprintf(buf, cap, "crafted goods from both neighbours for 1 coin");
}
void as_sell_words(const as_state *s, char *buf, size_t cap) {
  snprintf(buf, cap, as_neutral_turn(s) ? "Sell: it can do nothing else with this card; it goes to the discard pile, the neutral city takes 3 coins"
                                        : "Sell: the card goes to the discard pile, you take 3 coins");
}
void as_stage_words(const as_state *s, int p, char *buf, size_t cap) {
  const as_player *pl = &s->p[p];
  buf[0] = 0;
  if (pl->stages >= 3 || pl->civ < 0) return;
  as_pay pay;
  bool ok = as_can_stage(s, p, &pay);
  char b[160], gain[80];
  pay_words(s, p, &pay, ok, false, 0, b, sizeof b);
  as_stage_gain(&AS_CIV[pl->civ].stage[pl->stages], gain, sizeof gain);
  snprintf(buf, cap, "Stage %d gives %s. %s", pl->stages + 1, gain, b);
}

/* ── seat panels ─────────────────────────────────────────────────────── */
static cw_rect PART[AS_MAX_P][AS_PARTS]; /* where each part of a panel was drawn (the tooltips) */
cw_rect as_hud_part(int seat, int part) { return PART[seat][part]; }
cw_rect as_hud_age_rect(int which) {
  cw_vec2 sz = cw_r2d_canvas_size();
  float w = sz.x * 0.34f, h = sz.y * 0.098f, x = (sz.x - w) * 0.5f, y = sz.y * 0.008f;
  return which ? cw_rect_make(x + w * 0.33f, y + h * 0.4f, w * 0.66f, h * 0.58f) : cw_rect_make(x, y, w, h);
}
cw_rect as_hud_panel_rect(int seat, cw_vec2 sz) {
  float w = sz.x * 0.215f, h = sz.y * 0.118f;
  float x = ly_west(seat) ? sz.x * 0.006f : sz.x * 0.994f - w;
  float y = ly_far(seat) ? sz.y * 0.008f : sz.y * 0.836f - h;
  return cw_rect_make(x, y, w, h);
}
static cw_rect panel_rect(int seat) { return as_hud_panel_rect(seat, cw_r2d_canvas_size()); }
cw_vec2 as_hud_panel_point(int seat) {
  cw_rect r = panel_rect(seat);
  return cw_v2(r.x + r.w * 0.85f, ly_far(seat) ? r.y + r.h * 1.15f : r.y - r.h * 0.2f);
}

static void draw_panels(void) {
  as_text_ground(0x25221f, AS_SEAT_RGB, AS_MAX_P);
  const as_state *s = as_game_state(AV.g);
  cw_vec2 sz = cw_r2d_canvas_size();
  int turn = bk_match_over(AV.g->match) ? -1 : bk_match_turn(AV.g->match);
  const float small = sz.y * 0.0215f;
  for (int p = 0; p < s->players; p++) {
    cw_rect r = panel_rect(p);
    float u = r.h;
    bool now = p == turn || (p == s->neutral && turn >= 0 && as_neutral_turn(s));
    cw_r2d_round_rect(r, u * 0.08f, 6, cw_rgba(0.08f, 0.07f, 0.06f, now ? 0.96f : 0.93f));
    if (now) cw_r2d_round_rect_lines(r, u * 0.08f, u * 0.03f, 6, as_rgb(as_city_rgb(p), 1));
    cw_r2d_rect(cw_rect_make(r.x + u * 0.05f, r.y + u * 0.1f, u * 0.045f, u * 0.8f), as_rgb(as_city_rgb(p), 1));
    const as_player *pl = &s->p[p];
    const bk_seat *st = &AV.g->seat[p];
    char line[96];
    snprintf(line, sizeof line, "%s", civ_name(s, p));
    float nw = as_text(r.x + u * 0.16f, r.y + u * 0.03f, u * 0.2f, as_rgb(as_city_rgb(p), 1), line, 0, u * 0.012f);
    if (p == s->neutral) snprintf(line, sizeof line, "neutral");
    else
      snprintf(line, sizeof line, "%s%s", AS_SEAT_NAMES[p],
               st->kind == BK_SEAT_CPU ? (st->level == 0 ? ", Easy" : st->level == 1 ? ", Normal" : ", Hard") : "");
    as_text(r.x + u * 0.22f + nw, r.y + u * 0.07f, small, cw_hex(0xcfc2a4ff), line, 0, 0);
    /* points, big, on the right */
    snprintf(line, sizeof line, "%d", bk_counter_value(&AV.points[p]));
    float pw = as_text(r.x + r.w - u * 0.06f, r.y + u * 0.0f, u * 0.27f, cw_hex(0xf6e6b8ff), line, 2, 0);
    PART[p][AS_PART_PANEL] = r;
    PART[p][AS_PART_POINTS] = cw_rect_make(r.x + r.w - u * 0.06f - pw - u * 0.3f, r.y, pw + u * 0.36f, u * 0.34f);
    as_icon(AS_IC_VP, cw_v2(r.x + r.w - u * 0.06f - pw - u * 0.15f, r.y + u * 0.16f), u * 0.22f, 1);
    /* coins, shields, the wonder, learning */
    float y = r.y + u * 0.44f, x = r.x + u * 0.28f, is = u * 0.24f, x0 = x - is * 0.55f;
    as_icon(AS_IC_COIN, cw_v2(x, y), is, 1);
    snprintf(line, sizeof line, "%d", bk_counter_value(&AV.coins[p]));
    x += is * 0.62f + as_text(x + is * 0.62f, y - is * 0.48f, u * 0.22f, CW_WHITE, line, 0, 0) + u * 0.18f;
    PART[p][AS_PART_COINS] = cw_rect_make(x0, y - is * 0.6f, x - u * 0.09f - x0, is * 1.2f), x0 = x - is * 0.55f;
    as_icon(AS_IC_SHIELD, cw_v2(x, y), is, 1);
    snprintf(line, sizeof line, "%d", as_shields(s, p));
    x += is * 0.62f + as_text(x + is * 0.62f, y - is * 0.48f, u * 0.22f, CW_WHITE, line, 0, 0) + u * 0.18f;
    PART[p][AS_PART_SHIELDS] = cw_rect_make(x0, y - is * 0.6f, x - u * 0.09f - x0, is * 1.2f), x0 = x - is * 0.55f;
    as_icon(AS_IC_STAGE, cw_v2(x, y), is, 1);
    snprintf(line, sizeof line, "%d/3", pl->stages);
    x += is * 0.62f + as_text(x + is * 0.62f, y - is * 0.48f, u * 0.22f, CW_WHITE, line, 0, 0) + u * 0.18f;
    PART[p][AS_PART_STAGES] = cw_rect_make(x0, y - is * 0.6f, x - u * 0.09f - x0, is * 1.2f), x0 = x - is * 0.55f;
    for (int k = 0; k < AS_SYMS; k++) {
      int n = as_sym_count(s, p, k);
      as_icon(AS_IC_SYM0 + k, cw_v2(x, y), is * 0.9f, n ? 1.0f : 0.6f);
      snprintf(line, sizeof line, "%d", n);
      x += is * 0.55f + as_text(x + is * 0.55f, y - is * 0.48f, u * 0.2f, n ? CW_WHITE : cw_rgba(1, 1, 1, 0.4f), line, 0, 0) + u * 0.1f;
    }
    int wild = as_sym_wild(s, p);
    if (wild) as_icon(AS_IC_WILD, cw_v2(x + is * 0.3f, y), is * 0.9f, 1);
    PART[p][AS_PART_LEARNING] = cw_rect_make(x0, y - is * 0.6f, (wild ? x + is * 0.8f : x) - x0, is * 1.2f);
    /* goods made: each good with its count, then each choice */
    int fixed[AS_RES], nc;
    uint8_t masks[AS_CITY + 4];
    as_production(s, p, fixed, &nc, masks, false);
    y = r.y + u * 0.79f, x = r.x + u * 0.28f;
    float gs = u * 0.24f;
    x0 = x - gs * 0.6f;
    for (int g = 0; g < AS_RES; g++) {
      if (!fixed[g]) continue;
      as_icon(AS_IC_RES0 + g, cw_v2(x, y), gs, 1);
      x += gs * 0.6f;
      if (fixed[g] > 1) {
        snprintf(line, sizeof line, "%d", fixed[g]);
        x += as_text(x, y - gs * 0.45f, u * 0.19f, CW_WHITE, line, 0, 0);
      }
      x += gs * 0.42f;
    }
    for (int i = 0; i < nc && x < r.x + r.w - gs; i++) {
      cw_r2d_round_rect(cw_rect_make(x - gs * 0.55f, y - gs * 0.55f, gs * (0.2f + 0.85f * (float)count_bits(masks[i])), gs * 1.1f), gs * 0.2f, 4,
                        cw_rgba(1, 1, 1, 0.12f));
      for (int g = 0; g < AS_RES; g++)
        if (masks[i] >> g & 1) as_icon(AS_IC_RES0 + g, cw_v2(x, y), gs * 0.8f, 1), x += gs * 0.85f;
      x += gs * 0.45f;
    }
    PART[p][AS_PART_GOODS] = cw_rect_make(x0, y - gs * 0.6f, fmaxf(x, x0 + gs * 1.2f) - x0, gs * 1.2f);
  }
}

/* ── the age bar: the age, the pick, which way the hands pass, the order of this round's picks ─────────── */
static void draw_age_bar(void) {
  as_text_ground(0x2c261f, AS_SEAT_RGB, AS_MAX_P);
  const as_state *s = as_game_state(AV.g);
  if (s->age < 1) return;
  cw_vec2 sz = cw_r2d_canvas_size();
  float w = sz.x * 0.34f, h = sz.y * 0.098f, x = (sz.x - w) * 0.5f, y = sz.y * 0.008f;
  cw_r2d_round_rect(cw_rect_make(x, y, w, h), h * 0.15f, 6, cw_rgba(0.08f, 0.07f, 0.06f, 0.85f));
  char line[96];
  bool over = s->phase == AS_PH_OVER;
  snprintf(line, sizeof line, "Age %s", ROMAN[s->age]);
  as_text(x + w * 0.04f, y + h * 0.06f, h * 0.42f, cw_hex(0xf2d27aff), line, 0, 0);
  if (!over) {
    snprintf(line, sizeof line, "pick %d of 6", s->pick + 1);
    as_text(x + w * 0.04f, y + h * 0.56f, sz.y * 0.0215f, cw_hex(0xd8ccb0ff), line, 0, 0);
    if (s->neutral >= 0) snprintf(line, sizeof line, "hands swap, %s plays the neutral city", AS_SEAT_NAMES[s->first]);
    else snprintf(line, sizeof line, "hands pass %s", s->age == 2 ? "right" : "left");
    float tx = x + w * 0.34f;
    as_text(tx, y + h * 0.1f, sz.y * 0.0215f, cw_hex(0xd8ccb0ff), line, 0, 0);
    /* the order of this round: seat chips, the one choosing lifted */
    float cx = tx + h * 0.2f, cy = y + h * 0.68f, d = h * 0.36f;
    for (int k = 0; k < s->players; k++) {
      int p = as_round_seat(s, k);
      bool done = k < s->order_i, cur = k == s->order_i;
      float rr = cur ? d * 0.5f : d * 0.38f;
      cw_r2d_circle(cw_v2(cx, cy), rr + 2, 20, cw_rgba(0, 0, 0, 0.6f));
      cw_r2d_circle(cw_v2(cx, cy), rr, 20, as_rgb(as_city_rgb(p), done ? 0.35f : 1));
      if (done) cw_r2d_line(cw_v2(cx - rr * 0.5f, cy), cw_v2(cx + rr * 0.5f, cy), rr * 0.25f, cw_rgba(1, 1, 1, 0.8f));
      cx += d * 1.35f;
    }
    if (s->neutral < 0) as_text(cx + d * 0.1f, cy - sz.y * 0.0125f, sz.y * 0.0215f, cw_hex(0xd8ccb0ff), "pick order", 0, 0);
  } else as_text(x + w * 0.34f, y + h * 0.28f, sz.y * 0.03f, cw_hex(0xf6e6b8ff), "Final count", 0, 0);
}

/* ── the band at the foot ────────────────────────────────────────────── */
/* returns the laid-out text's height */
static float wrap_text(float x, float y, float w, float size, cw_color col, const char *s, int align) {
  cw_text_style st = { .size = size, .color = as_ink(col), .wrap_width = w, .align = align == 2 ? CW_ALIGN_RIGHT : align == 1 ? CW_ALIGN_CENTER : CW_ALIGN_LEFT,
                       .fixed_size = true, .own_backdrop = true };
  return cw_r2d_text(cw_ui_font_sans(), s, cw_v2(x, y), &st).height;
}
static float fit_size(const char *s, float size, float min_size, float w) {
  while (size > min_size && as_measure(size, s) > w) size = fmaxf(min_size, size * 0.95f);
  return size;
}

static const char *prompt_for(const as_state *s) {
  if (s->phase == AS_PH_PICK && as_neutral_turn(s)) return "{left|right} choose the neutral city's card    {ok} give it";
  if (s->phase == AS_PH_ACT && as_neutral_turn(s)) return "{left|right} what the neutral city does    {ok} do it    {back} put it back";
  if (s->phase == AS_PH_PICK) return "{left|right} choose a card    {ok} take it";
  if (s->phase == AS_PH_ACT) return "{left|right} build, raise or sell    {ok} do it    {back} put it back";
  return "";
}

static void draw_foot(void) {
  as_text_ground(0x2c261f, AS_SEAT_RGB, AS_MAX_P);
  const as_state *s = as_game_state(AV.g);
  cw_vec2 sz = cw_r2d_canvas_size();
  cw_font f = cw_ui_font_sans();
  const float min_size = sz.y * 0.0215f;
  float top = sz.y * 0.842f;
  cw_r2d_rect(cw_rect_make(0, top, sz.x, sz.y - top), cw_rgba(0.06f, 0.05f, 0.045f, 0.86f));
  int turn = bk_match_over(AV.g->match) ? -1 : bk_match_turn(AV.g->match);
  cw_color ink = cw_rgba(1, 1, 1, 0.95f);
  float mid_w = sz.x * 0.5f, mx = sz.x * 0.5f;
  char line[256];
  if (bk_match_over(AV.g->match)) {
    if (AV.g->over_ticks > 240 && as_game_any_person(AV.g)) cw_prompt_text(f, "{ok} play again", -1, cw_v2(mx, top + sz.y * 0.05f), sz.y * 0.032f, ink, CW_ALIGN_CENTER);
    return;
  }
  if (turn < 0) return;
  bool cpu = as_game_is_cpu(AV.g, turn);
  /* left: whose choice */
  float ls = sz.y * 0.034f;
  as_text(sz.x * 0.015f, top + sz.y * 0.018f, ls, as_rgb(as_city_rgb(turn), 1), civ_name(s, turn), 0, sz.y * 0.002f);
  bool for_n = as_neutral_turn(s);
  as_text(sz.x * 0.015f, top + sz.y * 0.07f, min_size, cw_hex(0xd8ccb0ff),
          for_n ? (cpu ? "chooses for the neutral city" : "for the neutral city") : cpu ? "is choosing" : s->phase == AS_PH_PICK ? "your pick" : "what to do with it", 0, 0);
  /* middle: the card under the cursor (or chosen) and what the choice does */
  int hover = bk_select_target(AV.g->sel, turn);
  const as_player *hand = &s->p[turn], *pl = &s->p[s->cur]; /* the hand the card comes from, the city it goes to */
  int city = s->cur;
  int slot = s->phase == AS_PH_ACT ? s->slot : hover >= 0 && hover < LY_T_BUILD ? hover : -1;
  if (slot >= 0 && slot < hand->hand_n) {
    int card = as_type(hand->hand[slot]);
    const as_card *c = &AS_CARDS[card];
    float ns = fit_size(c->name, sz.y * 0.034f, min_size, mid_w * 0.55f);
    float nw = as_text(mx - mid_w * 0.5f, top + sz.y * 0.008f, ns, as_rgb(as_mix(AS_KIND_RGB[c->kind], 0xffffff, 0.35f), 1), c->name, 0, sz.y * 0.002f);
    as_text(mx - mid_w * 0.5f + nw + sz.x * 0.012f, top + sz.y * 0.017f, min_size, cw_hex(0xbfb39aff), AS_KIND_NAMES[c->kind], 0, 0);
    as_card_words(card, line, sizeof line);
    float ws = fit_size(line, sz.y * 0.026f, min_size, mid_w);
    as_text(mx - mid_w * 0.5f, top + sz.y * 0.05f, ws, cw_hex(0xf4e7c8ff), line, 0, 0);
    /* the second line: the cost of the choice under the cursor */
    char pw[320] = "";
    if (s->phase == AS_PH_PICK || hover == LY_T_BUILD) as_build_words(s, city, card, pw, sizeof pw);
    else if (hover == LY_T_STAGE) as_stage_words(s, city, pw, sizeof pw);
    else if (hover == LY_T_SELL) as_sell_words(s, pw, sizeof pw);
    if (pw[0]) {
      float ps = fit_size(pw, sz.y * 0.025f, min_size, mid_w);
      as_text(mx - mid_w * 0.5f, top + sz.y * 0.087f, ps, cw_hex(0xe6d29aff), pw, 0, 0);
    }
  }
  if (!cpu) {
    float ps = sz.y * 0.026f;
    while (ps > min_size && cw_prompt_text_size(f, prompt_for(s), turn, ps).x > mid_w) ps = fmaxf(min_size, ps * 0.96f);
    cw_prompt_text(f, prompt_for(s), turn, cw_v2(mx, top + sz.y * 0.124f), ps, ink, CW_ALIGN_CENTER);
  }
  /* right: the last thing that happened */
  if (AV.event[0] && AV.event_age < 8 && AV.event_seat >= 0)
    wrap_text(sz.x * 0.77f, top + sz.y * 0.014f, sz.x * 0.215f, min_size, as_rgb(as_mix(as_city_rgb(AV.event_seat), 0xffffff, 0.25f), 1), AV.event, 2);
}

/* ── the battles after an age ───────────────────────────────────────── */
static void draw_battles(void) {
  as_text_ground(0x2c261f, AS_SEAT_RGB, AS_MAX_P);
  if (AV.banner_t <= 0) return;
  const as_state *s = as_game_state(AV.g);
  cw_vec2 sz = cw_r2d_canvas_size();
  float a = fminf(1.0f, fminf(AV.banner_t / 0.6f, (5.0f - AV.banner_t) / 0.4f));
  float w = sz.x * 0.44f, rh = sz.y * 0.055f, h = sz.y * 0.125f + rh * (float)s->players, x = (sz.x - w) * 0.5f, y = sz.y * 0.13f;
  cw_r2d_round_rect(cw_rect_make(x, y, w, h), sz.y * 0.02f, 8, cw_rgba(0.09f, 0.07f, 0.05f, 0.92f * a));
  cw_r2d_round_rect_lines(cw_rect_make(x, y, w, h), sz.y * 0.02f, sz.y * 0.004f, 8, as_rgb(0xc9a45a, a));
  char line[96];
  snprintf(line, sizeof line, "Battles of age %s", ROMAN[AV.banner_age]);
  as_text(sz.x * 0.5f, y + sz.y * 0.015f, sz.y * 0.038f, as_rgb(0xf2d27a, a), line, 1, 0);
  as_text(x + w * 0.66f, y + sz.y * 0.068f, sz.y * 0.0215f, as_rgb(0xd8ccb0, a), "vs left", 1, 0);
  as_text(x + w * 0.84f, y + sz.y * 0.068f, sz.y * 0.0215f, as_rgb(0xd8ccb0, a), "vs right", 1, 0);
  for (int p = 0; p < s->players; p++) {
    float ry = y + sz.y * 0.11f + rh * (float)p;
    as_text(x + w * 0.05f, ry, sz.y * 0.03f, as_rgb(as_city_rgb(p), a), civ_name(s, p), 0, 0);
    as_icon(AS_IC_SHIELD, cw_v2(x + w * 0.42f, ry + rh * 0.35f), rh * 0.7f, a);
    snprintf(line, sizeof line, "%d", as_shields(s, p));
    as_text(x + w * 0.47f, ry, sz.y * 0.03f, cw_rgba(1, 1, 1, a), line, 0, 0);
    for (int side = 0; side < 2; side++) {
      int r = s->p[p].battle[AV.banner_age - 1][side];
      float bx = x + w * (0.66f + 0.18f * (float)side);
      if (r > 0) as_icon_num(AS_IC_VP, r, cw_v2(bx, ry + rh * 0.35f), rh * 0.75f, a);
      else if (r < 0) as_icon(AS_IC_DEFEAT, cw_v2(bx, ry + rh * 0.35f), rh * 0.75f, a);
      else as_text(bx, ry, sz.y * 0.03f, cw_rgba(1, 1, 1, 0.6f * a), "even", 1, 0);
    }
  }
}

/* ── the how-to-play card ────────────────────────────────────────────── */
static void draw_help(cw_vec2 sz, bool prompt) {
  as_text_ground(0xf2e8cf, AS_SEAT_RGB, AS_MAX_P);
  cw_rect r = cw_rect_make(sz.x * 0.12f, sz.y * 0.07f, sz.x * 0.76f, sz.y * 0.86f);
  if (prompt) cw_r2d_rect(cw_rect_make(0, 0, sz.x, sz.y), cw_rgba(0, 0, 0, 0.45f));
  cw_r2d_round_rect(r, sz.y * 0.02f, 8, cw_rgba(0.95f, 0.91f, 0.81f, 1));
  cw_r2d_round_rect_lines(r, sz.y * 0.02f, sz.y * 0.005f, 8, cw_rgba(0.35f, 0.24f, 0.13f, 1));
  cw_color ink = cw_rgba(0.15f, 0.1f, 0.06f, 1);
  as_text(sz.x * 0.5f, r.y + sz.y * 0.022f, sz.y * 0.048f, ink, "How to play Ashlar", 1, 0);
  static const char *const LINES[] = {
    "Lead a city-state through three ages. Each age every seat gets a hand of seven cards, and every hand lies face up.",
    "Two players share a neutral city between them: each round one of you takes its pile's top card, picks your own card, then picks the neutral city's card from the same hand; then the other picks. Its marker changes hands every round and the hands swap. It fights and scores like a city, but cannot win.",
    "Picks go round the table one seat at a time. On yours, take a card from your hand and build it, set it under your wonder to raise the next stage, or sell it for 3 coins.",
    "A card shows what it gives on its coloured top band and its cost below. Use goods you make, or buy each one you lack from a neighbour for 2 coins (1 with a trading card). A chain mark means an earlier card makes it free.",
    "After each round the hands pass on: left in ages I and III, right in age II. The first to pick moves on one seat every round.",
    "At the end of each age compare shields with both neighbours: more wins 1, 3 or 5 points, fewer loses 1.",
    "Most points wins: civic cards, wonder stages, a point for every 3 coins, battles, trade and society cards, and learning (each symbol's count squared, plus 7 for every full set of three).",
  };
  float y = r.y + sz.y * 0.1f;
  const as_state *gs = AV.g && AV.g->match ? as_game_state(AV.g) : NULL;
  bool two = gs && gs->neutral >= 0;
  for (int i = 0; i < 7; i++) {
    if (i == 1 && !two) continue; /* the neutral city's line only at two players */
    cw_r2d_circle(cw_v2(r.x + sz.x * 0.03f, y + sz.y * 0.017f), sz.y * 0.007f, 12, cw_rgba(0.5f, 0.2f, 0.12f, 1));
    /* each point starts under the last one's words (the two-player card has one point more, in slightly smaller type) */
    y += wrap_text(r.x + sz.x * 0.045f, y, r.w - sz.x * 0.08f, sz.y * (two ? 0.0265f : 0.029f), ink, LINES[i], 0) + sz.y * (two ? 0.016f : 0.024f);
  }
  cw_prompt_text(cw_ui_font_sans(), "Point at anything, or move the cursor to it, for its meaning;  hold {look} to look closer", -1, cw_v2(sz.x * 0.5f, r.y + sz.y * 0.72f),
                 sz.y * 0.027f, cw_rgba(0.5f, 0.2f, 0.12f, 1), CW_ALIGN_CENTER);
  if (prompt) cw_prompt_text(cw_ui_font_sans(), "{ok} start playing", -1, cw_v2(sz.x * 0.5f, r.y + r.h - sz.y * 0.055f), sz.y * 0.032f, ink, CW_ALIGN_CENTER);
}

/* ── results ─────────────────────────────────────────────────────────── */
static void draw_results(void) {
  as_text_ground(0x2c261f, AS_SEAT_RGB, AS_MAX_P);
  const as_state *s = as_game_state(AV.g);
  if (AV.banner_t > 0) return;
  cw_vec2 sz = cw_r2d_canvas_size();
  cw_rect r = cw_rect_make(sz.x * 0.14f, sz.y * 0.16f, sz.x * 0.72f, sz.y * (0.19f + 0.07f * (float)s->players));
  cw_r2d_round_rect(r, sz.y * 0.02f, 8, cw_rgba(0.09f, 0.07f, 0.05f, 0.94f));
  cw_r2d_round_rect_lines(r, sz.y * 0.02f, sz.y * 0.004f, 8, cw_hex(0xc9a45aff));
  int8_t o[AS_MAX_P];
  as_standing(s, o);
  char line[96];
  int win = as_winner(s);
  if (win < 0) win = o[0];
  snprintf(line, sizeof line, "%s wins", civ_name(s, win));
  as_text(sz.x * 0.5f, r.y + sz.y * 0.02f, sz.y * 0.055f, as_rgb(as_city_rgb(win), 1), line, 1, 0);
  static const char *const COLS[8] = { "battles", "coins", "wonder", "civic", "trade", "society", "learning", "total" };
  for (int c = 0; c < 8; c++) as_text(r.x + r.w * (0.32f + 0.088f * (float)c), r.y + sz.y * 0.1f, sz.y * 0.0215f, cw_hex(0xd8c8a8ff), COLS[c], 1, 0);
  for (int k = 0; k < s->players; k++) {
    int p = o[k];
    float y = r.y + sz.y * (0.145f + 0.07f * (float)k);
    float nw = as_text(r.x + r.w * 0.04f, y, sz.y * 0.034f, as_rgb(as_city_rgb(p), 1), civ_name(s, p), 0, 0);
    if (p == s->neutral) as_text(r.x + r.w * 0.04f + nw + sz.x * 0.006f, y + sz.y * 0.008f, sz.y * 0.0215f, cw_hex(0xbfb39aff), "neutral", 0, 0);
    as_breakdown b = as_score(s, p);
    int v[8] = { b.military, b.treasury, b.wonder, b.civic, b.trade, b.guild, b.science, b.total };
    for (int c = 0; c < 8; c++) {
      snprintf(line, sizeof line, "%d", v[c]);
      as_text(r.x + r.w * (0.32f + 0.088f * (float)c), y, sz.y * 0.034f, c == 7 ? cw_hex(0xf2d27aff) : CW_WHITE, line, 1, 0);
    }
  }
}

void as_view_hud(float dt, bool help) {
  if (!AV.g->match) return;
  cw_vec2 sz = cw_r2d_canvas_size();
  as_rim was = as_icon_rim(0xf2e6c8, 0.06f); /* the HUD's panels are dark: its icons get a light rim */
  draw_panels();
  draw_age_bar();
  draw_foot();
  bk_gain(&AV.deltas, BK_MASON);
  bk_deltas_draw(&AV.deltas, cw_ui_font_sans(), sz.y * 0.04f);
  draw_battles();
  if (bk_match_over(AV.g->match)) draw_results();
  as_tips_draw(dt, help);
  if (bk_rules_begin(help)) draw_help(sz, true), bk_rules_end(); /* the card grows out of its hint (bk_rules.h) */
  as_text_ground(0, NULL, 0);
  as_icon_rim(was.rgb, was.width);
}

void as_view_help_page(cw_vec2 canvas) {
  draw_help(canvas, false);
  as_text_ground(0, NULL, 0);
}
