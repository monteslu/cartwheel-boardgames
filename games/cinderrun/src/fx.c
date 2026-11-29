/* Cinder Run's effects (fx.h). */
#include "fx.h"

#include <stdio.h>

#include "cartwheel/explosions.h"
#include "cartwheel/particles.h"

static struct {
  cw_node world;
  cw_node dust[CR_MAX_CARS], fire[CR_MAX_CARS], smoke[CR_MAX_CARS], vent[CR_FX_VENTS];
  bool dust_on[CR_MAX_CARS], fire_on[CR_MAX_CARS], vent_on[CR_FX_VENTS];
  cw_node sparks, puff, muzzle, collapse;
  cw_node boom[2];
  int next_boom, booms;
} F;

typedef struct pdesc {
  const char *shape;
  float radius;
  t3_vec3 extents;
  int amount;
  float lifetime, lifetime_random, explosiveness;
  t3_vec3 dir;
  float spread, speed_min, speed_max;
  t3_vec3 gravity;
  float damping, turbulence;
  float size, size_random;
  const char *size_curve, *color_ramp;
  float energy;
  const char *blend, *draw_mode;
  float stretch, spin, soft;
  int bursts, seed;
  bool sort;
  float bounce;
  const char *texture; /* a 4 x 4 flipbook played over life (tools/make-fx-textures.mjs) */
} pdesc;

static cw_node particles(cw_node parent, const char *name, const pdesc *d) {
  cw_node n = cw_node_new("GPUParticles3D", name);
  cw_node_add_child(parent, n);
  cw_node_set(n, "emitting", cw_val_bool(false));
  cw_node_set(n, "amount", cw_val_int(d->amount));
  cw_node_set(n, "lifetime", cw_val_float(d->lifetime));
  if (d->lifetime_random > 0) cw_node_set(n, "lifetime_random", cw_val_float(d->lifetime_random));
  if (d->explosiveness > 0) cw_node_set(n, "explosiveness", cw_val_float(d->explosiveness));
  cw_node_set(n, "emission_shape", cw_val_enum(d->shape ? d->shape : "POINT"));
  if (d->radius > 0) cw_node_set(n, "emission_radius", cw_val_float(d->radius));
  if (d->extents.x > 0) cw_node_set(n, "emission_extents", cw_val_vec3(d->extents.x, d->extents.y, d->extents.z));
  cw_node_set(n, "direction", cw_val_vec3(d->dir.x, d->dir.y, d->dir.z));
  cw_node_set(n, "spread", cw_val_float(d->spread));
  cw_node_set(n, "speed_min", cw_val_float(d->speed_min));
  cw_node_set(n, "speed_max", cw_val_float(d->speed_max));
  cw_node_set(n, "gravity", cw_val_vec3(d->gravity.x, d->gravity.y, d->gravity.z));
  if (d->damping > 0) cw_node_set(n, "damping", cw_val_float(d->damping));
  if (d->turbulence > 0) cw_node_set(n, "turbulence", cw_val_float(d->turbulence)), cw_node_set(n, "turbulence_scale", cw_val_float(0.35));
  cw_node_set(n, "size", cw_val_float(d->size));
  if (d->size_random > 0) cw_node_set(n, "size_random", cw_val_float(d->size_random));
  if (d->size_curve) cw_node_set(n, "size_curve", cw_val_string(d->size_curve));
  if (d->color_ramp) cw_node_set(n, "color_ramp", cw_val_string(d->color_ramp));
  cw_node_set(n, "energy", cw_val_float(d->energy > 0 ? d->energy : 1));
  cw_node_set(n, "blend", cw_val_enum(d->blend ? d->blend : "ALPHA"));
  if (d->draw_mode) cw_node_set(n, "draw_mode", cw_val_enum(d->draw_mode));
  if (d->stretch > 0) cw_node_set(n, "stretch", cw_val_float(d->stretch));
  if (d->spin > 0) cw_node_set(n, "spin", cw_val_float(d->spin));
  if (d->soft > 0) cw_node_set(n, "soft_distance", cw_val_float(d->soft));
  if (d->bursts > 0) cw_node_set(n, "bursts", cw_val_int(d->bursts));
  if (d->sort) cw_node_set(n, "sort", cw_val_bool(true));
  if (d->bounce > 0) cw_node_set(n, "bounce", cw_val_float(d->bounce));
  if (d->texture) {
    cw_node_set(n, "texture", cw_val_string(d->texture));
    cw_node_set(n, "hframes", cw_val_int(4)), cw_node_set(n, "vframes", cw_val_int(4));
  }
  cw_node_set(n, "seed", cw_val_int(d->seed));
  return n;
}

