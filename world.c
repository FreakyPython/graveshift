// ============================================================
//  WORLD - the building: drawing it, its light, walls to bump
//  into, the way for the zombies, blood marks and particles
// ============================================================
#include "game.h"

int   powerOn, doorOpen[NUM_DOOR], roomOpen[4], boards[NUM_WIN];
float powerFlicker, doorFall[NUM_DOOR], boardFly[NUM_WIN][BOARDS], worldTime, torchOn = 1, muzzleLight;
V3    muzzleColor = { 1, .75f, .4f };
Blast blast;

// ============ walls and furniture ============
typedef struct { float x0, z0, x1, z1, h; int door; } Block;    // door: -1, or the number of the door that fills it
static Block blocks[80];
static int numBlocks;

static void addBlock(float x0, float z0, float x1, float z1, float h, int door) { blocks[numBlocks++] = (Block){ x0, z0, x1, z1, h, door }; }

static void wallLine(int alongZ, float at, float a0, float a1)
{
    float p = a0 - WALL_T;
    for (;;) {                                  // the next door in this wall
        int d = -1; float best = 1e9f;
        for (int i = 0; i < NUM_DOOR; i++) {
            float where = alongZ ? doors[i].x : doors[i].z, m = alongZ ? doors[i].z : doors[i].x;
            if (doors[i].alongZ == alongZ && where == at && m > p && m < best) { best = m; d = i; }
        }
        float e = d < 0 ? a1 + WALL_T : best - DOOR_W / 2;
        if (alongZ) addBlock(at - WALL_T, p, at + WALL_T, e, ROOM_H, -1); else addBlock(p, at - WALL_T, e, at + WALL_T, ROOM_H, -1);
        if (d < 0) break;
        p = best + DOOR_W / 2;
        if (alongZ) addBlock(at - WALL_T, e, at + WALL_T, p, ROOM_H, d); else addBlock(e, at - WALL_T, p, at + WALL_T, ROOM_H, d);
    }
}
static int blockOn(const Block *b) { return b->door < 0 || !doorOpen[b->door]; }

// ============ the way to the player ============
// The floor is cut into squares of 25 cm. Each square knows how many steps it is to the player.
#define CELL .25f
#define GX 68
#define GZ 60
static unsigned char wallCell[GZ][GX];
static unsigned short steps[GZ][GX];

static void markCells(void)
{
    for (int z = 0; z < GZ; z++) for (int x = 0; x < GX; x++) {
        float px = (x + .5f) * CELL, pz = (z + .5f) * CELL, r = .24f;
        wallCell[z][x] = 0;
        for (int i = 0; i < numBlocks; i++) {
            const Block *b = &blocks[i];
            if (blockOn(b) && px > b->x0 - r && px < b->x1 + r && pz > b->z0 - r && pz < b->z1 + r) { wallCell[z][x] = 1; break; }
        }
    }
}
static const signed char dirX[8] = { 1, -1, 0, 0, 1, 1, -1, -1 }, dirZ[8] = { 0, 0, 1, -1, 1, -1, 1, -1 };
static int cellFree(int x, int z) { return x >= 0 && z >= 0 && x < GX && z < GZ && !wallCell[z][x]; }

void updatePaths(V3 target)
{
    static short queue[GX * GZ];
    int head = 0, tail = 0, tx = target.x / CELL, tz = target.z / CELL;
    tx = clampf(tx, 0, GX - 1); tz = clampf(tz, 0, GZ - 1);
    memset(steps, 0xFF, sizeof(steps));
    steps[tz][tx] = 0; queue[tail++] = tz * GX + tx;
    while (head < tail) {
        int c = queue[head++], x = c % GX, z = c / GX, s = steps[z][x];
        for (int k = 0; k < 8; k++) {
            int nx = x + dirX[k], nz = z + dirZ[k];
            if (!cellFree(nx, nz) || steps[nz][nx] != 0xFFFF) continue;
            if (k > 3 && (!cellFree(nx, z) || !cellFree(x, nz))) continue;      // not through corners
            steps[nz][nx] = s + 1; queue[tail++] = nz * GX + nx;
        }
    }
}
V3 pathDir(V3 p)
{
    int x = clampf(p.x / CELL, 0, GX - 1), z = clampf(p.z / CELL, 0, GZ - 1), best = steps[z][x];
    V3 d = { 0, 0, 0 };
    for (int k = 0; k < 8; k++) {
        int nx = x + dirX[k], nz = z + dirZ[k];
        if (nx < 0 || nz < 0 || nx >= GX || nz >= GZ || steps[nz][nx] == 0xFFFF) continue;
        if (steps[nz][nx] < best) { best = steps[nz][nx]; d = v3((nx + .5f) * CELL - p.x, 0, (nz + .5f) * CELL - p.z); }
    }
    return d.x == 0 && d.z == 0 ? d : norm(d);
}
int clearLine(V3 a, V3 b, float r)
{
    V3 d = sub(b, a); d.y = 0;
    float l = len(d);
    if (l < .01f) return 1;
    d = mul(d, 1 / l);
    for (float t = .1f; t < l; t += .12f) {
        int x = (a.x + d.x * t) / CELL, z = (a.z + d.z * t) / CELL;
        if (x < 0 || z < 0 || x >= GX || z >= GZ || (wallCell[z][x] && t < l - .4f && t > .3f)) return 0;
    }
    return 1;
}

