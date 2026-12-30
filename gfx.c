// ============================================================
//  GFX - talks to the graphics chip: pictures, camera, text, glow
// ============================================================
#include "game.h"

static unsigned int __attribute__((aligned(64))) list[300000];  // drawing commands and moving corners
static void *texAt[NUM_TEX];                    // where each picture is now
static unsigned int vramUsed, drawnAt, smallAt[2];
int glowOn = 1, statTris;
#define SMALL_W 120
#define SMALL_H 68
#define SMALL_BUF 128

V3 camPos, camR, camU, camF;
float camTanX, camTanY;

float rnd(void)
{
    static unsigned int s = 12345;
    s = s * 1664525u + 1013904223u;
    return (s >> 8) * (1.0f / 16777216.0f);
}

// ---------- pictures ----------
static int pictureBytes(const TexInfo *t)
{
    int n = 0;
    for (int l = 0; l < t->levels; l++) {
        int w = t->w >> l, h = t->h >> l;
        n += (w < 16 ? 16 : w) * h * (t->full ? 4 : 1);
    }
    return n;
}

// Video memory is the fastest place for a picture. It is small, so only the
// pictures that cover the most of the screen go there.
static void moveToVram(int t)
{
    const TexInfo *i = &texInfo[t];
    unsigned int n = i->w == 512 && i->h == 512 ? 512 * 448 : pictureBytes(i);
    n = (n + 63) & ~63u;
    if (vramUsed + n > sceGeEdramGetSize()) return;
    unsigned char *to = (unsigned char *)sceGeEdramGetAddr() + vramUsed;
    memcpy(to, assets + i->at[0], n);
    texAt[t] = to;
    vramUsed += n;
}

void useTexture(int t)
{
    const TexInfo *i = &texInfo[t];
    sceGuEnable(GU_TEXTURE_2D);
    if (!i->full) {
        sceGuClutMode(GU_PSM_8888, 0, 0xFF, 0);
        sceGuClutLoad(32, assets + i->pal);
    }
    sceGuTexMode(i->full ? GU_PSM_8888 : GU_PSM_T8, i->levels - 1, 0, GU_TRUE);
    for (int l = 0; l < i->levels; l++) {
        int w = i->w >> l;
        sceGuTexImage(l, w, i->h >> l, w < 16 ? 16 : w, (char *)texAt[t] + (i->at[l] - i->at[0]));
    }
    sceGuTexFunc(GU_TFX_MODULATE, GU_TCC_RGBA);
    sceGuTexFilter(i->levels > 1 ? GU_LINEAR_MIPMAP_NEAREST : GU_LINEAR, GU_LINEAR);
    sceGuTexScale(1, 1);
    sceGuTexFlush();
}
void clampTexture(int on) { int m = on ? GU_CLAMP : GU_REPEAT; sceGuTexWrap(m, m); }

void blendNormal(void)   { sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, GU_ONE_MINUS_SRC_ALPHA, 0, 0); }
void blendLight(void)    { sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, GU_FIX, 0, 0xFFFFFFFF); }
// screen = screen x picture x 2: gray leaves the screen as it is
void blendMultiply(void) { sceGuBlendFunc(GU_ADD, GU_DST_COLOR, GU_SRC_COLOR, 0, 0); }

void setupGraphics(void)
{
    void *frame0 = guGetStaticVramBuffer(BUFFER_W, SCREEN_H, GU_PSM_8888);
    void *frame1 = guGetStaticVramBuffer(BUFFER_W, SCREEN_H, GU_PSM_8888);
    void *depth  = guGetStaticVramBuffer(BUFFER_W, SCREEN_H, GU_PSM_4444);
    vramUsed = BUFFER_W * SCREEN_H * (4 + 4 + 2);
    drawnAt = (unsigned int)frame0;
    for (int i = 0; i < 2; i++) { smallAt[i] = vramUsed; vramUsed += SMALL_BUF * 72 * 4; }
    for (int i = 0; i < NUM_TEX; i++) texAt[i] = assets + texInfo[i].at[0];
    static const short first[] = { T_LM_OFF, T_LM_ON, T_TORCH, T_SPRITES, T_W_TRIM, T_FONTS };
    for (unsigned int i = 0; i < sizeof(first) / sizeof(first[0]); i++) moveToVram(first[i]);

    sceGuInit();
    sceGuStart(GU_DIRECT, list);
    sceGuDrawBuffer(GU_PSM_8888, frame0, BUFFER_W);
    sceGuDispBuffer(SCREEN_W, SCREEN_H, frame1, BUFFER_W);
    sceGuDepthBuffer(depth, BUFFER_W);
    sceGuOffset(2048 - SCREEN_W / 2, 2048 - SCREEN_H / 2);
    sceGuViewport(2048, 2048, SCREEN_W, SCREEN_H);
    sceGuDepthRange(65535, 0);
    sceGuScissor(0, 0, SCREEN_W, SCREEN_H);
    sceGuEnable(GU_SCISSOR_TEST);
    sceGuDepthFunc(GU_GEQUAL);
    sceGuEnable(GU_DEPTH_TEST);
    sceGuDisable(GU_CULL_FACE);
    sceGuShadeModel(GU_SMOOTH);
    sceGuEnable(GU_CLIP_PLANES);
    sceGuDisable(GU_BLEND);
    sceGuDisable(GU_ALPHA_TEST);
    sceGuAlphaFunc(GU_GREATER, 0, 0xFF);
    sceGuTexWrap(GU_REPEAT, GU_REPEAT);
    sceGuTexOffset(0, 0);
    sceGuFinish();
    sceGuSync(GU_SYNC_FINISH, GU_SYNC_WHAT_DONE);
    sceDisplayWaitVblankStart();
    sceGuDisplay(GU_TRUE);
}

