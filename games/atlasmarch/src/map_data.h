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
  { "Prairies", 0, 1, -8.192f, -2.688f, -8.192f, -2.128f },
  { "Laurentia", 0, 1, -5.592f, -2.054f, -5.592f, -2.664f },
  { "Cascadia", 0, 2, -8.558f, -1.321f, -8.558f, -0.761f },
  { "Appalachia", 0, 0, -6.192f, -1.088f, -6.192f, -0.528f },
  { "Mesoamerica", 0, 1, -7.525f, 0.212f, -7.525f, 0.772f },
  { "Llanos", 1, 1, -5.325f, 1.313f, -5.325f, 0.702f },
  { "Andes", 1, 2, -5.758f, 2.379f, -5.758f, 2.939f },
  { "Amazonia", 1, 1, -3.858f, 2.046f, -3.858f, 1.436f },
  { "Cerrado", 1, 2, -3.692f, 2.779f, -3.692f, 3.339f },
  { "Pampas", 1, 1, -5.058f, 4.213f, -5.058f, 4.773f },
  { "Albion", 2, 0, -1.725f, -2.521f, -1.725f, -3.131f },
  { "Nordland", 2, 2, 0.175f, -4.154f, 0.175f, -3.594f },
  { "Iberia", 2, 1, -1.925f, -0.821f, -1.925f, -0.261f },
  { "Gallia", 2, 1, -0.858f, -0.988f, -0.858f, -1.598f },
  { "Danubia", 2, 1, -0.058f, -2.754f, -0.058f, -2.194f },
  { "Adriatic", 2, 1, 0.742f, -1.054f, 0.742f, -0.494f },
  { "Sarmatia", 2, 0, 2.275f, -2.888f, 2.275f, -2.328f },
  { "Maghreb", 3, 0, -0.225f, 0.779f, -0.225f, 0.169f },
  { "Sahel", 3, 2, -0.958f, 1.079f, -0.958f, 1.639f },
  { "Nile", 3, 2, 1.442f, 0.746f, 1.442f, 0.136f },
  { "Horn", 3, 0, 1.942f, 1.612f, 1.942f, 2.172f },
  { "Equatoria", 3, 0, 0.675f, 2.079f, 0.675f, 2.639f },
  { "Kalahari", 3, 2, 0.875f, 3.346f, 0.875f, 3.906f },
  { "Levant", 4, 2, 2.575f, -0.454f, 2.575f, -1.064f },
  { "Arabia", 4, 0, 3.008f, 0.479f, 3.008f, 1.039f },
  { "Persia", 4, 2, 3.942f, -0.688f, 3.942f, -0.127f },
  { "Turan", 4, 1, 4.175f, -2.121f, 4.175f, -1.561f },
  { "Hindustan", 4, 2, 4.442f, 0.912f, 4.442f, 1.472f },
  { "Indochina", 4, 1, 6.042f, 0.512f, 6.042f, 1.072f },
  { "Yangtze", 4, 0, 6.975f, -0.188f, 6.975f, -0.798f },
  { "Gobi", 4, 2, 6.908f, -1.788f, 6.908f, -1.228f },
  { "Tibet", 4, 0, 5.208f, -0.454f, 5.208f, -1.064f },
  { "Taiga", 4, 2, 4.775f, -3.288f, 4.775f, -2.728f },
  { "Okhotsk", 4, 2, 8.608f, -3.288f, 8.608f, -2.728f },
  { "Honshu", 4, 2, 8.542f, -0.854f, 8.542f, -0.294f },
  { "Sunda", 5, 0, 6.842f, 1.746f, 6.842f, 2.306f },
  { "Papua", 5, 0, 8.742f, 2.079f, 8.742f, 1.469f },
  { "Outback", 5, 0, 7.508f, 3.146f, 7.508f, 3.706f },
  { "Coral Coast", 5, 1, 8.975f, 3.546f, 8.975f, 4.106f },
};
static const am_cont_def AM_CONTS[AM_NCONT] = {
  { "North America", 0, 8, 4, 0xc9a25a, -9.800f, 0.052f },
  { "South America", 8, 5, 3, 0x8fae5a, -8.200f, 1.350f },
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
