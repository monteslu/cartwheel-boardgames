/* boardkit: tooltips and the close look (bk_tip.h). */
#include "bk_tip.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bk_card.h"
#include "cartwheel/debug.h"
#include "cartwheel/platform.h"
#include "cartwheel/prompt.h"
#include "cartwheel/shell.h"
#include "cartwheel/ui.h"

struct bk_tip {
  bk_tip_desc d;
  cw_action look;
  int nkinds;
  /* this frame's HUD regions and keep-outs */
  struct { int id; cw_rect r; } region[BK_TIP_REGIONS_MAX];
  int nregions;
  cw_rect keep[BK_TIP_KEEPOUTS_MAX];
  int nkeep;
  /* which source moved last */
  int last_pad;
  cw_vec2 last_ptr;
  bool ptr_seen, from_pointer;
  /* the box */
  int focus, shown_thing;
  bk_tip_text shown;
  cw_rect thing_r; /* the shown thing on screen (kept while the box fades out) */
  bool have;
  float alpha;
  /* the close look */
  float look_a, hold_t;
  cw_vec2 hold_at;
  bool looking;
  /* the audit (BK_TIP_SWEEP) */
  bool kind_seen[BK_TIP_KINDS_MAX];
  int sweep_i;
  int logged;
  int32_t ok, things, missing, zoom_missing, hover_missing, kinds, kinds_seen, shown_frames, looks;
  int32_t focus_dbg, pointer_dbg; /* bk.tip_focus: the thing shown (-1 none); bk.tip_pointer: 1 when the pointer picked it */
};

/* ── colours ── */
cw_color bk_tip_paper(void) { return cw_hex(0x17120dff); }
cw_color bk_tip_ink(void) { return cw_hex(0xfbf5e9ff); }
cw_color bk_tip_ink_soft(void) { return cw_hex(0xe4d9c6ff); }
static cw_color brass(void) { return cw_hex(0xc9a45aff); }
static cw_color with_a(cw_color c, float a) { return cw_rgba(c.r, c.g, c.b, c.a * a); }


/* ── placement (pure) ── */
static float overlap_area(cw_rect a, cw_rect b) {
  float w = fminf(a.x + a.w, b.x + b.w) - fmaxf(a.x, b.x), h = fminf(a.y + a.h, b.y + b.h) - fmaxf(a.y, b.y);
  return w > 0 && h > 0 ? w * h : 0;
}
static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

cw_rect bk_tip_place(cw_vec2 canvas, cw_rect thing, cw_vec2 box, const cw_rect *keep, int nkeep, float gap, int *side) {
  const float m = canvas.y * 0.012f; /* the canvas margin */
  /* a thing inside a keep-out (a seat panel's part, in its own panel) takes the whole keep-out: the box goes beside the
   * panel, never over the rest of it */
  for (int k = 0; k < nkeep; k++) {
    float tx = thing.x + thing.w * 0.5f, ty = thing.y + thing.h * 0.5f;
    const cw_rect *q = &keep[k];
    if (tx >= q->x && tx <= q->x + q->w && ty >= q->y && ty <= q->y + q->h) {
      float x0 = fminf(thing.x, q->x), y0 = fminf(thing.y, q->y), x1 = fmaxf(thing.x + thing.w, q->x + q->w), y1 = fmaxf(thing.y + thing.h, q->y + q->h);
      thing = (cw_rect){ x0, y0, x1 - x0, y1 - y0 };
    }
  }
  float cx = thing.x + thing.w * 0.5f, cy = thing.y + thing.h * 0.5f;
  cw_rect cand[4] = {
    { thing.x + thing.w + gap, cy - box.y * 0.5f, box.x, box.y }, /* right */
    { thing.x - gap - box.x, cy - box.y * 0.5f, box.x, box.y },   /* left */
    { cx - box.x * 0.5f, thing.y - gap - box.y, box.x, box.y },   /* above */
    { cx - box.x * 0.5f, thing.y + thing.h + gap, box.x, box.y }, /* below */
  };
  int best = -1;
  float best_cover = INFINITY;
  for (int i = 0; i < 4; i++) {
    cw_rect *r = &cand[i];
    /* slide along the side to stay on the canvas; it may not cross the thing's side */
    if (i < 2) r->y = clampf(r->y, m, canvas.y - m - box.y);
    else r->x = clampf(r->x, m, canvas.x - m - box.x);
    bool fits = r->x >= m - 0.01f && r->y >= m - 0.01f && r->x + r->w <= canvas.x - m + 0.01f && r->y + r->h <= canvas.y - m + 0.01f;
    if (!fits || overlap_area(*r, thing) > 0) continue;
    float cover = 0;
    for (int k = 0; k < nkeep; k++) cover += overlap_area(*r, keep[k]);
    if (cover < best_cover - 0.5f) best_cover = cover, best = i;
    if (cover <= 0) break;
  }
  if (best >= 0) {
    if (side) *side = best;
    return cand[best];
  }
  /* no side fits: the corner farthest from the thing */
  if (side) *side = 4;
  float x = cx < canvas.x * 0.5f ? canvas.x - m - box.x : m, y = cy < canvas.y * 0.5f ? canvas.y - m - box.y : m;
  return (cw_rect){ x, y, box.x, box.y };
}

