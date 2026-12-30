// ============================================================
//  SHOP - doors, wall guns, the crate, tonics, the upgrade
//  machine, the generator, boards to repair and power-ups
// ============================================================
#include "game.h"

char  prompt[64], prompt2[64], msgA[48], msgB[64];
float instaT, doubleT, msgT, benchT;
int   crateAt, dropsThisRound;

static struct { int state, gun, show, uses; float t, lid; } crate;      // 0 closed, 1 changing guns, 2 take it, 3 closing, 4 going away
static float repairT, genT;
static int   repairPoints;
static Slot  inBench;
static int   benchFull;
typedef struct { int on, kind; V3 p; float t; } Drop;
static Drop drops[4];

static const char *const tonicNames[3] = { "IRON BLOOD", "QUICK HANDS", "SECOND WIND" };
static const char *const tonicHelp[3]  = { "You can take much more damage", "Reload almost twice as fast", "Get up again after you fall" };
static const int tonicPrice[3] = { 2500, 3000, 1500 };

void message(const char *a, const char *b, float t)
{
    snprintf(msgA, sizeof(msgA), "%s", a); snprintf(msgB, sizeof(msgB), "%s", b); msgT = t;
}
void resetShop(void)
{
    memset(&crate, 0, sizeof(crate)); memset(drops, 0, sizeof(drops));
    crateAt = 0; dropsThisRound = 0; repairT = genT = 0; repairPoints = 0; benchFull = 0; benchT = 0;
    instaT = doubleT = msgT = 0; prompt[0] = prompt2[0] = 0;
}
static int pay(int n)
{
    if (me.points < n) { playSound(S_NOPE, .8f, 1); return 0; }
    me.points -= n; popPoints(-n);
    playSound(S_BUY, .8f, 1);
    return 1;
}
static int closeTo(float x, float z, float r) { return distXZ(me.p, v3(x, 0, z)) < r; }
static int looksAt(float x, float z)
{
    float dx = x - me.p.x, dz = z - me.p.z, l = sqrtf(dx * dx + dz * dz);
    return l < .4f || (dx * sinf(me.yaw) - dz * cosf(me.yaw)) / l > .35f;
}

// ---------- power-ups ----------
void dropPower(V3 p, int kind)
{
    for (int i = 0; i < 4; i++) if (!drops[i].on) {
        drops[i] = (Drop){ 1, kind, v3(p.x, .75f, p.z), 26 };
        playAt(S_DROP, p, .8f, 1);
        return;
    }
}
void maybeDrop(V3 p)
{
    static int last = -1;
    if (specialRound || dropsThisRound >= 4 || rnd() > .035f) return;
    int k;
    do k = rnd() * (NUM_DROPS - .01f); while (k == last);
    last = k; dropsThisRound++;
    dropPower(p, k);
}
static void takeDrop(int k)
{
    static const char *const n[NUM_DROPS] = { "FULL AMMO", "ONE SHOT", "DOUBLE PAY", "CLEAN SWEEP", "REBUILD" };
    static const char *const h[NUM_DROPS] = { "Every weapon is filled up", "Every hit kills", "All points count twice", "The dead lie down again", "All windows are boarded up" };
    message(n[k], h[k], 2.6f);
    playSound(S_TAKE, .9f, 1);
    switch (k) {
    case D_AMMO:    fullAmmo(); break;
    case D_ONESHOT: instaT = 30; break;
    case D_DOUBLE:  doubleT = 30; break;
    case D_BOMB:
        playSound(S_BOOM, .8f, .8f); blast.p = me.p; blast.power = 1.2f; blast.size = 12; me.shake = 1;
        for (int i = 0; i < MAX_Z; i++) hurtZombie(i, 1e9f, 0, zombies[i].p, v3(0, 1, 0), HOW_SWEEP);
        givePoints(400);
        break;
    case D_REBUILD:
        for (int w = 0; w < NUM_WIN; w++) while (boards[w] < BOARDS) boardFly[w][boards[w]++] = 1;
        playSound(S_HAMMER1, .8f, 1); playSound(S_HAMMER2, .7f, .9f);
        givePoints(200);
        break;
    }
}