int roomAt(V3 p)
{
    for (int i = 0; i < 4; i++) if (p.x >= rooms[i].x0 && p.x <= rooms[i].x1 && p.z >= rooms[i].z0 && p.z <= rooms[i].z1) return i;
    return -1;
}
int blockedCircle(V3 *p, float r, int zombie)
{
    int hit = 0;
    for (int i = 0; i < numBlocks; i++) {
        const Block *b = &blocks[i];
        if (!blockOn(b)) continue;
        float cx = clampf(p->x, b->x0, b->x1), cz = clampf(p->z, b->z0, b->z1), dx = p->x - cx, dz = p->z - cz, d2 = dx * dx + dz * dz;
        if (d2 >= r * r) continue;
        hit = 1;
        if (d2 > 1e-7f) { float d = sqrtf(d2), k = (r - d) / d; p->x += dx * k; p->z += dz * k; }
        else {          // the middle is inside: leave by the nearest side
            float l = p->x - b->x0, q = b->x1 - p->x, u = p->z - b->z0, v = b->z1 - p->z, m = fminf(fminf(l, q), fminf(u, v));
            if (m == l) p->x = b->x0 - r; else if (m == q) p->x = b->x1 + r; else if (m == u) p->z = b->z0 - r; else p->z = b->z1 + r;
        }
    }
    return hit;
}
static int inWindow(V3 p)
{
    if (p.y < WIN_Y0 || p.y > WIN_Y1) return 0;
    for (int i = 0; i < NUM_WIN; i++) {
        float along = wins[i].nx ? p.z - wins[i].z : p.x - wins[i].x, away = wins[i].nx ? p.x - wins[i].x : p.z - wins[i].z;
        if (fabsf(along) < WIN_W / 2 && fabsf(away) < .3f) return 1;
    }
    return 0;
}
float hitWorld(V3 o, V3 d, float far, V3 *n)
{
    *n = v3(0, 1, 0);
    if (d.y < -.0001f && -o.y / d.y < far) far = -o.y / d.y;
    if (d.y > .0001f && (ROOM_H - o.y) / d.y < far) { far = (ROOM_H - o.y) / d.y; *n = v3(0, -1, 0); }
    for (int i = 0; i < numBlocks; i++) {
        const Block *b = &blocks[i];
        if (!blockOn(b)) continue;
        float lo[3] = { b->x0, 0, b->z0 }, hi[3] = { b->x1, b->h, b->z1 }, oo[3] = { o.x, o.y, o.z }, dd[3] = { d.x, d.y, d.z }, t0 = 0, t1 = far;
        int ax = -1, miss = 0;
        for (int k = 0; k < 3 && !miss; k++) {
            if (fabsf(dd[k]) < 1e-6f) { if (oo[k] < lo[k] || oo[k] > hi[k]) miss = 1; continue; }
            float inv = 1 / dd[k], a = (lo[k] - oo[k]) * inv, c = (hi[k] - oo[k]) * inv;
            if (a > c) { float t = a; a = c; c = t; }
            if (a > t0) { t0 = a; ax = k; }
            if (c < t1) t1 = c;
            if (t0 > t1) miss = 1;
        }
        if (miss || ax < 0 || t0 >= far) continue;
        if (b->h == ROOM_H && inWindow(add(o, mul(d, t0)))) continue;           // flies out of a window
        far = t0;
        *n = v3(ax == 0 ? (d.x > 0 ? -1 : 1) : 0, ax == 1 ? (d.y > 0 ? -1 : 1) : 0, ax == 2 ? (d.z > 0 ? -1 : 1) : 0);
    }
    return far;
}

// ============ light for things that move ============
static float tintR = 1, tintG = 1, tintB = 1;
void lightTint(float r, float g, float b) { tintR = r; tintG = g; tintB = b; }

typedef struct { float a[3], c[3]; V3 d; float torch; } Light;
static int lampsNow;                    // does the lamp light show in this picture (they flicker)

static Light lightAt(V3 p)
{
    const unsigned char *g = assets + (lampsNow ? AT_PROBE_ON : AT_PROBE_OFF);
    float x = clampf(p.x - PROBE_X0, 0, PROBE_NX - 1.01f), z = clampf(p.z - PROBE_Z0, 0, PROBE_NZ - 1.01f);
    int ix = x, iz = z;
    x -= ix; z -= iz;
    float s[9] = { 0 };
    for (int k = 0; k < 4; k++) {
        const unsigned char *q = g + ((iz + (k >> 1)) * PROBE_NX + ix + (k & 1)) * 9;
        float w = (k & 1 ? x : 1 - x) * (k & 2 ? z : 1 - z);
        for (int i = 0; i < 9; i++) s[i] += q[i] * w;
    }
    Light l;
    for (int i = 0; i < 3; i++) { l.a[i] = s[i]; l.c[i] = s[i + 3]; }
    l.d = norm(v3(s[6] - 128, s[7] - 128, s[8] - 128));
    V3 e = sub(p, camPos);
    float q = dot(e, camF), far = len(e);
    float side = q > .1f ? sqrtf(fmaxf(0, far * far - q * q)) / q / .62f : 2;
    l.torch = torchOn * clampf(1 - side, 0, 1) * clampf(1.15f - far / 13, 0, 1) * 105;
    if (muzzleLight > 0) l.torch += muzzleLight * clampf(1.2f - far / 9, 0, 1) * 150;
    if (blast.power > 0) { float b = blast.power * clampf(1.3f - len(sub(p, blast.p)) / blast.size, 0, 1) * 200; l.a[0] += b; l.a[1] += b * .6f; l.a[2] += b * .25f; }
    return l;
}
static unsigned int toColor(float r, float g, float b) { return RGB((int)clampf(r, 0, 255), (int)clampf(g, 0, 255), (int)clampf(b, 0, 255)); }

void setLight(V3 p, float extra, int shiny)
{
    Light l = lightAt(p);
    ScePspFVector3 d = { l.d.x, l.d.y, l.d.z }, t = { -camF.x, -camF.y + .15f, -camF.z };
    unsigned int c0 = toColor(l.c[0] * tintR, l.c[1] * tintG, l.c[2] * tintB), c1 = toColor(l.torch * tintR, l.torch * .96f * tintG, l.torch * .86f * tintB);
    sceGuEnable(GU_LIGHTING);
    sceGuEnable(GU_LIGHT0); sceGuEnable(GU_LIGHT1);
    sceGuLightMode(shiny ? GU_SEPARATE_SPECULAR_COLOR : GU_SINGLE_COLOR);
    sceGuLight(0, GU_DIRECTIONAL, shiny ? GU_DIFFUSE_AND_SPECULAR : GU_DIFFUSE, &d);
    sceGuLight(1, GU_DIRECTIONAL, GU_DIFFUSE, &t);
    sceGuLightColor(0, GU_DIFFUSE, c0); sceGuLightColor(1, GU_DIFFUSE, c1);
    if (shiny) { sceGuLightColor(0, GU_SPECULAR, toColor(l.a[0] + l.c[0], l.a[1] + l.c[1], l.a[2] + l.c[2])); sceGuSpecular(24); }
    sceGuAmbient(toColor((l.a[0] + extra) * tintR, (l.a[1] + extra) * tintG, (l.a[2] + extra) * tintB));
    sceGuMaterial(GU_AMBIENT | GU_DIFFUSE, WHITE);
    sceGuMaterial(GU_SPECULAR, RGB(30, 31, 34));
}
unsigned int lightColor(V3 p)
{
    Light l = lightAt(p);
    return toColor((l.a[0] + l.c[0] * .5f + l.torch) * 1.9f, (l.a[1] + l.c[1] * .5f + l.torch) * 1.9f, (l.a[2] + l.c[2] * .5f + l.torch * .9f) * 1.9f);
}

