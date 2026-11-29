/* Bolt Haulers' sound, made in code at load (no audio files). A salvage dock in space: steel plates, bolts and soft
 * console tones, nothing harsh. Every sound is shaped with a short attack and a fade at its end (no clicks) and scaled
 * to one peak level, so none jumps out over the others.
 *   hop      a soft console tick as the cursor steps
 *   pick     a tile lifted: a light metal clink and a rising hum
 *   turn     a ratchet click as the held tile turns
 *   bolt     a tile set down: a dull plate knock and two bolts driven home
 *   scrap    a tile on the scrap pile: a loose clatter
 *   back     a tile put back: a soft falling blip
 *   deal     a tile turned up in the yard: a quiet plate tap
 *   confirm  a choice made: two rising console notes
 *   chime    a person's turn: a soft bell over a low pad
 *   launch   the lift-off: a thruster swell that rises and fades
 *   card     a route card turned: a soft air swish
 *   thud     a rock knocks a tile off: a deep knock and grit
 *   tink     a rock glances off: a small high ping
 *   zap      a cannon shoots a rock down: a falling laser tone and a puff
 *   shield   a deflector stops a rock: a shimmering hum
 *   land     touchdown on a moon: a low settling tone and a soft bump
 *   coin     credits paid: two bright clinks
 *   fanfare  the game is over: a rising four-note arpeggio, held */
#include "sound.h"

#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/audio.h"
#include "cartwheel/platform.h"
#include "cartwheel/shell.h"

#define RATE 44100
#define TAU 6.2831853f
#define MAXS 3.0f /* the longest sound, seconds */

static cw_sound snd[BH_SND_COUNT];
static bool ready;
static uint32_t rng = 9173u;
static float nz(void) { rng = rng * 1664525u + 1013904223u; return (float)(rng >> 8) / 8388608.0f - 1.0f; }
static float env(float t, float a, float d) { return t < a ? t / a : expf(-(t - a) * d); }
static float tone(float f, float t) { return sinf(TAU * f * t); }

/* a struck metal part: partials (frequency, decay per second, level) */
static float ring(const float (*m)[3], int n, float t) {
  float v = 0;
  for (int i = 0; i < n; i++) v += tone(m[i][0], t) * expf(-t * m[i][1]) * m[i][2];
  return v;
}

/* fade the tail, scale to the peak, and make the sound */
static cw_sound finish(float *pcm, int n, float peak) {
  int fade = n < 2000 ? n / 4 : 1000;
  for (int i = 0; i < fade; i++) pcm[n - 1 - i] *= (float)i / (float)fade;
  for (int i = 0; i < 64 && i < n; i++) pcm[i] *= (float)i / 64.0f;
  float mx = 1e-6f;
  for (int i = 0; i < n; i++) mx = fmaxf(mx, fabsf(pcm[i]));
  for (int i = 0; i < n; i++) pcm[i] *= peak / mx;
  cw_sound s = cw_sound_from_pcm(pcm, n, 1, RATE, &(cw_sound_desc){ .max_voices = 6, .bus = cw_shell_sfx_bus() });
  if (!s.id) CW_FATAL("bolthaulers: a sound could not be made");
  return s;
}

