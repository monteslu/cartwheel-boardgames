/* boardkit: the text audit (bk_audit.h). This file calls the engine's own functions: the redirects are undone here. */
#define BK_AUDIT_IMPL
#include "bk_audit.h"
#undef cw_r2d_text
#undef cw_prompt_text
#undef cw_r2d_begin
#undef cw_r2d_end
#undef cw_r2d_set_transform

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "cartwheel/debug.h"
#include "cartwheel/platform.h"

#define AUDIT_MAX 192
#define AUDIT_BYTES 32768

typedef struct audit_text {
  float x0, y0, x1, y1; /* share of the canvas */
  float px;             /* em size at 1080 lines */
  cw_color c, o;        /* fill; outline (o.a 0: none) */
  float ow;             /* outline width as a share of the size */
  bool prompt;
  char t[33];
  char at[40];
} audit_text;

static struct {
  bool registered, on;
  int checked_frame; /* the frame the switch was last read in */
  uint64_t frame;
  bool window;  /* the open pass draws to the window */
  cw_xform2d xf;
  bool has_xf;
  audit_text list[AUDIT_MAX];
  int n, dropped;
  char json[AUDIT_BYTES];
} A = { .checked_frame = -1 };

static void reg(void) {
  if (A.registered) return;
  A.registered = true;
  A.json[0] = 0;
  cw_debug_bytes("bk.contrast", A.json, AUDIT_BYTES);
}

static bool on(void) {
  reg();
  uint64_t f = cw_frame_index();
  if ((int)(f & 0x7fffffff) != A.checked_frame) {
    A.checked_frame = (int)(f & 0x7fffffff);
    const char *v = cw_test_env("BK_CONTRAST_AUDIT");
    A.on = v && v[0] == '1';
  }
  return A.on;
}

static cw_vec2 xf_pt(float x, float y) {
  if (!A.has_xf) return cw_v2(x, y);
  const cw_xform2d *m = &A.xf;
  return cw_v2(m->a * x + m->c * y + m->tx, m->b * x + m->d * y + m->ty);
}

static float xf_scale(void) { return A.has_xf ? sqrtf(fabsf(A.xf.a * A.xf.d - A.xf.b * A.xf.c)) : 1.0f; }

static void note(float x, float y, float w, float h, float em, cw_color c, cw_color o, float ow, bool prompt, const char *s,
                 const char *file, int line) {
  if (!A.window || !on() || !s || !*s) return;
  if (A.n == AUDIT_MAX) {
    A.dropped++;
    return;
  }
  cw_vec2 cv = cw_r2d_canvas_size();
  if (cv.x <= 0 || cv.y <= 0) return;
  cw_vec2 p[4] = { xf_pt(x, y), xf_pt(x + w, y), xf_pt(x, y + h), xf_pt(x + w, y + h) };
  float x0 = p[0].x, x1 = p[0].x, y0 = p[0].y, y1 = p[0].y;
  for (int i = 1; i < 4; i++) x0 = fminf(x0, p[i].x), x1 = fmaxf(x1, p[i].x), y0 = fminf(y0, p[i].y), y1 = fmaxf(y1, p[i].y);
  audit_text *e = &A.list[A.n++];
  e->x0 = x0 / cv.x, e->x1 = x1 / cv.x, e->y0 = y0 / cv.y, e->y1 = y1 / cv.y;
  e->px = em * xf_scale() / cv.y * 1080.0f;
  e->c = c, e->o = o, e->ow = ow, e->prompt = prompt;
  int k = 0;
  for (; s[k] && k < 32; k++) e->t[k] = s[k];
  while (k > 0 && ((unsigned char)e->t[k - 1] & 0xc0) == 0x80) k--; /* never cut a UTF-8 character */
  if (k > 0 && ((unsigned char)e->t[k - 1] & 0x80)) k--;
  e->t[k] = 0;
  const char *b = file ? strrchr(file, '/') : NULL;
  snprintf(e->at, sizeof e->at, "%s:%d", b ? b + 1 : file ? file : "?", line);
}

static void esc(char **w, char *end, const char *s) {
  for (; *s && *w < end - 8; s++) {
    unsigned char ch = (unsigned char)*s;
    if (ch == '"' || ch == '\\') *(*w)++ = '\\', *(*w)++ = (char)ch;
    else if (ch < 0x20) *(*w)++ = ' ';
    else *(*w)++ = (char)ch;
  }
}