/* the dust a car throws up: fine black-and-tan grit low behind it, rolling and thinning */
static const pdesc DUST = { .shape = "SPHERE", .radius = 0.12f, .amount = 48, .lifetime = 1.6f, .lifetime_random = 0.3f,
                            .dir = { -1, 0.6f, 0 }, .spread = 35, .speed_min = 0.4f, .speed_max = 1.3f, .gravity = { 0, 0.25f, 0 },
                            .damping = 1.6f, .turbulence = 0.6f, .size = 0.55f, .size_random = 0.4f,
                            .size_curve = "0 0.35, 0.4 1, 1 1.8",
                            .color_ramp = "0 0.36 0.31 0.27 0, 0.12 0.34 0.29 0.25 0.55, 0.6 0.28 0.25 0.23 0.32, 1 0.25 0.23 0.22 0",
                            .soft = 0.3f, .sort = false, .texture = "fx/puff.png" };
/* a wreck's fire: tongues of flame, added light */
static const pdesc FIRE = { .shape = "SPHERE", .radius = 0.16f, .amount = 40, .lifetime = 0.75f, .lifetime_random = 0.3f,
                            .dir = { 0, 1, 0 }, .spread = 18, .speed_min = 0.5f, .speed_max = 1.1f, .gravity = { 0, 0.9f, 0 },
                            .damping = 1.0f, .turbulence = 0.5f, .size = 0.42f, .size_random = 0.35f, .size_curve = "0 0.6, 0.3 1, 1 0.2",
                            .color_ramp = "0 1 0.7 0.3 0, 0.1 1 0.5 0.12 1, 0.6 0.85 0.22 0.04 0.7, 1 0.3 0.06 0.02 0",
                            .energy = 2.4f, .blend = "ADD", .soft = 0.2f, .texture = "fx/flame.png" };
/* its smoke: a dark column leaning with the wind */
static const pdesc SMOKE = { .shape = "SPHERE", .radius = 0.2f, .amount = 36, .lifetime = 3.2f, .lifetime_random = 0.3f,
                             .dir = { 0.15f, 1, 0 }, .spread = 14, .speed_min = 0.6f, .speed_max = 1.0f, .gravity = { 0.25f, 0.2f, -0.05f },
                             .damping = 0.6f, .turbulence = 0.8f, .size = 0.9f, .size_random = 0.4f, .size_curve = "0 0.4, 0.4 1.1, 1 2.2",
                             .color_ramp = "0 0.12 0.1 0.09 0, 0.1 0.1 0.09 0.08 0.75, 0.6 0.14 0.13 0.13 0.45, 1 0.2 0.2 0.2 0",
                             .soft = 0.4f, .sort = true, .texture = "fx/puff.png" };
