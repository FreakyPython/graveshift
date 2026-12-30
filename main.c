// ============================================================
//  GRAVE SHIFT - a first person zombie game for the PSP
//
//  main.c    starts everything, the rounds, the menus, saving
//  gfx.c     the graphics chip: pictures, camera, text, glow
//  world.c   the building, its light, marks and particles
//  zombie.c  the zombies
//  player.c  you: walking, shooting, the gun in your hands
//  shop.c    everything you can buy or pick up
//  hud.c     points, ammo and menu screens
//  sound.c   mixes the sounds
//  assets.bin + assets.h   all pictures, models and sounds
// ============================================================
#include "game.h"

PSP_MODULE_INFO("GraveShift", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU);
PSP_MAIN_THREAD_STACK_SIZE_KB(128);
PSP_HEAP_SIZE_KB(512);          // we need almost no extra memory

int screen = SC_TITLE, menuPos, roundNum, roundState, toSpawn, bestRound, bestPoints, bestKills, specialRound;
float roundT, overT;
static int brightness = 3;
static float spawnT, titleT;
static int   backTo;            // where the options and help screens return to

// ---------- saving ----------
static struct { int magic, round, points, kills, scheme, assist, invert, sens, glow, music, sound, green, bright; } save;
#define SAVE_MAGIC 0x47525632
static void saveGame(void)
{
    save.magic = SAVE_MAGIC; save.round = bestRound; save.points = bestPoints; save.kills = bestKills;
    save.scheme = scheme; save.assist = aimAssist; save.invert = invert; save.sens = sensitivity;
    save.glow = glowOn; save.music = volMusic; save.sound = volSound; save.green = bloodGreen; save.bright = brightness;
    FILE *f = fopen("graveshift.sav", "wb");
    if (f) { fwrite(&save, sizeof(save), 1, f); fclose(f); }
}
static void loadGame(void)
{
    FILE *f = fopen("graveshift.sav", "rb");
    int got = f ? fread(&save, 1, sizeof(save), f) : 0;
    if (f) fclose(f);
    if (got != sizeof(save) || save.magic != SAVE_MAGIC) return;
    bestRound = save.round; bestPoints = save.points; bestKills = save.kills;
    scheme = save.scheme & 1; aimAssist = save.assist & 1; invert = save.invert & 1; glowOn = save.glow & 1; bloodGreen = save.green & 1;
    sensitivity = clampf(save.sens, 1, 10); volMusic = clampf(save.music, 0, 10); brightness = clampf(save.bright, 1, 5); volSound = clampf(save.sound, 0, 10);
}

// ---------- options ----------
const char *const optionNames[NUM_OPTIONS] = { "Controls", "Aim help", "Look up / down", "Look speed", "Brightness", "Glow", "Atmosphere volume", "Sound volume", "Blood" };
const char *optionValue(int i)
{
    static char s[16];
    switch (i) {
    case 0: return scheme ? "B: stick looks" : "A: stick walks";
    case 1: return aimAssist ? "ON" : "OFF";
    case 2: return invert ? "INVERTED" : "NORMAL";
    case 5: return glowOn ? "ON" : "OFF";
    case 8: return bloodGreen ? "GREEN" : "RED";
    }
    snprintf(s, sizeof(s), "%d", i == 3 ? sensitivity : i == 4 ? brightness : i == 6 ? volMusic : volSound);
    return s;
}
static void changeOption(int i, int d)
{
    switch (i) {
    case 0: scheme ^= 1; break;
    case 1: aimAssist ^= 1; break;
    case 2: invert ^= 1; break;
    case 3: sensitivity = clampf(sensitivity + d, 1, 10); break;
    case 4: brightness = clampf(brightness + d, 1, 5); break;
    case 5: glowOn ^= 1; break;
    case 6: volMusic = clampf(volMusic + d, 0, 10); break;
    case 7: volSound = clampf(volSound + d, 0, 10); break;
    case 8: bloodGreen ^= 1; break;
    }
    playSound(S_DRY, .6f, 1.4f);
}