// ---------- what is in front of the player ----------
static int randomGun(void)
{
    int g;
    do g = rnd() * (NUM_GUNS - .01f); while (!guns[g].inCrate || (g == G_ARC && rnd() < .5f) || (me.slots > 0 && me.gun[0].gun == g) || (me.slots > 1 && me.gun[1].gun == g));
    return g;
}
static void useThings(float dt, int held, int pressed)
{
    const char *key = scheme ? "[]" : "DOWN";
    prompt[0] = prompt2[0] = 0;
    if (!me.alive || me.downT > 0) return;
    // boards
    for (int w = 0; w < NUM_WIN; w++) {
        if (boards[w] >= BOARDS || !closeTo(wins[w].x + wins[w].nx * .4f, wins[w].z + wins[w].nz * .4f, 1.15f)) continue;
        int used = 0;
        for (int i = 0; i < MAX_Z; i++) if (zombies[i].state == Z_CLIMB && zombies[i].win == w) used = 1;
        if (used) continue;
        snprintf(prompt, sizeof(prompt), "Hold %s to put a board back", key);
        if (!held) { repairT = 0; return; }
        repairT += dt * 1.45f;
        if (repairT >= 1) {
            repairT = 0;
            boardFly[w][boards[w]++] = 1;
            playSound(rnd() < .5f ? S_HAMMER1 : S_HAMMER2, .8f, rndIn(.92f, 1.08f)); me.shake = .25f;
            if (repairPoints < 40 + roundNum * 20) { givePoints(10); repairPoints += 10; }
        }
        return;
    }
    repairT = 0;
    for (int i = 0; i < NUM_DOOR; i++) {
        if (doorOpen[i] || !closeTo(doors[i].x, doors[i].z, 1.35f) || !looksAt(doors[i].x, doors[i].z)) continue;
        snprintf(prompt, sizeof(prompt), "%s: clear the way", key); snprintf(prompt2, sizeof(prompt2), "%d", doors[i].price);
        if (pressed && pay(doors[i].price)) { openDoor(i); playSound(S_BREAK1, 1, .8f); playSound(S_DEBRIS, .9f, 1); me.shake = .6f; }
        return;
    }
    for (int i = 0; i < NUM_WALLGUN; i++) {
        float x = wallGuns[i].x + wallGuns[i].nx * .6f, z = wallGuns[i].z + wallGuns[i].nz * .6f;
        if (!closeTo(x, z, 1.0f) || !looksAt(wallGuns[i].x, wallGuns[i].z)) continue;
        int g = wallGuns[i].gun, have = -1;
        for (int k = 0; k < me.slots; k++) if (me.gun[k].gun == g) have = k;
        int price = have < 0 ? wallGuns[i].price : me.gun[have].up ? 2500 : wallGuns[i].price / 2;
        snprintf(prompt, sizeof(prompt), have < 0 ? "%s: take the %s" : "%s: ammo for the %s", key, guns[g].name); snprintf(prompt2, sizeof(prompt2), "%d", price);
        if (pressed && (have < 0 || me.gun[have].reserve < gunReserve(&me.gun[have])) && pay(price)) { if (have < 0) giveGun(g); else me.gun[have].reserve = gunReserve(&me.gun[have]); }
        return;
    }
    // the crate
    float cx = crateSpots[crateAt].x, cz = crateSpots[crateAt].z;
    if (closeTo(cx, cz, 1.35f) && looksAt(cx, cz)) {
        if (crate.state == 0) {
            snprintf(prompt, sizeof(prompt), "%s: open the supply crate", key); snprintf(prompt2, sizeof(prompt2), "950");
            if (pressed && pay(950)) { crate.state = 1; crate.t = 0; crate.uses++; crate.show = randomGun(); playSound(S_BOX, .8f, 1); }
        } else if (crate.state == 2) {
            snprintf(prompt, sizeof(prompt), "%s: take the %s", key, guns[crate.gun].name);
            if (pressed) { giveGun(crate.gun); crate.state = 3; crate.t = 0; }
        }
        return;
    }
    for (int i = 0; i < 3; i++) {
        if (!closeTo(machs[i].x, machs[i].z, 1.3f) || !looksAt(machs[i].x, machs[i].z)) continue;
        if (!powerOn) { snprintf(prompt, sizeof(prompt), "%s: needs power", tonicNames[i]); return; }
        if (me.tonic[i]) return;
        if (i == 2 && me.reviveBought >= 3) { snprintf(prompt, sizeof(prompt), "%s: empty", tonicNames[i]); return; }
        snprintf(prompt, sizeof(prompt), "%s: drink %s", key, tonicNames[i]); snprintf(prompt2, sizeof(prompt2), "%d", tonicPrice[i]);
        if (pressed && me.drinkT <= 0 && me.reloadT <= 0 && pay(tonicPrice[i])) {
            me.tonic[i] = 1; me.drink = i; me.drinkT = 1.6f; playSound(S_TONIC, .8f, 1);
            if (i == 0) { me.maxHp = 250; me.hp = 250; }
            if (i == 2) me.reviveBought++;
            message(tonicNames[i], tonicHelp[i], 3);
        }
        return;
    }
    if (closeTo(bench.x, bench.z, 1.4f) && looksAt(bench.x, bench.z)) {
        if (!powerOn) { snprintf(prompt, sizeof(prompt), "OVERCHARGER: needs power"); return; }
        if (benchFull == 2) {
            snprintf(prompt, sizeof(prompt), "%s: take %s", key, guns[inBench.gun].better);
            if (pressed) {
                benchFull = 0;
                int i = me.slots < 2 ? me.slots++ : me.cur;
                me.gun[i] = inBench; me.next = i == me.cur ? -1 : i; me.swap = i == me.cur ? .5f : 1; me.reloadT = 0;
                message(guns[inBench.gun].better, "Overcharged", 2.5f);
            }
        } else if (benchFull == 0 && !me.gun[me.cur].up && me.swap <= 0) {
            snprintf(prompt, sizeof(prompt), "%s: overcharge the %s", key, guns[me.gun[me.cur].gun].name); snprintf(prompt2, sizeof(prompt2), "5000");
            if (pressed && me.slots > 1 && pay(5000)) {
                inBench = me.gun[me.cur]; inBench.up = 1; inBench.mag = gunMag(&inBench); inBench.reserve = gunReserve(&inBench);
                if (me.cur == 0) me.gun[0] = me.gun[1];
                me.cur = 0; me.slots = 1; me.swap = .5f; me.next = -1; me.reloadT = 0;
                benchFull = 1; benchT = 0; playSound(S_ARC, .7f, .6f);
            } else if (pressed && me.slots < 2) message("YOU NEED A SECOND GUN", "Never stand here with empty hands", 2.5f);
        }
        return;
    }
    if (!powerOn && closeTo(genAt.x, genAt.z, 1.5f) && looksAt(genAt.x, genAt.z)) {
        snprintf(prompt, sizeof(prompt), "Hold %s to start the generator", key);
        if (held) {
            genT += dt * .7f;
            if (genT > 1) { powerOn = 1; powerFlicker = 2.2f; playSound(S_POWER, 1, 1); message("THE POWER IS ON", "Tonics and the overcharger work now", 3.5f); me.shake = .5f; }
        } else genT = 0;
    }
}

