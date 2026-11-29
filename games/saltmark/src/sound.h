/* Saltmark's sound, made in code at load (no audio files): wood on a painted board, wax seals, coins and a small
 * ship's bell. Everything plays on the shell's effects bus, short and soft. */
#ifndef SM_SOUND_H
#define SM_SOUND_H

#include <stdint.h>

enum {
  SM_SND_KNOCK,   /* a trader set down on a post */
  SM_SND_PICK,    /* the cursor steps to another lit choice */
  SM_SND_LIFT,    /* a trader picked up to move it */
  SM_SND_CONFIRM, /* a choice with no sound of its own (end the turn, stop moving) */
  SM_SND_PUSH,    /* a rival's trader knocked aside */
  SM_SND_SEAL,    /* a route claimed: a wax seal pressed */
  SM_SND_OFFICE,  /* an office set into its square */
  SM_SND_COIN,    /* a point scored */
  SM_SND_LEARN,   /* an ability learned */
  SM_SND_HOME,    /* traders brought from home */
  SM_SND_TURN,    /* the turn passes */
  SM_SND_END,     /* the game ends */
  SM_SND_COUNT
};

void sm_sound_init(void);
/* play one (vol: 0..1 of the sound's own level, pitch: rate) */
void sm_sound_play(int which, float vol, float pitch);
/* sounds played so far, and a bit per kind that has played (the play test reads both) */
int32_t sm_sound_count(void);
int32_t sm_sound_kinds(void);

#endif
