// ============================================================
//  HUD - everything flat on the screen: points, ammo, menus
// ============================================================
#include "game.h"

#define BLOOD RGB(170, 18, 14)
#define BONE  RGB(232, 222, 196)
#define DIM   RGB(150, 144, 130)

typedef struct { int n; float t, x; } Pop;
static Pop pops[8];
void popPoints(int n) { static int k; pops[k] = (Pop){ n, 1, rndIn(-14, 14) }; k = (k + 1) % 8; }
void updateHUD(float dt)
{
    for (int i = 0; i < 8; i++) if (pops[i].t > 0) pops[i].t -= dt * 1.3f;
    int d = me.points - me.shownPoints;
    if (d) { int s = d / 6; me.shownPoints += s ? s : d > 0 ? 1 : -1; }
}

static void edges(unsigned int c, float size)       // dark or red borders
{
    unsigned int o = c & 0xFFFFFF;
    box(0, 0, 480, size, c, o); box(0, 272 - size, 480, size, o, c);
    for (int s = 0; s < 2; s++) {
        Vtx2 *v = sceGuGetMemory(4 * sizeof(Vtx2)); short a = s ? 480 : 0, b = s ? 480 - size * 1.3f : size * 1.3f;
        v[0] = (Vtx2){ 0, 0, c, a, 0, 0, 0 }; v[1] = (Vtx2){ 0, 0, o, b, 0, 0, 0 }; v[2] = (Vtx2){ 0, 0, c, a, 272, 0, 0 }; v[3] = (Vtx2){ 0, 0, o, b, 272, 0, 0 };
        sceGuDisable(GU_TEXTURE_2D);
        sceGuDrawArray(GU_TRIANGLE_STRIP, FMT_2, 4, 0, v);
    }
}
static void tally(float x, float y, int n, unsigned int c)      // round 1-10 as scratches of blood
{
    for (int i = 0; i < n; i++) {
        int g = i / 5, k = i % 5;
        Vtx2 *v = sceGuGetMemory(4 * sizeof(Vtx2));
        float a = x + g * 46 + k * 9, w = 4;
        unsigned int c2 = fade(c, .75f);
        if (k < 4) { v[0] = (Vtx2){ 0, 0, c, a + (i * 7 % 3), y, 0, 0 }; v[1] = (Vtx2){ 0, 0, c, a + w + (i * 7 % 3), y + 2, 0, 0 }; v[2] = (Vtx2){ 0, 0, c2, a, y + 34, 0, 0 }; v[3] = (Vtx2){ 0, 0, c2, a + w - 2, y + 37, 0, 0 }; }
        else { a = x + g * 46; v[0] = (Vtx2){ 0, 0, c, a - 6, y + 26, 0, 0 }; v[1] = (Vtx2){ 0, 0, c, a - 5, y + 30, 0, 0 }; v[2] = (Vtx2){ 0, 0, c, a + 38, y + 6, 0, 0 }; v[3] = (Vtx2){ 0, 0, c, a + 37, y + 10, 0, 0 }; }
        sceGuDisable(GU_TEXTURE_2D);
        sceGuDrawArray(GU_TRIANGLE_STRIP, FMT_2, 4, 0, v);
    }
}