/* ── builders ── */
void bk_tip_title(bk_tip_text *t, const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(t->title, sizeof t->title, fmt, ap);
  va_end(ap);
}
void bk_tip_line(bk_tip_text *t, const char *fmt, ...) {
  if (t->nlines >= BK_TIP_LINES) return;
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(t->lines[t->nlines++], sizeof t->lines[0], fmt, ap);
  va_end(ap);
}
void bk_tip_card(bk_tip_text *t, int face) { t->use_card = true, t->card_face = face; }
void bk_tip_draw_card_face(int face, cw_rect r) { bk_card_paint_big(face, r); }

/* ── life ── */
static void take_kinds(bk_tip *t, const char *const *kinds) {
  t->d.kinds = kinds;
  t->nkinds = 0;
  while (t->d.kinds[t->nkinds]) t->nkinds++;
  if (t->nkinds > BK_TIP_KINDS_MAX) CW_FATAL("bk_tip: %d kinds (at most %d)", t->nkinds, BK_TIP_KINDS_MAX);
  if (t->d.face_kinds)
    for (int i = 0; t->d.face_kinds[i]; i++) {
      bool known = false;
      for (int k = 0; k < t->nkinds; k++) known |= !strcmp(t->d.face_kinds[i], t->d.kinds[k]);
      if (!known) CW_FATAL("bk_tip: face kind \"%s\" is not in kinds", t->d.face_kinds[i]);
    }
  t->kinds = t->nkinds;
}
void bk_tip_set_kinds(bk_tip *t, const char *const *kinds) {
  if (!kinds) CW_FATAL("bk_tip_set_kinds: kinds are required");
  if (kinds == t->d.kinds) return;
  take_kinds(t, kinds);
  bk_tip_audit_reset(t);
}
bk_tip *bk_tip_new(const bk_tip_desc *d) {
  if (!d || !d->describe || !d->kinds) CW_FATAL("bk_tip_new: describe and kinds are required");
  bk_tip *t = calloc(1, sizeof *t);
  t->d = *d;
  if (t->d.radius <= 0) t->d.radius = 48;
  take_kinds(t, d->kinds);
  if (t->d.no_look) t->look = -1;
  else {
    t->look = cw_action_add("look", 0.5f);
    cw_action_bind_text(t->look, t->d.look_bind ? t->d.look_bind : "pad:west, key:v");
  }
  t->last_pad = -2;
  t->focus = -1, t->shown_thing = -1;
  t->kinds = t->nkinds;
  cw_debug_i32("bk.tip_ok", &t->ok);
  cw_debug_i32("bk.tip_things", &t->things);
  cw_debug_i32("bk.tip_missing", &t->missing);
  cw_debug_i32("bk.tip_zoom_missing", &t->zoom_missing);
  cw_debug_i32("bk.tip_hover_missing", &t->hover_missing);
  cw_debug_i32("bk.tip_kinds", &t->kinds);
  cw_debug_i32("bk.tip_kinds_seen", &t->kinds_seen);
  cw_debug_i32("bk.tip_shown", &t->shown_frames);
  cw_debug_i32("bk.tip_looks", &t->looks);
  cw_debug_i32("bk.tip_focus", &t->focus_dbg);
  cw_debug_i32("bk.tip_pointer", &t->pointer_dbg);
  t->focus_dbg = -1;
  return t;
}
void bk_tip_free(bk_tip *t) { free(t); }
cw_action bk_tip_look_action(const bk_tip *t) { return t->look; }

