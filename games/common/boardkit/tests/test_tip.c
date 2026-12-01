/* bk_tip: the tooltip's pure parts and its audit (no window, no GPU).
 *
 * Placement (a thing inside a keep-out takes the whole keep-out), over a sweep of thing positions and sizes and box sizes on a 1920 x 1080 canvas: the box lies on the
 * canvas and never overlaps the thing it describes (whenever some side fits); near the right edge it flips to the
 * left; with the person's panel to the right of a thing it goes elsewhere instead of covering the panel.
 * Contrast: the box's ink on its paper is at least WCAG 4.5:1.
 * Audit: a game whose describe gives every thing words, and its face kinds a close-up, passes (bk.tip_ok 1) with
 * every inventory kind seen; HUD regions the pointer rests on count.
 *
 * CONTROLS that must fail: a box centred on its thing (what a naive tooltip does) is caught by the overlap check;
 * mid grey on mid grey is under 4.5:1; one kind's words removed from describe, and one face kind's close-up
 * removed, each drop bk.tip_ok to 0; a kind left out of the inventory drops it too. */
#include <math.h>
#include <string.h>

#include "boardkit/bk_tip.h"
#include "check.h"

static bool overlaps(cw_rect a, cw_rect b) {
  return a.x + 0.01f < b.x + b.w && b.x + 0.01f < a.x + a.w && a.y + 0.01f < b.y + b.h && b.y + 0.01f < a.y + a.h;
}
static bool on_canvas(cw_vec2 c, cw_rect r) { return r.x >= -0.01f && r.y >= -0.01f && r.x + r.w <= c.x + 0.01f && r.y + r.h <= c.y + 0.01f; }

/* the placement rules over a sweep; place == NULL: the naive centred box (the control) */
static int placement_broken(bool naive) {
  cw_vec2 cv = { 1920, 1080 };
  int bad = 0;
  for (float x = 0; x < 1900; x += 37)
    for (float y = 0; y < 1060; y += 29)
      for (int s = 0; s < 3; s++) {
        float tw = 40 + 60 * s, th = 40 + 90 * s;
        cw_rect thing = { x, y, tw, th };
        cw_vec2 box = { 300 + 80 * s, 180 + 160 * s };
        int side;
        cw_rect r = naive ? (cw_rect){ x + tw * 0.5f - box.x * 0.5f, y + th * 0.5f - box.y * 0.5f, box.x, box.y }
                          : bk_tip_place(cv, thing, box, NULL, 0, 20, &side);
        if (!naive && side == 4) continue; /* no side fits (a huge thing): checked below */
        bad += !on_canvas(cv, r) && !naive;
        bad += overlaps(r, thing);
      }
  return bad;
}

/* a pretend game: three cards (a face kind), a space, a score chip in the HUD */
static int mode; /* 0 all said, 1 the space's words removed, 2 a card's close-up removed, 3 a kind not in the inventory */
static void face(int thing, cw_rect r, void *user) { (void)thing, (void)r, (void)user; }
static bool describe(int thing, bk_tip_text *t, void *user) {
  (void)user;
  if (thing == BK_TIP_REGION + 0) {
    t->kind = mode == 3 ? "mystery" : "score";
    bk_tip_title(t, "Red's score");
    bk_tip_line(t, "12 points");
    return true;
  }
  if (thing == BK_TIP_REGION + 1) {
    t->kind = "space";
    if (mode == 1) return false;
    bk_tip_title(t, "Market square");
    bk_tip_line(t, "Trade two goods for one coin");
    return true;
  }
  if (thing >= BK_TIP_REGION + 2 && thing <= BK_TIP_REGION + 4) {
    t->kind = "card";
    bk_tip_title(t, "Copper mine");
    bk_tip_line(t, "Costs 3 coins, scores 2 points");
    if (!(mode == 2 && thing == BK_TIP_REGION + 3)) t->face = face, t->face_aspect = 0.7f;
    return true;
  }
  return false;
}