// ============ drawing the building ============
// Every wall is drawn three times, on top of itself:
//   1. only the light (calculated on a PC before, so it has real shadows)
//   2. add the light of your torch, a gun flash or an explosion
//   3. multiply by the photo of the wood or stone
// Corners very close to the camera are cut by us: the PSP leaves out triangles
// that reach too far outside of the screen.
typedef struct { short batch; short near; int a, n, clip, nclip; const unsigned short *ix; } Seen;
static Seen seen[NUM_BATCH];
static int numSeen;
typedef struct { float u, v, x, y, z, s, t; float c[4]; } Corner;       // u,v photo   s,t light picture   c color
#define MAX_CLIP 2400
static VtxT *clipT; static VtxC *clipC; static VtxT *clipL;
static int numClip;
static V3 wallsOfView[5];

static void clipTriangle(Corner *in, int kind)
{
    Corner a[9], b[9];
    int n = 3;
    memcpy(a, in, 3 * sizeof(Corner));
    for (int p = 0; p < 5; p++) {
        float d[9]; int out = 0, m = 0;
        for (int i = 0; i < n; i++) {
            d[i] = (a[i].x - camPos.x) * wallsOfView[p].x + (a[i].y - camPos.y) * wallsOfView[p].y + (a[i].z - camPos.z) * wallsOfView[p].z - (p == 0 ? .105f : 0);
            if (d[i] < 0) out++;
        }
        if (out == n) return;
        if (!out) continue;
        for (int i = 0; i < n; i++) {
            int j = (i + 1) % n;
            if (d[i] >= 0) b[m++] = a[i];
            if ((d[i] >= 0) != (d[j] >= 0)) {
                float f = d[i] / (d[i] - d[j]);
                float *o = (float *)&b[m++]; const float *x = (const float *)&a[i], *y = (const float *)&a[j];
                for (unsigned int k = 0; k < sizeof(Corner) / 4; k++) o[k] = x[k] + (y[k] - x[k]) * f;
            }
        }
        n = m;
        memcpy(a, b, n * sizeof(Corner));
    }
    for (int i = 1; i < n - 1 && numClip + 3 <= MAX_CLIP; i++) {
        const Corner *q[3] = { &a[0], &a[i], &a[i + 1] };
        for (int k = 0; k < 3; k++) {
            const Corner *c = q[k];
            clipT[numClip] = (VtxT){ c->u, c->v, c->x, c->y, c->z };
            if (kind == 0) clipL[numClip] = (VtxT){ c->s, c->t, c->x, c->y, c->z };
            else clipC[numClip] = (VtxC){ RGB((int)c->c[0], (int)c->c[1], (int)c->c[2]), c->x, c->y, c->z };
            numClip++;
        }
    }
}

// ---------- what can be seen through the doors and windows? ----------
// Drawing only those things saves the PSP a lot of work.
typedef struct { int room, n; V3 a[4], b[4]; } View;    // a room, and the openings you look through to see it
static View views[8];
static int numViews;
int cullOn = 1;

static int throughGap(V3 a, V3 b, V3 p, float r)        // is a ball between the left and right side of an opening?
{
    return a.x * (p.z - camPos.z) - a.z * (p.x - camPos.x) > -r && (p.x - camPos.x) * b.z - (p.z - camPos.z) * b.x > -r;
}
static int gapSides(float x, float z, int alongZ, float half, V3 *a, V3 *b)      // 0 = you stand in it, so you see everything
{
    half += .06f;
    V3 e = { alongZ ? 0 : half, 0, alongZ ? half : 0 }, c = { x - camPos.x, 0, z - camPos.z };
    if (fabsf(alongZ ? c.x : c.z) < .45f) return 0;
    *a = norm(sub(c, e)); *b = norm(add(c, e));
    if (a->x * b->z - a->z * b->x < 0) { V3 t = *a; *a = *b; *b = t; }
    return 1;
}
static int inView(const View *v, V3 p, float r)
{
    for (int i = 0; i < v->n; i++) if (!throughGap(v->a[i], v->b[i], p, r)) return 0;
    return 1;
}
static void lookInto(int room, const View *from, int used)
{
    if (numViews >= 8) return;
    View v = *from;
    v.room = room;
    views[numViews++] = v;
    used |= 1 << room;
    for (int i = 0; i < NUM_DOOR; i++) {
        int other = doors[i].roomA == room ? doors[i].roomB : doors[i].roomB == room ? doors[i].roomA : -1;
        V3 c = v3(doors[i].x, 1.1f, doors[i].z);
        if (other < 0 || used >> other & 1 || !ballVisible(c, 1.4f, 30) || !inView(&v, c, .85f)) continue;
        View w = v;
        if (gapSides(c.x, c.z, doors[i].alongZ, DOOR_W / 2, &w.a[w.n], &w.b[w.n])) w.n++;
        lookInto(other, &w, used);
    }
}
static void findViews(void)
{
    View start = { 0, 0 };
    int room = roomAt(camPos);
    numViews = 0;
    if (room >= 0 && cullOn) lookInto(room, &start, 0);
}
int seesBall(V3 p, float r)
{
    if (!numViews) return 1;
    int inside = 0;
    for (int i = 0; i < 4; i++) if (p.x > rooms[i].x0 && p.x < rooms[i].x1 && p.z > rooms[i].z0 && p.z < rooms[i].z1) inside = 1;
    for (int i = 0; i < numViews; i++) {
        const View *v = &views[i];
        float x = p.x - clampf(p.x, rooms[v->room].x0 - .3f, rooms[v->room].x1 + .3f), z = p.z - clampf(p.z, rooms[v->room].z0 - .3f, rooms[v->room].z1 + .3f);
        if (x * x + z * z < r * r + .0001f && inView(v, p, r)) return 1;
        if (inside) continue;
        for (int k = 0; k < NUM_WIN; k++) {         // it is outside: look through the windows
            V3 a, b;
            if (wins[k].room != v->room || !inView(v, p, r)) continue;
            if (!gapSides(wins[k].x, wins[k].z, wins[k].nx != 0, WIN_W / 2, &a, &b) || throughGap(a, b, p, r)) return 1;
        }
    }
    return 0;
}