void bk_tip_region(bk_tip *t, int id, cw_rect r) {
  if (id < 0 || id >= BK_TIP_REGIONS_MAX) CW_FATAL("bk_tip_region: id %d (0..%d)", id, BK_TIP_REGIONS_MAX - 1);
  if (t->nregions == BK_TIP_REGIONS_MAX) CW_FATAL("bk_tip_region: more than %d regions in a frame", BK_TIP_REGIONS_MAX);
  t->region[t->nregions].id = id, t->region[t->nregions].r = r;
  t->nregions++;
}
void bk_tip_keepout(bk_tip *t, cw_rect r) {
  if (t->nkeep < BK_TIP_KEEPOUTS_MAX) t->keep[t->nkeep++] = r;
}

/* ── describing ── */
static bool kind_in(const char *k, const char *const *list) {
  if (!k || !list) return false;
  for (int i = 0; list[i]; i++)
    if (!strcmp(k, list[i])) return true;
  return false;
}
static int kind_index(const bk_tip *t, const char *k) {
  if (!k) return -1;
  for (int i = 0; i < t->nkinds; i++)
    if (!strcmp(k, t->d.kinds[i])) return i;
  return -1;
}
static bool has_face(const bk_tip_text *x) { return x->face || x->use_card; }

/* the game's words for a thing, with the controls applied; false: nothing to show (absent or no words) */
static bool describe(bk_tip *t, int thing, bk_tip_text *x) {
  memset(x, 0, sizeof *x);
  bool said = t->d.describe(thing, x, t->d.user);
  if (x->absent) return false;
  const char *drop = cw_test_env("BK_TIP_DROP"), *dropz = cw_test_env("BK_TIP_DROP_ZOOM");
  if (drop && x->kind && !strcmp(drop, x->kind)) x->title[0] = 0, x->nlines = 0;
  if (dropz && x->kind && !strcmp(dropz, x->kind)) x->face = NULL, x->use_card = false;
  return said && x->title[0];
}

/* the audit of one thing (the sweep) */
static void audit(bk_tip *t, int thing, bool pointer_ok) {
  bk_tip_text x;
  bool said = describe(t, thing, &x);
  if (x.absent) return;
  t->things++;
  int k = kind_index(t, x.kind);
  const char *why = NULL;
  if (!said) t->missing++, why = "no words";
  else if (k < 0) t->missing++, why = "a kind not in the inventory";
  else {
    t->kind_seen[k] = true;
    if (kind_in(x.kind, t->d.face_kinds) && !has_face(&x)) t->zoom_missing++, why = "no close-up";
  }
  if (!pointer_ok) t->hover_missing++, why = why ? why : "the pointer cannot rest on it";
  if (why && t->logged < 12) {
    t->logged++;
    if (thing >= BK_TIP_REGION) cw_info("bk_tip: HUD region %d (kind %s): %s", thing - BK_TIP_REGION, x.kind ? x.kind : "none", why);
    else cw_info("bk_tip: target %d (kind %s): %s", thing, x.kind ? x.kind : "none", why);
  }
}