// ---------- rounds ----------
static float zombieHealth(void)
{
    float hp = 150;
    for (int r = 2; r <= roundNum; r++) hp = r < 10 ? hp + 100 : hp * 1.1f;
    return hp;
}
static void nextRound(void)
{
    static const signed char counts[10] = { 6, 8, 13, 18, 14, 24, 27, 28, 28, 18 };
    roundNum++;
    specialRound = roundNum % 5 == 0;
    toSpawn = roundNum <= 10 ? counts[roundNum - 1] : specialRound ? 18 + roundNum / 2 : 26 + roundNum;
    roundState = 1; roundT = 0; spawnT = roundNum == 1 ? 1 : 2.5f; dropsThisRound = 0;
    if (roundNum > 1 && me.grenades < 4) me.grenades = me.grenades + 2 > 4 ? 4 : me.grenades + 2;
    playSound(S_ROUND, .9f, 1);
}
static void updateRound(float dt)
{
    roundT += dt;
    if (roundState == 0) { if (roundT > 7) nextRound(); return; }
    spawnT -= dt;
    int most = 6 + roundNum * 2;
    if (most > 16) most = 16;
    if (toSpawn > 0 && spawnT <= 0 && zAlive < most) {
        float fast = clampf((roundNum - 3) * .16f, 0, 1);
        spawnZombie(specialRound, specialRound ? zombieHealth() * .7f : zombieHealth(), specialRound || rnd() < fast);
        toSpawn--;
        spawnT = clampf(3.2f * powf(.90f, roundNum), .45f, 3) * rndIn(.7f, 1.3f);
    }
    if (toSpawn == 0 && zAlive == 0) {
        if (specialRound) dropPower(v3(clampf(me.p.x + sinf(me.yaw) * 1.2f, .8f, 16.2f), 0, clampf(me.p.z - cosf(me.yaw) * 1.2f, .8f, 14.2f)), D_AMMO);
        roundState = 0; roundT = 0;
        playSound(S_ROUNDEND, .8f, 1);
    }
}

static void newGame(void)
{
    stopSounds();
    resetWorld(); resetZombies(); resetShop(); resetPlayer();
    roundNum = 0; roundState = 0; roundT = 5; overT = 0; specialRound = 0; toSpawn = 0; torchOn = 1;
    screen = SC_GAME;
}
static void toTitle(void)       // the menu: the building, with zombies walking around
{
    stopSounds();
    resetWorld(); resetZombies(); resetShop(); resetPlayer();
    me.alive = 0; me.hp = me.maxHp;
    roundNum = 3; boards[0] = 2; boards[1] = 0; boards[2] = 3;
    static const float at[4][3] = { { 4.2f, 2.2f, 1.2f }, { 6.6f, 3.4f, -1 }, { 2.4f, 4.4f, 1.8f }, { 6.3f, -1.2f, 0 } };
    for (int i = 0; i < 4; i++) {
        spawnZombie(0, 1e6f, 0);
        Zombie *z = &zombies[i];
        z->p = v3(at[i][0], 0, at[i][1]); z->yaw = at[i][2]; z->outfit = i % 3; z->speed = .5f; z->state = Z_CHASE; z->anim = i & 1 ? AN_WALK_B : AN_WALK_A;
        if (i == 3) { z->state = Z_TEAR; z->win = 0; boards[0] = 3; }
    }
    screen = SC_TITLE; menuPos = 0; titleT = 0;
}