static const void *uvOf(int kind)    { return assets + (kind ? AT_PROP_UV : AT_WALL_UV); }
static const void *lightOf(int kind) { return assets + (kind == 0 ? AT_WALL_LM : lampsNow ? AT_PROP_ON : AT_PROP_OFF); }

static void findSeen(void)
{
    numSeen = 0; numClip = 0;
    clipT = sceGuGetMemory(MAX_CLIP * sizeof(VtxT)); clipL = sceGuGetMemory(MAX_CLIP * sizeof(VtxT)); clipC = sceGuGetMemory(MAX_CLIP * sizeof(VtxC));
    float tx = camTanX * 1.2f, ty = camTanY * 1.3f;
    wallsOfView[0] = camF;
    wallsOfView[1] = add(mul(camF, tx), camR); wallsOfView[2] = sub(mul(camF, tx), camR);
    wallsOfView[3] = add(mul(camF, ty), camU); wallsOfView[4] = sub(mul(camF, ty), camU);
    for (int i = 0; i < NUM_BATCH; i++) {
        const Batch *b = &batches[i];
        if (b->kind == 2) continue;
        int v = ballVisible(v3(b->x, b->y, b->z), b->r, 30);
        if (!v || !seesBall(v3(b->x, b->y, b->z), b->r)) continue;
        Seen *s = &seen[numSeen++];
        const unsigned short *ix = (const unsigned short *)(assets + (b->kind ? AT_PROP_IX : AT_WALL_IX)) + b->first;
        s->batch = i; s->near = v == 2; s->ix = ix; s->n = b->count; s->clip = numClip; s->nclip = 0;
        if (v != 2) continue;
        unsigned short *out = sceGuGetMemory((b->count * 2 + 15) & ~15); int k = 0;
        const VtxT *t = uvOf(b->kind); const void *l = lightOf(b->kind);
        for (int j = 0; j < b->count; j += 3) {
            int bad = 0, behind = 0;
            for (int q = 0; q < 3; q++) {
                const VtxT *c = &t[ix[j + q]];
                V3 d = { c->x - camPos.x, c->y - camPos.y, c->z - camPos.z };
                float z = dot(d, camF);
                if (z < .11f) { bad = 1; behind++; }
                else if (fabsf(dot(d, camR)) > z * camTanX * 7 || fabsf(dot(d, camU)) > z * camTanY * 12) bad = 1;
            }
            if (behind == 3) continue;
            if (!bad) { out[k] = ix[j]; out[k + 1] = ix[j + 1]; out[k + 2] = ix[j + 2]; k += 3; continue; }
            Corner c[3];
            for (int q = 0; q < 3; q++) {
                int m = ix[j + q];
                c[q] = (Corner){ t[m].u, t[m].v, t[m].x, t[m].y, t[m].z, 0, 0, { 0, 0, 0, 0 } };
                if (b->kind == 0) { c[q].s = ((const VtxT *)l)[m].u; c[q].t = ((const VtxT *)l)[m].v; }
                else { unsigned int w = ((const VtxC *)l)[m].color; c[q].c[0] = w & 255; c[q].c[1] = w >> 8 & 255; c[q].c[2] = w >> 16 & 255; }
            }
            clipTriangle(c, b->kind);
        }
        s->ix = out; s->n = k; s->nclip = numClip - s->clip;
    }
}
static void drawSeen(const Seen *s, int kind, int pass)     // pass 0 = light, 1 = photo or only the shape
{
    if (s->n) {
        sceGumDrawArray(GU_TRIANGLES, (pass == 0 && kind ? FMT_C : FMT_T) | GU_INDEX_16BIT, s->n, s->ix, pass ? uvOf(kind) : lightOf(kind));
        statTris += s->n / 3;
    }
    if (s->nclip) sceGumDrawArray(GU_TRIANGLES, pass == 0 && kind ? FMT_C : FMT_T, s->nclip, 0, pass ? (void *)(clipT + s->clip) : kind ? (void *)(clipC + s->clip) : (void *)(clipL + s->clip));
}

// Throw a picture into the room like a projector does. wide: how far the light spreads.
static void projector(V3 e, V3 r, V3 u, V3 f, float wide)
{
    float k = .5f / wide;
    V3 s = add(mul(f, .5f), mul(r, k)), t = sub(mul(f, .5f), mul(u, k));
    ScePspFMatrix4 m = { { s.x, t.x, f.x, 0 }, { s.y, t.y, f.y, 0 }, { s.z, t.z, f.z, 0 }, { -dot(s, e), -dot(t, e), -dot(f, e), 1 } };
    sceGuSetMatrix(GU_TEXTURE, &m);
}
static void lightPass(float far, float wide)    // only what the light can reach
{
    for (int i = 0; i < numSeen; i++) {
        const Batch *b = &batches[seen[i].batch];
        V3 d = sub(v3(b->x, b->y, b->z), camPos);
        float z = dot(d, camF), k = b->r * sqrtf(1 + wide * wide) + .3f;
        if (z - b->r > far || fabsf(dot(d, camR)) - z * wide > k || fabsf(dot(d, camU)) - z * wide > k) continue;
        drawSeen(&seen[i], b->kind, 1);
    }
}

static void drawSky(void)
{
    enum { N = 20, M = 4 };
    VtxT *v = sceGuGetMemory(N * M * 6 * sizeof(VtxT)), *o = v;
    for (int j = 0; j < M; j++) for (int i = 0; i < N; i++) {
        VtxT q[4];
        for (int k = 0; k < 4; k++) {
            float a = (i + (k == 1 || k == 2)) / (float)N, b = (j + (k > 1)) / (float)M;
            float e = lerp(SKY_LOW, SKY_TOP, b) * PI / 180, y = a * 2 * PI;
            q[k] = (VtxT){ a, 1 - b, camPos.x + sinf(y) * cosf(e) * 60, camPos.y + sinf(e) * 60, camPos.z - cosf(y) * cosf(e) * 60 };
        }
        *o++ = q[0]; *o++ = q[1]; *o++ = q[2]; *o++ = q[0]; *o++ = q[2]; *o++ = q[3];
    }
    useTexture(T_SKY);
    sceGuTexFunc(GU_TFX_REPLACE, GU_TCC_RGB);
    sceGumDrawArray(GU_TRIANGLES, FMT_T, o - v, 0, v);
}

