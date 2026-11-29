/* Cinder Run's sound, made in code at load (no audio files):
 *   engine    a driving car: a rough low growl, looped, its pitch rising with the car's speed
 *   crunch    metal on metal (a ram, a shove): a dull hit and ringing panels
 *   crash     a car into rock: a thud and grit
 *   boom      a car going up: a crack, then a long low roll
 *   shot      the Sting's twin guns: a short rattle
 *   dice      dice tumbling on the dash: a run of small clicks
 *   thud      a boulder landing: a deep knock and pebbles
 *   rumble    the road falling away: a long grinding roll
 *   horn      a car across the line: two notes of a horn
 *   move / pick / back   the cursor
 * Everything plays on the shell's effects bus. */
#include "sound.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/audio.h"
#include "cartwheel/shell.h"

#define RATE 44100
enum { S_ENGINE, S_CRUNCH, S_CRASH, S_BOOM, S_SHOT, S_DICE, S_THUD, S_RUMBLE, S_HORN, S_MOVE, S_PICK, S_BACK, S_COUNT };

static cw_sound snd[S_COUNT];
static cw_voice engine_voice;
static float *pcm;
static uint32_t rng = 11;
static float nz(void) { rng = rng * 1664525u + 1013904223u; return (float)(rng >> 8) / 8388608.0f - 1.0f; }
static float env_ad(float t, float a, float d) { return t < a ? t / a : expf(-(t - a) * d); }

/* noise through a one-pole low-pass (k: 0..1, lower is darker), shaped by an attack and decay, plus ringing modes */
static cw_sound hit(float secs, float k, float a, float d, const float (*modes)[3], int nm, float gain) {
  int n = (int)(secs * RATE);
  float lp = 0, lp2 = 0;
  for (int i = 0; i < n; i++) {
    float t = (float)i / RATE;
    lp += (nz() - lp) * k, lp2 += (lp - lp2) * k;
    float v = lp2 * env_ad(t, a, d);
    for (int m = 0; m < nm; m++) v += sinf(6.2831853f * modes[m][0] * t) * expf(-t * modes[m][1]) * modes[m][2];
    pcm[i] = v * gain;
  }
  for (int i = 0; i < 400 && i < n; i++) pcm[n - 1 - i] *= (float)i / 400.0f;
  return cw_sound_from_pcm(pcm, n, 1, RATE, NULL);
}