void updateShop(float dt, int held, int pressed)
{
    useThings(dt, held, pressed);
    if (instaT > 0) instaT -= dt;
    if (doubleT > 0) doubleT -= dt;
    if (msgT > 0) msgT -= dt;
    static int shownRound;
    if (shownRound != roundNum) { shownRound = roundNum; repairPoints = 0; }
    for (int i = 0; i < 4; i++) if (drops[i].on) {
        drops[i].t -= dt;
        if (distXZ(drops[i].p, me.p) < .8f && me.alive) { drops[i].on = 0; takeDrop(drops[i].kind); }
        else if (drops[i].t < 0) drops[i].on = 0;
    }
    crate.t += dt;
    float open = crate.state == 1 || crate.state == 2 || crate.state == 4;
    crate.lid += (open - crate.lid) * fminf(1, dt * 6);
    switch (crate.state) {
    case 1:
        if ((int)(crate.t * crate.t * -.9f + crate.t * 11) != (int)((crate.t - dt) * (crate.t - dt) * -.9f + (crate.t - dt) * 11)) crate.show = randomGun();
        if (crate.t > 4) {
            crate.t = 0;
            if (crate.uses > 3 && rnd() < .3f) { crate.state = 4; me.points += 950; popPoints(950); playSound(S_SCREAM1, .9f, .7f); message("THE CRATE MOVES ON", "Your points are back. Find it again", 3); }
            else { crate.state = 2; crate.gun = crate.show; }
        }
        break;
    case 2: if (crate.t > 9) { crate.state = 3; crate.t = 0; } break;
    case 3: if (crate.t > 1.2f) crate.state = 0; break;
    case 4: if (crate.t > 3) {
            crate.state = 0; crate.uses = 0; int n = crateAt;
            while (n == crateAt) n = rnd() * 2.99f;
            crateAt = n;
        }
        break;
    }
    if (benchFull == 1) { benchT += dt; if (rnd() < dt * 14) particle(P_SPARK, v3(bench.x + rndIn(-.6f, .6f), 1.35f, bench.z), v3(rndIn(-1.5f, 1.5f), rndIn(.5f, 2), rndIn(0, 2)), .5f, .02f, RGB(120, 200, 255)); if (benchT > 3.2f) { benchFull = 2; playSound(S_TAKE, .8f, 1.2f); } }
}

