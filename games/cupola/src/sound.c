/* Cupola's sound, made in code at load (no audio files): warm wood, stone and clay for a sunny island terrace.
 *   move     a small wooden tick as the cursor hops
 *   pick     a marimba note (a builder or a space chosen)
 *   back     a soft note falling a step (a choice stepped back)
 *   confirm  two marimba notes rising a fourth (a step or a build decided)
 *   step     a soft wooden tap as a builder lands
 *   level    a dull stone thock as a white level settles
 *   dome     a round clay tonk as a blue cupola settles
 *   turn     a distant bell as the turn comes round
 *   climb    three notes rising as a builder steps up a level
 *   end      a rising arpeggio and a held chord (the match is won)
 * Every sound starts with a short attack (no click), is normalised to a modest peak, and plays on the shell's
 * effects bus. CUPOLA_TEST_MUTE=1 (a test switch) plays nothing: the sound check's control. */
#include "sound.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/audio.h"
#include "cartwheel/base.h"
#include "cartwheel/debug.h"
#include "cartwheel/shell.h"

#define RATE 44100
#define TAU 6.2831853f

static cw_sound snd[CS_COUNT];
static float *buf;
static int buf_n;
static uint32_t rng = 0x5eed;
static int32_t kinds, plays;
static struct { int s; float vol, pitch, t; } later[16];

static float nz(void) { rng = rng * 1664525u + 1013904223u; return (float)(rng >> 8) / 8388608.0f - 1.0f; }

/* partials of a struck glass or bell: frequency ratio, level, decay (1/s) */
typedef struct { float ratio, amp, decay; } partial;
static const partial WOOD[] = {{1, 1, 7}, {3.93f, 0.25f, 22}, {9.2f, 0.06f, 45}};
static const partial CLAY[] = {{1, 1, 6}, {1.58f, 0.3f, 10}, {2.42f, 0.15f, 16}};
static const partial BELL[] = {{1, 1, 2.6f}, {2.0f, 0.4f, 3.6f}, {2.76f, 0.22f, 5.5f}, {5.4f, 0.08f, 9}};

static void begin(float secs) {
  buf_n = (int)(secs * RATE);
  memset(buf, 0, sizeof(float) * (size_t)buf_n);
}

/* one struck note at `at` seconds: its partials over f0, a `attack`-second rise */
static void strike(float at, float f0, const partial *p, int np, float gain, float attack, float decay_k) {
  int i0 = (int)(at * RATE);
  for (int i = i0; i < buf_n; i++) {
    float t = (float)(i - i0) / RATE, e = t < attack ? t / attack : 1, v = 0;
    for (int k = 0; k < np; k++) v += sinf(TAU * f0 * p[k].ratio * t) * p[k].amp * expf(-t * p[k].decay * decay_k);
    buf[i] += v * e * gain;
  }
}

/* soft noise through two one-pole low-passes (k: lower is darker), swelling over `rise` and dying at `decay` */
static void brush(float at, float len, float k, float gain, float rise, float decay) {
  int i0 = (int)(at * RATE), i1 = (int)((at + len) * RATE);
  float lp = 0, lp2 = 0, hp = 0;
  for (int i = i0; i < i1 && i < buf_n; i++) {
    float t = (float)(i - i0) / RATE;
    lp += (nz() - lp) * k, lp2 += (lp - lp2) * k;
    float v = lp2 - hp;
    hp += (lp2 - hp) * 0.01f; /* a gentle high-pass: no rumble */
    float e = t < rise ? t / rise : expf(-(t - rise) * decay);
    buf[i] += v * e * gain;
  }
}

/* normalise to `peak`, fade the last 10 ms, and make it a sound */
static cw_sound finish(float peak) {
  float m = 0;
  for (int i = 0; i < buf_n; i++) m = fmaxf(m, fabsf(buf[i]));
  if (m <= 0) CW_FATAL("cupola: a silent sound was made");
  float g = peak / m;
  int fade = RATE / 100;
  for (int i = 0; i < buf_n; i++) {
    buf[i] *= g;
    if (i >= buf_n - fade) buf[i] *= (float)(buf_n - 1 - i) / (float)fade;
  }
  cw_sound s = cw_sound_from_pcm(buf, buf_n, 1, RATE, &(cw_sound_desc){.max_voices = 4, .bus = cw_shell_sfx_bus()});
  if (!s.id) CW_FATAL("cupola: a sound did not load");
  return s;
}

