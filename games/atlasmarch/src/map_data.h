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
  { "Klondike", 0, 1, -10.725f, -3.288f, -10.725f, -2.728f },
  { "Barrens", 0, 0, -7.725f, -3.521f, -7.725f, -4.131f },
  { "Thule", 0, 0, -3.525f, -4.454f, -3.525f, -3.894f },
  { "Prairies", 0, 1, -8.192f, -2.654f, -8.192f, -2.094f },
  { "Laurentia", 0, 1, -5.658f, -2.054f, -5.658f, -2.664f },
  { "Cascadia", 0, 2, -8.358f, -1.254f, -8.358f, -0.694f },
  { "Appalachia", 0, 0, -6.225f, -0.921f, -6.225f, -0.361f },
  { "Mesoamerica", 0, 1, -7.525f, 0.212f, -7.525f, 0.772f },
  { "Llanos", 1, 1, -5.325f, 1.279f, -5.325f, 0.669f },
  { "Andes", 1, 2, -5.758f, 2.346f, -5.758f, 2.906f },
  { "Amazonia", 1, 1, -4.458f, 1.712f, -4.458f, 2.272f },
  { "Cerrado", 1, 2, -3.625f, 2.879f, -3.625f, 3.439f },
  { "Pampas", 1, 1, -5.058f, 4.213f, -5.058f, 4.773f },
  { "Albion", 2, 0, -1.725f, -2.488f, -1.725f, -3.098f },
  { "Nordland", 2, 2, 0.008f, -4.121f, 0.008f, -3.561f },
  { "Iberia", 2, 1, -1.925f, -0.821f, -1.925f, -0.261f },
  { "Gallia", 2, 1, -1.125f, -1.288f, -1.125f, -1.898f },
  { "Danubia", 2, 1, 0.042f, -2.388f, 0.042f, -2.998f },
  { "Adriatic", 2, 1, 0.708f, -0.954f, 0.708f, -0.394f },
  { "Sarmatia", 2, 0, 2.375f, -3.021f, 2.375f, -2.461f },
  { "Maghreb", 3, 0, -0.792f, -0.054f, -0.792f, 0.506f },
  { "Sahel", 3, 2, -0.958f, 1.079f, -0.958f, 1.639f },
  { "Nile", 3, 2, 1.508f, 0.746f, 1.508f, 0.136f },
  { "Horn", 3, 0, 1.908f, 1.546f, 1.908f, 2.106f },
  { "Equatoria", 3, 0, 0.442f, 2.079f, 0.442f, 2.639f },
  { "Kalahari", 3, 2, 0.875f, 3.346f, 0.875f, 3.906f },
  { "Levant", 4, 2, 2.675f, -0.388f, 2.675f, -0.998f },
  { "Arabia", 4, 0, 2.842f, 0.379f, 2.842f, 0.939f },
  { "Persia", 4, 2, 3.975f, -0.354f, 3.975f, 0.206f },
  { "Turan", 4, 1, 4.075f, -2.121f, 4.075f, -1.561f },
  { "Hindustan", 4, 2, 4.475f, 0.946f, 4.475f, 1.506f },
  { "Indochina", 4, 1, 5.975f, 0.546f, 5.975f, 1.106f },
  { "Yangtze", 4, 0, 6.875f, -0.654f, 6.875f, -0.094f },
  { "Gobi", 4, 2, 6.275f, -1.788f, 6.275f, -1.228f },
  { "Tibet", 4, 0, 5.242f, -1.288f, 5.242f, -0.728f },
  { "Taiga", 4, 2, 4.775f, -3.288f, 4.775f, -2.728f },
  { "Okhotsk", 4, 2, 8.608f, -3.288f, 8.608f, -2.728f },
  { "Honshu", 4, 2, 8.542f, -0.854f, 8.542f, -0.294f },
  { "Sunda", 5, 0, 6.842f, 1.746f, 6.842f, 2.306f },
  { "Papua", 5, 0, 8.742f, 2.079f, 8.742f, 1.469f },
  { "Outback", 5, 0, 7.542f, 3.146f, 7.542f, 3.706f },
  { "Coral Coast", 5, 1, 8.942f, 3.546f, 8.942f, 4.106f },
};
static const am_cont_def AM_CONTS[AM_NCONT] = {
  { "North America", 0, 8, 4, 0xc9a25a, -9.800f, 0.052f },
  { "South America", 8, 5, 3, 0x8fae5a, -7.533f, 3.173f },
  { "Europe", 13, 7, 4, 0x6f9bb8, -2.831f, -1.709f },
  { "Africa", 20, 6, 4, 0xc9824e, -2.207f, 2.227f },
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
  0x00005b00000ull,
  0x0000b400000ull,
  0x00002e00000ull,
  0x00001800000ull,
  0x000184c0000ull,
  0x00014800000ull,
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