void drawHUD(void)
{
    char s[64];
    float hurt = me.alive ? clampf(1 - me.hp / me.maxHp, 0, 1) : 1;
    edges(RGBA(0, 0, 0, 120), 60);
    if (hurt > .02f) {
        float beat = .85f + .15f * sinf(worldTime * 7);
        edges(RGBA(120, 0, 0, (int)(190 * hurt * beat)), 80);
        unsigned int c = RGBA(150, 20, 14, (int)(230 * clampf(hurt * 1.4f - .3f, 0, 1)));
        picture(T_SPRITES, SPR_BLOOD1, -34, -40, 150, 130, c); picture(T_SPRITES, SPR_BLOOD2, 372, -30, 150, 120, c);
        picture(T_SPRITES, SPR_BLOOD2, -46, 170, 160, 140, c); picture(T_SPRITES, SPR_BLOOD1, 356, 160, 170, 150, c);
    }
    if (me.safeT > 0) edges(RGBA(60, 220, 90, (int)(70 * fminf(1, me.safeT))), 70);
    if (me.dirHurtT > 0) {      // where did it come from
        float a = me.dirHurt, x = 240 + sinf(a) * 86, y = 136 - cosf(a) * 86;
        picture(T_SPRITES, SPR_GLOW, x - 30, y - 30, 60, 60, RGBA(255, 20, 10, (int)(230 * me.dirHurtT)));
    }
    if (!me.alive) return;
    // crosshair
    const Slot *g = &me.gun[me.cur];
    if (me.aim < .6f && me.knifeT <= 0 && me.sprint < .4f) {
        float gap = 4 + guns[g->gun].spread * 260 * (1 + me.bobPower * .8f) + me.kick * 3;
        unsigned int c = RGBA(236, 232, 220, (int)(190 * (1 - me.aim * 1.6f)));
        if (me.aim < .6f) { box(240 - gap - 6, 135, 6, 2, c, c); box(240 + gap, 135, 6, 2, c, c); box(239, 136 - gap - 6, 2, 6, c, c); box(239, 136 + gap, 2, 6, c, c); }
    }
    if (me.hitT > 0) { float z = me.killT > 0 ? 30 : 24; picture(T_ICONS, ICO_HIT, 240 - z / 2, 136 - z / 2, z, z, fade(me.killT > 0 ? (me.headHit ? RGB(255, 190, 60) : RGB(255, 60, 40)) : WHITE, me.hitT * 8)); }
    // round
    unsigned int rc = BLOOD;
    if (roundState == 0) rc = fade(sinf(roundT * 8) > 0 ? RGB(240, 225, 210) : BLOOD, 1);
    if (roundNum <= 10) tally(18, 222, roundNum, rc);
    else { snprintf(s, sizeof(s), "%d", roundNum); text(&FONT_BIG, 14, 216, 1.15f, rc, 0, s); }
    // tonics
    static const Cell *const tc[3] = { &ICO_HEART, &ICO_RELOAD, &ICO_REVIVE }; static const unsigned int tcol[3] = { RGB(214, 50, 38), RGB(80, 140, 230), RGB(70, 190, 90) };
    for (int i = 0, x = 14; i < 3; i++) if (me.tonic[i]) { box(x, 190, 24, 24, RGBA(0, 0, 0, 150), RGBA(0, 0, 0, 150)); picture(T_ICONS, *tc[i], x + 2, 192, 20, 20, tcol[i]); x += 28; }
    // points
    snprintf(s, sizeof(s), "%d", me.shownPoints);
    text(&FONT_BIG, 464, 164, .72f, RGB(240, 206, 110), TXT_RIGHT, s);
    for (int i = 0; i < 8; i++) if (pops[i].t > 0) {
        float k = 1 - pops[i].t;
        snprintf(s, sizeof(s), pops[i].n > 0 ? "+%d" : "%d", pops[i].n);
        text(&FONT_TEXT, 398 - k * 46, 178 + pops[i].x * (.4f + k * 1.6f), .85f, fade(pops[i].n > 0 ? RGB(250, 224, 130) : RGB(230, 70, 50), pops[i].t * 2), TXT_RIGHT, s);
    }
    // ammo
    snprintf(s, sizeof(s), "%d", g->mag);
    float w = textWidth(&FONT_TEXT, .95f, "/ 000") + 6;
    int low = g->mag * 4 <= gunMag(g);
    text(&FONT_BIG, 464 - w, 208, .95f, low ? RGB(236, 74, 50) : BONE, TXT_RIGHT, s);
    snprintf(s, sizeof(s), "/ %d", g->reserve);
    text(&FONT_TEXT, 466 - w, 222, .95f, g->reserve ? DIM : RGB(236, 74, 50), 0, s);
    text(&FONT_TYPE, 464, 249, .60f, g->up ? RGB(200, 150, 255) : DIM, TXT_RIGHT, g->up ? guns[g->gun].better : guns[g->gun].name);
    for (int i = 0; i < me.grenades; i++) picture(T_ICONS, ICO_GRENADE, 449 - i * 13, 197, 16, 16, BONE);
    // power-ups
    int n = (instaT > 0) + (doubleT > 0), x = 240 - n * 17;
    for (int k = 0; k < 2; k++) { float t = k ? doubleT : instaT; if (t > 0) { if (t > 6 || fmodf(t, .5f) < .32f) { picture(T_SPRITES, SPR_GLOW, x - 6, 222, 44, 44, RGBA(255, 170, 50, 110)); picture(T_ICONS, k ? ICO_DOUBLE : ICO_ONESHOT, x + 2, 230, 28, 28, RGB(255, 222, 130)); } x += 34; } }
    // what you can do here
    if (prompt[0]) {
        float pw = textWidth(&FONT_TEXT, .9f, prompt), qw = prompt2[0] ? textWidth(&FONT_TEXT, .9f, prompt2) + 14 : 0, px = 240 - (pw + qw) / 2;
        box(px - 10, 182, pw + qw + 20, 24, RGBA(0, 0, 0, 130), RGBA(0, 0, 0, 130));
        text(&FONT_TEXT, px, 183, .9f, BONE, 0, prompt);
        if (prompt2[0]) text(&FONT_TEXT, px + pw + 14, 183, .9f, atoi(prompt2) <= me.points ? RGB(240, 206, 110) : RGB(230, 70, 50), 0, prompt2);
    }
    if (g->mag == 0 && g->reserve == 0) text(&FONT_TYPE, 240, 156, .7f, RGB(236, 74, 50), TXT_CENTER, "NO AMMO");
    else if (low && me.reloadT <= 0 && g->reserve && gunMag(g) > 2) text(&FONT_TYPE, 240, 156, .6f, fade(BONE, .6f + .4f * sinf(worldTime * 8)), TXT_CENTER, "RELOAD");
    // big words
    if (msgT > 0) {
        float a = fminf(1, msgT * 2);
        text(&FONT_TYPE, 240, 48, 1.25f, fade(RGB(244, 226, 170), a), TXT_CENTER, msgA);
        text(&FONT_TEXT, 240, 78, .85f, fade(BONE, a * .9f), TXT_CENTER, msgB);
    } else if (roundState == 1 && roundT < 4.5f) {
        float a = fminf(1, roundT) * fminf(1, (4.5f - roundT)); char q[24];
        snprintf(q, sizeof(q), "ROUND %d", roundNum);
        text(&FONT_TYPE, 240, 62, 1.8f, fade(RGB(196, 24, 18), a), TXT_CENTER, q);
        if (specialRound) text(&FONT_TEXT, 240, 104, .9f, fade(RGB(180, 220, 80), a), TXT_CENTER, "Hazmat crew. Don't breathe their gas");
        else if (roundNum == 1) text(&FONT_TEXT, 240, 104, .9f, fade(BONE, a), TXT_CENTER, "Keep them outside");
    }
}

