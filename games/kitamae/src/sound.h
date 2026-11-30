/* Kitamae's sound, made in code at load (no audio files): wooden pieces on a paper map, cards on the table, coins with
 * a square hole, a small temple bell and a pair of wooden clappers. Everything plays on the shell's effects bus, short
 * and soft. */
#ifndef KI_SOUND_H
#define KI_SOUND_H

#include <stdint.h>

enum {
  KI_SND_KNOCK,   /* a traveller set down on a road or lane */
  KI_SND_PICK,    /* the cursor steps to another lit choice */
  KI_SND_LIFT,    /* a traveller picked up to move it */
  KI_SND_CONFIRM, /* a choice with no sound of its own (start building, end the turn) */
  KI_SND_CARD,    /* a card played or bought: paper sliding over wood */
  KI_SND_HOUSE,   /* a house set into a town */
  KI_SND_COIN,    /* coins taken or paid */
  KI_SND_GOODS,   /* goods made: a run of small knocks */
  KI_SND_SEAL,    /* a province's seal turned */
  KI_SND_HIRE,    /* a traveller hired */
  KI_SND_TURN,    /* the turn passes: wooden clappers */
  KI_SND_END,     /* the game ends: three bell notes */
  KI_SND_COUNT
};

void ki_sound_init(void);
/* play one (vol: 0..1 of the sound's own level, pitch: rate) */
void ki_sound_play(int which, float vol, float pitch);
/* sounds played so far, and a bit per kind that has played (the play test reads both) */
int32_t ki_sound_count(void);
int32_t ki_sound_kinds(void);

#endif
