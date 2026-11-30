/* Tideholm's sound, made in code at load (no audio files), wood and water to match an island table:
 *   tick    the cursor: a small dry tap of wood
 *   pick    a confirm: a round wooden tock
 *   back    a take-back: the tock, lower and falling
 *   land    a piece set down: a hollow wooden knock
 *   dice    the dice: a short run of clicks that settles
 *   card    a card into a hand: a soft papery flick
 *   points  points scored: a small bright bell
 *   turn    a person's turn: two soft chime notes, rising
 *   horn    the corsair sails: a low swelling horn
 *   trade   an offer accepted: two bells, falling then rising
 *   end     the game is over: a gentle rising run of bells
 * Every sound fades in over a few milliseconds and out to silence, so none clicks. */
#include "sound.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/audio.h"
#include "cartwheel/base.h"
#include "cartwheel/shell.h"

#define RATE 44100
#define TAU 6.2831853f

static cw_sound snd[TH_SND_COUNT];
static bool ready;
static uint32_t rng = 9311u;
static float nz(void) { rng = rng * 1664525u + 1013904223u; return (float)(rng >> 8) / 8388608.0f - 1.0f; }

static float bell(float f, float t, float decay) {
  if (t < 0) return 0;
  float on = fminf(1, t * 220);
  return (sinf(TAU * f * t) * 0.55f + sinf(TAU * f * 2.0f * t) * 0.18f * expf(-t * 4) + sinf(TAU * f * 3.01f * t) * 0.07f * expf(-t * 7)) *
         expf(-t * decay) * on;
}
static float click(float t, float f) { return t < 0 ? 0 : sinf(TAU * f * t) * expf(-t * 160) * fminf(1, t * 3000); }

static cw_sound make(th_sound k, float secs) {
  int n = (int)(secs * (float)RATE);
  float *pcm = calloc((size_t)n, sizeof *pcm);
  if (!pcm) CW_FATAL("tideholm: no memory for a sound");
  float lp = 0;
  for (int i = 0; i < n; i++) {
    float t = (float)i / (float)RATE, v = 0, w = nz();
    switch (k) {
    case TH_SND_TICK: v = sinf(TAU * 1250 * t) * expf(-t * 90) * 0.35f + w * expf(-t * 400) * 0.08f; break;
    case TH_SND_PICK: v = (sinf(TAU * 520 * t) * 0.5f + sinf(TAU * 790 * t) * 0.22f) * expf(-t * 32) * fminf(1, t * 900) + w * expf(-t * 300) * 0.1f; break;
    case TH_SND_BACK: v = sinf(TAU * (430 - 160 * t) * t) * expf(-t * 26) * fminf(1, t * 900) * 0.5f; break;
    case TH_SND_LAND:
      lp += (w - lp) * 0.3f;
      v = (sinf(TAU * (200 - 60 * t) * t) * expf(-t * 24) * 0.6f + sinf(TAU * 430 * t) * expf(-t * 45) * 0.2f + lp * expf(-t * 70) * 0.3f) * fminf(1, t * 1200);
      break;
    case TH_SND_DICE: { /* clicks closer together, then two last knocks */
      static const float AT[9] = { 0, 0.07f, 0.13f, 0.18f, 0.22f, 0.26f, 0.29f, 0.4f, 0.46f };
      for (int q = 0; q < 9; q++) v += click(t - AT[q], 1600 + 220 * (float)(q % 3)) * (q >= 7 ? 0.5f : 0.3f);
      break;
    }
    case TH_SND_CARD: lp += (w - lp) * 0.5f; v = lp * expf(-t * 40) * fminf(1, t * 600) * 0.5f + sinf(TAU * 2100 * t) * expf(-t * 70) * 0.05f; break;
    case TH_SND_POINTS: v = bell(1320, t, 7) * 0.7f + bell(1980, t - 0.06f, 9) * 0.35f; break;
    case TH_SND_TURN: v = bell(784, t, 5) * 0.6f + bell(1047, t - 0.13f, 4.5f) * 0.6f; break;
    case TH_SND_HORN: {
      float env = sinf(3.14159f * fminf(1, t / 0.9f));
      v = (sinf(TAU * 110 * t) * 0.5f + sinf(TAU * 220 * t) * 0.22f + sinf(TAU * 330 * t) * 0.08f) * env * 0.7f;
      break;
    }
    case TH_SND_TRADE: v = bell(880, t, 5) * 0.5f + bell(660, t - 0.11f, 5) * 0.45f + bell(990, t - 0.22f, 4) * 0.45f; break;
    case TH_SND_END: {
      static const float NOTE[4] = { 523.25f, 659.25f, 783.99f, 1046.5f };
      for (int q = 0; q < 4; q++) v += bell(NOTE[q], t - 0.24f * (float)q, q == 3 ? 1.6f : 3.0f) * 0.42f;
      break;
    }
    default: CW_FATAL("tideholm: no sound %d", (int)k);
    }
    pcm[i] = v * 0.6f;
  }
  for (int i = 0; i < 600 && i < n; i++) pcm[n - 1 - i] *= (float)i / 600.0f; /* the tail to silence */
  cw_sound s = cw_sound_from_pcm(pcm, n, 1, RATE, &(cw_sound_desc){ .max_voices = 4, .bus = cw_shell_sfx_bus() });
  free(pcm);
  return s;
}

void th_sound_init(void) {
  static const float SECS[TH_SND_COUNT] = { 0.07f, 0.2f, 0.22f, 0.4f, 0.6f, 0.15f, 0.5f, 0.9f, 1.0f, 1.0f, 2.8f };
  for (int k = 0; k < TH_SND_COUNT; k++) snd[k] = make((th_sound)k, SECS[k]);
  ready = true;
}

void th_sound_play(th_sound s, float pan, float pitch) {
  static const float VOL[TH_SND_COUNT] = { 0.3f, 0.5f, 0.45f, 0.6f, 0.55f, 0.3f, 0.4f, 0.5f, 0.45f, 0.5f, 0.55f };
  if (!ready || s < 0 || s >= TH_SND_COUNT) return;
  pan = pan < -0.7f ? -0.7f : pan > 0.7f ? 0.7f : pan;
  cw_audio_play(snd[s], &(cw_play_desc){ .volume = VOL[s], .pitch = pitch > 0 ? pitch : 1, .pan = pan });
}
