/* Bolt Haulers' sound (sound.c): made in code at load (no audio files), played on the shell's effects bus.
 * Presentation only: the rules never hear it. */
#ifndef BH_SOUND_H
#define BH_SOUND_H

typedef enum bh_sound {
  BH_SND_HOP,     /* the cursor steps to another target */
  BH_SND_PICK,    /* a tile lifted off the yard */
  BH_SND_TURN,    /* the held tile turned a quarter */
  BH_SND_BOLT,    /* a tile set down and bolted to a hull */
  BH_SND_SCRAP,   /* a tile thrown on the scrap pile */
  BH_SND_BACK,    /* a tile put back in the yard */
  BH_SND_DEAL,    /* a tile turned up in the yard */
  BH_SND_CONFIRM, /* a choice made (lock, a card's choice) */
  BH_SND_CHIME,   /* a person's turn comes */
  BH_SND_LAUNCH,  /* the hulls lift off for the flight */
  BH_SND_CARD,    /* a route card turned over */
  BH_SND_THUD,    /* a rock knocks a tile off */
  BH_SND_TINK,    /* a rock glances off a plain edge */
  BH_SND_ZAP,     /* a cannon shoots a rock down */
  BH_SND_SHIELD,  /* a deflector stops a rock */
  BH_SND_LAND,    /* a hauler sets down on a moon */
  BH_SND_COIN,    /* credits paid */
  BH_SND_FANFARE, /* the game is over */
  BH_SND_COUNT
} bh_sound;

void bh_sound_init(void);
/* vol 0..1, pitch 1 = as made, pan -1 left .. 1 right */
void bh_sound_play(bh_sound s, float vol, float pitch, float pan);

#endif
