/* Ashlar sound, made in code at load (no audio files): cards on a cloth, coins, cut stone and a bronze gong. Everything
 * plays on the shell effects bus, short and soft. */
#ifndef AS_SOUND_H
#define AS_SOUND_H

#include <stdint.h>

enum {
  AS_SND_CARD,    /* a card laid down in a city */
  AS_SND_PICK,    /* the cursor steps to another card or plaque */
  AS_SND_LIFT,    /* a card picked up out of the hand */
  AS_SND_CONFIRM, /* a choice with no sound of its own */
  AS_SND_PASS,    /* the hands pass to the next seats: a sweep of cards */
  AS_SND_STONE,   /* a wonder stage set down: a deep knock of stone */
  AS_SND_SELL,    /* a card sold */
  AS_SND_COIN,    /* coins paid to a neighbour or taken */
  AS_SND_BATTLE,  /* the battles at the end of an age: two low drum strokes */
  AS_SND_AGE,     /* a new age: a bronze gong, soft */
  AS_SND_TURN,    /* a person to choose: a small bell */
  AS_SND_END,     /* the game ends: three bell notes up a chord */
  AS_SND_COUNT
};

void as_sound_init(void);
/* play one (vol: 0..1 of the sound's own level, pitch: rate) */
void as_sound_play(int which, float vol, float pitch);
/* sounds played so far, and a bit per kind that has played (the play test reads both) */
int32_t as_sound_count(void);
int32_t as_sound_kinds(void);

#endif