static void make(bh_sound which, float *pcm) {
  float secs = 0.2f, peak = 0.5f;
  switch (which) {
  case BH_SND_HOP: secs = 0.06f, peak = 0.32f; break;
  case BH_SND_PICK: secs = 0.32f; break;
  case BH_SND_TURN: secs = 0.12f, peak = 0.4f; break;
  case BH_SND_BOLT: secs = 0.55f, peak = 0.6f; break;
  case BH_SND_SCRAP: secs = 0.7f; break;
  case BH_SND_BACK: secs = 0.2f, peak = 0.4f; break;
  case BH_SND_DEAL: secs = 0.12f, peak = 0.3f; break;
  case BH_SND_CONFIRM: secs = 0.32f, peak = 0.42f; break;
  case BH_SND_CHIME: secs = 1.4f, peak = 0.42f; break;
  case BH_SND_LAUNCH: secs = 2.0f, peak = 0.45f; break;
  case BH_SND_CARD: secs = 0.4f, peak = 0.35f; break;
  case BH_SND_THUD: secs = 0.8f, peak = 0.62f; break;
  case BH_SND_TINK: secs = 0.35f, peak = 0.38f; break;
  case BH_SND_ZAP: secs = 0.5f, peak = 0.45f; break;
  case BH_SND_SHIELD: secs = 0.8f, peak = 0.4f; break;
  case BH_SND_LAND: secs = 0.9f, peak = 0.5f; break;
  case BH_SND_COIN: secs = 0.45f, peak = 0.4f; break;
  case BH_SND_FANFARE: secs = MAXS, peak = 0.5f; break;
  default: CW_FATAL("bolthaulers: no sound %d", (int)which);
  }
  int n = (int)(secs * RATE);
  float lp = 0, lp2 = 0;
  for (int i = 0; i < n; i++) {
    float t = (float)i / RATE, v = 0, x = nz();
    switch (which) {
    case BH_SND_HOP: v = tone(1250, t) * env(t, 0.002f, 70) + tone(2500, t) * env(t, 0.001f, 120) * 0.2f; break;
    case BH_SND_PICK: {
      static const float m[][3] = { { 1480, 26, 0.4f }, { 2210, 34, 0.25f }, { 3330, 50, 0.12f } };
      v = ring(m, 3, t) + tone(300 + 500 * t, t) * env(t, 0.04f, 9) * 0.25f;
    } break;
    case BH_SND_TURN:
      for (int k = 0; k < 3; k++) { float u = t - 0.03f * (float)k; if (u >= 0) v += tone(2100 - 200 * (float)k, u) * expf(-u * 160) * 0.5f; }
      lp += (x - lp) * 0.4f; v += lp * expf(-t * 90) * 0.3f;
      break;
    case BH_SND_BOLT: {
      static const float m[][3] = { { 150, 14, 0.6f }, { 233, 20, 0.35f }, { 611, 32, 0.2f }, { 1245, 50, 0.08f } };
      lp += (x - lp) * 0.15f;
      v = ring(m, 4, t) + lp * env(t, 0.001f, 40) * 0.5f;
      for (int k = 0; k < 2; k++) { float u = t - 0.17f - 0.09f * (float)k; if (u >= 0) v += (tone(1850, u) * 0.4f + tone(2900, u) * 0.2f) * expf(-u * 70); }
    } break;
    case BH_SND_SCRAP: {
      lp += (x - lp) * 0.3f;
      for (int k = 0; k < 5; k++) {
        float u = t - (0.0f + 0.07f * (float)k + 0.02f * (float)(k * k % 3));
        if (u >= 0) v += (tone(420 + 170 * (float)k, u) * 0.4f + lp * 0.5f) * expf(-u * 35) * (1.0f - 0.15f * (float)k);
      }
    } break;
    case BH_SND_BACK: v = tone(900 - 900 * t, t) * env(t, 0.004f, 18); break;
    case BH_SND_DEAL: lp += (x - lp) * 0.35f; v = lp * env(t, 0.001f, 60) * 0.6f + tone(820, t) * env(t, 0.001f, 55) * 0.5f; break;
    case BH_SND_CONFIRM: {
      float u = t - 0.09f;
      v = tone(880, t) * env(t, 0.004f, 22) * 0.5f + (u >= 0 ? tone(1318.5f, u) * env(u, 0.004f, 12) * 0.55f : 0);
    } break;
    case BH_SND_CHIME:
      v = (tone(659.3f, t) * 0.5f + tone(988, t) * 0.25f + tone(1318.5f, t) * 0.1f) * env(t, 0.006f, 3.0f) +
          tone(329.6f, t) * sinf(3.14159f * fminf(1, t / 1.4f)) * 0.18f;
      break;
    case BH_SND_LAUNCH: {
      lp += (x - lp) * 0.05f, lp2 += (lp - lp2) * 0.08f;
      float sw = sinf(3.14159f * fminf(1, t / secs));
      v = (lp2 * 6.0f + tone(70 + 40 * t, t) * 0.35f + tone(140 + 80 * t, t) * 0.12f) * sw * sw;
    } break;
    case BH_SND_CARD: {
      float k = 0.05f + 0.35f * sinf(3.14159f * fminf(1, t / 0.35f));
      lp += (x - lp) * k;
      v = lp * sinf(3.14159f * fminf(1, t / 0.38f));
    } break;
    case BH_SND_THUD: {
      static const float m[][3] = { { 70, 9, 0.7f }, { 132, 15, 0.35f }, { 330, 30, 0.12f } };
      lp += (x - lp) * 0.2f, lp2 += (lp - lp2) * 0.3f;
      v = ring(m, 3, t) + lp2 * env(t, 0.002f, 10) * 0.9f;
    } break;
    case BH_SND_TINK: { static const float m[][3] = { { 2640, 18, 0.5f }, { 3960, 26, 0.25f } }; v = ring(m, 2, t); } break;
    case BH_SND_ZAP:
      lp += (x - lp) * 0.12f;
      v = tone(1400 * expf(-t * 5) + 200, t) * env(t, 0.003f, 9) * 0.5f + (t > 0.12f ? lp * env(t - 0.12f, 0.01f, 9) * 1.2f : 0);
      break;
    case BH_SND_SHIELD:
      v = (tone(520, t) * 0.4f + tone(523.5f, t) * 0.4f + tone(1040, t) * 0.15f) * (0.75f + 0.25f * tone(9, t)) * sinf(3.14159f * fminf(1, t / secs));
      break;
    case BH_SND_LAND:
      lp += (x - lp) * 0.08f;
      v = tone(260 - 120 * t, t) * env(t, 0.05f, 3.5f) * 0.4f + (t > 0.45f ? (tone(95, t) * 0.5f + lp * 0.6f) * env(t - 0.45f, 0.004f, 14) : 0);
      break;
    case BH_SND_COIN:
      v = (tone(2637, t) * 0.4f + tone(3951, t) * 0.2f) * env(t, 0.001f, 30) +
          (t > 0.08f ? (tone(3136, t) * 0.4f + tone(4699, t) * 0.15f) * env(t - 0.08f, 0.001f, 22) : 0);
      break;
    case BH_SND_FANFARE: {
      static const float notes[4] = { 523.25f, 659.25f, 783.99f, 1046.5f };
      for (int k = 0; k < 4; k++) {
        float u = t - 0.16f * (float)k;
        if (u < 0) continue;
        float d = k == 3 ? 1.1f : 2.6f;
        v += (tone(notes[k], u) * 0.45f + tone(notes[k] * 2, u) * 0.12f + tone(notes[k] * 3, u) * 0.05f) * env(u, 0.01f, d);
      }
      v += (tone(261.6f, t) + tone(392, t) * 0.6f) * 0.12f * sinf(3.14159f * fminf(1, t / secs));
    } break;
    default: break;
    }
    pcm[i] = v;
  }
  snd[which] = finish(pcm, n, peak);
}

void bh_sound_init(void) {
  float *pcm = malloc(sizeof(float) * (size_t)(MAXS * RATE + 16));
  if (!pcm) CW_FATAL("bolthaulers: no memory for the sounds");
  for (int s = 0; s < BH_SND_COUNT; s++) make((bh_sound)s, pcm);
  free(pcm);
  ready = true;
}

void bh_sound_play(bh_sound s, float vol, float pitch, float pan) {
  if (!ready || s < 0 || s >= BH_SND_COUNT) CW_FATAL("bolthaulers: sound %d played before bh_sound_init", (int)s);
  cw_audio_play(snd[s], &(cw_play_desc){ .volume = vol, .pitch = pitch > 0 ? pitch : 1, .pan = pan });
}