static void drawPlank(int kind, V3 p, V3 along, V3 up, V3 out)
{
    modelMatrix(along, up, out, p);
    drawMesh(M_PLANK0 + kind % 3);
}
static void drawBoards(void)
{
    useTexture(T_W_BOARD);
    sceGuEnable(GU_FRAGMENT_2X);
    for (int i = 0; i < NUM_WIN; i++) {
        V3 n = v3(wins[i].nx, 0, wins[i].nz), c = add(v3(wins[i].x, 1.5f, wins[i].z), mul(n, WALL_T + .035f)), a = v3(n.z, 0, -n.x);
        if (!ballVisible(c, 1.6f, 22) || !seesBall(c, 1.1f)) continue;
        setLight(add(c, mul(n, .35f)), 6, 0);
        for (int k = 0; k < BOARDS; k++) {
            float fly = boardFly[i][k];
            if (k >= boards[i] && fly <= 0) continue;
            float turn = sinf(i * 7.1f + k * 2.3f) * .13f, y = WIN_Y0 + .13f + k * .26f, away = (k & 1) * .03f;
            V3 p = add(c, mul(n, away)); p.y = y;
            p = add(p, mul(a, sinf(i * 3.3f + k * 5.1f) * .06f));
            if (fly > 0) {                      // falls down (or comes up again when you repair)
                float f = fly * fly;
                p.y = lerp(y, .06f, f); p = add(p, mul(n, .15f + fly * .55f)); turn += fly * (k & 1 ? 2.2f : -2.6f);
            }
            float s = sinf(turn), q = cosf(turn);
            drawPlank(i + k, p, add(mul(a, q), v3(0, s, 0)), sub(v3(0, q, 0), mul(a, s)), n);
        }
    }
    for (int i = 0; i < NUM_DOOR; i++) {
        if (doorOpen[i] && doorFall[i] <= 0) continue;
        V3 c = v3(doors[i].x, 1.1f, doors[i].z), a = doors[i].alongZ ? v3(0, 0, 1) : v3(1, 0, 0), n = v3(a.z, 0, a.x);
        if (!ballVisible(c, 1.8f, 22) || !seesBall(c, 1.6f)) continue;
        if (dot(sub(camPos, c), n) < 0) n = mul(n, -1);
        setLight(add(c, mul(n, .5f)), 4, 0);
        for (int k = 0; k < 11; k++) {
            float turn = k > 8 ? (k == 9 ? .92f : -.92f) : sinf(k * 4.7f + i) * .16f, y = k > 8 ? 1.1f : .12f + k * .25f, f = doorOpen[i] ? 1 - doorFall[i] : 0;
            V3 p = v3(c.x, y - f * f * y * .9f, c.z);
            p = add(p, mul(n, (k > 8 ? .16f : (k & 1) * .05f) + f * (k & 1 ? 1.3f : -1.3f))); turn += f * (k & 1 ? 2 : -2.4f);
            float s = sinf(turn), q = cosf(turn);
            if (doorOpen[i] && f > .97f) continue;
            drawPlank(k + i, p, add(mul(a, q), v3(0, s, 0)), sub(v3(0, q, 0), mul(a, s)), n);
        }
    }
    sceGuDisable(GU_LIGHTING);
    sceGuDisable(GU_FRAGMENT_2X);
}

void drawWorld(void)
{
    lampsNow = powerOn;
    if (powerFlicker > 0) lampsNow = sinf(powerFlicker * 37) + sinf(powerFlicker * 61) > powerFlicker - 1.2f;
    begin3D();
    sceGumMatrixMode(GU_MODEL); sceGumLoadIdentity();
    findViews();
    findSeen();
    // 1. light
    useTexture(lampsNow ? T_LM_ON : T_LM_OFF);
    sceGuTexFunc(GU_TFX_REPLACE, GU_TCC_RGB);
    for (int i = 0; i < numSeen; i++) if (!batches[seen[i].batch].kind) drawSeen(&seen[i], 0, 0);
    sceGuDisable(GU_TEXTURE_2D);
    for (int i = 0; i < numSeen; i++) if (batches[seen[i].batch].kind) drawSeen(&seen[i], 1, 0);
    // 2. more light on top
    sceGuDepthMask(GU_TRUE);
    sceGuEnable(GU_BLEND);
    sceGuBlendFunc(GU_ADD, GU_FIX, GU_FIX, 0xFFFFFF, 0xFFFFFF);
    clampTexture(1);
    useTexture(T_TORCH);
    sceGuTexMapMode(GU_TEXTURE_MATRIX, 0, 0);
    sceGuTexProjMapMode(GU_POSITION);
    sceGuEnable(GU_FOG);
    if (torchOn > 0) {
        sceGuFog(2, 15, 0);                     // the torch gets weaker with the distance
        int t = 132 * torchOn;
        sceGuColor(RGB(t, t * 97 / 100, t * 88 / 100));
        projector(sub(add(camPos, mul(camR, .10f)), mul(camU, .12f)), camR, camU, camF, .62f);
        lightPass(14, .62f);
    }
    if (muzzleLight > 0) {
        sceGuFog(1, 10, 0);
        sceGuColor(toColor(200 * muzzleLight * muzzleColor.x, 200 * muzzleLight * muzzleColor.y, 200 * muzzleLight * muzzleColor.z));
        projector(sub(camPos, mul(camF, .3f)), camR, camU, camF, 1.5f);
        lightPass(9.5f, 1.5f);
    }
    sceGuDisable(GU_FOG);
    if (blast.power > 0) {                      // from above, straight down
        int b = clampf(blast.power * 255, 0, 255);
        sceGuColor(RGB(b, b * 6 / 10, b / 4));
        float k = .5f / blast.size;
        ScePspFMatrix4 m = { { k, 0, 0, 0 }, { 0, 0, 0, 0 }, { 0, k, 0, 0 }, { .5f - blast.p.x * k, .5f - blast.p.z * k, 1, 1 } };
        sceGuSetMatrix(GU_TEXTURE, &m);
        lightPass(40, 9);
    }
    sceGuTexMapMode(GU_TEXTURE_COORDS, 0, 0);
    clampTexture(0);
    // 3. the photos
    blendMultiply();
    int last = -1;
    for (int i = 0; i < numSeen; i++) {
        const Batch *b = &batches[seen[i].batch];
        if (b->tex != last) { useTexture(b->tex); sceGuTexFunc(GU_TFX_REPLACE, GU_TCC_RGB); last = b->tex; }
        drawSeen(&seen[i], b->kind, 1);
    }
    sceGuDisable(GU_BLEND);
    sceGuDepthMask(GU_FALSE);
    // outside: light and photo together, with fog
    sceGuEnable(GU_FRAGMENT_2X);
    sceGuEnable(GU_FOG);
    sceGuFog(6, 40, RGB(16, 24, 36));
    for (int i = 0; i < NUM_BATCH; i++) {
        const Batch *b = &batches[i];
        if (b->kind != 2 || !ballVisible(v3(b->x, b->y, b->z), b->r, 40)) continue;
        useTexture(b->tex);
        sceGumDrawArray(GU_TRIANGLES, FMT_TC | GU_INDEX_16BIT, b->count, (unsigned short *)(assets + AT_OUT_IX) + b->first, assets + AT_OUT_V);
        statTris += b->count / 3;
    }
    sceGuDisable(GU_FRAGMENT_2X);
    sceGuDisable(GU_FOG);
    drawSky();
    drawBoards();
}

