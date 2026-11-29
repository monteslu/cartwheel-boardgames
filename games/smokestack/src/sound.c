/* Smokestack's sound, made in code at load (no audio files), soft and short, on the shell's effects bus:
 *   hop      the cursor moves to another choice: a light wooden tick
 *   pick     a good is lifted from its city: a small bright wooden tok
 *   confirm  a choice is played: a low wooden knock
 *   land     a track tile settles on the board: a wooden thud with two quiet rail clicks
 *   good     a good drops into a city: a small rounded tock
 *   turn     the turn passes to another seat: two soft bell notes
 *   coin     money comes in: two small clinks
 *   point    a point is scored: a warm bell
 *   chuff    the locomotive's chimney: a soft breath of steam
 *   whistle  a train reaches its city: a gentle two-note steam whistle that swells and fades
 *   end      the game is over: a slow rising chord
 * Presentation only: the view plays them from what changed, the rules never hear of them. */
#include "sound.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/audio.h"
#include "cartwheel/platform.h"
#include "cartwheel/shell.h"

#define RATE 44100
#define TAU 6.2831853f

static cw_sound snd[RL_SND_COUNT];
static double last_at[RL_SND_COUNT];
static bool ready;
static float gap_scale = 1;
static uint32_t rng = 9137;
static float nz(void) { rng = rng * 1664525u + 1013904223u; return (float)(rng >> 8) / 8388608.0f - 1.0f; }
static float env_ad(float t, float a, float d) { return t < a ? t / a : expf(-(t - a) * d); }

/* a bell tone: a partial set over a soft strike, fading */
static float bell(float t, float f, float decay) {
  return (sinf(TAU * f * t) * 0.5f + sinf(TAU * f * 2.0f * t) * 0.18f * expf(-t * 4) + sinf(TAU * f * 3.01f * t) * 0.08f * expf(-t * 7)) *
         expf(-t * decay) * fminf(1, t * 180);
}

