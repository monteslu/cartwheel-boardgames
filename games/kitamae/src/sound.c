/* Kitamae's sound (sound.h), synthesised at load:
 *   knock    a wooden traveller set down on the map: a short low knock, its noise darkened
 *   pick     the cursor moving: a very soft high tick
 *   lift     a traveller picked up: a soft knock that rises
 *   confirm  a plain choice: a muted click with a short tone
 *   card     a card played or bought: a soft brush of filtered noise, falling
 *   house    a house set into a town: a deeper knock and a small bell
 *   coin     coins: two clinks, soft
 *   goods    goods made: a run of small knocks, like pieces gathered in a hand
 *   seal     a province's seal turned: a low wooden tap and a warm hum
 *   hire     a traveller hired: two knocks rising
 *   turn     the turn passes: a pair of wooden clappers struck once, a short dry ring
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

static cw_sound SND[KI_SND_COUNT];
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
/* a wooden knock at f Hz: a falling tone, a second mode, and a burst of darkened noise */
static float knock(float t, float f, float *lp) {
  *lp += (noise() - *lp) * 0.18f;
  return (sinf(TAU * f * (1 - 0.25f * t) * t) * 0.6f * expf(-t * 38) + sinf(TAU * f * 2.3f * t) * 0.18f * expf(-t * 70) +
          *lp * 0.9f * expf(-t * 90)) *
         attack(t, 0.0015f);
}

static cw_sound make(int kind) {
  static const float LEN[KI_SND_COUNT] = { 0.25f, 0.06f, 0.22f, 0.12f, 0.24f, 0.9f, 0.5f, 0.5f, 0.6f, 0.4f, 0.5f, 2.4f };
  int n = (int)(LEN[kind] * RATE);
  float *pcm = malloc(sizeof(float) * (size_t)n);
  if (!pcm) CW_FATAL("kitamae: no memory for a sound");
  float lp = 0, lp2 = 0;
  for (int i = 0; i < n; i++) {
    float t = (float)i / RATE, v = 0;
    switch (kind) {
    case KI_SND_KNOCK: v = knock(t, 240, &lp); break;
    case KI_SND_PICK:
      lp += (noise() - lp) * 0.3f;
      v = (sinf(TAU * 1500 * t) * 0.25f + lp * 0.25f) * expf(-t * 120) * attack(t, 0.001f);
      break;
    case KI_SND_LIFT: v = sinf(TAU * (300 + 500 * t) * t) * 0.45f * expf(-t * 22) * attack(t, 0.003f); break;
    case KI_SND_CONFIRM:
      lp += (noise() - lp) * 0.25f;
      v = (sinf(TAU * 620 * t) * 0.35f * expf(-t * 40) + lp * 0.4f * expf(-t * 120)) * attack(t, 0.0015f);
      break;
    case KI_SND_CARD:
      lp += (noise() - lp) * (0.35f - 0.25f * fminf(t / 0.18f, 1));
      v = lp * 0.9f * sinf(3.14159f * fminf(t / 0.2f, 1)) * attack(t, 0.01f);
      break;
    case KI_SND_SEAL:
      v = knock(t, 140, &lp) + (sinf(TAU * 196 * t) * 0.14f + sinf(TAU * 294 * t) * 0.08f) * sinf(3.14159f * fminf(t / 0.6f, 1));
      break;
    case KI_SND_HOUSE: v = knock(t, 170, &lp) + (t > 0.06f ? bell(t - 0.06f, 1046) * 0.22f : 0); break;
    case KI_SND_COIN:
      v = ((sinf(TAU * 2600 * t) * 0.3f + sinf(TAU * 3900 * t) * 0.12f) * expf(-t * 28) +
           (t > 0.09f ? (sinf(TAU * 3100 * t) * 0.24f + sinf(TAU * 4650 * t) * 0.1f) * expf(-(t - 0.09f) * 30) : 0)) *
          attack(t, 0.002f);
      break;
    case KI_SND_HIRE: v = knock(t, 220, &lp) + (t > 0.1f ? knock(t - 0.1f, 300, &lp2) * 0.8f : 0); break;
    case KI_SND_GOODS:
      for (int k = 0; k < 4; k++) {
        float s = t - 0.075f * (float)k;
        if (s > 0) v += sinf(TAU * (330 + 40 * (float)k) * s) * 0.35f * expf(-s * 55) * attack(s, 0.0015f);
      }
      break;
    case KI_SND_TURN: /* clappers: two hard woods, a bright knock with a short ring */
      lp += (noise() - lp) * 0.5f;
      v = (sinf(TAU * 1180 * t) * 0.4f * expf(-t * 30) + sinf(TAU * 2950 * t) * 0.15f * expf(-t * 45) + lp * 0.5f * expf(-t * 160)) * attack(t, 0.001f);
      break;
    default: /* end: G, B, D, a little apart, the last held */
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

void ki_sound_init(void) {
  if (ready) return;
  for (int k = 0; k < KI_SND_COUNT; k++) SND[k] = make(k);
  ready = true;
}

void ki_sound_play(int which, float vol, float pitch) {
  if (!ready || which < 0 || which >= KI_SND_COUNT) return;
  const char *m = cw_test_env("KITAMAE_TEST_MUTE"); /* the sound check's control: nothing is played (read each time: */
  if (m && m[0] == '1') return;                       /* the switch comes in after init) */
  cw_audio_play(SND[which], &(cw_play_desc){ .volume = vol, .pitch = pitch });
  played++;
  kinds |= 1 << which;
}

int32_t ki_sound_count(void) { return played; }
int32_t ki_sound_kinds(void) { return kinds; }
