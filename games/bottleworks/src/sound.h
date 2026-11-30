/* Bottleworks' sound, made in code at load (no audio files): tiles thunked onto a concrete floor, bottles clinking,
 * coins, the shift whistle. Everything plays on the shell's effects bus, short and soft. */
#ifndef BW_SOUND_H
#define BW_SOUND_H

#include <stdint.h>

enum {
  BW_SND_THUNK,   /* a tile set down */
  BW_SND_PICK,    /* the cursor steps to another lit choice */
  BW_SND_CONFIRM, /* a choice with no sound of its own */
  BW_SND_BID,     /* crew put down as a bid */
  BW_SND_PASS,    /* dropping out */
  BW_SND_TEAR,    /* a tile torn down */
  BW_SND_COIN,    /* cash in */
  BW_SND_WHISTLE, /* a shift starts */
  BW_SND_POWER,   /* the power price goes up: a low hum rising */
  BW_SND_TURN,    /* the turn passes: two bottles touching */
  BW_SND_END,     /* the game ends */
  BW_SND_COUNT
};

void bw_sound_init(void);
void bw_sound_play(int which, float vol, float pitch);
int32_t bw_sound_count(void);
int32_t bw_sound_kinds(void);

#endif
