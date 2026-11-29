/* Cupola's sound (sound.c): made in code at load, no audio files. Warm wood, stone and clay for a sunny terrace. */
#ifndef CUPOLA_SOUND_H
#define CUPOLA_SOUND_H

#include <stdint.h>

typedef enum {
  CS_MOVE,    /* the cursor hops: a small wooden tick */
  CS_PICK,    /* a builder or a space chosen: a marimba note */
  CS_BACK,    /* a choice stepped back: a soft falling note */
  CS_CONFIRM, /* a step or a build decided: two notes rising */
  CS_STEP,    /* a builder lands on a space: a soft wooden tap */
  CS_LEVEL,   /* a white level settles: a dull stone thock */
  CS_DOME,    /* a blue cupola settles: a clay tonk */
  CS_TURN,    /* the turn comes round: a distant bell */
  CS_CLIMB,   /* a builder steps up a level: three notes rising */
  CS_END,     /* the match is won: a rising arpeggio and a held chord */
  CS_COUNT
} cs_sound;

void cs_sound_init(void);
/* play now (vol 0..1 of the sound's level; pitch 1 = as made) */
void cs_sound_play(cs_sound s, float vol, float pitch);
/* play after `delay` seconds (cs_sound_update counts it down) */
void cs_sound_later(cs_sound s, float vol, float pitch, float delay);
void cs_sound_update(float dt);
/* every play since load: a bit per sound kind, and how many (the cu.snd_* debug fields) */
int32_t cs_sound_kinds(void);
int32_t cs_sound_plays(void);

#endif
