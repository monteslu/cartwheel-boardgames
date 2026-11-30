/* Atlas March's sound (sound.h), synthesised at load:
 *   knock    a wooden troop set down on the map: a short low knock, its noise darkened
 *   pick     the cursor moving: a very soft high tick
 *   confirm  a plain choice: a muted click with a short tone
 *   dice     dice in a wooden tray: a run of small bright knocks that settle
 *   take     a region taken: a low drum and a soft brass fifth
 *   card     a card: a short papery swish
 *   march    troops on the move: three soft drum taps
 *   out      a player out: a low falling brass note
 *   turn     the turn passes: one soft drum stroke, a long gentle fade
 *   end      the game ends: a rising brass call, the last note held
 * Every envelope starts with a few milliseconds of attack (no click) and ends at zero; nothing is loud. */
#include "sound.h"

#include <math.h>
#include <stdlib.h>

#include "cartwheel/audio.h"
#include "cartwheel/debug.h"
#include "cartwheel/shell.h"

#define RATE 44100
#define TAU 6.2831853f

static cw_sound SND[AM_SND_COUNT];
static bool ready;
static int32_t played, kinds;
static uint32_t rng = 1013904223u;
static float noise(void) { rng = rng * 1664525u + 1013904223u; return (float)(rng >> 8) / 8388608.0f - 1.0f; }
static float attack(float t, float a) { return t < a ? t / a : 1.0f; }

/* a wooden knock at f Hz: a falling tone, a second mode, and a burst of darkened noise */
static float knock(float t, float f, float *lp) {
  *lp += (noise() - *lp) * 0.18f;
  return (sinf(TAU * f * (1 - 0.25f * t) * t) * 0.6f * expf(-t * 38) + sinf(TAU * f * 2.3f * t) * 0.18f * expf(-t * 70) +
          *lp * 0.9f * expf(-t * 90)) *
         attack(t, 0.0015f);
}
/* a drum: a pitched body that falls a little, and a soft skin noise */
static float drum(float t, float f, float *lp) {
  *lp += (noise() - *lp) * 0.08f;
  return (sinf(TAU * f * (1 - 0.18f * fminf(t, 0.5f)) * t) * 0.7f * expf(-t * 7) + *lp * 0.5f * expf(-t * 30)) * attack(t, 0.004f);
}
/* a soft brass note: a few harmonics that swell in and fade */
static float brass(float t, float f, float len) {
  float env = attack(t, 0.05f) * (t < len ? 1.0f : expf(-(t - len) * 6));
  return (sinf(TAU * f * t) * 0.5f + sinf(TAU * f * 2 * t) * 0.22f + sinf(TAU * f * 3 * t) * 0.1f) * env;
}

static cw_sound make(int kind) {
  static const float LEN[AM_SND_COUNT] = { 0.25f, 0.06f, 0.12f, 0.55f, 1.3f, 0.25f, 0.7f, 1.4f, 1.6f, 2.4f };
  int n = (int)(LEN[kind] * RATE);
  float *pcm = malloc(sizeof(float) * (size_t)n);
  if (!pcm) CW_FATAL("atlasmarch: no memory for a sound");
  float lp = 0, lp2 = 0;
  for (int i = 0; i < n; i++) {
    float t = (float)i / RATE, v = 0;
    switch (kind) {
    case AM_SND_KNOCK: v = knock(t, 240, &lp); break;
    case AM_SND_PICK:
      lp += (noise() - lp) * 0.3f;
      v = (sinf(TAU * 1500 * t) * 0.25f + lp * 0.25f) * expf(-t * 120) * attack(t, 0.001f);
      break;
    case AM_SND_CONFIRM:
      lp += (noise() - lp) * 0.25f;
      v = (sinf(TAU * 620 * t) * 0.35f * expf(-t * 40) + lp * 0.4f * expf(-t * 120)) * attack(t, 0.0015f);
      break;
    case AM_SND_DICE:
      for (int k = 0; k < 6; k++) {
        float s = t - 0.06f * (float)k - 0.01f * (float)(k * k);
        if (s > 0) v += sinf(TAU * (900 + 170 * (float)((k * 5) % 4)) * s) * 0.28f * expf(-s * 70) * attack(s, 0.001f) / (1 + 0.3f * (float)k);
      }
      lp += (noise() - lp) * 0.4f;
      v += lp * 0.25f * expf(-t * 9) * attack(t, 0.002f);
      break;
    case AM_SND_TAKE: v = drum(t, 70, &lp) * 0.9f + (t > 0.08f ? (brass(t - 0.08f, 196, 0.5f) + brass(t - 0.08f, 294, 0.5f) * 0.7f) * 0.25f : 0); break;
    case AM_SND_CARD:
      lp += (noise() - lp) * 0.5f;
      lp2 += (lp - lp2) * 0.3f;
      v = (lp - lp2) * 0.9f * sinf(3.14159f * fminf(t / 0.2f, 1)) ;
      break;
    case AM_SND_MARCH:
      for (int k = 0; k < 3; k++) {
        float s = t - 0.16f * (float)k;
        if (s > 0) v += drum(s, 110 - 8 * (float)k, &lp) * 0.45f;
      }
      break;
    case AM_SND_OUT: v = brass(t, 220 * (1 - 0.12f * fminf(t, 1)), 0.7f) * 0.45f + drum(t, 55, &lp) * 0.5f; break;
    case AM_SND_TURN: v = drum(t, 90, &lp) * 0.6f; break;
    default: /* end: G, C, E, G up, a little apart, the last held */
      v = brass(t, 392, 0.15f) * 0.3f + (t > 0.2f ? brass(t - 0.2f, 523, 0.15f) * 0.3f : 0) + (t > 0.4f ? brass(t - 0.4f, 659, 0.15f) * 0.3f : 0) +
          (t > 0.6f ? brass(t - 0.6f, 784, 1.0f) * 0.35f : 0);
      break;
    }
    pcm[i] = v * 0.5f;
  }
  for (int i = 0; i < 300 && i < n; i++) pcm[n - 1 - i] *= (float)i / 300.0f; /* every tail ends at zero */
  cw_sound s = cw_sound_from_pcm(pcm, n, 1, RATE, &(cw_sound_desc){ .max_voices = 6, .bus = cw_shell_sfx_bus() });
  free(pcm);
  return s;
}

void am_sound_init(void) {
  if (ready) return;
  for (int k = 0; k < AM_SND_COUNT; k++) SND[k] = make(k);
  ready = true;
}

void am_sound_play(int which, float vol, float pitch) {
  if (!ready || which < 0 || which >= AM_SND_COUNT) return;
  const char *m = cw_test_env("ATLASMARCH_TEST_MUTE"); /* the sound check's control: nothing is played (read each time: */
  if (m && m[0] == '1') return;                         /* the switch comes in after init) */
  cw_audio_play(SND[which], &(cw_play_desc){ .volume = vol, .pitch = pitch });
  played++;
  kinds |= 1 << which;
}

int32_t am_sound_count(void) { return played; }
int32_t am_sound_kinds(void) { return kinds; }
