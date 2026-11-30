/* Atlas March's sound, made in code at load (no audio files): wooden troops on a map, dice in a tray, cards, a
 * distant drum. Everything plays on the shell's effects bus, short and soft. */
#ifndef AM_SOUND_H
#define AM_SOUND_H

#include <stdint.h>

enum {
  AM_SND_KNOCK,   /* a troop set down */
  AM_SND_PICK,    /* the cursor steps to another lit choice */
  AM_SND_CONFIRM, /* a plain choice (a step of a choice, stop, end the turn) */
  AM_SND_DICE,    /* dice rattle onto the tray */
  AM_SND_TAKE,    /* a region taken: a low drum and a brass note */
  AM_SND_CARD,    /* a card drawn or traded */
  AM_SND_MARCH,   /* troops moved (in, or along the front) */
  AM_SND_OUT,     /* a player out of the game */
  AM_SND_TURN,    /* the turn passes: one soft drum stroke */
  AM_SND_END,     /* the game ends: a short brass call */
  AM_SND_COUNT
};

void am_sound_init(void);
/* play one (vol: 0..1 of the sound's own level, pitch: rate) */
void am_sound_play(int which, float vol, float pitch);
/* sounds played so far, and a bit per kind that has played (the play test reads both) */
int32_t am_sound_count(void);
int32_t am_sound_kinds(void);

#endif
