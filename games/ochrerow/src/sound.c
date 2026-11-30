/* Ochre Row's sound, made in code at load (no audio files): wood, paper and coin for a colourman's table.
 * move a wooden tick, pick and back a soft knock, confirm two marimba notes, land a clack of pressed pigment on wood,
 * card a paper slide, coin a bright clink, turn a soft bell, score three rising notes, end a slow arpeggio.
 * Every sound starts with a short attack (no click), is normalised to a modest peak, and plays on the shell's effects
 * bus. OCHREROW_TEST_MUTE=1 (a test switch) plays nothing: the sound check's control. */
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

static cw_sound snd[OS_COUNT];
static float *buf;
static int buf_n;
static uint32_t rng = 0x5eed;
static int32_t kinds, plays;
static struct { int s; float vol, pitch, t; } later[16];

static float nz(void) { rng = rng * 1664525u + 1013904223u; return (float)(rng >> 8) / 8388608.0f - 1.0f; }

/* partials of a struck glass or bell: frequency ratio, level, decay (1/s) */
typedef struct { float ratio, amp, decay; } partial;
static const partial GLASS[] = {{1, 1, 9}, {2.32f, 0.35f, 16}, {4.25f, 0.18f, 26}, {6.63f, 0.07f, 40}};
static const partial WOOD[] = {{1, 1, 30}, {2.9f, 0.45f, 55}, {5.1f, 0.18f, 90}};
static const partial MARIMBA[] = {{1, 1, 7}, {3.93f, 0.25f, 22}, {9.2f, 0.05f, 40}};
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
  if (m <= 0) CW_FATAL("ochrerow: a silent sound was made");
  float g = peak / m;
  int fade = RATE / 100;
  for (int i = 0; i < buf_n; i++) {
    buf[i] *= g;
    if (i >= buf_n - fade) buf[i] *= (float)(buf_n - 1 - i) / (float)fade;
  }
  cw_sound s = cw_sound_from_pcm(buf, buf_n, 1, RATE, &(cw_sound_desc){.max_voices = 4, .bus = cw_shell_sfx_bus()});
  if (!s.id) CW_FATAL("ochrerow: a sound did not load");
  return s;
}

void os_sound_init(void) {
  buf = malloc(sizeof(float) * RATE * 3);
  if (!buf) CW_FATAL("ochrerow: no memory for the sounds");
  begin(0.06f), strike(0, 1760, WOOD, 2, 1, 0.0015f, 1.2f);
  snd[OS_MOVE] = finish(0.2f);
  begin(0.2f), strike(0, 784, WOOD, 3, 1, 0.002f, 0.8f), brush(0, 0.02f, 0.3f, 0.3f, 0.001f, 150);
  snd[OS_PICK] = finish(0.34f);
  begin(0.22f), strike(0, 587.3f, WOOD, 3, 1, 0.002f, 0.8f);
  snd[OS_BACK] = finish(0.28f);
  begin(0.7f), strike(0, 523.25f, MARIMBA, 3, 0.85f, 0.003f, 0.8f), strike(0.09f, 784, MARIMBA, 3, 1, 0.003f, 0.8f);
  snd[OS_CONFIRM] = finish(0.4f);
  /* a cube landing: a short low clack and a dry tap */
  begin(0.14f), strike(0, 330, WOOD, 3, 1, 0.001f, 1.6f), brush(0, 0.025f, 0.45f, 0.7f, 0.0008f, 160);
  snd[OS_LAND] = finish(0.3f);
  begin(0.26f), brush(0, 0.26f, 0.1f, 1, 0.05f, 16);
  snd[OS_CARD] = finish(0.2f);
  begin(0.6f), strike(0, 2093, GLASS, 4, 1, 0.001f, 0.9f), strike(0.04f, 2637, GLASS, 3, 0.6f, 0.001f, 1.0f);
  snd[OS_COIN] = finish(0.34f);
  begin(1.4f), strike(0, 659.25f, BELL, 4, 1, 0.008f, 1.2f), strike(0, 440, BELL, 3, 0.35f, 0.012f, 1.4f);
  snd[OS_TURN] = finish(0.3f);
  begin(1.0f);
  { const float f[3] = {523.25f, 659.25f, 784}; for (int k = 0; k < 3; k++) strike(0.11f * (float)k, f[k], MARIMBA, 3, 0.8f + 0.1f * (float)k, 0.003f, 0.6f); }
  snd[OS_SCORE] = finish(0.42f);
  begin(2.8f);
  { const float f[4] = {392, 523.25f, 659.25f, 784}; for (int k = 0; k < 4; k++) strike(0.18f * (float)k, f[k], BELL, 4, 0.7f, 0.006f, 0.6f); }
  snd[OS_END] = finish(0.45f);
  free(buf);
  buf = NULL;
}

void os_sound_play(os_sound s, float vol, float pitch) {
  const char *mute = cw_test_env("OCHREROW_TEST_MUTE"); /* read at every play: a switch arrives from frame 2 on */
  if ((mute && *mute) || s < 0 || s >= OS_COUNT || !snd[s].id) return;
  cw_audio_play(snd[s], &(cw_play_desc){.volume = vol > 0 ? vol : 1, .pitch = pitch > 0 ? pitch : 1, .bus = cw_shell_sfx_bus()});
  kinds |= 1 << s, plays++;
}

void os_sound_later(os_sound s, float vol, float pitch, float delay) {
  for (int k = 0; k < 16; k++)
    if (later[k].t <= 0) { later[k].s = s, later[k].vol = vol, later[k].pitch = pitch, later[k].t = delay > 0 ? delay : 1e-4f; return; }
  os_sound_play(s, vol, pitch); /* a full queue plays it now rather than losing it */
}

void os_sound_update(float dt) {
  for (int k = 0; k < 16; k++)
    if (later[k].t > 0 && (later[k].t -= dt) <= 0) later[k].t = 0, os_sound_play(later[k].s, later[k].vol, later[k].pitch);
}

int32_t os_sound_kinds(void) { return kinds; }
int32_t os_sound_plays(void) { return plays; }
