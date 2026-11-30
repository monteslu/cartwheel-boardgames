/* Bottleworks' sound (sound.h), synthesised at load:
 *   thunk    a tile set down on the floor: a short low thump, its noise darkened
 *   pick     the cursor moving: a very soft high tick
 *   confirm  a plain choice: a muted click with a short tone
 *   bid      crew stepping up: two soft knocks
 *   pass     dropping out: a soft falling tone
 *   tear     a tile torn down: a scrape of darkened noise and a low knock
 *   coin     cash in: two clinks, soft
 *   whistle  a shift starts: a short, soft two-tone steam whistle
 *   power    the power price rises: a low hum swelling up a step
 *   turn     the turn passes: two glass bottles touching
 *   end      the game ends: three glass notes up a major chord
 * Every envelope starts with a few milliseconds of attack (no click) and ends at zero; nothing is loud. */
#include "sound.h"

#include <math.h>
#include <stdlib.h>

#include "cartwheel/audio.h"
#include "cartwheel/debug.h"
#include "cartwheel/shell.h"

#define RATE 44100
#define TAU 6.2831853f

static cw_sound SND[BW_SND_COUNT];
static bool ready;
static int32_t played, kinds;
static uint32_t rng = 1013904223u;
static float noise(void) { rng = rng * 1664525u + 1013904223u; return (float)(rng >> 8) / 8388608.0f - 1.0f; }
static float attack(float t, float a) { return t < a ? t / a : 1.0f; }

/* glass: a bottle tapped, bright partials fading fast */
static float glass(float t, float f) {
  return (sinf(TAU * f * t) * 0.45f * expf(-t * 6.0f) + sinf(TAU * f * 2.32f * t) * 0.2f * expf(-t * 9.0f) +
          sinf(TAU * f * 4.1f * t) * 0.08f * expf(-t * 14.0f)) * attack(t, 0.002f);
}
static float thump(float t, float f, float *lp) {
  *lp += (noise() - *lp) * 0.12f;
  return (sinf(TAU * f * (1 - 0.3f * t) * t) * 0.65f * expf(-t * 30) + *lp * 0.8f * expf(-t * 60)) * attack(t, 0.0015f);
}

static cw_sound make(int kind) {
  static const float LEN[BW_SND_COUNT] = { 0.28f, 0.06f, 0.12f, 0.3f, 0.3f, 0.45f, 0.5f, 0.8f, 0.9f, 0.9f, 2.2f };
  int n = (int)(LEN[kind] * RATE);
  float *pcm = malloc(sizeof(float) * (size_t)n);
  if (!pcm) CW_FATAL("bottleworks: no memory for a sound");
  float lp = 0, lp2 = 0;
  for (int i = 0; i < n; i++) {
    float t = (float)i / RATE, v = 0;
    switch (kind) {
    case BW_SND_THUNK: v = thump(t, 150, &lp); break;
    case BW_SND_PICK:
      lp += (noise() - lp) * 0.3f;
      v = (sinf(TAU * 1500 * t) * 0.25f + lp * 0.25f) * expf(-t * 120) * attack(t, 0.001f);
      break;
    case BW_SND_CONFIRM:
      lp += (noise() - lp) * 0.25f;
      v = (sinf(TAU * 620 * t) * 0.35f * expf(-t * 40) + lp * 0.4f * expf(-t * 120)) * attack(t, 0.0015f);
      break;
    case BW_SND_BID: v = thump(t, 260, &lp) * 0.7f + (t > 0.1f ? thump(t - 0.1f, 300, &lp2) * 0.6f : 0); break;
    case BW_SND_PASS: v = sinf(TAU * (440 - 260 * t) * t) * 0.3f * expf(-t * 9) * attack(t, 0.004f); break;
    case BW_SND_TEAR:
      lp += (noise() - lp) * 0.08f;
      v = lp * 1.1f * sinf(3.14159f * fminf(t / 0.3f, 1)) * (t < 0.3f ? 1 : 0) + (t > 0.28f ? thump(t - 0.28f, 120, &lp2) : 0);
      break;
    case BW_SND_COIN:
      v = ((sinf(TAU * 2600 * t) * 0.3f + sinf(TAU * 3900 * t) * 0.12f) * expf(-t * 28) +
           (t > 0.09f ? (sinf(TAU * 3100 * t) * 0.24f + sinf(TAU * 4650 * t) * 0.1f) * expf(-(t - 0.09f) * 30) : 0)) *
          attack(t, 0.002f);
      break;
    case BW_SND_WHISTLE: {
      lp += (noise() - lp) * 0.2f;
      float env = sinf(3.14159f * fminf(t / 0.8f, 1));
      v = (sinf(TAU * 880 * t) * 0.16f + sinf(TAU * 1108 * t) * 0.12f + lp * 0.08f) * env * env;
      break;
    }
    case BW_SND_POWER: {
      float f = 70 + 18 * fminf(t / 0.5f, 1);
      v = (sinf(TAU * f * t) * 0.35f + sinf(TAU * f * 2 * t) * 0.12f) * sinf(3.14159f * fminf(t / 0.9f, 1));
      break;
    }
    case BW_SND_TURN: v = glass(t, 1320) * 0.4f + (t > 0.07f ? glass(t - 0.07f, 1480) * 0.3f : 0); break;
    default: v = glass(t, 784) * 0.45f + (t > 0.2f ? glass(t - 0.2f, 988) * 0.45f : 0) + (t > 0.4f ? glass(t - 0.4f, 1175) * 0.55f : 0); break;
    }
    pcm[i] = v * 0.5f;
  }
  for (int i = 0; i < 300 && i < n; i++) pcm[n - 1 - i] *= (float)i / 300.0f; /* every tail ends at zero */
  cw_sound s = cw_sound_from_pcm(pcm, n, 1, RATE, &(cw_sound_desc){ .max_voices = 6, .bus = cw_shell_sfx_bus() });
  free(pcm);
  return s;
}

void bw_sound_init(void) {
  if (ready) return;
  for (int k = 0; k < BW_SND_COUNT; k++) SND[k] = make(k);
  ready = true;
}

void bw_sound_play(int which, float vol, float pitch) {
  if (!ready || which < 0 || which >= BW_SND_COUNT) return;
  const char *m = cw_test_env("BOTTLEWORKS_TEST_MUTE"); /* the sound check's control: nothing is played */
  if (m && m[0] == '1') return;
  cw_audio_play(SND[which], &(cw_play_desc){ .volume = vol, .pitch = pitch });
  played++;
  kinds |= 1 << which;
}

int32_t bw_sound_count(void) { return played; }
int32_t bw_sound_kinds(void) { return kinds; }