// ============ marks on walls and floor ============
#define FIXED 22                        // chalk guns, writing, old stains
#define MARKS (FIXED + 60)
static VtxT marks[MARKS][6];
static V3 markAt[MARKS];
static int nextMark, numFixed;

static void makeMark(int i, V3 p, V3 n, float w, float h, Cell c, float turn)
{
    V3 r = fabsf(n.y) > .5f ? v3(1, 0, 0) : v3(n.z, 0, -n.x), u = cross(n, r);
    V3 a = add(mul(r, cosf(turn)), mul(u, sinf(turn))), b = sub(mul(u, cosf(turn)), mul(r, sinf(turn)));
    p = add(p, mul(n, .008f + (i % 5) * .0008f)); markAt[i] = p;
    float u0 = (c.x + 1) / 256.0f, v0 = (c.y + 1) / 256.0f, u1 = (c.x + c.w - 1) / 256.0f, v1 = (c.y + c.h - 1) / 256.0f;
    a = mul(a, w / 2); b = mul(b, h / 2);
    V3 q[4] = { add(sub(p, a), b), add(add(p, a), b), sub(add(p, a), b), sub(sub(p, a), b) };
    float tu[4] = { u0, u1, u1, u0 }, tv[4] = { v0, v0, v1, v1 };
    static const int o[6] = { 0, 1, 2, 0, 2, 3 };
    for (int k = 0; k < 6; k++) marks[i][k] = (VtxT){ tu[o[k]], tv[o[k]], q[o[k]].x, q[o[k]].y, q[o[k]].z };
}
void addDecal(V3 p, V3 n, float size, Cell c, float turn)
{
    int i = FIXED + nextMark;
    nextMark = (nextMark + 1) % (MARKS - FIXED);
    makeMark(i, p, n, size, size, c, turn);
    sceKernelDcacheWritebackRange(marks[i], sizeof(marks[i]));
}
static void fixedMark(float x, float y, float z, float nx, float ny, float nz, float w, Cell c, float turn)
{
    if (numFixed < FIXED) makeMark(numFixed++, v3(x, y, z), v3(nx, ny, nz), w, w * c.h / c.w, c, turn);
}

// ============ particles ============
typedef struct { int kind; V3 p, v; float life, max, size, turn, spin; unsigned int color; } Part;
#define MAX_PART 260
static Part parts[MAX_PART];

void particle(int kind, V3 p, V3 v, float life, float size, unsigned int color)
{
    static int at;
    for (int k = 0; k < 12 && parts[at].life > 0; k++) at = (at + 1) % MAX_PART;
    parts[at] = (Part){ kind, p, v, life, life, size, rnd() * 6.3f, rndIn(-1, 1), color };
    at = (at + 1) % MAX_PART;
}
void bloodBurst(V3 p, V3 dir, int n)
{
    unsigned int c = lightColor(p);
    int l = clampf((c & 255) * 1.3f + 50, 0, 255);
    unsigned int red = bloodGreen ? RGB(l / 3, l, l / 4) : RGB(l, l, l);
    for (int i = 0; i < n; i++) {
        V3 v = add(mul(dir, rndIn(-.6f, 2.2f)), v3(rndIn(-1, 1), rndIn(0, 2.0f), rndIn(-1, 1)));
        particle(P_BLOOD, p, v, rndIn(.35f, .8f), rndIn(.012f, .04f), red);
    }
    particle(P_SMOKE, p, mul(dir, .5f), .35f, .13f, bloodGreen ? RGBA(40, 130, 30, 150) : RGBA(130, 14, 10, 170));
}
void explosionLook(V3 p)
{
    blast.p = p; blast.power = 1.3f; blast.size = 6;
    for (int i = 0; i < 12; i++) particle(P_FIRE, add(p, v3(rndIn(-.5f, .5f), rndIn(0, .5f), rndIn(-.5f, .5f))), v3(rndIn(-1.5f, 1.5f), rndIn(.5f, 2.5f), rndIn(-1.5f, 1.5f)), rndIn(.25f, .5f), rndIn(.4f, .8f), WHITE);
    for (int i = 0; i < 12; i++) particle(P_SMOKE, add(p, v3(rndIn(-.6f, .6f), .3f, rndIn(-.6f, .6f))), v3(rndIn(-1, 1), rndIn(.3f, 1.4f), rndIn(-1, 1)), rndIn(1, 2.2f), rndIn(.4f, .9f), RGBA(70, 64, 58, 150));
    for (int i = 0; i < 18; i++) particle(P_SPARK, p, v3(rndIn(-5, 5), rndIn(1, 6), rndIn(-5, 5)), rndIn(.3f, .9f), .035f, RGB(255, 190, 90));
}
static void updateParticles(float dt)
{
    for (int i = 0; i < MAX_PART; i++) {
        Part *p = &parts[i];
        if (p->life <= 0) continue;
        p->life -= dt;
        p->p = add(p->p, mul(p->v, dt));
        p->turn += p->spin * dt;
        switch (p->kind) {
        case P_BLOOD: case P_WOOD:
            p->v.y -= 9 * dt;
            if (p->p.y < .02f) {
                if (p->kind == P_BLOOD && p->size > .028f && rnd() < .35f && roomAt(p->p) >= 0 && !bloodGreen)
                    addDecal(v3(p->p.x, 0, p->p.z), v3(0, 1, 0), rndIn(.15f, .45f), rnd() < .5f ? DEC_SPLAT1 : DEC_SPLAT3, rnd() * 6.3f);
                p->life = 0;
            }
            break;
        case P_SPARK: p->v.y -= 9 * dt; if (p->p.y < .02f) p->v.y = fabsf(p->v.y) * .4f; break;
        case P_SMOKE: case P_GAS: p->v = mul(p->v, 1 - 1.6f * dt); p->size += dt * (p->kind == P_GAS ? .35f : .45f); break;
        case P_FIRE: p->size += dt * .8f; p->v = mul(p->v, 1 - 3 * dt); break;
        }
    }
}