/* a lava vent: heat shimmer as a faint ember glow rising */
static const pdesc VENT = { .shape = "BOX", .extents = { 0.3f, 0.02f, 0.3f }, .amount = 18, .lifetime = 1.6f, .lifetime_random = 0.4f,
                            .dir = { 0, 1, 0 }, .spread = 10, .speed_min = 0.25f, .speed_max = 0.6f, .gravity = { 0, 0.3f, 0 },
                            .turbulence = 0.4f, .size = 0.28f, .size_random = 0.5f, .size_curve = "0 0.5, 0.4 1, 1 1.6",
                            .color_ramp = "0 1 0.45 0.1 0, 0.2 0.9 0.3 0.06 0.45, 1 0.3 0.25 0.22 0", .energy = 1.6f, .blend = "ADD", .soft = 0.2f, .texture = "fx/puff.png" };
/* sparks: hot streaks that fall and bounce off the road */
static const pdesc SPARKS = { .shape = "POINT", .amount = 192, .lifetime = 0.7f, .lifetime_random = 0.4f, .explosiveness = 1,
                              .dir = { 0, 1, 0 }, .spread = 70, .speed_min = 2.5f, .speed_max = 6.5f, .gravity = { 0, -9.8f, 0 },
                              .damping = 0.6f, .size = 0.035f, .draw_mode = "STRETCHED", .stretch = 0.05f,
                              .color_ramp = "0 1 0.95 0.75 1, 0.5 1 0.55 0.15 1, 1 0.5 0.1 0.02 0", .energy = 6, .blend = "ADD",
                              .bursts = 4, .bounce = 0.35f };
/* a puff of ash and grit */
static const pdesc PUFF = { .shape = "SPHERE", .radius = 0.25f, .amount = 96, .lifetime = 1.8f, .lifetime_random = 0.3f, .explosiveness = 0.9f,
                            .dir = { 0, 1, 0 }, .spread = 80, .speed_min = 0.6f, .speed_max = 2.0f, .gravity = { 0, 0.2f, 0 },
                            .damping = 2.0f, .turbulence = 0.6f, .size = 0.8f, .size_random = 0.4f, .size_curve = "0 0.4, 0.3 1, 1 1.7",
                            .color_ramp = "0 0.35 0.31 0.28 0, 0.1 0.33 0.3 0.27 0.6, 1 0.27 0.25 0.24 0", .soft = 0.4f, .bursts = 4, .texture = "fx/puff.png" };
/* a muzzle flash: a short cone of fire */
static const pdesc MUZZLE = { .shape = "POINT", .amount = 48, .lifetime = 0.22f, .explosiveness = 1, .dir = { 1, 0, 0 }, .spread = 12,
                              .speed_min = 3, .speed_max = 7, .damping = 6, .size = 0.25f, .size_random = 0.4f, .size_curve = "0 1, 1 0.1",
                              .color_ramp = "0 1 0.9 0.6 1, 0.5 1 0.5 0.1 0.8, 1 0.4 0.1 0 0", .energy = 4, .blend = "ADD", .bursts = 3, .texture = "fx/flame.png" };
/* the ash wall where the rear section collapses */
static const pdesc COLLAPSE = { .shape = "BOX", .extents = { 0.4f, 0.1f, 4.6f }, .amount = 320, .lifetime = 2.6f, .lifetime_random = 0.3f,
                                .explosiveness = 0.6f, .dir = { -0.2f, 1, 0 }, .spread = 30, .speed_min = 0.8f, .speed_max = 2.6f,
                                .gravity = { -0.3f, 0.15f, 0 }, .damping = 1.2f, .turbulence = 0.9f, .size = 1.3f, .size_random = 0.4f,
                                .size_curve = "0 0.3, 0.3 1, 1 1.8",
                                .color_ramp = "0 0.3 0.27 0.25 0, 0.1 0.28 0.25 0.23 0.7, 0.7 0.22 0.2 0.19 0.4, 1 0.2 0.19 0.18 0",
                                .soft = 0.5f, .bursts = 2, .sort = true, .texture = "fx/puff.png" };