// ---------- drawing ----------
static void turned(V3 p, float yaw, V3 *r, V3 *f) { *f = v3(sinf(yaw), 0, cosf(yaw)); *r = v3(cosf(yaw), 0, -sinf(yaw)); }

void drawShop(void)
{
    static const V3 up = { 0, 1, 0 };
    V3 r, f;
    clampTexture(0);
    sceGuEnable(GU_FRAGMENT_2X);
    for (int i = 0; i < 3; i++) {
        V3 p = v3(machs[i].x, 0, machs[i].z);
        if (!ballVisible(add(p, v3(0, 1, 0)), 1.2f, 25) || !seesBall(add(p, v3(0, 1, 0)), 1.2f)) continue;
        useTexture(T_MACH0 + i);
        setLight(v3(p.x + machs[i].nx * .7f, 1.2f, p.z + machs[i].nz * .7f), powerOn && powerFlicker <= 0 ? 52 : 0, 0);
        turned(p, atan2f(machs[i].nx, machs[i].nz), &r, &f);
        modelMatrix(r, up, f, p); drawMesh(M_MACHINE);
    }
    V3 p = v3(bench.x, 0, bench.z);
    if (ballVisible(add(p, v3(0, 1, 0)), 1.2f, 25) && seesBall(add(p, v3(0, 1, 0)), 1.2f)) {
        useTexture(T_BENCH);
        setLight(v3(p.x, 1.2f, p.z + .8f), powerOn ? 26 : 4, 1);
        turned(p, atan2f(bench.nx, bench.nz), &r, &f);
        modelMatrix(r, up, f, p); drawMesh(M_BENCH);
        if (benchFull == 2) { setLight(v3(p.x, 1.2f, p.z + .8f), 60, 1); lightTint(1, 1, 1); modelMatrix(v3(0, 0, 1), up, v3(-1, 0, 0), v3(p.x, 1.12f + .02f * sinf(worldTime * 3), p.z + .2f)); drawGunModel(inBench.gun, 1, 15); }
    }
    // the crate
    const float H = CRATE_H * .6f, D = CRATE_D / 2;
    float yaw = crateSpots[crateAt].turn == 90 ? -PI / 2 : crateSpots[crateAt].z < 4 ? 0 : 0;
    p = v3(crateSpots[crateAt].x, 0, crateSpots[crateAt].z);
    if (crate.state == 4) p.y = crate.t * crate.t * .35f;
    if (ballVisible(add(p, v3(0, .6f, 0)), 1.4f, 25) && seesBall(add(p, v3(0, .6f, 0)), 1.4f)) {
        turned(p, yaw + (crate.state == 4 ? sinf(crate.t * 30) * .05f : 0), &r, &f);
        useTexture(T_CRATE);
        setLight(add(p, add(mul(f, .7f), v3(0, 1, 0))), 6 + crate.lid * 25, 0);
        modelMatrix(r, up, f, p); drawMesh(M_CRATE_BODY);
        float a = -crate.lid * 1.75f, c = cosf(a), s = sinf(a);
        // turn the lid around the edge at the back
        V3 u2 = add(mul(up, c), mul(f, s)), f2 = sub(mul(f, c), mul(up, s)), hinge = add(p, add(mul(up, H), mul(f, -D)));
        V3 o = sub(hinge, add(mul(u2, H), mul(f2, -D)));
        modelMatrix(r, u2, f2, o); drawMesh(M_CRATE_LID);
        if (crate.state == 1 || crate.state == 2) {
            float rise = crate.state == 1 ? smooth(crate.t / 3) : 1 - clampf((crate.t - 5) / 4, 0, 1);
            int g = crate.state == 1 ? crate.show : crate.gun;
            setLight(add(p, v3(0, 1.2f, 0)), 75, 1);
            V3 q = add(p, v3(0, .45f + rise * .65f, 0));
            modelMatrix(mul(f, 1), up, mul(r, -1), q); drawGunModel(g, 0, 15);
        }
    }
    sceGuDisable(GU_LIGHTING); sceGuDisable(GU_FRAGMENT_2X);
    drawBombs();
}