static cw_sound make(int kind) {
  static const float SECS[RL_SND_COUNT] = { 0.08f, 0.14f, 0.18f, 0.32f, 0.2f, 1.1f, 0.3f, 1.2f, 0.4f, 1.1f, 2.4f };
  int n = (int)(SECS[kind] * RATE);
  float *pcm = calloc((size_t)n, sizeof *pcm);
  if (!pcm) CW_FATAL("smokestack: no memory for a sound");
  float lp = 0, lp2 = 0;
  for (int i = 0; i < n; i++) {
    float t = (float)i / RATE, v = 0, w = nz();
    switch (kind) {
    case RL_SND_HOP:
      v = sinf(TAU * 1250 * t) * expf(-t * 90) * 0.35f + w * expf(-t * 400) * 0.08f;
      break;
    case RL_SND_PICK:
      v = (sinf(TAU * 880 * t) * 0.45f + sinf(TAU * 1320 * t) * 0.18f) * expf(-t * 45) + w * expf(-t * 300) * 0.08f;
      break;
    case RL_SND_CONFIRM:
      v = sinf(TAU * (240 - 60 * t) * t) * expf(-t * 32) * 0.7f + sinf(TAU * 480 * t) * expf(-t * 60) * 0.18f + w * expf(-t * 220) * 0.12f;
      break;
    case RL_SND_LAND: { /* wood on the board, then the rails ring twice, quietly */
      lp += (w - lp) * 0.25f;
      v = sinf(TAU * (150 - 50 * t) * t) * expf(-t * 22) * 0.7f + lp * expf(-t * 70) * 0.35f;
      for (int k = 0; k < 2; k++) {
        float tk = t - 0.045f - 0.055f * (float)k;
        if (tk > 0) v += (sinf(TAU * 2400 * tk) * 0.12f + sinf(TAU * 3550 * tk) * 0.07f) * expf(-tk * 70);
      }
      break;
    }
    case RL_SND_GOOD:
      v = sinf(TAU * 520 * t) * expf(-t * 38) * 0.5f + sinf(TAU * 780 * t) * expf(-t * 55) * 0.15f + w * expf(-t * 350) * 0.06f;
      break;
    case RL_SND_TURN: /* G5 then C6 */
      v = bell(t, 784, 3.2f) * 0.55f + (t > 0.16f ? bell(t - 0.16f, 1046.5f, 3.0f) * 0.5f : 0);
      break;
    case RL_SND_COIN:
      v = (sinf(TAU * 2637 * t) * 0.3f + sinf(TAU * 3951 * t) * 0.12f) * expf(-t * 30) * fminf(1, t * 400) +
          (t > 0.07f ? (sinf(TAU * 3136 * (t - 0.07f)) * 0.26f + sinf(TAU * 4699 * (t - 0.07f)) * 0.1f) * expf(-(t - 0.07f) * 26) : 0);
      break;
    case RL_SND_POINT: /* E5 with a fifth over it */
      v = bell(t, 659.25f, 2.6f) * 0.6f + bell(t, 987.8f, 3.4f) * 0.25f;
      break;
    case RL_SND_CHUFF: /* breathy low noise that swells and fades */
      lp += (w - lp) * 0.08f, lp2 += (lp - lp2) * 0.12f;
      v = lp2 * 5.0f * sinf(3.14159f * fminf(1, t / 0.4f)) * expf(-t * 4);
      break;
    case RL_SND_WHISTLE: { /* two reeds a third apart, a touch of breath, a slow swell and a slower fade */
      float sw = t < 0.18f ? t / 0.18f : expf(-(t - 0.18f) * 3.2f);
      float vib = 1 + 0.004f * sinf(TAU * 5.5f * t);
      lp += (w - lp) * 0.3f;
      v = (sinf(TAU * 587.3f * vib * t) * 0.32f + sinf(TAU * 740 * vib * t) * 0.26f + sinf(TAU * 1174.7f * vib * t) * 0.06f + lp * 0.08f) * sw;
      break;
    }
    case RL_SND_END: { /* C4 E4 G4 C5, each a little later, ringing together */
      static const float F[4] = { 261.63f, 329.63f, 392.0f, 523.25f };
      for (int k = 0; k < 4; k++) {
        float tk = t - 0.22f * (float)k;
        if (tk > 0) v += bell(tk, F[k], 1.5f) * 0.3f;
      }
      break;
    }
    default: CW_FATAL("smokestack: no sound %d", kind);
    }
    pcm[i] = v * env_ad(t, 0.0015f, 0);
  }
  for (int i = 0; i < 300 && i < n; i++) pcm[n - 1 - i] *= (float)i / 300.0f; /* no click at the end */
  cw_sound s = cw_sound_from_pcm(pcm, n, 1, RATE, &(cw_sound_desc){ .max_voices = 4, .bus = cw_shell_sfx_bus() });
  free(pcm);
  return s;
}

void rl_sound_pace(float scale) { gap_scale = scale > 0 ? scale : 1; }

void rl_sound_init(void) {
  for (int k = 0; k < RL_SND_COUNT; k++) snd[k] = make(k), last_at[k] = -1;
  ready = true;
}

bool rl_sound_play(rl_sound s, float pitch) {
  /* how loud each is, and the least gap between two of a kind (a burst plays once) */
  static const float VOL[RL_SND_COUNT] = { 0.3f, 0.45f, 0.5f, 0.55f, 0.32f, 0.32f, 0.38f, 0.42f, 0.16f, 0.36f, 0.5f };
  static const float GAP[RL_SND_COUNT] = { 0.05f, 0.1f, 0.1f, 0.12f, 0.09f, 0.5f, 0.15f, 0.3f, 0.12f, 0.8f, 2.0f };
  if (!ready || s < 0 || s >= RL_SND_COUNT) return false;
  double now = cw_time();
  if (last_at[s] >= 0 && now - last_at[s] < GAP[s] * gap_scale) return false;
  last_at[s] = now;
  cw_audio_play(snd[s], &(cw_play_desc){ .volume = VOL[s], .pitch = pitch > 0 ? pitch : 1 });
  return true;
}
