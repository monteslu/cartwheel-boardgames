/* Hoardwake: the table in 3D. The wooden table, the board slab wearing the warren picture with the rock it is carved
 * into (rooms, tunnels, the deep line's groove), stones round the rooms, the props (crystal caves, shops, treasures on
 * their pedestals, cache chests, padlocks on locked tunnels, the gate), the dragon asleep on its hoard beyond the
 * depths with its bag and the noise tray, and the pieces the view moves (burglars, noise cubes). The models come from
 * models/hoardwake.blend (assets/models/hoardwake.glb). */
#ifndef HG_BOARD_H
#define HG_BOARD_H

#include "cartwheel/scene.h"
#include "rules.h"
#include "three.h"

/* the models in hoardwake.glb, and their material slots */
enum { HB_DRAGON_BODY, HB_DRAGON_HEAD, HB_DRAGON_WINGS, HB_HOARD, HB_BURGLAR0, HB_BURGLAR1, HB_BURGLAR2, HB_BURGLAR3, HB_CRYSTALS,
       HB_CHEST, HB_CHEST_BIG, HB_PEDESTAL, HB_ART5, HB_ART7, HB_ART10, HB_ART15, HB_ART20, HB_ART25, HB_ART30, HB_SHOP,
       HB_PADLOCK, HB_GATE, HB_RIM0, HB_RIM1, HB_RIM2, HB_MODELS };
enum { HB_BASE, HB_SHINY, HB_SEAT, HB_GLOW, HB_GEM, HB_WING, HB_SLOTS };
/* where the dragon's neck leaves its shoulders, in the dragon's own units: the head model's origin, which it lifts about */
#define HB_HEAD_PIVOT_X 1.6f
#define HB_HEAD_PIVOT_Y 1.35f
#define HB_HEAD_PIVOT_Z (-0.75f)

#define HB_FLOOR_Y 0.115f  /* the board picture's top: the warren's floor */
#define HB_TABLE_Y (-0.2f) /* the table top round the board */
#define HB_MAX_PROPS 64
typedef struct hb_prop { cw_node node; int model; float ground; } hb_prop;

typedef struct hb_board {
  cw_node root;
  cw_node treasure[HW_ROOMS]; /* the gem on its pedestal (hidden once taken) */
  cw_node cache[HW_ROOMS];    /* the chest (hidden once opened) */
  cw_node dragon, dragon_head, dragon_body, dragon_wings, bag;
  int treasure_model[HW_ROOMS];
  hb_prop prop[HB_MAX_PROPS]; /* every prop that stands on something, and where its ground is (the grounding check) */
  int nprops;
  t3_material *eye_mat; /* the dragon's eyes: they brighten while it is awake */
  t3_vec3 bag_at, tray_at, dragon_at, spent_at;
} hb_board;

void hb_build(hb_board *b, cw_node parent);
cw_node hb_mesh_node(cw_node parent, const char *name, t3_geometry *geo, t3_material *mat, bool cast, bool receive);
cw_node hb_group(cw_node parent, const char *name);
/* a burglar figure in a seat colour, variant 0..3 its tool (its feet at the node's origin) */
cw_node hb_burglar(cw_node parent, const char *name, uint32_t rgb, int variant);
/* a model of hoardwake.glb as a group, one mesh per slot; mats[slot] (may be NULL) overrides a slot's material */
cw_node hb_model(cw_node parent, const char *name, int model, t3_material *const *mats, bool cast);
t3_geometry *hb_model_part(int model, int slot);
/* the lowest point of a model placed at a node, in world units */
float hb_model_bottom(cw_node n, int model);
/* where a room's treasure rests on its pedestal */
t3_vec3 hb_treasure_rest(int room);
float hb_pedestal_top(void); /* the pedestals' top, where the treasures stand */
float hb_treasure_scale(int room); /* its size there (carried, it shows at 0.6 of it) */
/* the crystal caves' slow glow, each frame */
void hb_crystal_glow(float time);
/* a noise cube (owner: 0..3 a seat colour, 4 the dragon's black) */
cw_node hb_cube(cw_node parent, int owner);
/* a treasure's gem colour by its points */
uint32_t hb_gem_rgb(int value);

#endif