static void icon3D(V3 p, float size, float turn, Cell c, unsigned int color)
{
    VtxTC *v = sceGuGetMemory(6 * sizeof(VtxTC));
    V3 r = v3(cosf(turn) * size, 0, sinf(turn) * size), u = v3(0, size, 0);
    float u0 = c.x / 256.0f, v0 = c.y / 128.0f, u1 = (c.x + c.w) / 256.0f, v1 = (c.y + c.h) / 128.0f;
    V3 a = add(sub(p, r), u), b = add(add(p, r), u), q = sub(add(p, r), u), d = sub(sub(p, r), u);
    v[0] = (VtxTC){ u0, v0, color, a.x, a.y, a.z }; v[1] = (VtxTC){ u1, v0, color, b.x, b.y, b.z }; v[2] = (VtxTC){ u1, v1, color, q.x, q.y, q.z };
    v[3] = v[0]; v[4] = v[2]; v[5] = (VtxTC){ u0, v1, color, d.x, d.y, d.z };
    useTexture(T_ICONS);
    sceGumDrawArray(GU_TRIANGLES, FMT_TC, 6, 0, v);
}
static const Cell *dropIcon(int k) { static const Cell *const c[NUM_DROPS] = { &ICO_AMMO, &ICO_ONESHOT, &ICO_DOUBLE, &ICO_BOMB, &ICO_HAMMER }; return c[k]; }

void drawShopGlow(void)
{
    VtxTC *v = sceGuGetMemory(24 * 6 * sizeof(VtxTC)), *o = v;
    static const unsigned int col[3] = { RGBA(255, 60, 40, 80), RGBA(70, 140, 255, 80), RGBA(80, 255, 110, 80) };
    if (powerOn && powerFlicker <= 0) {
        for (int i = 0; i < 3; i++) o = billboard(o, v3(machs[i].x + machs[i].nx * .5f, 1.55f, machs[i].z + machs[i].nz * .5f), .8f, .7f, 0, SPR_GLOW, col[i]);
        for (int k = -1; k < 2; k += 2) o = billboard(o, v3(bench.x + k * .5f, 1.5f, bench.z), .3f, .3f, 0, SPR_GLOW, RGBA(90, 180, 255, 120 + (int)(60 * sinf(worldTime * 9 + k))));
    }
    if (benchFull) o = billboard(o, v3(bench.x, 1.25f, bench.z + .1f), .6f, .5f, worldTime, SPR_GLOW, benchFull == 1 ? RGBA(130, 200, 255, 200) : RGBA(190, 120, 255, 130));
    V3 c = v3(crateSpots[crateAt].x, .5f, crateSpots[crateAt].z);
    if (crate.lid > .05f) {
        o = billboard(o, add(c, v3(0, .3f, 0)), .9f, .8f, 0, SPR_GLOW, RGBA(255, 205, 110, (int)(150 * crate.lid)));
        o = billboard(o, c, .55f, .35f, 0, SPR_GLOW, RGBA(255, 235, 170, (int)(200 * crate.lid)));
    } else o = billboard(o, add(c, v3(0, .1f, 0)), .7f, .45f, 0, SPR_GLOW, RGBA(255, 190, 90, 34));
    for (int i = 0; i < 4; i++) if (drops[i].on && (drops[i].t > 7 || fmodf(drops[i].t, .4f) < .28f)) {
        o = billboard(o, drops[i].p, .5f, .5f, worldTime, SPR_GLOW, RGBA(255, 190, 70, 170));
        o = billboard(o, drops[i].p, .42f, .42f, -worldTime * .7f, SPR_FLASH1, RGBA(255, 200, 90, 90));
    }
    blendLight();
    drawBillboards(v, o);
    blendNormal();
    for (int i = 0; i < 4; i++) if (drops[i].on && (drops[i].t > 7 || fmodf(drops[i].t, .4f) < .28f)) {
        V3 p = drops[i].p; p.y += sinf(worldTime * 2.5f) * .06f;
        float turn = atan2f(camR.z, camR.x) + sinf(worldTime * 1.8f) * .7f;
        icon3D(sub(p, mul(camF, -.012f)), .2f, turn, *dropIcon(drops[i].kind), RGB(90, 50, 10));
        icon3D(p, .2f, turn, *dropIcon(drops[i].kind), RGB(255, 226, 140));
    }
}