void beginFrame(void)
{
    statTris = 0;
    sceGuStart(GU_DIRECT, list);
    sceGuClearColor(0xFF000000);
    sceGuClearDepth(0);
    sceGuDepthMask(GU_FALSE);
    sceGuClear(GU_COLOR_BUFFER_BIT | GU_DEPTH_BUFFER_BIT);
}
void endFrame(void)
{
    sceGuFinish();
    sceGuSync(GU_SYNC_FINISH, GU_SYNC_WHAT_DONE);
    sceDisplayWaitVblankStart();
    drawnAt = (unsigned int)sceGuSwapBuffers();
}

// ---------- camera ----------
void setCamera(V3 eye, float yaw, float pitch, float roll, float fov)
{
    camPos = eye;
    camF = v3(sinf(yaw) * cosf(pitch), sinf(pitch), -cosf(yaw) * cosf(pitch));
    camR = v3(cosf(yaw), 0, sinf(yaw));
    camU = cross(camR, camF);
    if (roll != 0) {
        V3 r = add(mul(camR, cosf(roll)), mul(camU, sinf(roll)));
        camR = r; camU = cross(camR, camF);
    }
    camTanY = tanf(fov * PI / 360);
    camTanX = camTanY * 16 / 9;
    sceGumMatrixMode(GU_PROJECTION);
    sceGumLoadIdentity();
    sceGumPerspective(fov, 16.0f / 9.0f, .1f, 70.0f);
    ScePspFMatrix4 m = {
        { camR.x, camU.x, -camF.x, 0 }, { camR.y, camU.y, -camF.y, 0 }, { camR.z, camU.z, -camF.z, 0 },
        { -dot(camR, eye), -dot(camU, eye), dot(camF, eye), 1 } };
    sceGumMatrixMode(GU_VIEW);
    sceGumLoadMatrix(&m);
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
}

// 0 = not in view, 1 = in view, 2 = in view and very close
int ballVisible(V3 c, float r, float far)
{
    V3 d = sub(c, camPos);
    float z = dot(d, camF), x = fabsf(dot(d, camR)), y = fabsf(dot(d, camU));
    if (z < -r || z > far + r) return 0;
    if (x - z * camTanX > r * sqrtf(1 + camTanX * camTanX)) return 0;
    if (y - z * camTanY > r * sqrtf(1 + camTanY * camTanY)) return 0;
    return z - r < .5f || (x + r) > (z - r) * camTanX * 6 ? 2 : 1;
}

// ---------- models ----------
void modelMatrix(V3 r, V3 u, V3 f, V3 p)
{
    ScePspFMatrix4 m = { { r.x * 4, r.y * 4, r.z * 4, 0 }, { u.x * 4, u.y * 4, u.z * 4, 0 }, { f.x * 4, f.y * 4, f.z * 4, 0 }, { p.x, p.y, p.z, 1 } };
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadMatrix(&m);
}
void drawMesh(int m)
{
    const MeshInfo *i = &meshInfo[m];
    if (i->ni == 0) return;
    sceGuTexScale(.5f, .5f);
    sceGumDrawArray(GU_TRIANGLES, FMT_M | GU_INDEX_16BIT, i->ni, assets + i->i, assets + i->v);
    statTris += i->ni / 3;
}

