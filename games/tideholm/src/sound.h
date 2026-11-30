/* Tideholm's sound (sound.c): made in code at load, played on the shell's effects bus. Presentation only: the rules
 * and the match never read it. */
#ifndef TH_SOUND_H
#define TH_SOUND_H

typedef enum {
  TH_SND_TICK,   /* the cursor steps to another choice */
  TH_SND_PICK,   /* a choice confirmed */
  TH_SND_BACK,   /* a move taken back, the trade table closed */
  TH_SND_LAND,   /* a piece set down on the island */
  TH_SND_DICE,   /* the dice rattle and land */
  TH_SND_CARD,   /* a card lands in a hand */
  TH_SND_POINTS, /* a player scores */
  TH_SND_TURN,   /* a person's turn comes, or an offer waits for them */
  TH_SND_HORN,   /* the corsair sails */
  TH_SND_TRADE,  /* an offer accepted */
  TH_SND_END,    /* the island is settled: the game is over */
  TH_SND_COUNT,
} th_sound;

void th_sound_init(void);
/* pan -1 left .. 1 right; pitch 1 = as made */
void th_sound_play(th_sound s, float pan, float pitch);

#endif
