/* Mandible's sound, made in code at load (no audio files): heavy carved pieces on a felt-topped wooden table, and a
 * soft wooden mallet for the turn and the score. Every sound is short and quiet, with a soft attack (no clicks):
 *   tick     the cursor moving: a tiny wooden click
 *   lift     a piece taken up: a light double tap of wood
 *   back     a piece put back: the same tap, lower
 *   set      a move confirmed: a short breath of felt as the piece leaves the hand
 *   land     a piece at rest on the felt: a muffled low thud with a little wood in it
 *   stack    a piece at rest on another: a brighter clack of wood on wood over the thud
 *   turn     the next side's turn: two mallet notes, up for Ivory, lower for Ebony
 *   press    one more side of an Empress covered: a small bell, higher with each side
 *   win      the game won: a rising mallet arpeggio that rings out
 *   draw     a drawn game: two calm mallet notes
 * Everything plays on the shell's effects bus. */
#include "sound.h"

#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/audio.h"
#include "cartwheel/core.h"
#include "cartwheel/shell.h"

#define RATE 44100
#define TAU 6.2831853f

static cw_sound snd[MS_COUNT];
static float *pcm;
static uint32_t rng = 0x6d616e64u;
static float nz(void) { rng = rng * 1664525u + 1013904223u; return (float)(rng >> 8) / 8388608.0f - 1.0f; }

/* a soft start (a few milliseconds) and a short tail so no sound clicks at either end */
static cw_sound finish(int n, float gain) {
  int a = RATE / 400, z = RATE / 100;
  for (int i = 0; i < n; i++) {
    float e = 1;
    if (i < a) e = (float)i / (float)a;
    if (n - 1 - i < z) e *= (float)(n - 1 - i) / (float)z;
    pcm[i] *= e * gain;
  }
  return cw_sound_from_pcm(pcm, n, 1, RATE, &(cw_sound_desc){ .max_voices = 6, .bus = cw_shell_sfx_bus() });
}

/* a wooden knock: ringing modes {Hz, decay per second, level} over a burst of darkened noise */
static cw_sound knock(float secs, const float (*modes)[3], int nm, float noise, float k, float nd, float gain) {
  int n = (int)(secs * RATE);
  float lp = 0, lp2 = 0;
  for (int i = 0; i < n; i++) {
    float t = (float)i / RATE, v = 0;
    lp += (nz() - lp) * k, lp2 += (lp - lp2) * k;
    v += lp2 * noise * expf(-t * nd);
    for (int m = 0; m < nm; m++) v += sinf(TAU * modes[m][0] * t) * expf(-t * modes[m][1]) * modes[m][2];
    pcm[i] = v;
  }
  return finish(n, gain);
}

/* a soft mallet on a wooden bar, added into pcm at `at` seconds: the note, its fourth partial (a marimba's bright
 * overtone, gone in a moment) and a soft strike */
static void mallet(int n, float at, float f, float amp, float decay) {
  int s = (int)(at * RATE);
  for (int i = 0; s + i < n; i++) {
    float t = (float)i / RATE;
    float a = fminf(1, t * 300);
    pcm[s + i] += (sinf(TAU * f * t) * expf(-t * decay) + 0.22f * sinf(TAU * f * 3.93f * t) * expf(-t * decay * 6)) * a * amp;
  }
}

/* a small bell (inharmonic partials, a long soft fade), added at `at` seconds */
static void bell(int n, float at, float f, float amp) {
  int s = (int)(at * RATE);
  for (int i = 0; s + i < n; i++) {
    float t = (float)i / RATE;
    float a = fminf(1, t * 250);
    pcm[s + i] += (sinf(TAU * f * t) * 0.5f * expf(-t * 3.2f) + sinf(TAU * f * 2.76f * t) * 0.18f * expf(-t * 6) +
                   sinf(TAU * f * 5.40f * t) * 0.07f * expf(-t * 11)) * a * amp;
  }
}

