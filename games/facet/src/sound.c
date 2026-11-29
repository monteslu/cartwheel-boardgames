/* Facet's sound, made in code at load (no audio files): glass and gem tones for a lapidary's table.
 *   move     a small glass tick as the cursor hops
 *   pick     a crystal ping (a stone joins the pick, a card is chosen)
 *   back     a soft ping falling a step (a pick stepped back)
 *   confirm  two glass notes rising a fifth (a move played)
 *   land     a short clink as a stone settles in its setting
 *   card     a soft paper slide (a card fulfilled, set aside or dealt)
 *   turn     a soft bell as the turn comes round
 *   score    three rising bell notes (points won)
 *   end      a slow rising arpeggio and a held chord (the game ends)
 * Every sound starts with a short attack (no click), is normalised to a modest peak, and plays on the shell's
 * effects bus. FACET_TEST_MUTE=1 (a test switch) plays nothing: the sound check's control. */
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

static cw_sound snd[FS_COUNT];
static float *buf;
static int buf_n;
static uint32_t rng = 0x5eed;
static int32_t kinds, plays;
static struct { int s; float vol, pitch, t; } later[16];

static float nz(void) { rng = rng * 1664525u + 1013904223u; return (float)(rng >> 8) / 8388608.0f - 1.0f; }

/* partials of a struck glass or bell: frequency ratio, level, decay (1/s) */
typedef struct { float ratio, amp, decay; } partial;
static const partial GLASS[] = {{1, 1, 9}, {2.32f, 0.35f, 16}, {4.25f, 0.18f, 26}, {6.63f, 0.07f, 40}};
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
  if (m <= 0) CW_FATAL("facet: a silent sound was made");
  float g = peak / m;
  int fade = RATE / 100;
  for (int i = 0; i < buf_n; i++) {
    buf[i] *= g;
    if (i >= buf_n - fade) buf[i] *= (float)(buf_n - 1 - i) / (float)fade;
  }
  cw_sound s = cw_sound_from_pcm(buf, buf_n, 1, RATE, &(cw_sound_desc){.max_voices = 4, .bus = cw_shell_sfx_bus()});
  if (!s.id) CW_FATAL("facet: a sound did not load");
  return s;
}

void fs_sound_init(void) {
  buf = malloc(sizeof(float) * RATE * 3);
  if (!buf) CW_FATAL("facet: no memory for the sounds");
  /* the cursor: one tiny glass tick, high and very short */
  begin(0.07f), strike(0, 2637, GLASS, 2, 1, 0.002f, 6);
  snd[FS_MOVE] = finish(0.22f);
  /* pick: a crystal ping (E6) */
  begin(0.45f), strike(0, 1318.5f, GLASS, 4, 1, 0.002f, 1);
  snd[FS_PICK] = finish(0.4f);
  /* back: the ping a whole step lower, falling to the note below, softer */
  begin(0.35f), strike(0, 1174.7f, GLASS, 3, 0.7f, 0.003f, 1.4f), strike(0.06f, 987.8f, GLASS, 3, 0.8f, 0.003f, 1.4f);
  snd[FS_BACK] = finish(0.3f);
  /* confirm: two glass notes a fifth apart (A5, E6) */
  begin(0.7f), strike(0, 880, GLASS, 4, 0.8f, 0.003f, 0.7f), strike(0.085f, 1318.5f, GLASS, 4, 1, 0.003f, 0.7f);
  snd[FS_CONFIRM] = finish(0.42f);
  /* a stone landing: a short bright clink with a touch of tap */
  begin(0.18f), strike(0, 2349.3f, GLASS, 3, 1, 0.0015f, 2.2f), brush(0, 0.03f, 0.25f, 0.5f, 0.002f, 120);
  snd[FS_LAND] = finish(0.3f);
  /* a card: a soft paper slide, mid noise swelling and fading */
  begin(0.26f), brush(0, 0.26f, 0.1f, 1, 0.05f, 16);
  snd[FS_CARD] = finish(0.22f);
  /* the turn: a soft bell (G5 with its fifth below), slow attack */
  begin(1.4f), strike(0, 784, BELL, 4, 1, 0.008f, 1.2f), strike(0, 523.25f, BELL, 3, 0.35f, 0.012f, 1.4f);
  snd[FS_TURN] = finish(0.32f);
  /* score: three rising bell notes (C6 E6 G6) */
  begin(1.2f);
  { const float f[3] = {1046.5f, 1318.5f, 1568}; for (int k = 0; k < 3; k++) strike(0.11f * (float)k, f[k], BELL, 4, 0.75f + 0.1f * (float)k, 0.004f, 1.6f); }
  snd[FS_SCORE] = finish(0.42f);
  /* the end: C5 E5 G5 C6 rising, then the chord held and fading */
  begin(2.8f);
  { const float f[4] = {523.25f, 659.25f, 784, 1046.5f}; for (int k = 0; k < 4; k++) strike(0.18f * (float)k, f[k], BELL, 4, 0.7f, 0.006f, 0.6f); }
  snd[FS_END] = finish(0.45f);
  free(buf);
  buf = NULL;
}

void fs_sound_play(fs_sound s, float vol, float pitch) {
  const char *mute = cw_test_env("FACET_TEST_MUTE"); /* read at every play: a switch arrives from frame 2 on */
  if ((mute && *mute) || s < 0 || s >= FS_COUNT || !snd[s].id) return;
  cw_audio_play(snd[s], &(cw_play_desc){.volume = vol > 0 ? vol : 1, .pitch = pitch > 0 ? pitch : 1, .bus = cw_shell_sfx_bus()});
  kinds |= 1 << s, plays++;
}

void fs_sound_later(fs_sound s, float vol, float pitch, float delay) {
  for (int k = 0; k < 16; k++)
    if (later[k].t <= 0) { later[k].s = s, later[k].vol = vol, later[k].pitch = pitch, later[k].t = delay > 0 ? delay : 1e-4f; return; }
  fs_sound_play(s, vol, pitch); /* a full queue plays it now rather than losing it */
}

void fs_sound_update(float dt) {
  for (int k = 0; k < 16; k++)
    if (later[k].t > 0 && (later[k].t -= dt) <= 0) later[k].t = 0, fs_sound_play(later[k].s, later[k].vol, later[k].pitch);
}

int32_t fs_sound_kinds(void) { return kinds; }
int32_t fs_sound_plays(void) { return plays; }