static float scale1080(void) { return cw_r2d_canvas_size().y / 1080.0f; }

static cw_rect thing_rect(const bk_tip *t, bk_select *sel, int seat, int thing, const bk_tip_text *x) {
  if (x->bounds.w > 0 && x->bounds.h > 0) return x->bounds;
  if (thing >= BK_TIP_REGION) {
    for (int i = t->nregions - 1; i >= 0; i--)
      if (t->region[i].id == thing - BK_TIP_REGION) return t->region[i].r;
    return (cw_rect){ 0, 0, 0, 0 };
  }
  float r = t->d.radius * scale1080();
  cw_vec2 p = sel ? cw_cursors_screen(bk_select_cursors(sel), seat < 0 ? 0 : seat, thing) : cw_v2(0, 0);
  return (cw_rect){ p.x - r, p.y - r, 2 * r, 2 * r };
}

static bool in_rect(cw_rect r, cw_vec2 p) { return p.x >= r.x && p.y >= r.y && p.x < r.x + r.w && p.y < r.y + r.h; }

/* what the pointer rests on at p: a HUD region (the last given wins), else the nearest present target within reach */
static int hit(bk_tip *t, bk_select *sel, int seat, cw_vec2 p) {
  for (int i = t->nregions - 1; i >= 0; i--)
    if (in_rect(t->region[i].r, p)) return BK_TIP_REGION + t->region[i].id;
  if (!sel) return -1;
  cw_cursors *cur = bk_select_cursors(sel);
  int n = cw_cursors_count(cur), best = -1;
  float reach = t->d.radius * scale1080(), bd = INFINITY;
  for (int i = 0; i < n && i < BK_SELECT_MAX_TARGETS; i++) {
    cw_vec2 q = cw_cursors_screen(cur, seat < 0 ? 0 : seat, i);
    float dx = q.x - p.x, dy = q.y - p.y, dd = dx * dx + dy * dy;
    if (dd > reach * reach || dd >= bd) continue;
    bk_tip_text x;
    memset(&x, 0, sizeof x);
    t->d.describe(i, &x, t->d.user);
    if (x.absent) continue;
    bd = dd, best = i;
  }
  return best;
}

bool bk_tip_audit(bk_tip *t, bk_select *sel, int seat) {
  cw_vec2 sz = cw_r2d_canvas_size();
  if (sel) {
    cw_cursors *cur = bk_select_cursors(sel);
    int n = cw_cursors_count(cur);
    for (int i = 0; i < n && i < BK_SELECT_MAX_TARGETS; i++) {
      cw_vec2 q = cw_cursors_screen(cur, seat < 0 ? 0 : seat, i);
      bool on_screen = q.x >= 0 && q.y >= 0 && q.x < sz.x && q.y < sz.y;
      audit(t, i, !on_screen || hit(t, sel, seat, q) >= 0);
    }
  }
  for (int i = 0; i < t->nregions; i++) {
    cw_rect r = t->region[i].r;
    audit(t, BK_TIP_REGION + t->region[i].id, hit(t, sel, seat, cw_v2(r.x + r.w * 0.5f, r.y + r.h * 0.5f)) >= 0);
  }
  int seen = 0;
  for (int k = 0; k < t->nkinds; k++) seen += t->kind_seen[k];
  t->kinds_seen = seen;
  t->ok = t->things > 0 && !t->missing && !t->zoom_missing && !t->hover_missing && seen == t->nkinds;
  return t->ok;
}

