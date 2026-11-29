/* Sevenfold Vale's sound (sound.c): made in code at load, played on the shell's effects bus. Presentation only: the
 * rules and the match never read it. */
#ifndef SV_SOUND_H
#define SV_SOUND_H

typedef enum {
  SV_SND_TICK,    /* the cursor steps to another choice */
  SV_SND_PICK,    /* a choice confirmed */
  SV_SND_BACK,    /* a move taken back */
  SV_SND_LAND,    /* a building lands on its hex */
  SV_SND_RESHAPE, /* a hex turns into another land */
  SV_SND_TOKEN,   /* a power token drops into a bowl */
  SV_SND_POINTS,  /* a seat scores points */
  SV_SND_TURN,    /* a person's turn comes */
  SV_SND_ROUND,   /* a new round begins */
  SV_SND_TOWN,    /* a town is founded */
  SV_SND_END,     /* the game is over: the final count */
  SV_SND_COUNT,
} sv_sound;

void sv_sound_init(void);
/* pan -1 left .. 1 right; pitch 1 = as made */
void sv_sound_play(sv_sound s, float pan, float pitch);

#endif