/* the blast: a fireball, smoke, sparks, debris, a ground ring; its light swells and fades */
static cw_node boom(cw_node parent, int k) {
  char nm[24];
  snprintf(nm, sizeof nm, "Boom%d", k);
  cw_node b = cw_node_new("Explosion3D", nm);
  cw_node_add_child(parent, b);
  cw_node_set(b, "duration", cw_val_float(3.5));
  cw_node_set(b, "flash_energy", cw_val_float(26));
  cw_node_set(b, "flash_color", cw_val_color(1, 0.55f, 0.2f, 1));
  cw_node_set(b, "flash_range", cw_val_float(7));
  cw_node_set(b, "flash_rise", cw_val_float(0.12));
  cw_node_set(b, "flash_duration", cw_val_float(1.1));
  cw_node_set(b, "scorch_size", cw_val_float(1.6));
  cw_node_set(b, "scorch_texture", cw_val_string("fx/scorch.png"));
  cw_node_set(b, "shake_amount", cw_val_float(1));
  cw_node_set(b, "shake_radius", cw_val_float(12));
  cw_node_set(b, "shake_time", cw_val_float(0.6));
  pdesc ball = { .shape = "SPHERE", .radius = 0.35f, .amount = 64, .lifetime = 1.3f, .lifetime_random = 0.3f, .explosiveness = 0.9f,
                 .dir = { 0, 1, 0 }, .spread = 180, .speed_min = 0.6f, .speed_max = 2.2f, .gravity = { 0, 1.4f, 0 }, .damping = 2.4f,
                 .turbulence = 0.6f, .size = 1.5f, .size_random = 0.35f, .size_curve = "0 0.4, 0.25 1, 1 1.3",
                 .color_ramp = "0 1 0.5 0.15 0, 0.04 1 0.38 0.07 0.9, 0.4 0.75 0.15 0.02 0.75, 1 0.15 0.03 0.01 0", .energy = 1.7f, .blend = "ADD",
                 .soft = 0.3f, .seed = 11 + k, .texture = "fx/puff.png" };
  pdesc smoke = { .shape = "SPHERE", .radius = 0.4f, .amount = 40, .lifetime = 3.2f, .lifetime_random = 0.3f, .explosiveness = 0.8f,
                  .dir = { 0, 1, 0 }, .spread = 100, .speed_min = 0.8f, .speed_max = 2.8f, .gravity = { 0.2f, 0.7f, 0 }, .damping = 1.2f,
                  .turbulence = 1.0f, .size = 1.5f, .size_random = 0.35f, .size_curve = "0 0.4, 0.3 1, 1 1.8",
                  .color_ramp = "0 0.08 0.06 0.05 0, 0.2 0.08 0.065 0.055 0, 0.35 0.09 0.08 0.075 0.85, 0.7 0.12 0.11 0.11 0.6, 1 0.15 0.15 0.15 0", .soft = 0.5f,
                  .sort = true, .seed = 21 + k, .texture = "fx/puff.png" };
  pdesc sparks = SPARKS;
  sparks.bursts = 0, sparks.amount = 140, sparks.spread = 180, sparks.speed_max = 8, sparks.energy = 3, sparks.seed = 31 + k;
  pdesc debris = { .shape = "SPHERE", .radius = 0.15f, .amount = 24, .lifetime = 1.6f, .explosiveness = 1, .dir = { 0, 1, 0 },
                   .spread = 60, .speed_min = 3, .speed_max = 7, .gravity = { 0, -9.8f, 0 }, .size = 0.12f, .size_random = 0.6f,
                   .draw_mode = "MESH", .blend = "OPAQUE", .spin = 6, .bounce = 0.3f, .seed = 41 + k };
  const pdesc *parts[4] = { &ball, &smoke, &sparks, &debris };
  static const char *const NAMES[4] = { "Ball", "Smoke", "Sparks", "Debris" };
  for (int i = 0; i < 4; i++) {
    cw_node p = particles(b, NAMES[i], parts[i]);
    cw_node_set(p, "one_shot", cw_val_bool(true));
    if (i == 3) cw_node_set(p, "mesh_primitive", cw_val_enum("BOX")), cw_node_set(p, "color", cw_val_color(0.08f, 0.07f, 0.065f, 1));
  }
  cw_node w = cw_node_new("Shockwave3D", "Wave");
  cw_node_add_child(b, w);
  cw_node_set(w, "autostart", cw_val_bool(false));
  cw_node_set(w, "ground", cw_val_bool(true));
  cw_node_set(w, "max_radius", cw_val_float(3.2));
  cw_node_set(w, "duration", cw_val_float(0.7));
  cw_node_set(w, "thickness", cw_val_float(0.6));
  cw_node_set(w, "strength", cw_val_float(0.35));
  return b;
}