/* ── drawing ── */
static cw_font font_of(bk_tip *t) {
  if (!t->d.font.id) t->d.font = cw_ui_font_sans();
  return t->d.font;
}
static float text_h(cw_font f, const char *s, float size, float wrap, float *w) {
  cw_text_style st = { .size = size, .wrap_width = wrap };
  cw_text_metrics m = cw_font_measure(f, s, &st);
  if (w) *w = m.width;
  return m.height;
}
static void text_at(cw_font f, const char *s, cw_vec2 at, float size, float wrap, cw_color c) {
  cw_text_style st = { .size = size, .wrap_width = wrap, .color = c, .own_backdrop = true };
  cw_r2d_text(f, s, at, &st);
}

static float face_aspect(const bk_tip_text *x) {
  float a = x->use_card ? bk_card_face_aspect(x->card_face) : x->face_aspect;
  if (!(a > 0)) a = x->face_aspect > 0 ? x->face_aspect : 0.716f;
  return a;
}
static void draw_face(bk_tip *t, int thing, const bk_tip_text *x, cw_rect r) {
  cw_r2d_round_rect((cw_rect){ r.x - 3, r.y - 3, r.w + 6, r.h + 6 }, 6, 6, cw_hex(0x0a0806ff));
  if (x->use_card) bk_tip_draw_card_face(x->card_face, r);
  else x->face(thing, r, t->d.user);
}

static void draw_box(bk_tip *t, bk_select *sel, int seat, float a) {
  const bk_tip_text *x = &t->shown;
  cw_vec2 sz = cw_r2d_canvas_size();
  float s = scale1080(), pad = 18 * s, ts = 34 * s, ls = 27 * s, ps = 25 * s;
  float maxw = fminf(sz.x * 0.3f, 560 * s), wrap = maxw - 2 * pad;
  cw_font f = font_of(t);
  float w = 0, tw, th = text_h(f, x->title, ts, wrap, &tw), lh[BK_TIP_LINES], lines_h = 0;
  w = tw;
  for (int i = 0; i < x->nlines; i++) {
    float lw;
    lh[i] = text_h(f, x->lines[i], ls, wrap, &lw);
    lines_h += lh[i] + 4 * s;
    if (lw > w) w = lw;
  }
  bool face = has_face(x);
  float fw = 0, fh = 0;
  if (face) {
    float asp = face_aspect(x);
    fh = 300 * s, fw = fh * asp;
    if (fw > wrap) fw = wrap, fh = fw / asp;
    if (fw > w) w = fw;
  }
  const char *pr = "{look} look closer";
  cw_vec2 psz = face ? cw_prompt_text_size(f, pr, seat, ps) : cw_v2(0, 0);
  if (psz.x > w) w = psz.x;
  if (w < 240 * s) w = 240 * s;
  float h = pad + (face ? fh + pad : 0) + th + 8 * s + lines_h + (face ? psz.y + 6 * s : 0) + pad;
  cw_rect thing = t->thing_r;
  float arrow = 14 * s;
  int side;
  cw_rect b = bk_tip_place(sz, thing, cw_v2(w + 2 * pad, h), t->keep, t->nkeep, arrow + 6 * s, &side);
  cw_color edge = x->accent.a > 0 ? x->accent : brass();
  /* shadow, paper, edge, the little pointer toward the thing */
  cw_r2d_round_rect((cw_rect){ b.x + 5 * s, b.y + 7 * s, b.w, b.h }, 12 * s, 8, cw_rgba(0, 0, 0, 0.35f * a));
  cw_r2d_round_rect(b, 12 * s, 8, with_a(bk_tip_paper(), 0.96f * a));
  cw_r2d_round_rect_lines(b, 12 * s, 3 * s, 8, with_a(edge, a));
  if (side < 4) {
    float tcx = thing.x + thing.w * 0.5f, tcy = thing.y + thing.h * 0.5f;
    cw_vec2 p[3];
    if (side < 2) {
      float ey = clampf(tcy, b.y + 16 * s, b.y + b.h - 16 * s), ex = side == 0 ? b.x : b.x + b.w, dir = side == 0 ? -1.0f : 1.0f;
      p[0] = cw_v2(ex, ey - arrow * 0.8f), p[1] = cw_v2(ex + dir * arrow, ey), p[2] = cw_v2(ex, ey + arrow * 0.8f);
    } else {
      float ex = clampf(tcx, b.x + 16 * s, b.x + b.w - 16 * s), ey = side == 2 ? b.y + b.h : b.y, dir = side == 2 ? 1.0f : -1.0f;
      p[0] = cw_v2(ex - arrow * 0.8f, ey), p[1] = cw_v2(ex, ey + dir * arrow), p[2] = cw_v2(ex + arrow * 0.8f, ey);
    }
    cw_r2d_polygon(p, 3, with_a(edge, a));
  }
  float y = b.y + pad, x0 = b.x + pad;
  if (face) {
    cw_rect fr = { b.x + (b.w - fw) * 0.5f, y, fw, fh };
    if (a > 0.55f) draw_face(t, t->shown_thing, x, fr); /* a painter draws opaque: the face joins once the box is mostly in */
    y += fh + pad;
  }
  text_at(f, x->title, cw_v2(x0, y), ts, wrap, with_a(bk_tip_ink(), a));
  y += th + 8 * s;
  for (int i = 0; i < x->nlines; i++) {
    text_at(f, x->lines[i], cw_v2(x0, y), ls, wrap, with_a(bk_tip_ink_soft(), a));
    y += lh[i] + 4 * s;
  }
  if (face) cw_prompt_text(f, pr, seat, cw_v2(x0, y + 2 * s), ps, with_a(bk_tip_ink_soft(), a), CW_ALIGN_LEFT);
}