static void publish(void) {
  char *w = A.json, *end = A.json + AUDIT_BYTES;
  int n = snprintf(w, (size_t)(end - w), "{\"frame\":%llu,\"dropped\":%d,\"texts\":[", (unsigned long long)A.frame, A.dropped);
  w += n;
  for (int i = 0; i < A.n && w < end - 512; i++) {
    const audit_text *e = &A.list[i];
    w += snprintf(w, (size_t)(end - w),
                  "%s{\"box\":[%.5f,%.5f,%.5f,%.5f],\"px\":%.2f,\"c\":[%.4f,%.4f,%.4f,%.4f],\"o\":[%.4f,%.4f,%.4f,%.4f],\"ow\":%.4f,"
                  "\"prompt\":%s,\"t\":\"",
                  i ? "," : "", (double)e->x0, (double)e->y0, (double)e->x1, (double)e->y1, (double)e->px, (double)e->c.r,
                  (double)e->c.g, (double)e->c.b, (double)e->c.a, (double)e->o.r, (double)e->o.g, (double)e->o.b, (double)e->o.a,
                  (double)e->ow, e->prompt ? "true" : "false");
    esc(&w, end, e->t);
    w += snprintf(w, (size_t)(end - w), "\",\"at\":\"");
    esc(&w, end, e->at);
    w += snprintf(w, (size_t)(end - w), "\"}");
  }
  snprintf(w, (size_t)(end - w), "]}");
}

void bk__audit_begin(const cw_r2d_pass_desc *d) {
  A.window = !d || CW_HANDLE_IS_NULL(d->target);
  A.has_xf = false;
  if (A.window && on() && cw_frame_index() != A.frame) A.frame = cw_frame_index(), A.n = 0, A.dropped = 0;
  cw_r2d_begin(d);
}

void bk__audit_end(void) {
  cw_r2d_end();
  if (A.window && A.on) publish();
  A.window = false;
}

void bk__audit_set_transform(const cw_xform2d *m) {
  A.has_xf = m != NULL;
  if (m) A.xf = *m;
  cw_r2d_set_transform(m);
}

cw_text_metrics bk__audit_text(const char *file, int line, cw_font f, const char *s, cw_vec2 p, const cw_text_style *st) {
#if !defined(NDEBUG) && !defined(CW_TEXT_NO_CALLER)
  cw__text_caller(file, line);
#endif
  cw_text_metrics m = cw_r2d_text(f, s, p, st);
  if (A.window && A.on) {
    cw_text_style z = { 0 };
    const cw_text_style *t = st ? st : &z;
    cw_color c = t->color;
    if (c.r == 0 && c.g == 0 && c.b == 0 && c.a == 0) c = CW_WHITE;
    cw_color o = { 0, 0, 0, 0 };
    float ow = 0, em = t->size > 0 ? cw_text_drawn_size(f, t->size) : m.line_height;
    if (t->outline_width > 0) {
      o = t->outline_color;
      if (o.r == 0 && o.g == 0 && o.b == 0 && o.a == 0) o = (cw_color){ 0, 0, 0, 1 };
      ow = t->size > 0 ? t->outline_width / t->size : 0;
    }
    float w = m.width;
    if (t->wrap_width > 0 && t->align != CW_ALIGN_LEFT) w = fmaxf(w, t->wrap_width);
    note(p.x, p.y, w, m.height, em, c, o, ow, false, s, file, line);
  }
  return m;
}

cw_vec2 bk__audit_prompt_text(const char *file, int line, cw_font f, const char *text, int player, cw_vec2 pos, float size,
                              cw_color color, cw_text_align align) {
  cw_vec2 b = cw_prompt_text(f, text, player, pos, size, color, align);
  if (A.window && A.on) {
    float x = align == CW_ALIGN_CENTER ? pos.x - b.x * 0.5f : align == CW_ALIGN_RIGHT ? pos.x - b.x : pos.x;
    /* the engine gives prompt words a dark outline of its own */
    note(x, pos.y, b.x, b.y, cw_text_drawn_size(f, size), color, (cw_color){ 0.03f, 0.03f, 0.03f, 0.85f }, 0.1f, true, text, file, line);
  }
  return b;
}
