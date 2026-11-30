/* Ashlar sound (sound.h), synthesised at load:
 *   card     a card laid on the cloth: a soft papery slap
 *   pick     the cursor moving: a very soft high tick
 *   lift     a card picked up: a short rising swish
 *   confirm  a plain choice: a muted click with a short tone
 *   pass     the hands passing: a run of soft slaps
 *   stone    a wonder stage set down: a deep stone knock with a low ring
 *   sell     a card sold: a slap and a clink
 *   coin     coins: two clinks, soft
 *   battle   the battles: two low drum strokes
 *   age      a new age: a soft bronze gong
 *   turn     a person to choose: one stroke of a small bell
 *   end      the game ends: three bell notes up a major chord
 * Every envelope starts with a few milliseconds of attack (no click) and ends at zero; nothing is loud. */
#include "sound.h"

#include <math.h>
#include <stdlib.h>

#include "cartwheel/audio.h"
#include "cartwheel/debug.h"
#include "cartwheel/shell.h"

#define RATE 44100
#define TAU 6.2831853f

static cw_sound SND[AS_SND_COUNT];
static bool ready;
static int32_t played, kinds;
static uint32_t rng = 1013904223u;
static float noise(void) { rng = rng * 1664525u + 1013904223u; return (float)(rng >> 8) / 8388608.0f - 1.0f; }
static float attack(float t, float a) { return t < a ? t / a : 1.0f; }

/* a bell: inharmonic partials of a small bronze bell, each fading at its own rate */
static float bell(float t, float f) {
  return (sinf(TAU * f * t) * 0.5f * expf(-t * 2.2f) + sinf(TAU * f * 2.0f * t) * 0.18f * expf(-t * 3.5f) +
          sinf(TAU * f * 2.76f * t) * 0.1f * expf(-t * 5.0f) + sinf(TAU * f * 5.4f * t) * 0.04f * expf(-t * 9.0f)) *
         attack(t, 0.004f);
}

static float slap(float t, float *lp) {
  *lp += (noise() - *lp) * 0.45f;
  return *lp * 0.9f * expf(-t * 60) * attack(t, 0.002f);
}
static float drum(float t, float f, float *lp) {
  *lp += (noise() - *lp) * 0.08f;
  return (sinf(TAU * f * (1 - 0.3f * t) * t) * 0.8f * expf(-t * 9) + *lp * 0.6f * expf(-t * 30)) * attack(t, 0.003f);
}

static cw_sound make(int kind) {
  static const float LEN[AS_SND_COUNT] = { 0.25f, 0.06f, 0.2f, 0.12f, 0.5f, 0.9f, 0.45f, 0.45f, 1.0f, 2.6f, 1.4f, 2.4f };
  int n = (int)(LEN[kind] * RATE);
  float *pcm = malloc(sizeof(float) * (size_t)n);
  if (!pcm) CW_FATAL("ashlar: no memory for a sound");
  float lp = 0, lp2 = 0;
  for (int i = 0; i < n; i++) {
    float t = (float)i / RATE, v = 0;
    switch (kind) {
    case AS_SND_CARD: v = slap(t, &lp) + sinf(TAU * 180 * t) * 0.15f * expf(-t * 40) * attack(t, 0.002f); break;
    case AS_SND_PICK:
      lp += (noise() - lp) * 0.3f;
      v = (sinf(TAU * 1500 * t) * 0.25f + lp * 0.25f) * expf(-t * 120) * attack(t, 0.001f);
      break;
    case AS_SND_LIFT:
      lp += (noise() - lp) * (0.1f + 0.6f * t / 0.2f);
      v = lp * 0.5f * sinf(3.14159f * fminf(t / 0.2f, 1)) * attack(t, 0.01f);
      break;
    case AS_SND_CONFIRM:
      lp += (noise() - lp) * 0.25f;
      v = (sinf(TAU * 620 * t) * 0.35f * expf(-t * 40) + lp * 0.4f * expf(-t * 120)) * attack(t, 0.0015f);
      break;
    case AS_SND_PASS:
      for (int k = 0; k < 5; k++) {
        float s = t - 0.07f * (float)k;
        if (s > 0) v += slap(s, k & 1 ? &lp2 : &lp) * 0.6f;
      }
      break;
    case AS_SND_STONE:
      lp += (noise() - lp) * 0.05f;
      v = (sinf(TAU * 70 * (1 - 0.2f * t) * t) * 0.9f * expf(-t * 7) + lp * 1.3f * expf(-t * 22)) * attack(t, 0.004f) +
          bell(t, 196) * 0.12f;
      break;
    case AS_SND_SELL:
      v = slap(t, &lp) * 0.8f + (t > 0.08f ? (sinf(TAU * 2700 * t) * 0.25f + sinf(TAU * 4000 * t) * 0.1f) * expf(-(t - 0.08f) * 30) : 0);
      break;
    case AS_SND_COIN:
      v = ((sinf(TAU * 2600 * t) * 0.3f + sinf(TAU * 3900 * t) * 0.12f) * expf(-t * 28) +
           (t > 0.09f ? (sinf(TAU * 3100 * t) * 0.24f + sinf(TAU * 4650 * t) * 0.1f) * expf(-(t - 0.09f) * 30) : 0)) *
          attack(t, 0.002f);
      break;
    case AS_SND_BATTLE: v = drum(t, 90, &lp) + (t > 0.32f ? drum(t - 0.32f, 80, &lp2) : 0); break;
    case AS_SND_AGE:
      v = (sinf(TAU * 110 * t) * 0.4f + sinf(TAU * 110 * 2.4f * t) * 0.2f * expf(-t * 1.5f) + sinf(TAU * 110 * 3.9f * t) * 0.1f * expf(-t * 3)) *
          expf(-t * 1.2f) * attack(t, 0.02f);
      break;
    case AS_SND_TURN: v = bell(t, 784) * 0.5f; break;
    default:
      v = bell(t, 392) * 0.4f + (t > 0.22f ? bell(t - 0.22f, 494) * 0.4f : 0) + (t > 0.44f ? bell(t - 0.44f, 587) * 0.5f : 0);
      break;
    }
    pcm[i] = v * 0.5f;
  }
  for (int i = 0; i < 300 && i < n; i++) pcm[n - 1 - i] *= (float)i / 300.0f; /* every tail ends at zero */
  cw_sound s = cw_sound_from_pcm(pcm, n, 1, RATE, &(cw_sound_desc){ .max_voices = 6, .bus = cw_shell_sfx_bus() });
  free(pcm);
  return s;
}

void as_sound_init(void) {
  if (ready) return;
  for (int k = 0; k < AS_SND_COUNT; k++) SND[k] = make(k);
  ready = true;
}

void as_sound_play(int which, float vol, float pitch) {
  if (!ready || which < 0 || which >= AS_SND_COUNT) return;
  const char *m = cw_test_env("ASHLAR_TEST_MUTE"); /* the sound check's control: nothing is played (read each time: */
  if (m && m[0] == '1') return;                       /* the switch comes in after init) */
  cw_audio_play(SND[which], &(cw_play_desc){ .volume = vol, .pitch = pitch });
  played++;
  kinds |= 1 << which;
}

int32_t as_sound_count(void) { return played; }
int32_t as_sound_kinds(void) { return kinds; }
