/* Cinder Run's painted textures (art.c): RGBA8, sRGB, the caller frees them. */
#ifndef CR_ART_H
#define CR_ART_H

#include <stdbool.h>
#include <stdint.h>

uint8_t *art_road(int w, int h, uint32_t seed, bool finish);
uint8_t *art_ground(int n);
uint8_t *art_stone(int n);
uint8_t *art_slick(int n);
uint8_t *art_vent(int n, bool glow);
uint8_t *art_cinder(int n);
uint8_t *art_road_glow(int w, int h, uint32_t seed);
uint8_t *art_backdrop(int w, int h);

#endif
