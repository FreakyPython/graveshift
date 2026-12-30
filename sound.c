// ============================================================
//  SOUND - mixes all sounds. They are stored in 4 bits per step
//  (ADPCM), which is 4 times smaller than normal sound.
// ============================================================
#include "game.h"

#define VOICES 14                       // 3 loops + 11 short sounds
typedef struct {
    volatile int on;
    const unsigned char *data;
    int n, at, loop, value, step;       // unpacking
    float frac, speed, a, b;            // between two steps
    float left, right, wantL, wantR;
} Voice;
static Voice voices[VOICES];
int volMusic = 8, volSound = 9;
static V3 ear, earRight;

static const short stepSize[89] = {
    7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,73,80,88,97,107,118,130,143,157,173,190,209,230,253,279,307,337,371,408,449,494,544,598,658,724,796,876,963,1060,1166,1282,1411,1552,1707,1878,2066,2272,2499,2749,3024,3327,3660,4026,4428,4871,5358,5894,6484,7132,7845,8630,9493,10442,11487,12635,13899,15289,16818,18500,20350,22385,24623,27086,29794,32767 };
static const signed char stepMove[8] = { -1, -1, -1, -1, 2, 4, 6, 8 };

static inline int nextSample(Voice *v)
{
    if (v->at >= v->n) {
        if (!v->loop) { v->on = 0; return 0; }
        v->at = 0; v->value = 0; v->step = 0;
    }
    int c = v->data[v->at >> 1];
    c = v->at & 1 ? c >> 4 : c & 15;
    v->at++;
    int s = stepSize[v->step], q = s >> 3;
    if (c & 4) q += s;
    if (c & 2) q += s >> 1;
    if (c & 1) q += s >> 2;
    int x = c & 8 ? v->value - q : v->value + q;
    v->value = x < -32768 ? -32768 : x > 32767 ? 32767 : x;
    int k = v->step + stepMove[c & 7];
    v->step = k < 0 ? 0 : k > 88 ? 88 : k;
    return v->value;
}

// The PSP can stop a program that divides by zero. This tells the math chip
// to carry on instead. Every thread that does math needs it.
static void soundCallback(void *buffer, unsigned int count, void *unused)
{
    __asm__ volatile ("ctc1 %0, $31" : : "r" (0x01000000));
    static float mixL[2048], mixR[2048];
    short *out = buffer;
    if (count > 2048) count = 2048;
    memset(mixL, 0, count * 4); memset(mixR, 0, count * 4);
    for (int k = 0; k < VOICES; k++) {
        Voice *v = &voices[k];
        if (!v->on) continue;
        for (unsigned int i = 0; i < count; i++) {
            v->frac += v->speed;
            while (v->frac >= 1) { v->frac -= 1; v->a = v->b; v->b = nextSample(v); }
            float s = v->a + (v->b - v->a) * v->frac;
            v->left += (v->wantL - v->left) * .002f; v->right += (v->wantR - v->right) * .002f;
            mixL[i] += s * v->left; mixR[i] += s * v->right;
            if (!v->on) break;
        }
    }
    for (unsigned int i = 0; i < count; i++) {
        float l = clampf(mixL[i] * (1 / 32768.0f), -1.5f, 1.5f), r = clampf(mixR[i] * (1 / 32768.0f), -1.5f, 1.5f);
        *out++ = (l - l * l * l * .148f) * 32000;       // soft limit, so loud moments don't crackle
        *out++ = (r - r * r * r * .148f) * 32000;
    }
}

static void startVoice(Voice *v, int s, float l, float r, float pitch)
{
    const SoundInfo *i = &soundInfo[s];
    v->on = 0;
    v->data = assets + i->at; v->n = i->samples; v->loop = i->loop;
    v->at = v->value = v->step = 0;
    v->frac = 0; v->a = v->b = 0; v->speed = i->rate / 44100.0f * pitch;
    v->left = v->wantL = l; v->right = v->wantR = r;
    v->on = 1;
}
static int play2(int s, float l, float r, float pitch)
{
    float vol = volSound * .1f;
    if (l + r < .01f || volSound == 0) return -1;
    // a free voice, or the one that is closest to its end
    int best = 3, left = 1 << 30;
    for (int k = 3; k < VOICES; k++) {
        if (!voices[k].on) { best = k; break; }
        if (voices[k].n - voices[k].at < left) { left = voices[k].n - voices[k].at; best = k; }
    }
    startVoice(&voices[best], s, l * vol, r * vol, pitch);
    return best;
}
int playSound(int s, float vol, float pitch) { return play2(s, vol, vol, pitch); }
int playAt(int s, V3 p, float vol, float pitch)
{
    V3 d = sub(p, ear);
    float l = len(d), v = vol / (1 + l * l * .045f), side = l > .1f ? dot(d, earRight) / l : 0;
    return play2(s, v * (1 - side * .65f) * .9f, v * (1 + side * .65f) * .9f, pitch);
}
void loopSound(int slot, int s, float vol)
{
    Voice *v = &voices[slot];
    vol *= volMusic * .1f;
    if (vol <= 0) { v->wantL = v->wantR = 0; return; }
    if (!v->on || v->data != assets + soundInfo[s].at) startVoice(v, s, 0, 0, 1);
    v->wantL = v->wantR = vol;
}
void hearFrom(V3 p, V3 right) { ear = p; earRight = right; }
void stopSounds(void) { for (int k = 3; k < VOICES; k++) voices[k].on = 0; }
void setupSound(void)
{
    pspAudioInit();
    pspAudioSetChannelCallback(0, soundCallback, NULL);
}
