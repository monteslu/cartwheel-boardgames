/* Cinder Run's effects: dust behind every car, fire and smoke on wrecks, heat over the lava vents, sparks where metal
 * meets metal, the blast when a car goes up, the ash cloud where the road falls away. All on the fixed step (the
 * engine's GPU particles), render only: nothing here feeds the rules. A blast's light swells and fades (the engine's
 * explosion kit: one smooth rise and fall, never a flicker) and the camera never moves; impacts rumble the pads. */
#ifndef CR_FX_H
#define CR_FX_H

#include <stdbool.h>

#include "cartwheel/scene.h"
#include "rules.h"

void fx_init(cw_node world);
/* a car's dust: on while it drives (speed 0..1), at its tail */
void fx_dust(int car, bool on, t3_vec3 at, float speed);
/* a wreck's fire and smoke (on while the wreck is on the road) */
void fx_fire(int car, bool on, t3_vec3 at);
/* heat and a thin smoke over a lava vent (slot 0..CR_FX_VENTS-1) */
#define CR_FX_VENTS 10
void fx_vent(int slot, bool on, t3_vec3 at);
/* one-shots */
void fx_sparks(t3_vec3 at, t3_vec3 dir);
void fx_puff(t3_vec3 at, float size); /* a cloud of dust (a boulder landing, a car spinning on a slick) */
void fx_muzzle(t3_vec3 at, t3_vec3 dir);
void fx_explode(t3_vec3 at);
/* the ash wall where the rear section falls away (x: the section's rear edge) */
void fx_collapse(t3_vec3 at);
int fx_explosions(void);

#endif