static void draw_look(bk_tip *t, float a) {
  const bk_tip_text *x = &t->shown;
  cw_vec2 sz = cw_r2d_canvas_size();
  float s = scale1080();
  cw_r2d_rect((cw_rect){ 0, 0, sz.x, sz.y }, cw_rgba(0.02f, 0.015f, 0.01f, 0.7f * a));
  cw_font f = font_of(t);
  float ts = 52 * s, ls = 36 * s, pad = 28 * s;
  bool face = has_face(x);
  float fh = face ? sz.y * 0.72f : 0, fw = face ? fh * face_aspect(x) : 0;
  if (fw > sz.x * 0.5f) fw = sz.x * 0.5f, fh = fw / face_aspect(x);
  float wrap = face ? fminf(sz.x * 0.36f, sz.x - fw - 4 * pad) : sz.x * 0.5f;
  float tw, th = text_h(f, x->title, ts, wrap, &tw), words_h = th + 12 * s;
  for (int i = 0; i < x->nlines; i++) words_h += text_h(f, x->lines[i], ls, wrap, NULL) + 8 * s;
  float total_w = (face ? fw + pad : 0) + wrap, x0 = (sz.x - total_w) * 0.5f;
  cw_rect panel = { x0 - pad, (sz.y - fmaxf(fh, words_h)) * 0.5f - pad, total_w + 2 * pad, fmaxf(fh, words_h) + 2 * pad };
  cw_r2d_round_rect(panel, 18 * s, 8, with_a(bk_tip_paper(), 0.97f * a));
  cw_r2d_round_rect_lines(panel, 18 * s, 4 * s, 8, with_a(x->accent.a > 0 ? x->accent : brass(), a));
  if (face && a > 0.55f) draw_face(t, t->shown_thing, x, (cw_rect){ x0, (sz.y - fh) * 0.5f, fw, fh });
  float wx = x0 + (face ? fw + pad : 0), y = (sz.y - words_h) * 0.5f;
  text_at(f, x->title, cw_v2(wx, y), ts, wrap, with_a(bk_tip_ink(), a));
  y += th + 12 * s;
  for (int i = 0; i < x->nlines; i++) {
    text_at(f, x->lines[i], cw_v2(wx, y), ls, wrap, with_a(bk_tip_ink_soft(), a));
    y += text_h(f, x->lines[i], ls, wrap, NULL) + 8 * s;
  }
}

