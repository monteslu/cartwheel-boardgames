/* Saltmark's sound (sound.h), synthesised at load:
 *   knock    a wooden block set down on the board: a short low knock, its noise darkened
 *   pick     the cursor moving: a very soft high tick
 *   lift     a block picked up: a soft knock that rises
 *   confirm  a plain choice: a muted click with a short tone
 *   push     a rival's block knocked aside: two dull knocks
 *   seal     a route claimed: a soft low press and a warm hum, like wax under a stamp
 *   office   a little house set into its square: a deeper knock and a small bell
 *   coin     a point: two clinks, soft
 *   learn    an ability: two bell notes rising a fifth
 *   home     traders brought home: a run of small knocks, like blocks gathered in a hand
 *   turn     the turn passes: one stroke of a small ship's bell, a long gentle fade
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

static cw_sound SND[SM_SND_COUNT];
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
  static const float LEN[SM_SND_COUNT] = { 0.25f, 0.06f, 0.22f, 0.12f, 0.36f, 0.6f, 0.9f, 0.5f, 1.4f, 0.5f, 1.6f, 2.4f };
  int n = (int)(LEN[kind] * RATE);
  float *pcm = malloc(sizeof(float) * (size_t)n);
  if (!pcm) CW_FATAL("saltmark: no memory for a sound");
  float lp = 0, lp2 = 0;
  for (int i = 0; i < n; i++) {
    float t = (float)i / RATE, v = 0;
    switch (kind) {
    case SM_SND_KNOCK: v = knock(t, 240, &lp); break;
    case SM_SND_PICK:
      lp += (noise() - lp) * 0.3f;
      v = (sinf(TAU * 1500 * t) * 0.25f + lp * 0.25f) * expf(-t * 120) * attack(t, 0.001f);
      break;
    case SM_SND_LIFT: v = sinf(TAU * (300 + 500 * t) * t) * 0.45f * expf(-t * 22) * attack(t, 0.003f); break;
    case SM_SND_CONFIRM:
      lp += (noise() - lp) * 0.25f;
      v = (sinf(TAU * 620 * t) * 0.35f * expf(-t * 40) + lp * 0.4f * expf(-t * 120)) * attack(t, 0.0015f);
      break;
    case SM_SND_PUSH: v = knock(t, 180, &lp) + (t > 0.11f ? knock(t - 0.11f, 150, &lp2) * 0.8f : 0); break;
    case SM_SND_SEAL:
      lp += (noise() - lp) * 0.05f;
      v = (sinf(TAU * 95 * t) * 0.6f * expf(-t * 9) + lp * 1.2f * expf(-t * 25)) * attack(t, 0.006f) +
          (sinf(TAU * 196 * t) * 0.18f + sinf(TAU * 294 * t) * 0.1f) * sinf(3.14159f * fminf(t / 0.6f, 1));
      break;
    case SM_SND_OFFICE: v = knock(t, 170, &lp) + (t > 0.06f ? bell(t - 0.06f, 1046) * 0.22f : 0); break;
    case SM_SND_COIN:
      v = ((sinf(TAU * 2600 * t) * 0.3f + sinf(TAU * 3900 * t) * 0.12f) * expf(-t * 28) +
           (t > 0.09f ? (sinf(TAU * 3100 * t) * 0.24f + sinf(TAU * 4650 * t) * 0.1f) * expf(-(t - 0.09f) * 30) : 0)) *
          attack(t, 0.002f);
      break;
    case SM_SND_LEARN: v = bell(t, 587) * 0.5f + (t > 0.18f ? bell(t - 0.18f, 880) * 0.5f : 0); break;
    case SM_SND_HOME:
      for (int k = 0; k < 4; k++) {
        float s = t - 0.075f * (float)k;
        if (s > 0) v += sinf(TAU * (330 + 40 * (float)k) * s) * 0.35f * expf(-s * 55) * attack(s, 0.0015f);
      }
      break;
    case SM_SND_TURN: v = bell(t, 784) * 0.55f; break;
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

void sm_sound_init(void) {
  if (ready) return;
  for (int k = 0; k < SM_SND_COUNT; k++) SND[k] = make(k);
  ready = true;
}

void sm_sound_play(int which, float vol, float pitch) {
  if (!ready || which < 0 || which >= SM_SND_COUNT) return;
  const char *m = cw_test_env("SALTMARK_TEST_MUTE"); /* the sound check's control: nothing is played (read each time: */
  if (m && m[0] == '1') return;                       /* the switch comes in after init) */
  cw_audio_play(SND[which], &(cw_play_desc){ .volume = vol, .pitch = pitch });
  played++;
  kinds |= 1 << which;
}

int32_t sm_sound_count(void) { return played; }
int32_t sm_sound_kinds(void) { return kinds; }
