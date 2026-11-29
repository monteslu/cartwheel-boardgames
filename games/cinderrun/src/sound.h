/* Cinder Run's sound (sound.c): made in code at load, played on the shell's effects bus. Presentation only. */
#ifndef CR_SOUND_H
#define CR_SOUND_H

typedef enum { CR_SND_CRUNCH, CR_SND_CRASH, CR_SND_BOOM, CR_SND_SHOT, CR_SND_DICE, CR_SND_THUD, CR_SND_RUMBLE, CR_SND_HORN,
               CR_SND_MOVE, CR_SND_PICK, CR_SND_BACK } cr_sound;

void sound_init(void);
void sound_play(cr_sound s, float pan); /* pan -1 left .. 1 right */
/* the driving car's engine: speed 0..1 (0: quiet) */
void sound_engine(float speed, float pan);

#endif