void sound_init(void) {
  pcm = malloc(sizeof(float) * RATE * 4);
  { /* the engine: a sawtooth growl at 46 Hz with its harmonics roughened by noise, looped on whole cycles */
    float f0 = 46.0f;
    int cycles = 92, n = (int)((float)cycles * RATE / f0);
    float lp = 0;
    for (int i = 0; i < n; i++) {
      float t = (float)i / RATE, ph = fmodf(t * f0, 1.0f);
      float saw = 2 * ph - 1, sq = ph < 0.5f ? 1 : -1;
      lp += (nz() - lp) * 0.08f;
      float chug = 0.75f + 0.25f * sinf(6.2831853f * f0 * 0.5f * t);
      pcm[i] = (0.45f * saw + 0.25f * sq + 0.35f * lp * (1 + saw)) * chug * 0.5f;
    }
    snd[S_ENGINE] = cw_sound_from_pcm(pcm, n, 1, RATE, NULL);
    cw_sound_set_loop(snd[S_ENGINE], true, 0, n);
  }
  { const float m[][3] = { { 310, 18, 0.35f }, { 523, 26, 0.25f }, { 870, 40, 0.18f }, { 1490, 60, 0.1f } }; snd[S_CRUNCH] = hit(0.7f, 0.35f, 0.002f, 9, m, 4, 0.9f); }
  { const float m[][3] = { { 90, 20, 0.5f }, { 170, 30, 0.25f } }; snd[S_CRASH] = hit(0.6f, 0.2f, 0.003f, 8, m, 2, 0.9f); }
  { /* the blast: a sharp crack over a long low roll */
    int n = (int)(2.6f * RATE);
    float lp = 0, lp2 = 0, cr = 0;
    for (int i = 0; i < n; i++) {
      float t = (float)i / RATE;
      lp += (nz() - lp) * 0.025f, lp2 += (lp - lp2) * 0.05f;
      cr += (nz() - cr) * 0.6f;
      float roll = lp2 * 9.0f * env_ad(t, 0.02f, 1.6f) + sinf(6.2831853f * (52 - 14 * t) * t) * 0.35f * env_ad(t, 0.01f, 2.4f);
      pcm[i] = (roll + cr * env_ad(t, 0.001f, 30)) * 0.85f;
    }
    snd[S_BOOM] = cw_sound_from_pcm(pcm, n, 1, RATE, NULL);
  }
  { /* the guns: five cracks in a short burst */
    int n = (int)(0.5f * RATE);
    memset(pcm, 0, sizeof(float) * (size_t)n);
    for (int k = 0; k < 5; k++) {
      int at = (int)((0.012f + 0.07f * (float)k) * RATE);
      float lp = 0;
      for (int i = 0; at + i < n && i < RATE / 8; i++) {
        float t = (float)i / RATE;
        lp += (nz() - lp) * 0.5f;
        pcm[at + i] += (lp * expf(-t * 60) + sinf(6.2831853f * 140 * t) * 0.4f * expf(-t * 40)) * 0.7f;
      }
    }
    snd[S_SHOT] = cw_sound_from_pcm(pcm, n, 1, RATE, NULL);
  }
  { /* the dice: small clicks thinning out */
    int n = (int)(0.9f * RATE);
    memset(pcm, 0, sizeof(float) * (size_t)n);
    float t = 0.0f;
    for (int k = 0; k < 14; k++) {
      t += 0.025f + 0.05f * (float)k / 14.0f + 0.02f * (nz() * 0.5f + 0.5f);
      int at = (int)(t * RATE);
      float f = 1800 + 900 * (nz() * 0.5f + 0.5f), g = 0.5f * (1 - (float)k / 16.0f);
      for (int i = 0; at + i < n && i < 900; i++) pcm[at + i] += sinf(6.2831853f * f * (float)i / RATE) * expf(-(float)i / RATE * 220) * g;
    }
    snd[S_DICE] = cw_sound_from_pcm(pcm, n, 1, RATE, NULL);
  }
  { const float m[][3] = { { 62, 9, 0.7f }, { 118, 16, 0.3f } }; snd[S_THUD] = hit(0.9f, 0.3f, 0.002f, 6, m, 2, 0.9f); }
  { /* the road falling away: a long grinding roll that swells and dies */
    int n = (int)(2.4f * RATE);
    float lp = 0, lp2 = 0;
    for (int i = 0; i < n; i++) {
      float t = (float)i / RATE;
      lp += (nz() - lp) * 0.06f, lp2 += (lp - lp2) * 0.08f;
      float grit = nz() * 0.15f * (0.5f + 0.5f * sinf(6.2831853f * 7 * t));
      float sw = sinf(3.14159f * t / 2.4f);
      pcm[i] = (lp2 * 6.0f + grit) * sw * 0.8f;
    }
    snd[S_RUMBLE] = cw_sound_from_pcm(pcm, n, 1, RATE, NULL);
  }
  { /* the horn: two notes, a rough reed */
    int n = (int)(0.8f * RATE);
    for (int i = 0; i < n; i++) {
      float t = (float)i / RATE, f = t < 0.32f ? 392 : 523.25f;
      float ph = fmodf(t * f, 1.0f), ph2 = fmodf(t * f * 1.005f, 1.0f);
      float e = (t < 0.32f ? env_ad(t, 0.02f, 0) * (t > 0.28f ? (0.32f - t) / 0.04f : 1) : env_ad(t - 0.34f, 0.02f, 2.5f)) * (t > 0.32f && t < 0.34f ? 0 : 1);
      pcm[i] = ((2 * ph - 1) + (2 * ph2 - 1)) * 0.16f * e;
    }
    snd[S_HORN] = cw_sound_from_pcm(pcm, n, 1, RATE, NULL);
  }
  { const float m[][3] = { { 1400, 70, 0.3f } }; snd[S_MOVE] = hit(0.06f, 0.5f, 0.001f, 80, m, 1, 0.35f); }
  { const float m[][3] = { { 2100, 50, 0.4f }, { 3200, 80, 0.2f } }; snd[S_PICK] = hit(0.12f, 0.5f, 0.001f, 60, m, 2, 0.45f); }
  { const float m[][3] = { { 800, 50, 0.4f } }; snd[S_BACK] = hit(0.1f, 0.4f, 0.001f, 60, m, 1, 0.4f); }
  free(pcm);
  pcm = NULL;
}

static void play(int s, float vol, float pitch, float pan) {
  cw_audio_play(snd[s], &(cw_play_desc){ .bus = cw_shell_sfx_bus(), .volume = vol, .pitch = pitch > 0 ? pitch : 1, .pan = pan });
}

void sound_play(cr_sound s, float pan) {
  pan = pan < -0.8f ? -0.8f : pan > 0.8f ? 0.8f : pan;
  switch (s) {
  case CR_SND_CRUNCH: play(S_CRUNCH, 0.9f, 1, pan); break;
  case CR_SND_CRASH: play(S_CRASH, 0.9f, 1, pan); break;
  case CR_SND_BOOM: play(S_BOOM, 1.0f, 1, pan); break;
  case CR_SND_SHOT: play(S_SHOT, 0.7f, 1, pan); break;
  case CR_SND_DICE: play(S_DICE, 0.7f, 1, pan); break;
  case CR_SND_THUD: play(S_THUD, 0.9f, 1, pan); break;
  case CR_SND_RUMBLE: play(S_RUMBLE, 0.9f, 1, 0); break;
  case CR_SND_HORN: play(S_HORN, 0.7f, 1, pan); break;
  case CR_SND_MOVE: play(S_MOVE, 0.6f, 1, 0); break;
  case CR_SND_PICK: play(S_PICK, 0.7f, 1, 0); break;
  case CR_SND_BACK: play(S_BACK, 0.7f, 1, 0); break;
  }
}

void sound_engine(float speed, float pan) {
  float vol = speed * 0.55f;
  if (vol < 0.02f) {
    if (cw_voice_is_playing(engine_voice)) cw_voice_stop(engine_voice, 0.15f), engine_voice = (cw_voice){ 0 };
    return;
  }
  if (!cw_voice_is_playing(engine_voice))
    engine_voice = cw_audio_play(snd[S_ENGINE], &(cw_play_desc){ .bus = cw_shell_sfx_bus(), .volume = vol, .loop = true, .pan = pan });
  else cw_voice_set_volume(engine_voice, vol), cw_voice_set_pitch(engine_voice, 0.8f + speed * 0.7f);
}
