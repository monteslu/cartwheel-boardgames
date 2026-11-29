/* Sevenfold Vale's sound, made in code at load (no audio files), all soft and warm to match a sunny valley of wooden
 * cottages:
 *   tick      the cursor: a small dry tap of wood
 *   pick      a confirm: a round wooden tock
 *   back      a take-back: the tock, lower and falling
 *   land      a building set down: a hollow wooden knock and a little grit
 *   reshape   a hex turning over: a short swell of soft earth and a low thump
 *   token     a power token: a glass bead dropping into a clay bowl
 *   points    points scored: a small bright bell
 *   turn      a person's turn: two soft chime notes, rising
 *   round     a new round: one low hand bell
 *   town      a town founded: three bell notes together, swelling and fading
 *   end       the final count: a gentle rising run of bells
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

static cw_sound snd[SV_SND_COUNT];
static bool ready;
static uint32_t rng = 7177u;
static float nz(void) { rng = rng * 1664525u + 1013904223u; return (float)(rng >> 8) / 8388608.0f - 1.0f; }

/* a soft bell: a fundamental and two quieter, quicker partials */
static float bell(float f, float t, float decay) {
  if (t < 0) return 0;
  float on = fminf(1, t * 220);
  return (sinf(TAU * f * t) * 0.55f + sinf(TAU * f * 2.0f * t) * 0.18f * expf(-t * 4) + sinf(TAU * f * 3.01f * t) * 0.07f * expf(-t * 7)) *
         expf(-t * decay) * on;
}

static cw_sound make(sv_sound k, float secs) {
  int n = (int)(secs * (float)RATE);
  float *pcm = calloc((size_t)n, sizeof *pcm);
  if (!pcm) CW_FATAL("sevenfoldvale: no memory for a sound");
  float lp = 0, lp2 = 0;
  for (int i = 0; i < n; i++) {
    float t = (float)i / (float)RATE, v = 0, w = nz();
    switch (k) {
    case SV_SND_TICK: v = sinf(TAU * 1250 * t) * expf(-t * 90) * 0.35f + w * expf(-t * 400) * 0.08f; break;
    case SV_SND_PICK:
      v = (sinf(TAU * 520 * t) * 0.5f + sinf(TAU * 790 * t) * 0.22f) * expf(-t * 32) * fminf(1, t * 900) + w * expf(-t * 300) * 0.1f;
      break;
    case SV_SND_BACK: v = sinf(TAU * (430 - 160 * t) * t) * expf(-t * 26) * fminf(1, t * 900) * 0.5f; break;
    case SV_SND_LAND:
      lp += (w - lp) * 0.3f;
      v = sinf(TAU * (190 - 60 * t) * t) * expf(-t * 24) * 0.6f + sinf(TAU * 410 * t) * expf(-t * 45) * 0.2f + lp * expf(-t * 70) * 0.35f;
      v *= fminf(1, t * 1200);
      break;
    case SV_SND_RESHAPE: /* low-passed noise swelling and dying over half a second, a low thump at its peak */
      lp += (w - lp) * 0.05f, lp2 += (lp - lp2) * 0.08f;
      v = lp2 * 5.0f * sinf(3.14159f * fminf(1, t / 0.5f)) + sinf(TAU * 75 * t) * expf(-fabsf(t - 0.12f) * 18) * 0.25f * fminf(1, t * 40);
      break;
    case SV_SND_TOKEN: v = (sinf(TAU * 2350 * t) * 0.4f + sinf(TAU * 3520 * t) * 0.2f) * expf(-t * 55) * fminf(1, t * 2000); break;
    case SV_SND_POINTS: v = bell(1320, t, 7) * 0.7f + bell(1980, t - 0.06f, 9) * 0.35f; break;
    case SV_SND_TURN: v = bell(784, t, 5) * 0.6f + bell(1047, t - 0.13f, 4.5f) * 0.6f; break;
    case SV_SND_ROUND: v = bell(392, t, 2.4f) * 0.8f; break;
    case SV_SND_TOWN: v = (bell(523, t, 2.2f) + bell(659, t, 2.2f) * 0.8f + bell(784, t, 2.2f) * 0.7f) * 0.45f * fminf(1, t * 12); break;
    case SV_SND_END: { /* C E G C, a quarter second apart, the last one held */
      static const float NOTE[4] = { 523.25f, 659.25f, 783.99f, 1046.5f };
      for (int q = 0; q < 4; q++) v += bell(NOTE[q], t - 0.24f * (float)q, q == 3 ? 1.6f : 3.0f) * 0.42f;
      break;
    }
    default: CW_FATAL("sevenfoldvale: no sound %d", (int)k);
    }
    pcm[i] = v * 0.6f;
  }
  for (int i = 0; i < 600 && i < n; i++) pcm[n - 1 - i] *= (float)i / 600.0f; /* the tail to silence */
  cw_sound s = cw_sound_from_pcm(pcm, n, 1, RATE, &(cw_sound_desc){ .max_voices = 4, .bus = cw_shell_sfx_bus() });
  free(pcm);
  return s;
}

void sv_sound_init(void) {
  static const float SECS[SV_SND_COUNT] = { 0.07f, 0.2f, 0.22f, 0.4f, 0.6f, 0.12f, 0.5f, 0.9f, 1.8f, 2.0f, 2.8f };
  for (int k = 0; k < SV_SND_COUNT; k++) snd[k] = make((sv_sound)k, SECS[k]);
  ready = true;
}

void sv_sound_play(sv_sound s, float pan, float pitch) {
  static const float VOL[SV_SND_COUNT] = { 0.3f, 0.5f, 0.45f, 0.6f, 0.45f, 0.25f, 0.4f, 0.5f, 0.45f, 0.5f, 0.55f };
  if (!ready || s < 0 || s >= SV_SND_COUNT) return;
  pan = pan < -0.7f ? -0.7f : pan > 0.7f ? 0.7f : pan;
  cw_audio_play(snd[s], &(cw_play_desc){ .volume = VOL[s], .pitch = pitch > 0 ? pitch : 1, .pan = pan });
}