void cs_sound_init(void) {
  buf = malloc(sizeof(float) * RATE * 3);
  if (!buf) CW_FATAL("cupola: no memory for the sounds");
  /* the cursor: a tiny wooden tick */
  begin(0.06f), strike(0, 1760, WOOD, 2, 1, 0.0015f, 3), brush(0, 0.012f, 0.3f, 0.3f, 0.001f, 300);
  snd[CS_MOVE] = finish(0.2f);
  /* pick: a marimba note (A5) */
  begin(0.4f), strike(0, 880, WOOD, 3, 1, 0.002f, 1);
  snd[CS_PICK] = finish(0.4f);
  /* back: E5 falling to D5, softer */
  begin(0.35f), strike(0, 659.25f, WOOD, 3, 0.7f, 0.002f, 1.2f), strike(0.07f, 587.33f, WOOD, 3, 0.8f, 0.002f, 1.2f);
  snd[CS_BACK] = finish(0.3f);
  /* confirm: E5 then A5 */
  begin(0.6f), strike(0, 659.25f, WOOD, 3, 0.8f, 0.002f, 0.8f), strike(0.09f, 880, WOOD, 3, 1, 0.002f, 0.8f);
  snd[CS_CONFIRM] = finish(0.42f);
  /* a builder lands: a low wooden tap with a little grit */
  begin(0.2f), strike(0, 330, WOOD, 2, 1, 0.002f, 2.5f), brush(0, 0.04f, 0.18f, 0.5f, 0.002f, 90);
  snd[CS_STEP] = finish(0.34f);
  /* a level settles: a dull stone thock, its pitch sinking a little, and dust */
  begin(0.4f);
  for (int i = 0; i < buf_n; i++) { float t = (float)i / RATE; buf[i] += sinf(TAU * (150 - 30 * t) * t) * expf(-t * 14) * (t < 0.004f ? t / 0.004f : 1); }
  brush(0, 0.3f, 0.06f, 0.8f, 0.004f, 18);
  snd[CS_LEVEL] = finish(0.5f);
  /* a cupola settles: a round clay tonk ringing a little */
  begin(0.7f), strike(0, 392, CLAY, 3, 1, 0.003f, 1), brush(0, 0.05f, 0.12f, 0.4f, 0.003f, 60);
  snd[CS_DOME] = finish(0.45f);
  /* the turn: a distant bell (D5 with the octave below), slow attack */
  begin(1.5f), strike(0, 587.33f, BELL, 4, 1, 0.01f, 1.1f), strike(0, 293.66f, BELL, 2, 0.3f, 0.015f, 1.3f);
  snd[CS_TURN] = finish(0.3f);
  /* climb: three marimba notes rising (D5 F#5 A5) */
  begin(0.9f);
  { const float f[3] = {587.33f, 739.99f, 880}; for (int k = 0; k < 3; k++) strike(0.1f * (float)k, f[k], WOOD, 3, 0.8f + 0.1f * (float)k, 0.002f, 0.8f); }
  snd[CS_CLIMB] = finish(0.42f);
  /* the end: D5 F#5 A5 D6 on the bell, then the chord held and fading */
  begin(2.8f);
  { const float f[4] = {587.33f, 739.99f, 880, 1174.66f}; for (int k = 0; k < 4; k++) strike(0.18f * (float)k, f[k], BELL, 4, 0.7f, 0.006f, 0.6f); }
  snd[CS_END] = finish(0.45f);
  free(buf);
  buf = NULL;
}

void cs_sound_play(cs_sound s, float vol, float pitch) {
  const char *mute = cw_test_env("CUPOLA_TEST_MUTE"); /* read at every play: a switch arrives from frame 2 on */
  if ((mute && *mute) || s < 0 || s >= CS_COUNT || !snd[s].id) return;
  cw_audio_play(snd[s], &(cw_play_desc){.volume = vol > 0 ? vol : 1, .pitch = pitch > 0 ? pitch : 1, .bus = cw_shell_sfx_bus()});
  kinds |= 1 << s, plays++;
}

void cs_sound_later(cs_sound s, float vol, float pitch, float delay) {
  for (int k = 0; k < 16; k++)
    if (later[k].t <= 0) { later[k].s = s, later[k].vol = vol, later[k].pitch = pitch, later[k].t = delay > 0 ? delay : 1e-4f; return; }
  cs_sound_play(s, vol, pitch); /* a full queue plays it now rather than losing it */
}

void cs_sound_update(float dt) {
  for (int k = 0; k < 16; k++)
    if (later[k].t > 0 && (later[k].t -= dt) <= 0) later[k].t = 0, cs_sound_play(later[k].s, later[k].vol, later[k].pitch);
}

int32_t cs_sound_kinds(void) { return kinds; }
int32_t cs_sound_plays(void) { return plays; }