// ---------- drawing one picture ----------
static void placeCamera(void)
{
    if (screen == SC_TITLE || (backTo == SC_TITLE && (screen == SC_OPTIONS || screen == SC_HELP))) {
        float a = titleT * .13f;
        setCamera(v3(7.9f, 1.55f, 6.3f), -.72f + sinf(a) * .20f, -.05f + sinf(a * 1.7f) * .02f, 0, 58);
        torchOn = .75f + .1f * sinf(titleT * 3) * sinf(titleT * 11);
    } else {
        float sh = me.shake * me.shake * .012f, b = me.bobPower;
        V3 eye = v3(me.p.x, me.eye + sinf(me.bob * 2) * .018f * b, me.p.z);
        eye = add(eye, mul(v3(cosf(me.yaw), 0, sinf(me.yaw)), sinf(me.bob) * .014f * b));
        setCamera(eye, me.yaw + sinf(worldTime * 71) * sh + me.kickSide * .0012f, me.pitch + sinf(worldTime * 83) * sh + me.kick * .004f,
                  sinf(worldTime * 59) * sh + (me.alive ? 0 : (1.62f - me.eye) * .35f), lerp(62, 48, smooth(me.aim)) + me.sprint * 4);
        torchOn = 1;
    }
}
static void drawScene(void)
{
    drawWorld();
    clampTexture(0);
    drawShop();
    drawZombies();
    drawSeeThrough();
    if (screen == SC_GAME || screen == SC_PAUSE || screen == SC_OVER || (backTo == SC_PAUSE && (screen == SC_OPTIONS || screen == SC_HELP))) if (me.alive || screen == SC_OVER) drawGunInHand();
    begin2D();
    if (brightness > 1) {       // screen = screen + screen x gray
        int k = (brightness - 1) * 38;
        sceGuBlendFunc(GU_ADD, GU_DST_COLOR, GU_FIX, 0, 0xFFFFFF);
        box(0, 0, 480, 272, RGB(k, k, k), RGB(k, k, k));
        blendNormal();
    }
    drawGlow(170, .55f);
}

static void beginMenu(int s) { menuPos = 0; screen = s; playSound(S_DRY, .6f, 1.2f); }

// ---------- menus ----------
static volatile int running = 1;
static void updateMenus(unsigned int pressed)
{
    int count = screen == SC_TITLE || screen == SC_PAUSE ? 4 : screen == SC_OPTIONS ? NUM_OPTIONS : 0;
    if (count) {
        if (pressed & PSP_CTRL_DOWN) { menuPos = (menuPos + 1) % count; playSound(S_DRY, .4f, 1.6f); }
        if (pressed & PSP_CTRL_UP)   { menuPos = (menuPos + count - 1) % count; playSound(S_DRY, .4f, 1.6f); }
    }
    int ok = pressed & PSP_CTRL_CROSS, back = pressed & PSP_CTRL_CIRCLE;
    switch (screen) {
    case SC_TITLE:
        if (pressed & PSP_CTRL_START) { newGame(); break; }
        if (!ok) break;
        backTo = SC_TITLE;
        if (menuPos == 0) newGame(); else if (menuPos == 1) beginMenu(SC_OPTIONS); else if (menuPos == 2) beginMenu(SC_HELP); else running = 0;
        break;
    case SC_PAUSE:
        backTo = SC_PAUSE;
        if (back || (pressed & PSP_CTRL_START)) { screen = SC_GAME; break; }
        if (!ok) break;
        if (menuPos == 0) screen = SC_GAME; else if (menuPos == 1) beginMenu(SC_OPTIONS); else if (menuPos == 2) beginMenu(SC_HELP); else { me.hp = 0; me.alive = 0; screen = SC_GAME; }
        break;
    case SC_OPTIONS:
        if (pressed & (PSP_CTRL_LEFT | PSP_CTRL_RIGHT | PSP_CTRL_CROSS)) changeOption(menuPos, pressed & PSP_CTRL_LEFT ? -1 : 1);
        if (back) { saveGame(); beginMenu(backTo); menuPos = 1; }
        break;
    case SC_HELP: if (back || ok) { beginMenu(backTo); menuPos = 2; } break;
    case SC_OVER:
        if (overT < 3.5f) break;
        if (ok || (pressed & PSP_CTRL_START)) newGame(); else if (back) toTitle();
        break;
    }
}

// ---------- the HOME button ----------
static int exitCallback(int a, int b, void *c) { running = 0; return 0; }
static int callbackThread(SceSize args, void *argp)
{
    int id = sceKernelCreateCallback("Exit Callback", exitCallback, NULL);
    sceKernelRegisterExitCallback(id);
    sceKernelSleepThreadCB();
    return 0;
}

