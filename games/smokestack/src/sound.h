/* Smokestack's sound (sound.c): made in code at load, played on the shell's effects bus. Presentation only. */
#ifndef RL_SOUND_H
#define RL_SOUND_H

#include <stdbool.h>

typedef enum {
  RL_SND_HOP, RL_SND_PICK, RL_SND_CONFIRM, RL_SND_LAND, RL_SND_GOOD, RL_SND_TURN, RL_SND_COIN, RL_SND_POINT,
  RL_SND_CHUFF, RL_SND_WHISTLE, RL_SND_END, RL_SND_COUNT
} rl_sound;

void rl_sound_init(void);
void rl_sound_pace(float scale); /* the least gap between two of a kind, times this (a fast self-playing match: 3) */
bool rl_sound_play(rl_sound s, float pitch); /* pitch 0 or 1: as made; false when it was too soon after the last one */

#endif