void fx_init(cw_node world) {
  F.world = world;
  cw_node root = cw_node_new("Node3D", "Fx");
  cw_node_add_child(world, root);
  for (int c = 0; c < CR_MAX_CARS; c++) {
    char nm[24];
    pdesc d = DUST;
    d.seed = 100 + c;
    snprintf(nm, sizeof nm, "Dust%d", c);
    F.dust[c] = particles(root, nm, &d);
    pdesc f = FIRE;
    f.seed = 200 + c;
    snprintf(nm, sizeof nm, "Fire%d", c);
    F.fire[c] = particles(root, nm, &f);
    pdesc s = SMOKE;
    s.seed = 300 + c;
    snprintf(nm, sizeof nm, "Smoke%d", c);
    F.smoke[c] = particles(root, nm, &s);
  }
  for (int i = 0; i < CR_FX_VENTS; i++) {
    char nm[24];
    pdesc v = VENT;
    v.seed = 400 + i;
    snprintf(nm, sizeof nm, "Vent%d", i);
    F.vent[i] = particles(root, nm, &v);
  }
  F.sparks = particles(root, "Sparks", &SPARKS);
  F.puff = particles(root, "Puff", &PUFF);
  F.muzzle = particles(root, "Muzzle", &MUZZLE);
  F.collapse = particles(root, "Collapse", &COLLAPSE);
  for (int k = 0; k < 2; k++) F.boom[k] = boom(root, k);
}

static void toggle(cw_node n, bool *was, bool on, t3_vec3 at) {
  if (on) cw_node3d_set_position(n, at);
  if (on != *was) cw_node_set(n, "emitting", cw_val_bool(on)), *was = on;
}

void fx_dust(int car, bool on, t3_vec3 at, float speed) {
  toggle(F.dust[car], &F.dust_on[car], on, at);
  if (on) cw_node_set(F.dust[car], "speed_scale", cw_val_float(0.6f + 0.6f * speed));
}
void fx_fire(int car, bool on, t3_vec3 at) {
  bool was = F.fire_on[car];
  toggle(F.fire[car], &F.fire_on[car], on, at);
  bool w2 = was;
  toggle(F.smoke[car], &w2, on, (t3_vec3){ at.x, at.y + 0.25f, at.z });
}
void fx_vent(int slot, bool on, t3_vec3 at) { toggle(F.vent[slot], &F.vent_on[slot], on, at); }
void fx_sparks(t3_vec3 at, t3_vec3 dir) { cw_particles_burst(F.sparks, at, dir); }
void fx_puff(t3_vec3 at, float size) {
  (void)size;
  cw_particles_burst(F.puff, at, (t3_vec3){ 0, 1, 0 });
}
void fx_muzzle(t3_vec3 at, t3_vec3 dir) { cw_particles_burst(F.muzzle, at, dir); }
void fx_collapse(t3_vec3 at) { cw_particles_burst(F.collapse, at, (t3_vec3){ -0.2f, 1, 0 }); }
void fx_explode(t3_vec3 at) {
  cw_node b = F.boom[F.next_boom];
  F.next_boom ^= 1;
  cw_node3d_set_position(b, at);
  cw_explosion_fire(b);
  F.booms++;
}
int fx_explosions(void) { return F.booms; }