int main(void) {
  CHECK(placement_broken(false) == 0, "the box stays on the canvas and never covers its thing (sweep)");
  CONTROL(placement_broken(true) > 0, "a box centred on its thing covers it");

  cw_vec2 cv = { 1920, 1080 };
  int side;
  cw_rect thing = { 1840, 500, 60, 80 };
  cw_rect r = bk_tip_place(cv, thing, cw_v2(400, 300), NULL, 0, 20, &side);
  CHECK(side == 1 && r.x + r.w <= thing.x, "at the right edge the box flips to the left (side %d)", side);
  cw_rect mid = { 900, 500, 60, 80 }, panel = { 980, 300, 500, 500 };
  r = bk_tip_place(cv, mid, cw_v2(400, 300), &panel, 1, 20, &side);
  CHECK(!overlaps(r, panel) && !overlaps(r, mid), "with the person's panel to the right it goes elsewhere (side %d)", side);
  cw_rect part = { 120, 60, 60, 40 }, own = { 20, 10, 460, 160 };
  r = bk_tip_place(cv, part, cw_v2(400, 200), &own, 1, 20, &side);
  CHECK(!overlaps(r, own), "a thing inside the person's own panel: the box goes beside the whole panel (side %d)", side);
  cw_rect top = { 900, 4, 60, 60 };
  r = bk_tip_place(cv, top, cw_v2(400, 300), NULL, 0, 20, &side);
  CHECK(on_canvas(cv, r) && !overlaps(r, top), "a thing at the top edge: the box stays on screen");

  float c1 = bk_contrast(bk_tip_ink(), bk_tip_paper()), c2 = bk_contrast(bk_tip_ink_soft(), bk_tip_paper());
  CHECK(c1 >= 4.5f && c2 >= 4.5f, "ink on paper %.1f:1, soft ink %.1f:1 (WCAG 4.5:1)", c1, c2);
  CONTROL(bk_contrast(cw_hex(0x777777ff), cw_hex(0x8a8a8aff)) < 4.5f, "mid grey on mid grey is under 4.5:1");
  CHECK(fabsf(bk_contrast(CW_WHITE, CW_BLACK) - 21) < 0.05f, "white on black is 21:1");

  static const char *const KINDS[] = { "score", "space", "card", NULL };
  static const char *const FACES[] = { "card", NULL };
  bk_tip *tip = bk_tip_new(&(bk_tip_desc){ .describe = describe, .kinds = KINDS, .face_kinds = FACES });
  for (int i = 0; i < 5; i++) bk_tip_region(tip, i, (cw_rect){ 100.0f + 120 * i, 40, 100, 60 });
  mode = 0;
  CHECK(bk_tip_audit(tip, NULL, -1), "every thing has words, every card a close-up, every kind seen: ok");
  bk_tip_audit_reset(tip);
  mode = 1;
  CONTROL(!bk_tip_audit(tip, NULL, -1), "the space's description removed");
  bk_tip_audit_reset(tip);
  mode = 2;
  CONTROL(!bk_tip_audit(tip, NULL, -1), "one card's close-up removed");
  bk_tip_audit_reset(tip);
  mode = 3;
  CONTROL(!bk_tip_audit(tip, NULL, -1), "a kind left out of the inventory");
  bk_tip_audit_reset(tip);
  mode = 0;
  CHECK(bk_tip_audit(tip, NULL, -1), "back to whole: ok again");
  /* another inventory: a kind nothing on the table describes is never seen; a list without it is whole again */
  static const char *const MORE[] = { "score", "space", "card", "harbour", NULL };
  bk_tip_set_kinds(tip, MORE);
  CONTROL(!bk_tip_audit(tip, NULL, -1), "a new inventory with a kind nothing shows is not ok");
  bk_tip_set_kinds(tip, KINDS);
  CHECK(bk_tip_audit(tip, NULL, -1), "back to the first inventory: ok");
  /* the rules in words */
  bk_tip_text w;
  memset(&w, 0, sizeof w);
  bk_tip_title(&w, "Crate rack");
  bk_tip_line(&w, "Stores 4 crates of bottled soda");
  bk_tip_line(&w, "Draws 14 power");
  CHECK(bk_tip_says(&w, "4 crate") && bk_tip_says(&w, "STORES crates") && bk_tip_says(&w, "rack"), "a line holding every token says it");
  CONTROL(!bk_tip_says(&w, "4 power"), "a number matches only as a whole number (4 is not 14)");
  CONTROL(!bk_tip_says(&w, "4 crate power"), "the tokens must share one line");
  bk_tip_rules_reset();
  bk_tip_rule_expect(&w, "rack", "4 crate");
  bk_tip_rule_expect(&w, "rack", "14 power");
  CHECK(bk_tip_rules_missing() == 0, "both rules said: none missing");
  bk_tip_rule_expect(&w, "rack", "2 crew");
  CONTROL(bk_tip_rules_missing() == 1, "a rule the words leave out is counted missing");
  bk_tip_rules_reset();
  /* no_look: a game without the close look adds no look action (the one above, the control, has one) */
  CONTROL(!(bk_tip_look_action(tip) < 0), "a tooltip with the close look has no look action");
  bk_tip *plain = bk_tip_new(&(bk_tip_desc){ .describe = describe, .kinds = KINDS, .no_look = true });
  CHECK(bk_tip_look_action(plain) < 0 && !bk_tip_looking(plain), "no_look: no look action, never looking");
  bk_tip_free(plain);
  bk_tip_free(tip);
  return DONE("tip");
}
