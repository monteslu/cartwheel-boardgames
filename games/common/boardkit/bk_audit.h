/* boardkit: the text audit behind the contrast check (bk_contrast.h, tests/contrast.mjs).
 *
 * bk_add_app compiles every source of a game (and the kit's) with this header included first, so the game's
 * cw_r2d_text and cw_prompt_text calls go through the kit, which draws them exactly as the engine would and, while
 * the test switch BK_CONTRAST_AUDIT is "1", notes each text drawn to the window this frame: its box as a share of
 * the canvas, its colour, its outline, its size at 1080 lines, its first characters and the file and line that drew
 * it. The note is the debug field `bk.contrast` (JSON text), rewritten at the end of every window pass, so a test
 * that screenshots a frame and reads the field without stepping gets the boxes and colours of that very frame; the
 * frame's pixels say what each text sits on. Text drawn into a render target (a card face) is not HUD text and is
 * left out. Off (the default) it costs a flag test per call.
 *
 * Nothing here reaches the simulation. A game needs no code for it. */
#ifndef BK_AUDIT_H
#define BK_AUDIT_H

#include "cartwheel/prompt.h"
#include "cartwheel/render2d.h"

#ifdef __cplusplus
extern "C" {
#endif

/* (file and line first: a call's arguments may hold compound literals, whose commas a fixed-arity macro would split) */
cw_text_metrics bk__audit_text(const char *file, int line, cw_font f, const char *s, cw_vec2 p, const cw_text_style *st);
cw_vec2 bk__audit_prompt_text(const char *file, int line, cw_font f, const char *text, int player, cw_vec2 pos, float size,
                              cw_color color, cw_text_align align);
void bk__audit_begin(const cw_r2d_pass_desc *d);
void bk__audit_end(void);
void bk__audit_set_transform(const cw_xform2d *m);

#ifdef __cplusplus
}
#endif

#ifndef BK_AUDIT_IMPL
#undef cw_r2d_text
#define cw_r2d_text(...) bk__audit_text(__FILE__, __LINE__, __VA_ARGS__)
#define cw_prompt_text(...) bk__audit_prompt_text(__FILE__, __LINE__, __VA_ARGS__)
#define cw_r2d_begin(...) bk__audit_begin(__VA_ARGS__)
#define cw_r2d_end() bk__audit_end()
#define cw_r2d_set_transform(...) bk__audit_set_transform(__VA_ARGS__)
#endif

#endif