// ---------- menus ----------
static void shade(float a) { box(0, 0, 480, 272, fade(RGB(4, 5, 8), a), fade(RGB(10, 2, 2), a)); }
static void help(const char *s) { box(0, 246, 480, 26, RGBA(0, 0, 0, 0), RGBA(0, 0, 0, 200)); text(&FONT_TEXT, 240, 249, .78f, DIM, TXT_CENTER, s); }
static void line(float y, const char *s, int on)
{
    if (on) { box(120, y - 1, 240, 24, RGBA(130, 12, 8, 170), RGBA(70, 4, 4, 170)); box(120, y - 1, 3, 24, RGB(230, 60, 40), RGB(230, 60, 40)); }
    text(&FONT_TYPE, 240, y + 2, .82f, on ? WHITE : DIM, TXT_CENTER, s);
}
void drawTitle(void)
{
    static const char *const item[4] = { "START THE SHIFT", "OPTIONS", "HOW TO PLAY", "QUIT" };
    edges(RGBA(0, 0, 0, 230), 110);
    box(0, 0, 480, 130, RGBA(0, 0, 0, 170), RGBA(0, 0, 0, 0));
    Cell c = { 0, 0, 512, 128 };
    picture(T_LOGO, c, 40, 14 + sinf(worldTime * .9f) * 1.5f, 400, 100, WHITE);
    for (int i = 0; i < 4; i++) line(132 + i * 26, item[i], menuPos == i);
    char s[64];
    if (bestRound) { snprintf(s, sizeof(s), "Best: round %d   %d kills   %d points", bestRound, bestKills, bestPoints); help(s); }
    else help("Up / Down: choose     X: OK");
}
void drawOptions(void)
{
    shade(.55f);
    text(&FONT_TYPE, 240, 14, 1.2f, RGB(196, 24, 18), TXT_CENTER, "OPTIONS");
    for (int i = 0; i < NUM_OPTIONS; i++) {
        float y = 42 + i * 22.5f; int on = menuPos == i;
        if (on) box(60, y - 1, 360, 22, RGBA(130, 12, 8, 170), RGBA(70, 4, 4, 170));
        text(&FONT_TEXT, 74, y, .88f, on ? WHITE : DIM, 0, optionNames[i]);
        text(&FONT_TEXT, 406, y, .88f, on ? RGB(244, 214, 130) : DIM, TXT_RIGHT, optionValue(i));
    }
    help("Left / Right: change     O: back");
}
void drawHelpScreen(void)
{
    static const char *const a[2][10] = {
        { "Stick", "[] and O, /\\ and X", "R", "L", "D-pad left", "D-pad right", "D-pad up", "D-pad down", "SELECT", "START" },
        { "D-pad", "Stick", "R", "L", "[]", "O", "/\\", "[] near a thing", "X", "START" } };
    static const char *const b[10] = { "Walk (push forward: run)", "Look around", "Shoot", "Aim (snaps to a zombie)", "Reload", "Knife", "Change weapon", "Use, buy, repair windows", "Throw a grenade", "Pause" };
    shade(.62f);
    text(&FONT_TYPE, 240, 10, 1.1f, RGB(196, 24, 18), TXT_CENTER, "HOW TO PLAY");
    for (int i = 0; i < 10; i++) { text(&FONT_TEXT, 200, 38 + i * 16.5f, .78f, RGB(244, 214, 130), TXT_RIGHT, a[scheme][i]); text(&FONT_TEXT, 216, 38 + i * 16.5f, .78f, BONE, 0, b[i]); }
    text(&FONT_TEXT, 240, 208, .74f, DIM, TXT_CENTER, "Hits, kills and repairs give points. Buy guns from the wall and open doors.");
    text(&FONT_TEXT, 240, 223, .74f, DIM, TXT_CENTER, "Find the generator: it wakes up the tonics and the overcharger.");
    help(screen == SC_HELP ? "O: back" : "");
}
void drawPause(void)
{
    static const char *const item[4] = { "GO ON", "OPTIONS", "HOW TO PLAY", "END THE SHIFT" };
    shade(.6f);
    text(&FONT_TYPE, 240, 50, 1.5f, RGB(196, 24, 18), TXT_CENTER, "PAUSED");
    for (int i = 0; i < 4; i++) line(112 + i * 28, item[i], menuPos == i);
}
void drawGameOver(void)
{
    float a = clampf(overT - 1.6f, 0, 1); char s[64];
    shade(a * .72f);
    if (overT < 1.2f) return;
    a = clampf(overT - 1.2f, 0, 1);
    text(&FONT_TYPE, 240, 40, 1.9f, fade(RGB(196, 24, 18), a), TXT_CENTER, "YOUR SHIFT IS OVER");
    snprintf(s, sizeof(s), "You survived %d round%s", roundNum, roundNum == 1 ? "" : "s"); text(&FONT_TYPE, 240, 92, .9f, fade(BONE, a), TXT_CENTER, s);
    if (overT < 2.4f) return;
    static const char *const n[4] = { "Kills", "Headshots", "Points", "Best round" };
    int v[4] = { me.kills, me.heads, me.points, bestRound };
    for (int i = 0; i < 4; i++) {
        if (overT < 2.4f + i * .35f) break;
        text(&FONT_TEXT, 226, 128 + i * 21, .95f, DIM, TXT_RIGHT, n[i]);
        snprintf(s, sizeof(s), "%d", v[i]); text(&FONT_TEXT, 254, 128 + i * 21, .95f, i == 3 && me.best ? RGB(244, 206, 100) : WHITE, 0, s);
    }
    if (me.best && overT > 4) text(&FONT_TEXT, 330, 191, .95f, RGB(244, 206, 100), 0, "NEW!");
    if (overT > 3.5f) help("X: once more     O: main menu");
}
