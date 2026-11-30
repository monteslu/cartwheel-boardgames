/* Ochre Row's sound (sound.c): made in code at load, no audio files. Wood, paper and coin for a colourman's table. */
#ifndef OCHREROW_SOUND_H
#define OCHREROW_SOUND_H

#include <stdint.h>

typedef enum {
  OS_MOVE,    /* the cursor hops: a small wooden tick */
  OS_PICK,    /* a card chosen, a cube picked: a soft knock */
  OS_BACK,    /* a pick stepped back: a lower knock */
  OS_CONFIRM, /* a move played: two warm marimba notes */
  OS_LAND,    /* a cube lands: a short clack of pressed pigment on wood */
  OS_CARD,    /* a card slides into place: a soft paper slide */
  OS_COIN,    /* a coin taken: a bright clink */
  OS_TURN,    /* the turn comes round: a soft bell */
  OS_SCORE,   /* a commission claimed: three rising notes */
  OS_END,     /* the game ends: a slow rising arpeggio */
  OS_COUNT
} os_sound;

void os_sound_init(void);
void os_sound_play(os_sound s, float vol, float pitch);
void os_sound_later(os_sound s, float vol, float pitch, float delay);
void os_sound_update(float dt);
int32_t os_sound_kinds(void); /* a bit per kind played since load */
int32_t os_sound_plays(void);

#endif
