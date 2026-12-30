// GRAVE SHIFT - things that every part of the game shares.
#pragma once
#include <pspkernel.h>
#include <pspdisplay.h>
#include <pspctrl.h>
#include <pspgu.h>
#include <pspgum.h>
#include <pspge.h>
#include <pspaudiolib.h>
#include <psppower.h>
#include <math.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

#define SCREEN_W 480
#define SCREEN_H 272
#define BUFFER_W 512

typedef struct { float x, y, z; } V3;
#include "assets.h"             // where every picture, model and sound is

extern unsigned char assets[];  // the contents of assets.bin

// ---------- math ----------
#define RGBA(r, g, b, a) ((unsigned int)(r) | (unsigned int)(g) << 8 | (unsigned int)(b) << 16 | (unsigned int)(a) << 24)
#define RGB(r, g, b) RGBA(r, g, b, 255)
#define WHITE 0xFFFFFFFFu
#define PI 3.14159265f

static inline V3 v3(float x, float y, float z) { V3 r = { x, y, z }; return r; }
static inline V3 add(V3 a, V3 b) { return v3(a.x + b.x, a.y + b.y, a.z + b.z); }
static inline V3 sub(V3 a, V3 b) { return v3(a.x - b.x, a.y - b.y, a.z - b.z); }
static inline V3 mul(V3 a, float s) { return v3(a.x * s, a.y * s, a.z * s); }
static inline float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline V3 cross(V3 a, V3 b) { return v3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
static inline float len(V3 a) { return sqrtf(dot(a, a)); }
static inline V3 norm(V3 a) { float l = len(a); return l > .00001f ? mul(a, 1 / l) : v3(0, 1, 0); }
static inline float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static inline float lerp(float a, float b, float t) { return a + (b - a) * t; }
static inline float smooth(float t) { t = clampf(t, 0, 1); return t * t * (3 - 2 * t); }
static inline float distXZ(V3 a, V3 b) { float x = a.x - b.x, z = a.z - b.z; return sqrtf(x * x + z * z); }
static inline float angleDiff(float a, float b)     // the short way from b to a
{
    float d = a - b;
    while (d > PI) d -= 2 * PI;
    while (d < -PI) d += 2 * PI;
    return d;
}
float rnd(void);                // 0 ... 1
static inline float rndIn(float a, float b) { return a + (b - a) * rnd(); }
static inline unsigned int fade(unsigned int c, float a) { return (c & 0xFFFFFF) | (unsigned int)((c >> 24) * clampf(a, 0, 1)) << 24; }

// ---------- gfx.c: drawing ----------
typedef struct { float u, v; float x, y, z; } VtxT;                     // picture + place
typedef struct { unsigned int color; float x, y, z; } VtxC;             // color + place
typedef struct { float u, v; unsigned int color; float x, y, z; } VtxTC;
typedef struct { unsigned char u, v; signed char nx, ny, nz, pad; short x, y, z; } VtxM;   // models: 12 bytes
typedef struct { short u, v; unsigned int color; short x, y, z, pad; } Vtx2;
#define FMT_T   (GU_TEXTURE_32BITF | GU_VERTEX_32BITF | GU_TRANSFORM_3D)
#define FMT_C   (GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D)
#define FMT_TC  (GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D)
#define FMT_M   (GU_TEXTURE_8BIT | GU_NORMAL_8BIT | GU_VERTEX_16BIT | GU_TRANSFORM_3D)
#define FMT_2   (GU_TEXTURE_16BIT | GU_COLOR_8888 | GU_VERTEX_16BIT | GU_TRANSFORM_2D)

extern V3 camPos, camR, camU, camF;
extern float camTanX, camTanY;
extern int glowOn;
extern int statTris;            // counts triangles, for speed tests
void setupGraphics(void);
void useTexture(int t);
void clampTexture(int on);
void blendNormal(void);
void blendLight(void);
void blendMultiply(void);
void setCamera(V3 eye, float yaw, float pitch, float roll, float fov);
int  ballVisible(V3 c, float r, float far);
int seesBall(V3 p, float r);        // can you see it through the doors and windows?
void modelMatrix(V3 r, V3 u, V3 f, V3 p);           // for models (they are stored at 1/4 size)
void drawMesh(int m);
void beginFrame(void);
void endFrame(void);
void begin2D(void);
void begin3D(void);
void drawGlow(int limit, float power);
#define TXT_CENTER 1
#define TXT_RIGHT  2
#define TXT_NOSHADOW 4
float textWidth(const Font *f, float scale, const char *s);
void text(const Font *f, float x, float y, float scale, unsigned int c, int flags, const char *s);
void box(float x, float y, float w, float h, unsigned int top, unsigned int bottom);
void picture(int tex, Cell c, float x, float y, float w, float h, unsigned int color);
VtxTC *billboard(VtxTC *v, V3 p, float w, float h, float turn, Cell c, unsigned int color);     // adds 6 corners
VtxTC *beam(VtxTC *v, V3 a, V3 b, float w, Cell c, unsigned int color);
void drawBillboards(VtxTC *first, VtxTC *end);

// ---------- sound.c ----------
extern int volMusic, volSound;      // 0 ... 10
void setupSound(void);
int  playSound(int s, float vol, float pitch);                  // same volume everywhere
int  playAt(int s, V3 p, float vol, float pitch);               // quieter when far away
void loopSound(int slot, int s, float vol);                     // 3 loops: 0 ambient, 1 wind, 2 hum
void hearFrom(V3 p, V3 right);
void stopSounds(void);

// ---------- world.c: the building ----------
extern int   powerOn;               // the generator runs
extern float powerFlicker;          // seconds of flickering lamps left
extern int   doorOpen[NUM_DOOR], roomOpen[4];
extern float doorFall[NUM_DOOR];    // the planks fly away after buying
#define BOARDS 5
extern int   boards[NUM_WIN];
extern float boardFly[NUM_WIN][BOARDS];     // 0 = in place, more = falling or going back
extern float worldTime;
extern float torchOn, muzzleLight;
extern V3    muzzleColor;
typedef struct { V3 p; float power, size; } Blast;
extern Blast blast;                 // light of an explosion
void resetWorld(void);
void updateWorld(float dt);
void drawWorld(void);
void drawSeeThrough(void);          // decals, light beams, particles
void setLight(V3 p, float extra, int shiny);        // light for a model at p
void lightTint(float r, float g, float b);          // call before setLight
unsigned int lightColor(V3 p);      // the same light as one color, for particles
int  roomAt(V3 p);
int  blockedCircle(V3 *p, float r, int zombie);     // push out of walls and furniture
int  clearLine(V3 a, V3 b, float r);
float hitWorld(V3 from, V3 dir, float far, V3 *normal);   // distance to the first wall
void updatePaths(V3 target);
V3   pathDir(V3 p);                 // which way to the player
void openDoor(int i);
void addDecal(V3 p, V3 n, float size, Cell c, float turn);
enum { P_BLOOD, P_SMOKE, P_SPARK, P_DUST, P_GAS, P_FIRE, P_WOOD, P_GLOW };
void particle(int kind, V3 p, V3 v, float life, float size, unsigned int color);
void bloodBurst(V3 p, V3 dir, int n);
void explosionLook(V3 p);

// ---------- zombie.c ----------
#define MAX_Z 20
enum { Z_NONE, Z_WALK, Z_WAIT, Z_TEAR, Z_CLIMB, Z_CHASE, Z_ATTACK, Z_DEAD };
typedef struct {
    int   state, kind, outfit, win, slot, headless, crawler, runner;
    V3    p;
    float yaw, hp, speed, t, animT, blend, stuck, voice, flinch, sink, seed, hitT;
    int   anim, frameA, frameB, lastFrame, didHit, seen;
    float mix;
} Zombie;
extern Zombie zombies[MAX_Z];
extern int zAlive, bloodGreen;
void resetZombies(void);
void spawnZombie(int kind, float hp, int runner);
void updateZombies(float dt);
void drawZombies(void);
int  shootZombies(V3 from, V3 dir, float far, int *head, float *dist);      // -1 = nothing hit
void hurtZombie(int i, float dmg, int head, V3 at, V3 dir, int how);
enum { HOW_GUN, HOW_KNIFE, HOW_BLAST, HOW_ARC, HOW_SWEEP };
V3   zombieHead(const Zombie *z);
void blastZombies(V3 p, float radius, float dmg);

// ---------- player.c ----------
enum { G_PISTOL, G_ENFIELD, G_LEVER, G_DBL, G_STEN, G_M4, G_SEMI, G_ARC, NUM_GUNS, G_KNIFE = 8 };
typedef struct { const char *name, *better; float dmg, rate; int automatic, mag, reserve, pellets; float spread, reload, kick; int sound, inCrate; } Gun;
extern const Gun guns[NUM_GUNS];
typedef struct { int gun, up, mag, reserve; } Slot;
typedef struct {
    V3    p, vel;
    float yaw, pitch, hp, maxHp, hurtT, eye, bob, bobPower, stepAt, swayX, swayY, shake, kick, kickSide;
    float aim, swap, fireT, reloadT, reloadLen, knifeT, throwT, drinkT, flash, hitT, killT, downT, safeT, sprint, useT;
    int   slots, cur, next, points, shownPoints, grenades, tonic[3], alive, canSprint, drink, headHit, magOut, knifed, thrown;
    Slot  gun[2];
    int   kills, heads, round, best, reviveBought;
    float dirHurt, dirHurtT;
} Player;
extern Player me;
void resetPlayer(void);
void updatePlayer(float dt, const SceCtrlData *pad, unsigned int pressed);
void drawGunInHand(void);
void hurtPlayer(float dmg, V3 from);
void givePoints(int n);
void giveGun(int g);
void fullAmmo(void);
int  gunMag(const Slot *s);
int  gunReserve(const Slot *s);
void drawGunModel(int g, int up, int parts);
extern int scheme, aimAssist, invert, sensitivity;      // options
typedef struct { V3 p, v; float t; int on; } Bomb;
extern Bomb bombs[4];
void updateBombs(float dt);
void drawBombs(void);

// ---------- shop.c: everything you can buy or pick up ----------
extern char  prompt[64], prompt2[64];
extern float instaT, doubleT;       // power-up time left
extern int   crateAt, dropsThisRound;
extern float benchT;
void resetShop(void);
void updateShop(float dt, int useHeld, int usePressed);
void drawShop(void);
void drawShopGlow(void);
void maybeDrop(V3 p);
void dropPower(V3 p, int kind);
void message(const char *a, const char *b, float seconds);
extern char  msgA[48], msgB[64];
extern float msgT;
enum { D_AMMO, D_ONESHOT, D_DOUBLE, D_BOMB, D_REBUILD, NUM_DROPS };

// ---------- hud.c ----------
void drawHUD(void);
void drawTitle(void);
void drawOptions(void);
void drawHelpScreen(void);
void drawPause(void);
void drawGameOver(void);
void popPoints(int n);
void updateHUD(float dt);

// ---------- main.c ----------
enum { SC_TITLE, SC_OPTIONS, SC_HELP, SC_GAME, SC_PAUSE, SC_OVER };
extern int screen, menuPos, roundNum, roundState, toSpawn, bestRound, bestPoints, bestKills, specialRound;
extern float roundT, overT;
#define NUM_OPTIONS 9
extern const char *const optionNames[NUM_OPTIONS];
const char *optionValue(int i);