// ---------- 2D ----------
void begin2D(void)
{
    sceGuDisable(GU_DEPTH_TEST);
    sceGuDisable(GU_LIGHTING);
    sceGuDisable(GU_FOG);
    sceGuDisable(GU_FRAGMENT_2X);
    sceGuDepthMask(GU_TRUE);
    sceGuEnable(GU_BLEND);
    sceGuEnable(GU_ALPHA_TEST);
    clampTexture(1);
    blendNormal();
}
void begin3D(void)
{
    sceGuEnable(GU_DEPTH_TEST);
    sceGuDepthMask(GU_FALSE);
    sceGuDisable(GU_BLEND);
    sceGuDisable(GU_ALPHA_TEST);
    clampTexture(0);
}
float textWidth(const Font *f, float scale, const char *s)
{
    float w = 0;
    for (; *s; s++) if (*s >= 32 && *s < 127) w += f->g[*s - 32].step;
    return w * scale;
}
static void letters(const Font *f, float x, float y, float scale, unsigned int c, const char *s)
{
    int n = strlen(s), k = 0;
    if (!n) return;
    Vtx2 *v = sceGuGetMemory(n * 2 * sizeof(Vtx2));
    for (; *s; s++) {
        if (*s < 32 || *s >= 127) continue;
        const Glyph *g = &f->g[*s - 32];
        if (g->w) {
            float x0 = x + g->ox * scale, y0 = y + g->oy * scale;
            v[k++] = (Vtx2){ g->x, g->y, c, x0 + .5f, y0 + .5f, 0, 0 };
            v[k++] = (Vtx2){ g->x + g->w, g->y + g->h, c, x0 + g->w * scale + .5f, y0 + g->h * scale + .5f, 0, 0 };
        }
        x += g->step * scale;
    }
    if (k) sceGuDrawArray(GU_SPRITES, FMT_2, k, 0, v);
}
// y is the top of the line
void text(const Font *f, float x, float y, float scale, unsigned int c, int flags, const char *s)
{
    if (flags & TXT_CENTER) x -= textWidth(f, scale, s) / 2;
    if (flags & TXT_RIGHT)  x -= textWidth(f, scale, s);
    useTexture(T_FONTS);
    if (!(flags & TXT_NOSHADOW)) letters(f, x + 1, y + 1, scale, (c >> 24) * 3 / 4 << 24, s);
    letters(f, x, y, scale, c, s);
}
void box(float x, float y, float w, float h, unsigned int top, unsigned int bottom)
{
    Vtx2 *v = sceGuGetMemory(4 * sizeof(Vtx2));
    v[0] = (Vtx2){ 0, 0, top, x, y, 0, 0 };        v[1] = (Vtx2){ 0, 0, top, x + w, y, 0, 0 };
    v[2] = (Vtx2){ 0, 0, bottom, x, y + h, 0, 0 }; v[3] = (Vtx2){ 0, 0, bottom, x + w, y + h, 0, 0 };
    sceGuDisable(GU_TEXTURE_2D);
    sceGuDrawArray(GU_TRIANGLE_STRIP, FMT_2, 4, 0, v);
}
void picture(int tex, Cell c, float x, float y, float w, float h, unsigned int color)
{
    useTexture(tex);
    Vtx2 *v = sceGuGetMemory(2 * sizeof(Vtx2));
    v[0] = (Vtx2){ c.x, c.y, color, x, y, 0, 0 };
    v[1] = (Vtx2){ c.x + c.w, c.y + c.h, color, x + w, y + h, 0, 0 };
    sceGuDrawArray(GU_SPRITES, FMT_2, 2, 0, v);
}

// ---------- flat pictures in the 3D world ----------
static VtxTC *quad(VtxTC *v, V3 a, V3 b, V3 c, V3 d, Cell k, unsigned int color)
{
    float u0 = (k.x + .5f) / 256, v0 = (k.y + .5f) / 256, u1 = (k.x + k.w - .5f) / 256, v1 = (k.y + k.h - .5f) / 256;
    VtxTC q[4] = { { u0, v0, color, a.x, a.y, a.z }, { u1, v0, color, b.x, b.y, b.z }, { u1, v1, color, c.x, c.y, c.z }, { u0, v1, color, d.x, d.y, d.z } };
    v[0] = q[0]; v[1] = q[1]; v[2] = q[2]; v[3] = q[0]; v[4] = q[2]; v[5] = q[3];
    return v + 6;
}
VtxTC *billboard(VtxTC *v, V3 p, float w, float h, float turn, Cell c, unsigned int color)
{
    float s = sinf(turn), k = cosf(turn);
    V3 r = add(mul(camR, k), mul(camU, s)), u = sub(mul(camU, k), mul(camR, s));
    r = mul(r, w); u = mul(u, h);
    return quad(v, add(sub(p, r), u), add(add(p, r), u), sub(add(p, r), u), sub(sub(p, r), u), c, color);
}
VtxTC *beam(VtxTC *v, V3 a, V3 b, float w, Cell c, unsigned int color)
{
    V3 s = mul(norm(cross(sub(b, a), sub(camPos, a))), w);
    return quad(v, add(a, s), add(b, s), sub(b, s), sub(a, s), c, color);
}
void drawBillboards(VtxTC *first, VtxTC *end)
{
    if (end == first) return;
    useTexture(T_SPRITES);
    sceGumDrawArray(GU_TRIANGLES, FMT_TC, end - first, 0, first);
    statTris += (end - first) / 3;
}

