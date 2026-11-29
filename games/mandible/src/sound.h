/* Mandible's sound: carved pieces on a felt-topped wooden table, made in code at load (sound.c). */
#ifndef MANDIBLE_SOUND_H
#define MANDIBLE_SOUND_H

typedef enum {
  MS_TICK,    /* the cursor moves to another pick, or the card turns a page */
  MS_LIFT,    /* a piece is taken up */
  MS_BACK,    /* a taken piece is put back */
  MS_SET,     /* a move is confirmed: the piece leaves the hand */
  MS_LAND,    /* a piece comes to rest on the felt */
  MS_STACK,   /* a piece comes to rest on top of another */
  MS_TURN,    /* the other side's turn begins */
  MS_PRESS,   /* one more side of an Empress is covered */
  MS_WIN,     /* the game is won */
  MS_DRAW,    /* the game is drawn */
  MS_COUNT
} mandible_sound;

void sound_init(void);
/* side: 0 Ivory, 1 Ebony (a turn chime's voice), or how many sides are covered (MS_PRESS); otherwise unused */
void sound_play(mandible_sound s, int arg);

#endif