static void stepGame(float dt, const SceCtrlData *pad, unsigned int pressed)
{
    unsigned int use = scheme ? PSP_CTRL_SQUARE : PSP_CTRL_DOWN;
    updatePlayer(dt, pad, pressed);
    updateShop(dt, pad->Buttons & use, pressed & use);
    updateRound(dt);
    updateZombies(dt);
    updateBombs(dt);
    updateWorld(dt);
    updateHUD(dt);
    static float beat;
    if (me.alive && me.hp < me.maxHp * .45f) { beat -= dt; if (beat <= 0) { beat = .85f; playSound(S_HEART, .9f, 1); } } else beat = 0;
    if (!me.alive) {
        if (overT == 0) {
            playSound(S_GAMEOVER, .9f, 1);
            if (roundNum > bestRound || (roundNum == bestRound && me.points > bestPoints)) { me.best = roundNum > bestRound; bestRound = roundNum; bestPoints = me.points; bestKills = me.kills; }
            saveGame();
            screen = SC_OVER;
        }
        overT += dt;
    }
}

int main(void)
{
    __asm__ volatile ("ctc1 %0, $31" : : "r" (0x01000000));     // carry on after a math mistake (see sound.c)
    SceCtrlData pad;
    unsigned int old = 0xFFFFFFFF;
    int id = sceKernelCreateThread("callbacks", callbackThread, 0x11, 0xFA0, 0, 0);
    if (id >= 0) sceKernelStartThread(id, 0, 0);
    scePowerSetClockFrequency(333, 333, 166);                   // full speed on a real PSP
    setupGraphics();
    sceKernelDcacheWritebackAll();
    sceCtrlSetSamplingCycle(0);
    sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);
    loadGame();
    setupSound();
    toTitle();
#ifdef AUTOTEST
    #include "autotest.h"
#endif

    unsigned int last = sceDisplayGetVcount();
    while (running) {
        sceCtrlPeekBufferPositive(&pad, 1);
        unsigned int b = pad.Buttons;
        if (screen != SC_GAME) {        // in menus the stick works like the D-pad
            if (pad.Ly < 50)  b |= PSP_CTRL_UP;
            if (pad.Ly > 205) b |= PSP_CTRL_DOWN;
            if (pad.Lx < 50)  b |= PSP_CTRL_LEFT;
            if (pad.Lx > 205) b |= PSP_CTRL_RIGHT;
        }
        unsigned int pressed = b & ~old;
        old = b;
        // Time since the last picture. Slow pictures give bigger steps, so the game never runs in slow motion.
        unsigned int now = sceDisplayGetVcount();
        float dt = clampf((now - last) / 60.0f, 1 / 60.0f, 1 / 12.0f);
        last = now;

        if (screen == SC_GAME) {
            if (pressed & PSP_CTRL_START) { beginMenu(SC_PAUSE); }
            else stepGame(dt, &pad, pressed);
        } else {
            updateMenus(pressed);
            if (screen == SC_OVER) { if (overT < 20) stepGame(dt, &pad, 0); }
            else if (screen == SC_TITLE || (backTo == SC_TITLE && screen != SC_GAME)) { titleT += dt; updateZombies(dt); updateWorld(dt); boards[0] = 3; }
        }
        hearFrom(v3(me.p.x, 1.6f, me.p.z), v3(cosf(me.yaw), 0, sinf(me.yaw)));
        loopSound(0, S_AMBIENT, .55f); loopSound(1, S_WIND, .30f);
        loopSound(2, S_HUM, powerOn ? .30f / (1 + distXZ(me.p, genAt) * .5f) : 0);

        beginFrame();
        placeCamera();
        drawScene();
        switch (screen) {
        case SC_TITLE:   drawTitle(); break;
        case SC_OPTIONS: drawOptions(); break;
        case SC_HELP:    drawHelpScreen(); break;
        case SC_GAME:    drawHUD(); break;
        case SC_PAUSE:   drawHUD(); drawPause(); break;
        case SC_OVER:    drawHUD(); drawGameOver(); break;
        }
        endFrame();
    }
    pspAudioEnd();
    sceGuTerm();
    sceKernelExitGame();
    return 0;
}
