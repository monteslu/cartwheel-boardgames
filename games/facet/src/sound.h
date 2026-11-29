/* Facet's sound (sound.c): made in code at load, no audio files. Glass and gem tones for a lapidary's table. */
#ifndef FACET_SOUND_H
#define FACET_SOUND_H

#include <stdint.h>

typedef enum {
  FS_MOVE,    /* the cursor hops: a small glass tick */
  FS_PICK,    /* a stone picked, a card chosen: a crystal ping */
  FS_BACK,    /* a pick stepped back: a soft falling ping */
  FS_CONFIRM, /* a move played: two glass notes */
  FS_LAND,    /* a stone settles in its setting: a short clink */
  FS_CARD,    /* a card set down or dealt: a soft paper slide */
  FS_TURN,    /* the turn comes round: a soft bell */
  FS_SCORE,   /* points won: three rising bell notes */
  FS_END,     /* the game ends: a slow rising arpeggio and a held chord */
  FS_COUNT
} fs_sound;

void fs_sound_init(void);
/* play now (vol 0..1 of the sound's level; pitch 1 = as made) */
void fs_sound_play(fs_sound s, float vol, float pitch);
/* play after `delay` seconds (fs_sound_update counts it down) */
void fs_sound_later(fs_sound s, float vol, float pitch, float delay);
void fs_sound_update(float dt);
/* every play since load: a bit per sound kind, and how many (the facet.snd_* debug fields) */
int32_t fs_sound_kinds(void);
int32_t fs_sound_plays(void);

#endif