// Beams of moonlight in the windows, lamps, fire: all see-through things.
void drawSeeThrough(void)
{
    sceGumMatrixMode(GU_MODEL); sceGumLoadIdentity();
    sceGuDisable(GU_LIGHTING); sceGuDisable(GU_FRAGMENT_2X); sceGuDisable(GU_FOG);
    sceGuDepthMask(GU_TRUE);
    sceGuEnable(GU_BLEND);
    clampTexture(1);
    // marks: multiply, so they get the light of the wall for free
    blendMultiply();
    useTexture(T_DECALS);
    sceGuTexFunc(GU_TFX_REPLACE, GU_TCC_RGB);
    sceGuDepthOffset(24);
    for (int i = 0; i < MARKS; i++) if (marks[i][0].x != 0 && ballVisible(markAt[i], .7f, 16)) sceGumDrawArray(GU_TRIANGLES, FMT_T, 6, 0, marks[i]);
    sceGuDepthOffset(0);
    sceGuEnable(GU_ALPHA_TEST);

    VtxTC *v = sceGuGetMemory((MAX_PART + 60) * 6 * sizeof(VtxTC)), *o = v;
    // normal ones first
    for (int i = 0; i < MAX_PART; i++) {
        const Part *p = &parts[i];
        if (p->life <= 0) continue;
        float a = p->life / p->max;
        switch (p->kind) {
        case P_BLOOD: o = billboard(o, p->p, p->size, p->size * 1.5f, p->turn, SPR_DROP, p->color); break;
        case P_WOOD:  o = billboard(o, p->p, p->size, p->size * .3f, p->turn * 4, SPR_DUST, p->color); break;
        case P_SMOKE: o = billboard(o, p->p, p->size, p->size, p->turn, i & 1 ? SPR_SMOKE1 : SPR_SMOKE2, fade(p->color, a)); break;
        case P_GAS:   o = billboard(o, p->p, p->size, p->size, p->turn, i & 1 ? SPR_SMOKE1 : SPR_SMOKE2, fade(p->color, fminf(1, a * 2))); break;
        }
    }
    blendNormal();
    drawBillboards(v, o);
    // now the ones that add light
    v = o;
    for (int i = 0; i < MAX_PART; i++) {
        const Part *p = &parts[i];
        if (p->life <= 0) continue;
        float a = p->life / p->max;
        if (p->kind == P_SPARK) o = beam(o, p->p, sub(p->p, mul(p->v, .025f)), p->size * .5f, SPR_TRACER, fade(p->color, a * 1.5f));
        if (p->kind == P_FIRE)  o = billboard(o, p->p, p->size, p->size, p->turn, SPR_FIRE, fade(p->color, a * 1.4f));
        if (p->kind == P_GLOW)  o = billboard(o, p->p, p->size, p->size, p->turn, SPR_GLOW, fade(p->color, a));
        if (p->kind == P_DUST)  o = billboard(o, p->p, p->size, p->size, 0, SPR_DUST, fade(p->color, sinf(a * PI)));
    }
    if (lampsNow) for (int i = 0; i < 4; i++) {
        V3 p = v3(lampAt[i][0], ROOM_H - .93f, lampAt[i][1]);
        o = billboard(o, p, .16f, .16f, 0, SPR_BULB, WHITE);
        o = billboard(o, p, .75f, .75f, 0, SPR_GLOW, RGBA(255, 190, 110, 90));
    }
    float f = .85f + .1f * sinf(worldTime * 13) + .06f * sinf(worldTime * 31);
    static const V3 fires[2] = { { 16.2f, .62f, 8.75f }, { 16.1f, .75f, 1.25f } };
    o = billboard(o, v3(oilAt.x, oilAt.y + .02f, oilAt.z), .035f, .06f * f, 0, SPR_FIRE, WHITE);
    o = billboard(o, oilAt, .42f * f, .42f * f, 0, SPR_GLOW, RGBA(255, 150, 60, 105));
    for (int i = 0; i < 2; i++) o = billboard(o, fires[i], .5f * f, .5f * f, 0, SPR_GLOW, RGBA(255, 110, 40, 85));
    drawShopGlow();
    blendLight();
    drawBillboards(v, o);
    // moon beams: soft sheets from the window along the light
    v = o = sceGuGetMemory(NUM_WIN * 4 * 6 * sizeof(VtxTC));
    V3 fall = mul(moonDir, -1);
    for (int i = 0; i < NUM_WIN; i++) {
        V3 n = v3(wins[i].nx, 0, wins[i].nz), a = v3(n.z * WIN_W / 2, 0, -n.x * WIN_W / 2), c = add(v3(wins[i].x, 0, wins[i].z), mul(n, .1f));
        if (dot(n, fall) < .1f || !ballVisible(add(c, v3(0, 1, 0)), 2.5f, 20)) continue;
        for (int k = 0; k < 4; k++) {
            V3 t = add(c, v3(0, WIN_Y1 - .1f - k * .33f, 0)), e = add(t, mul(fall, t.y / -fall.y * .97f));
            float close = clampf((len(sub(add(mul(t, .5f), mul(e, .5f)), camPos)) - .5f) * .8f, 0, 1);
            unsigned int col = fade(RGBA(130, 165, 215, 46), close);
            VtxTC q[4]; V3 w[4] = { sub(t, a), add(t, a), add(e, a), sub(e, a) };
            for (int j = 0; j < 4; j++) q[j] = (VtxTC){ (SPR_SHAFT.x + .5f + (j == 1 || j == 2 ? 63 : 0)) / 256, (SPR_SHAFT.y + .5f + (j > 1 ? 63 : 0)) / 256, col, w[j].x, w[j].y, w[j].z };
            *o++ = q[0]; *o++ = q[1]; *o++ = q[2]; *o++ = q[0]; *o++ = q[2]; *o++ = q[3];
        }
    }
    drawBillboards(v, o);
    blendNormal();
}