// ---------- glow: bright things shine over their edges ----------
// 1. Copy the finished picture to a small one.  2. Keep only the bright parts.
// 3. Blur it.  4. Add it on top of the big picture.
static void drawTo(unsigned int where, int bufW, int w, int h)
{
    sceGuDrawBufferList(GU_PSM_8888, (void *)where, bufW);
    sceGuScissor(0, 0, w, h);
}
static void copyPicture(unsigned int from, int bufW, int texW, int texH, float w, float h, float toW, float toH, float ox, float oy, unsigned int color)
{
    typedef struct { float u, v; unsigned int color; float x, y, z; } FV;
    sceGuEnable(GU_TEXTURE_2D);
    sceGuTexMode(GU_PSM_8888, 0, 0, GU_FALSE);
    sceGuTexImage(0, texW, texH, bufW, (char *)sceGeEdramGetAddr() + from);
    sceGuTexFunc(GU_TFX_MODULATE, GU_TCC_RGB);
    sceGuTexFilter(GU_LINEAR, GU_LINEAR);
    sceGuTexFlush();
    int strips = (int)(w / 40 + .5f);           // narrow strips are read much faster
    FV *v = sceGuGetMemory(strips * 2 * sizeof(FV));
    for (int i = 0; i < strips; i++) {
        float a = i / (float)strips, b = (i + 1) / (float)strips;
        v[i * 2]     = (FV){ a * w + ox, oy, color, a * toW, 0, 0 };
        v[i * 2 + 1] = (FV){ b * w + ox, h + oy, color, b * toW, toH, 0 };
    }
    sceGuDrawArray(GU_SPRITES, GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, strips * 2, 0, v);
}
void drawGlow(int limit, float power)
{
    if (!glowOn) return;
    sceGuDisable(GU_ALPHA_TEST);
    clampTexture(1);
    drawTo(smallAt[0], SMALL_BUF, SMALL_W, SMALL_H);
    sceGuDisable(GU_BLEND);
    copyPicture(drawnAt, BUFFER_W, 512, 512, SCREEN_W, SCREEN_H, SMALL_W, SMALL_H, 0, 0, WHITE);
    sceGuEnable(GU_BLEND);
    sceGuBlendFunc(GU_REVERSE_SUBTRACT, GU_FIX, GU_FIX, 0xFFFFFF, 0xFFFFFF);
    box(0, 0, SMALL_W, SMALL_H, RGB(limit, limit, limit), RGB(limit, limit, limit));
    for (int pass = 0; pass < 2; pass++) {
        float d = pass ? 3.0f : 1.4f;
        drawTo(smallAt[1 - pass], SMALL_BUF, SMALL_W, SMALL_H);
        for (int k = 0; k < 4; k++) {
            sceGuBlendFunc(GU_ADD, GU_FIX, GU_FIX, 0x404040, k ? 0xFFFFFF : 0);
            copyPicture(smallAt[pass], SMALL_BUF, 128, 128, SMALL_W, SMALL_H, SMALL_W, SMALL_H, k & 1 ? d : -d, k & 2 ? d : -d, WHITE);
        }
    }
    drawTo(drawnAt, BUFFER_W, SCREEN_W, SCREEN_H);
    int p = power * 255;
    sceGuBlendFunc(GU_ADD, GU_FIX, GU_FIX, RGB(p, p, p) & 0xFFFFFF, 0xFFFFFF);
    copyPicture(smallAt[0], SMALL_BUF, 128, 128, SMALL_W, SMALL_H, SCREEN_W, SCREEN_H, 0, 0, WHITE);
    sceGuEnable(GU_ALPHA_TEST);
    blendNormal();
}
