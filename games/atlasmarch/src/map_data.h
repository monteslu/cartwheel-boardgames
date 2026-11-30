/* Atlas March board: made by tools/gen-map.mjs (do not edit). Regions, continents, who touches whom, where each
 * army and name stands on the table (world units: x east, z south, board centred on 0). */
#ifndef AM_MAP_DATA_H
#define AM_MAP_DATA_H

#include <stdint.h>

#define AM_NTERR 42
#define AM_NCONT 6
#define AM_NSEA 17
#define AM_BOARD_W 24.000f
#define AM_BOARD_D 11.925f

typedef struct am_terr_def { const char *name; int cont, design; float x, z, lx, lz; } am_terr_def;
typedef struct am_cont_def { const char *name; int first, count, bonus; uint32_t rgb; float lx, lz; } am_cont_def;

static const am_terr_def AM_TERRS[AM_NTERR] = {
  { "Klondike", 0, 1, -10.733f, -3.300f, -10.733f, -2.800f },
  { "Barrens", 0, 0, -7.733f, -3.517f, -7.733f, -3.017f },
  { "Thule", 0, 0, -3.534f, -4.474f, -3.534f, -3.974f },
  { "Prairies", 0, 1, -8.200f, -2.408f, -8.200f, -1.908f },
  { "Laurentia", 0, 1, -5.667f, -2.047f, -5.667f, -1.547f },
  { "Cascadia", 0, 2, -8.333f, -1.134f, -8.333f, -0.634f },
  { "Appalachia", 0, 0, -6.600f, -0.901f, -5.185f, -0.851f },
  { "Mesoamerica", 0, 1, -7.533f, 0.123f, -6.030f, 0.173f },
  { "Llanos", 1, 1, -5.333f, 1.283f, -4.268f, 1.333f },
  { "Andes", 1, 2, -5.667f, 2.352f, -5.667f, 2.852f },
  { "Amazonia", 1, 1, -4.467f, 1.817f, -3.227f, 1.867f },
  { "Cerrado", 1, 2, -3.867f, 2.691f, -3.867f, 3.191f },
  { "Pampas", 1, 1, -5.067f, 4.191f, -5.067f, 4.691f },
  { "Albion", 2, 0, -1.376f, -2.306f, -1.376f, -3.206f },
  { "Nordland", 2, 2, 0.363f, -3.710f, 0.363f, -3.210f },
  { "Iberia", 2, 1, -1.368f, -0.869f, -0.303f, -0.819f },
  { "Gallia", 2, 1, -1.058f, -1.457f, 0.007f, -1.407f },
  { "Danubia", 2, 1, 0.383f, -1.970f, 1.536f, -1.920f },
  { "Adriatic", 2, 1, 0.898f, -0.920f, -0.112f, -0.420f },
  { "Sarmatia", 2, 0, 2.143f, -2.408f, 3.383f, -2.358f },
  { "Maghreb", 3, 0, -0.454f, 0.044f, -1.607f, 0.094f },
  { "Sahel", 3, 2, -0.762f, 0.753f, -0.762f, 1.253f },
  { "Nile", 3, 2, 1.323f, 0.466f, 1.323f, 0.966f },
  { "Horn", 3, 0, 1.804f, 1.491f, 1.804f, 1.991f },
  { "Equatoria", 3, 0, 0.667f, 1.956f, 0.667f, 2.456f },
  { "Kalahari", 3, 2, 0.867f, 3.314f, 0.867f, 3.814f },
  { "Levant", 4, 2, 1.961f, -0.660f, 1.961f, -1.560f },
  { "Arabia", 4, 0, 2.375f, 0.238f, 3.440f, 0.288f },
  { "Persia", 4, 2, 2.864f, -0.487f, 3.929f, -0.437f },
  { "Turan", 4, 1, 3.757f, -1.701f, 3.757f, -1.201f },
  { "Hindustan", 4, 2, 4.467f, 0.263f, 4.467f, 0.763f },
  { "Indochina", 4, 1, 6.000f, 0.539f, 7.327f, 0.589f },
  { "Yangtze", 4, 0, 6.667f, -0.233f, 6.667f, -1.133f },
  { "Gobi", 4, 2, 6.200f, -1.619f, 6.200f, -2.519f },
  { "Tibet", 4, 0, 5.000f, -0.749f, 5.000f, -1.649f },
  { "Taiga", 4, 2, 4.734f, -3.091f, 4.734f, -3.991f },
  { "Okhotsk", 4, 2, 8.600f, -3.300f, 8.600f, -2.800f },
  { "Honshu", 4, 2, 8.467f, -0.863f, 8.467f, -0.363f },
  { "Sunda", 5, 0, 6.867f, 1.750f, 6.867f, 2.250f },
  { "Papua", 5, 0, 8.800f, 2.084f, 8.800f, 2.584f },
  { "Outback", 5, 0, 7.533f, 3.385f, 7.533f, 3.885f },
  { "Coral Coast", 5, 1, 8.933f, 3.456f, 8.933f, 4.336f },
};
static const am_cont_def AM_CONTS[AM_NCONT] = {
  { "North America", 0, 8, 4, 0xc9a25a, -9.800f, 0.052f },
  { "South America", 8, 5, 3, 0x8fae5a, -7.533f, 3.173f },
  { "Europe", 13, 7, 4, 0x6f9bb8, -2.684f, -1.693f },
  { "Africa", 20, 6, 4, 0xc9824e, -2.200f, 2.218f },
  { "Asia", 26, 12, 8, 0xa8a14e, 10.333f, -0.978f },
  { "Oceania", 38, 4, 2, 0xa47fae, 10.733f, 3.314f },
};
/* neighbours of each region, a bit each */
static const uint64_t AM_ADJ[AM_NTERR] = {
  0x0100000002aull,
  0x0000000001dull,
  0x00000002012ull,
  0x00000000073ull,
  0x0000000004eull,
  0x000000000c9ull,
  0x000000000b8ull,
  0x00000000160ull,
  0x00000000680ull,
  0x00000001d00ull,
  0x00000200b00ull,
  0x00000001600ull,
  0x00000000a00ull,
  0x00000014004ull,
  0x000000a2000ull,
  0x00000110000ull,
  0x0000006a000ull,
  0x000000d4000ull,
  0x000041b0000ull,
  0x00824064000ull,
  0x00000648000ull,
  0x00001500400ull,
  0x0000db00000ull,
  0x0000b400000ull,
  0x00002e00000ull,
  0x00001800000ull,
  0x000184c0000ull,
  0x00014c00000ull,
  0x0046c000000ull,
  0x00c10080000ull,
  0x00490000000ull,
  0x04540000000ull,
  0x04680000000ull,
  0x03d00000000ull,
  0x00bf0000000ull,
  0x01620080000ull,
  0x02a00000001ull,
  0x01200000000ull,
  0x18180000000ull,
  0x24000000000ull,
  0x24000000000ull,
  0x18000000000ull,
};
/* the sea lanes (the table draws them; the strait across the edge is the first) */
static const uint8_t AM_SEA[AM_NSEA][2] = {
  { 0, 36 }, { 2, 1 }, { 2, 4 }, { 2, 13 }, { 13, 16 }, { 13, 14 }, { 15, 20 }, { 18, 20 }, { 23, 27 }, { 27, 28 }, { 10, 21 }, { 31, 38 }, { 32, 38 }, { 33, 37 }, { 36, 37 }, { 38, 40 }, { 39, 41 },
};

#endif
