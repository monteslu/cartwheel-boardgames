/* Worsted's sound (sound.h), synthesised at load:
 *   build    a building set down: a deep wooden knock with a brick's dull second knock
 *   pick     the cursor moving: a very soft high tick
 *   card     a card played: a short brush of paper (filtered noise)
 *   confirm  a plain choice: a muted click with a short tone
 *   canal    a canal: a hollow low bump and a slow wash of water
 *   rail     a railway: two iron clanks and a short soft whistle
 *   sell     goods sold: a low cart rumble and a small bell
 *   coin     money: two clinks, soft
 *   develop  tiles taken off: two light taps
 *   loan     a loan: a heavy dull bag of coins
 *   turn     the turn passes: one stroke of a mill bell, a long gentle fade
 *   era      an era ends: three bell notes up a major chord
 * Every envelope starts with a few milliseconds of attack (no click) and ends at zero; nothing is loud. */
#include "sound.h"

#include <math.h>
#include <stdlib.h>

#include "cartwheel/audio.h"
#include "cartwheel/debug.h"
#include "cartwheel/shell.h"

#define RATE 44100
#define TAU 6.2831853f

static cw_sound SND[WO_SND_COUNT];
static bool ready;
static int32_t played, kinds;
static uint32_t rng = 1013904223u;
static float noise(void) { rng = rng * 1664525u + 1013904223u; return (float)(rng >> 8) / 8388608.0f - 1.0f; }
static float attack(float t, float a) { return t < a ? t / a : 1.0f; }

static float bell(float t, float f) {
  return (sinf(TAU * f * t) * 0.5f * expf(-t * 2.2f) + sinf(TAU * f * 2.0f * t) * 0.18f * expf(-t * 3.5f) +
          sinf(TAU * f * 2.76f * t) * 0.1f * expf(-t * 5.0f) + sinf(TAU * f * 5.4f * t) * 0.04f * expf(-t * 9.0f)) *
         attack(t, 0.004f);
}
static float knock(float t, float f, float *lp) {
  *lp += (noise() - *lp) * 0.18f;
  return (sinf(TAU * f * (1 - 0.25f * t) * t) * 0.6f * expf(-t * 38) + sinf(TAU * f * 2.3f * t) * 0.18f * expf(-t * 70) +
          *lp * 0.9f * expf(-t * 90)) *
         attack(t, 0.0015f);
}
static float clink(float t, float f) {
  return (sinf(TAU * f * t) * 0.3f + sinf(TAU * f * 1.5f * t) * 0.12f) * expf(-t * 28) * attack(t, 0.002f);
}

static cw_sound make(int kind) {
  static const float LEN[WO_SND_COUNT] = { 0.35f, 0.06f, 0.16f, 0.12f, 0.9f, 0.8f, 0.9f, 0.4f, 0.25f, 0.45f, 1.6f, 2.4f };
  int n = (int)(LEN[kind] * RATE);
  float *pcm = malloc(sizeof(float) * (size_t)n);
  if (!pcm) CW_FATAL("worsted: no memory for a sound");
  float lp = 0, lp2 = 0;
  for (int i = 0; i < n; i++) {
    float t = (float)i / RATE, v = 0;
    switch (kind) {
    case WO_SND_BUILD: v = knock(t, 150, &lp) + (t > 0.05f ? knock(t - 0.05f, 210, &lp2) * 0.5f : 0); break;
    case WO_SND_PICK:
      lp += (noise() - lp) * 0.3f;
      v = (sinf(TAU * 1500 * t) * 0.25f + lp * 0.25f) * expf(-t * 120) * attack(t, 0.001f);
      break;
    case WO_SND_CARD:
      lp += (noise() - lp) * 0.45f;
      lp2 += (lp - lp2) * 0.3f;
      v = (lp - lp2) * 0.9f * sinf(3.14159f * fminf(t / 0.16f, 1));
      break;
    case WO_SND_CONFIRM:
      lp += (noise() - lp) * 0.25f;
      v = (sinf(TAU * 620 * t) * 0.35f * expf(-t * 40) + lp * 0.4f * expf(-t * 120)) * attack(t, 0.0015f);
      break;
    case WO_SND_CANAL:
      lp += (noise() - lp) * 0.04f;
      v = sinf(TAU * 80 * t) * 0.55f * expf(-t * 12) * attack(t, 0.004f) + lp * 1.4f * sinf(3.14159f * fminf(t / 0.9f, 1)) * 0.6f;
      break;
    case WO_SND_RAIL: {
      float wh = t > 0.3f ? (sinf(TAU * 880 * t) * 0.6f + sinf(TAU * 1320 * t) * 0.3f) * 0.12f * sinf(3.14159f * fminf((t - 0.3f) / 0.45f, 1)) : 0;
      v = clink(t, 900) * 0.7f + (t > 0.12f ? clink(t - 0.12f, 820) * 0.6f : 0) + wh;
      break;
    }
    case WO_SND_SELL:
      lp += (noise() - lp) * 0.03f;
      v = lp * 1.6f * expf(-t * 5) * attack(t, 0.01f) + (t > 0.25f ? bell(t - 0.25f, 1175) * 0.18f : 0);
      break;
    case WO_SND_COIN: v = clink(t, 2600) + (t > 0.09f ? clink(t - 0.09f, 3100) * 0.8f : 0); break;
    case WO_SND_DEVELOP: v = knock(t, 420, &lp) * 0.5f + (t > 0.1f ? knock(t - 0.1f, 470, &lp2) * 0.45f : 0); break;
    case WO_SND_LOAN:
      lp += (noise() - lp) * 0.12f;
      v = (lp * 0.9f * expf(-t * 18) + sinf(TAU * 110 * t) * 0.4f * expf(-t * 14)) * attack(t, 0.003f) + clink(t, 2200) * 0.3f;
      break;
    case WO_SND_TURN: v = bell(t, 698) * 0.55f; break;
    default: v = bell(t, 349) * 0.4f + (t > 0.22f ? bell(t - 0.22f, 440) * 0.4f : 0) + (t > 0.44f ? bell(t - 0.44f, 523) * 0.5f : 0); break;
    }
    pcm[i] = v * 0.5f;
  }
  for (int i = 0; i < 300 && i < n; i++) pcm[n - 1 - i] *= (float)i / 300.0f; /* every tail ends at zero */
  cw_sound s = cw_sound_from_pcm(pcm, n, 1, RATE, &(cw_sound_desc){ .max_voices = 6, .bus = cw_shell_sfx_bus() });
  free(pcm);
  return s;
}

void wo_sound_init(void) {
  if (ready) return;
  for (int k = 0; k < WO_SND_COUNT; k++) SND[k] = make(k);
  ready = true;
}

void wo_sound_play(int which, float vol, float pitch) {
  if (!ready || which < 0 || which >= WO_SND_COUNT) return;
  const char *m = cw_test_env("WORSTED_TEST_MUTE"); /* the sound check's control: nothing is played */
  if (m && m[0] == '1') return;
  cw_audio_play(SND[which], &(cw_play_desc){ .volume = vol, .pitch = pitch });
  played++;
  kinds |= 1 << which;
}

int32_t wo_sound_count(void) { return played; }
int32_t wo_sound_kinds(void) { return kinds; }