// ============ start and update ============
void openDoor(int i)
{
    doorOpen[i] = 1; doorFall[i] = 1;
    if (roomOpen[doors[i].roomA] || roomOpen[doors[i].roomB]) roomOpen[doors[i].roomA] = roomOpen[doors[i].roomB] = 1;
    markCells();
    for (int k = 0; k < 14; k++) particle(P_SMOKE, v3(doors[i].x + rndIn(-.6f, .6f), rndIn(.1f, 2), doors[i].z + rndIn(-.6f, .6f)), v3(rndIn(-.8f, .8f), rndIn(0, .5f), rndIn(-.8f, .8f)), rndIn(.6f, 1.4f), .35f, RGBA(110, 98, 84, 90));
}

void resetWorld(void)
{
    memset(doorOpen, 0, sizeof(doorOpen)); memset(doorFall, 0, sizeof(doorFall)); memset(roomOpen, 0, sizeof(roomOpen));
    memset(boardFly, 0, sizeof(boardFly)); memset(parts, 0, sizeof(parts)); memset(marks, 0, sizeof(marks));
    roomOpen[0] = 1; powerOn = 0; powerFlicker = 0; muzzleLight = 0; blast.power = 0; nextMark = numFixed = 0;
    for (int i = 0; i < NUM_WIN; i++) boards[i] = BOARDS;
    numBlocks = 0;
    wallLine(1, 0, 0, 15); wallLine(1, 17, 0, 15); wallLine(0, 0, 0, 17); wallLine(0, 15, 0, 17);
    wallLine(1, 9, 0, 15); wallLine(0, 8, 0, 17);
    for (int i = 0; i < NUM_SOLID; i++) addBlock(solids[i].x - solids[i].w, solids[i].z - solids[i].d, solids[i].x + solids[i].w, solids[i].z + solids[i].d, .85f, -1);
    for (int i = 0; i < 3; i++) {
        float w = machs[i].nx ? .37f : .5f, d = machs[i].nx ? .5f : .37f;
        addBlock(machs[i].x - w, machs[i].z - d, machs[i].x + w, machs[i].z + d, 2, -1);
        w = crateSpots[i].turn ? .32f : .6f; d = crateSpots[i].turn ? .6f : .32f;
        addBlock(crateSpots[i].x - w, crateSpots[i].z - d, crateSpots[i].x + w, crateSpots[i].z + d, .7f, -1);
    }
    addBlock(bench.x - .83f, bench.z - .38f, bench.x + .83f, bench.z + .38f, 1.4f, -1);
    markCells();
    for (int i = 0; i < NUM_WALLGUN; i++) fixedMark(wallGuns[i].x + wallGuns[i].nx * WALL_T, 1.55f, wallGuns[i].z + wallGuns[i].nz * WALL_T, wallGuns[i].nx, 0, wallGuns[i].nz, 1.25f, wallGuns[i].c, 0);
    fixedMark(.12f, 1.75f, 2.2f, 1, 0, 0, 1.3f, DEC_TEXT_BOARDS, .04f);
    fixedMark(6.0f, 1.7f, 7.88f, 0, 0, -1, .95f, DEC_TALLY, -.03f);
    fixedMark(16.88f, 1.6f, 6.4f, -1, 0, 0, 1.0f, DEC_TEXT_HEAR, .05f);
    fixedMark(12.2f, 1.7f, 8.12f, 0, 0, 1, 1.3f, DEC_TEXT_GEN, -.04f);
    fixedMark(12.7f, 1.35f, 8.12f, 0, 0, 1, .7f, DEC_ARROW, 0);
    fixedMark(5.6f, 1.6f, 8.12f, 0, 0, 1, .9f, DEC_TEXT_DARK, .06f);
    fixedMark(3.4f, 0, 3.2f, 0, 1, 0, 1.3f, DEC_POOL, 1);     fixedMark(6.4f, 0, 5.2f, 0, 1, 0, .9f, DEC_SPLAT2, 2);
    fixedMark(12.4f, 0, 3.4f, 0, 1, 0, 1.2f, DEC_SPLAT1, .5f); fixedMark(4.2f, 0, 12.2f, 0, 1, 0, 1.4f, DEC_POOL, 2.5f);
    fixedMark(12.8f, 0, 12.4f, 0, 1, 0, 1.1f, DEC_SPLAT3, 0);  fixedMark(8.88f, 1.2f, 2.9f, -1, 0, 0, .9f, DEC_SPLAT1, 1.2f);
    fixedMark(1.2f, 1.2f, 14.88f, 0, 0, -1, 1.0f, DEC_SPLAT3, .3f);
    sceKernelDcacheWritebackAll();
}

void updateWorld(float dt)
{
    worldTime += dt;
    if (powerFlicker > 0) powerFlicker -= dt;
    muzzleLight -= dt * 14; if (muzzleLight < 0) muzzleLight = 0;
    blast.power -= dt * 3; if (blast.power < 0) blast.power = 0;
    for (int i = 0; i < NUM_DOOR; i++) if (doorFall[i] > 0) doorFall[i] -= dt * 1.3f;
    for (int i = 0; i < NUM_WIN; i++) for (int k = 0; k < BOARDS; k++) if (boardFly[i][k] > 0) {
        if (k < boards[i]) { boardFly[i][k] -= dt * 3.2f; if (boardFly[i][k] < 0) boardFly[i][k] = 0; }     // back in its place
        else { boardFly[i][k] += dt * 1.8f; if (boardFly[i][k] > 1.05f) boardFly[i][k] = 0; }               // on the floor: gone
    }
    if (rnd() < dt * 9) {       // dust in the moonlight
        V3 p = add(me.p, v3(rndIn(-3, 3), rndIn(.4f, 2.4f), rndIn(-3, 3)));
        particle(P_DUST, p, v3(rndIn(-.08f, .08f), rndIn(-.05f, .03f), rndIn(-.08f, .08f)), rndIn(3, 6), rndIn(.006f, .013f), fade(lightColor(p), .55f));
    }
    if (rnd() < dt * 5) particle(P_SPARK, v3(16.25f, .8f, rnd() < .5f ? 8.75f : 1.25f), v3(rndIn(-.8f, 0), rndIn(1, 2.2f), rndIn(-.3f, .3f)), rndIn(.3f, .8f), .012f, RGB(255, 150, 60));
    updateParticles(dt);
}