static void ease(float *v, float to, float rate, float dt) { *v += (to - *v) * (1 - expf(-rate * dt)); }

static void end_frame(bk_tip *t) { t->nregions = 0, t->nkeep = 0; }

void bk_tip_hide(bk_tip *t, float dt) {
  (void)dt;
  t->alpha = 0, t->look_a = 0; /* a menu over the table: the box goes with the table */
  t->have = false, t->focus = -1, t->looking = false;
  t->focus_dbg = -1, t->pointer_dbg = 0;
  end_frame(t);
}

void bk_tip_draw(bk_tip *t, bk_select *sel, int seat, float dt) {
  bool sw = cw_test_env("BK_TIP_SWEEP") && strcmp(cw_test_env("BK_TIP_SWEEP"), "0");
  if (sw) bk_tip_audit(t, sel, seat);
  /* which source moved last */
  int pad_t = sel && seat >= 0 ? bk_select_target(sel, seat) : -1;
  if (pad_t != t->last_pad) t->from_pointer = false, t->last_pad = pad_t;
  cw_pointer pt = cw_input_pointer();
  cw_vec2 pp = cw_r2d_window_to_canvas(pt.pos);
  const char *fake = cw_test_env("BK_TIP_POINTER"); /* screenshots: a mouse resting at x,y (canvas shares 0..1) */
  float fx, fy;
  if (fake && sscanf(fake, "%f,%f", &fx, &fy) == 2) {
    cw_vec2 cs = cw_r2d_canvas_size();
    pt = (cw_pointer){ .present = true };
    pp = cw_v2(fx * cs.x, fy * cs.y);
    t->ptr_seen = false; /* the mouse stays the last thing moved, whatever the pad cursor does meanwhile */
  }
  if (pt.present) {
    float dx = pp.x - t->last_ptr.x, dy = pp.y - t->last_ptr.y;
    if (pt.touch ? pt.down : (!t->ptr_seen || dx * dx + dy * dy > 4)) t->from_pointer = true;
    t->last_ptr = pp, t->ptr_seen = true;
  } else if (t->from_pointer) t->from_pointer = false;
  int focus = t->from_pointer ? hit(t, sel, seat, pp) : pad_t;
  if (sw) { /* the box cycles through every thing so each is drawn */
    int n = sel ? cw_cursors_count(bk_select_cursors(sel)) : 0, all = n + t->nregions;
    if (all > 0) {
      int i = t->sweep_i++ % all;
      focus = i < n ? i : BK_TIP_REGION + t->region[i - n].id;
    }
  }
  bk_tip_text x;
  bool show = focus >= 0 && describe(t, focus, &x);
  if (show) {
    if (focus != t->focus || !t->have) t->alpha = fminf(t->alpha, 0.35f);
    t->shown = x, t->focus = focus, t->shown_thing = focus, t->have = true;
    t->thing_r = thing_rect(t, sel, seat, focus, &x);
  } else t->have = false, t->focus = -1;
  ease(&t->alpha, show ? 1 : 0, 18, dt);
  /* the close look: the action held, the pointer's second button, or a finger held still */
  bool held = false;
  if (t->look >= 0) {
    if (seat >= 0) held = cw_action_pressed(seat, t->look);
    else for (int p = 0; p < 4; p++) held |= cw_action_pressed(p, t->look);
  }
  held |= pt.present && !pt.touch && pt.secondary;
  const char *lk = cw_test_env("BK_TIP_LOOK"); /* screenshots: the close look held */
  held |= lk && strcmp(lk, "0");
  if (pt.present && pt.touch && pt.down) {
    float dx = pp.x - t->hold_at.x, dy = pp.y - t->hold_at.y;
    if (t->hold_t == 0 || dx * dx + dy * dy > 144) t->hold_at = pp, t->hold_t = dt > 0 ? dt : 1e-4f;
    else t->hold_t += dt;
    held |= t->hold_t >= 0.45f;
  } else t->hold_t = 0;
  bool look = held && show && !sw && !t->d.no_look;
  if (look && !t->looking) t->looks++;
  t->looking = look;
  ease(&t->look_a, look ? 1 : 0, 16, dt);
  bool any = t->shown_thing >= 0 && t->shown.title[0]; /* fading out after the focus left */
  if (any && t->alpha > 0.02f && t->look_a < 0.98f) {
    draw_box(t, sel, seat, t->alpha * (1 - t->look_a));
    t->shown_frames++;
  }
  if (any && t->look_a > 0.02f) draw_look(t, t->look_a);
  t->focus_dbg = show ? focus : -1, t->pointer_dbg = show && t->from_pointer;
  end_frame(t);
}

