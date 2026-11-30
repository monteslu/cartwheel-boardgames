/* Worsted's sound, made in code at load (no audio files): wood and brick on a painted board, a barge's bump, a
 * locomotive's short whistle, coins, cards and a mill bell. Everything plays on the shell's effects bus, short and
 * soft. */
#ifndef WO_SOUND_H
#define WO_SOUND_H

#include <stdint.h>

enum {
  WO_SND_BUILD,   /* a building set on its space */
  WO_SND_PICK,    /* the cursor steps to another lit choice */
  WO_SND_CARD,    /* a card played */
  WO_SND_CONFIRM, /* a choice with no sound of its own (pass, done) */
  WO_SND_CANAL,   /* a canal opened: a barge's bump and water */
  WO_SND_RAIL,    /* a railway laid: rail clanks and a short whistle */
  WO_SND_SELL,    /* goods sold: a cart's rumble and a bell */
  WO_SND_COIN,    /* money: clinks */
  WO_SND_DEVELOP, /* tiles taken off the board: two soft taps */
  WO_SND_LOAN,    /* a loan: a heavy coin bag */
  WO_SND_TURN,    /* the turn passes: a mill bell, once */
  WO_SND_ERA,     /* an era ends: the bell three times, rising */
  WO_SND_COUNT
};

void wo_sound_init(void);
/* play one (vol: 0..1 of the sound's own level, pitch: rate) */
void wo_sound_play(int which, float vol, float pitch);
/* sounds played so far, and a bit per kind that has played (the play test reads both) */
int32_t wo_sound_count(void);
int32_t wo_sound_kinds(void);

#endif