void sound_init(void) {
  pcm = malloc(sizeof(float) * RATE * 3);
  if (!pcm) CW_FATAL("mandible: no memory for the sounds");
  { const float m[][3] = { { 1850, 95, 0.5f }, { 2900, 140, 0.2f } }; snd[MS_TICK] = knock(0.06f, m, 2, 0.6f, 0.6f, 200, 0.22f); }
  { /* lift: two quick taps, the second a touch higher */
    int n = (int)(0.16f * RATE);
    memset(pcm, 0, sizeof(float) * (size_t)n);
    for (int k = 0; k < 2; k++) {
      int s = (int)((k ? 0.045f : 0) * RATE);
      float f = k ? 1180.0f : 960.0f;
      for (int i = 0; s + i < n; i++) {
        float t = (float)i / RATE;
        pcm[s + i] += (sinf(TAU * f * t) * 0.5f + sinf(TAU * f * 1.62f * t) * 0.2f) * expf(-t * 70) * (k ? 0.8f : 1);
      }
    }
    snd[MS_LIFT] = finish(n, 0.32f);
  }
  { const float m[][3] = { { 640, 55, 0.5f }, { 1010, 80, 0.2f } }; snd[MS_BACK] = knock(0.14f, m, 2, 0.4f, 0.4f, 120, 0.3f); }
  { /* set: felt brushed as the piece leaves the hand, swelling and fading */
    int n = (int)(0.2f * RATE);
    float lp = 0, lp2 = 0;
    for (int i = 0; i < n; i++) {
      float t = (float)i / RATE;
      lp += (nz() - lp) * 0.18f, lp2 += (lp - lp2) * 0.18f;
      pcm[i] = lp2 * 3.0f * sinf(3.14159f * t / 0.2f);
    }
    snd[MS_SET] = finish(n, 0.22f);
  }
  { const float m[][3] = { { 150, 22, 0.7f }, { 236, 34, 0.3f }, { 470, 60, 0.12f } }; snd[MS_LAND] = knock(0.4f, m, 3, 1.4f, 0.12f, 45, 0.5f); }
  { const float m[][3] = { { 150, 24, 0.5f }, { 720, 45, 0.35f }, { 1130, 60, 0.2f } }; snd[MS_STACK] = knock(0.4f, m, 3, 1.0f, 0.25f, 60, 0.5f); }
  { /* turn: Ivory's two notes rise (E5 to A5), Ebony's sit lower (A4 to D5); stored as one sound each, picked by side */
    int n = (int)(0.9f * RATE);
    memset(pcm, 0, sizeof(float) * (size_t)n);
    mallet(n, 0, 659.25f, 0.42f, 7), mallet(n, 0.09f, 880.0f, 0.42f, 6);
    snd[MS_TURN] = finish(n, 0.36f);
  }
  { /* press: a bell at C6; played higher with each side covered */
    int n = (int)(1.4f * RATE);
    memset(pcm, 0, sizeof(float) * (size_t)n);
    bell(n, 0, 1046.5f, 0.7f);
    snd[MS_PRESS] = finish(n, 0.3f);
  }
  { /* win: C5 E5 G5 C6 rolled, then the chord rings out */
    int n = (int)(2.4f * RATE);
    memset(pcm, 0, sizeof(float) * (size_t)n);
    const float f[4] = { 523.25f, 659.25f, 783.99f, 1046.5f };
    for (int k = 0; k < 4; k++) mallet(n, 0.11f * (float)k, f[k], 0.34f, 2.6f);
    for (int k = 0; k < 3; k++) mallet(n, 0.55f, f[k] * 0.5f, 0.2f, 1.6f);
    snd[MS_WIN] = finish(n, 0.42f);
  }
  { /* draw: G4 then C5, calm */
    int n = (int)(1.5f * RATE);
    memset(pcm, 0, sizeof(float) * (size_t)n);
    mallet(n, 0, 392.0f, 0.4f, 3.2f), mallet(n, 0.22f, 523.25f, 0.4f, 2.6f);
    snd[MS_DRAW] = finish(n, 0.4f);
  }
  free(pcm);
  pcm = NULL;
}

static void play(mandible_sound s, float vol, float pitch) {
  cw_audio_play(snd[s], &(cw_play_desc){ .bus = cw_shell_sfx_bus(), .volume = vol, .pitch = pitch });
}

void sound_play(mandible_sound s, int arg) {
  switch (s) {
  case MS_TURN: play(MS_TURN, 0.8f, arg ? 0.6674f : 1.0f); break; /* Ebony a fifth lower: A4 to D5 */
  case MS_PRESS: { /* up a whole tone with each side covered, from C6 */
    int k = arg < 1 ? 1 : arg > 6 ? 6 : arg;
    play(MS_PRESS, 0.75f, powf(2.0f, (float)(2 * (k - 1)) / 12.0f) * 0.75f);
    break;
  }
  default: play(s, 1.0f, 1.0f);
  }
}