int bk_tip_focus(const bk_tip *t) { return t->have ? t->focus : -1; }
bool bk_tip_looking(const bk_tip *t) { return t->looking; }

void bk_tip_audit_reset(bk_tip *t) {
  memset(t->kind_seen, 0, sizeof t->kind_seen);
  t->ok = t->things = t->missing = t->zoom_missing = t->hover_missing = t->kinds_seen = 0;
}

/* ── the rules in words (a game's check) ── */
static int32_t rules_n, rules_missing, rules_ok;
static bool rules_published;
static void rules_publish(void) {
  if (rules_published) return;
  rules_published = true;
  cw_debug_i32("bk.tip_rules", &rules_n);
  cw_debug_i32("bk.tip_rules_missing", &rules_missing);
  cw_debug_i32("bk.tip_rules_ok", &rules_ok);
}
static int lower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
static bool is_digit(int c) { return c >= '0' && c <= '9'; }
/* does s hold the token (case-insensitive; a number token only as a whole number) */
static bool holds(const char *s, const char *tok, size_t n) {
  bool num = n > 0;
  for (size_t i = 0; i < n; i++) num &= is_digit(tok[i]) != 0;
  for (const char *p = s; *p; p++) {
    size_t i = 0;
    while (i < n && p[i] && lower((unsigned char)p[i]) == lower((unsigned char)tok[i])) i++;
    if (i < n) continue;
    if (num && ((p > s && is_digit(p[-1])) || is_digit(p[n]))) continue;
    return true;
  }
  return false;
}
static bool line_says(const char *line, const char *needle) {
  const char *p = needle;
  while (*p) {
    while (*p == ' ') p++;
    const char *e = p;
    while (*e && *e != ' ') e++;
    if (e > p && !holds(line, p, (size_t)(e - p))) return false;
    p = e;
  }
  return true;
}
bool bk_tip_says(const bk_tip_text *t, const char *needle) {
  if (!needle || !needle[0]) return true;
  if (line_says(t->title, needle)) return true;
  for (int i = 0; i < t->nlines; i++)
    if (line_says(t->lines[i], needle)) return true;
  return false;
}
void bk_tip_rule_expect(const bk_tip_text *t, const char *item, const char *needle) {
  rules_publish();
  rules_n++;
  if (!bk_tip_says(t, needle)) {
    if (rules_missing < 12) cw_info("bk_tip rules: %s does not say \"%s\"", item, needle);
    rules_missing++;
  }
  rules_ok = rules_n > 0 && rules_missing == 0;
}
bool bk_tip_rule_dropped(const char *item) {
  const char *d = cw_test_env("BK_TIP_DROP_RULE");
  return d && item && !strcmp(d, item);
}
bool bk_tip_rules_on(void) {
  const char *r = cw_test_env("BK_TIP_RULES");
  return r && strcmp(r, "0");
}
void bk_tip_rules_reset(void) {
  rules_publish();
  rules_n = rules_missing = rules_ok = 0;
}
int bk_tip_rules_missing(void) { return rules_missing; }
