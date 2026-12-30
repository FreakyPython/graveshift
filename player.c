// ============================================================
//  PLAYER - walking, looking, shooting and the gun in your hands
// ============================================================
#include "game.h"

Player me;
Bomb bombs[4];
int scheme, aimAssist = 1, invert, sensitivity = 5;

//  name, name after the upgrade, damage, seconds between shots, automatic, magazine, spare, pellets, spread, reload time, kick, sound, in the crate
const Gun guns[NUM_GUNS] = {
    { "M9 SIDEARM",   "THE UNDERTAKER", 40,  .16f, 0, 12, 60,  1, .012f, 1.5f, 1.0f, S_PISTOL,  0 },
    { "NO.4 RIFLE",   "LONG GOODBYE",   160, 1.0f, 0, 10, 60,  1, .004f, 2.4f, 2.4f, S_RIFLE,   0 },
    { "LEVER ACTION", "HIGH NOON",      190, .62f, 0, 8,  80,  1, .005f, 2.6f, 2.2f, S_RIFLE,   1 },
    { "DOUBLE BARREL","LAST RITES",     85,  .30f, 0, 2,  60,  8, .065f, 2.2f, 3.6f, S_SHOTGUN, 1 },
    { "STEN GUN",     "NIGHT NURSE",    62,  .105f, 1, 32, 192, 1, .024f, 2.0f, .75f, S_SMG,    1 },
    { "M4 CARBINE",   "MOURNING STAR",  90,  .085f, 1, 30, 210, 1, .016f, 1.9f, .8f, S_CARBINE, 1 },
    { "AUTO SHOTGUN", "GRAVEDIGGER",    70,  .26f, 1, 6,  54,  7, .060f, 2.7f, 3.0f, S_SHOTGUN, 1 },
    { "ARC CASTER",   "STORM FRONT",    1200, .75f, 0, 6, 36,  1, 0,     2.6f, 2.0f, S_ARC,     1 },
};
int gunMag(const Slot *s)     { int m = guns[s->gun].mag; return s->up ? m + (m + 1) / 2 : m; }
int gunReserve(const Slot *s) { int m = guns[s->gun].reserve; return s->up ? m + m / 2 : m; }

void resetPlayer(void)
{
    memset(&me, 0, sizeof(me));
    memset(bombs, 0, sizeof(bombs));
    me.p = v3(4.4f, 0, 4.6f); me.yaw = .2f;
    me.hp = me.maxHp = 100; me.alive = 1; me.eye = 1.62f;
    me.points = me.shownPoints = 500; me.grenades = 2; me.slots = 1; me.next = -1;
    me.gun[0] = (Slot){ G_PISTOL, 0, 12, 60 };
}
void givePoints(int n)
{
    if (doubleT > 0) n *= 2;
    me.points += n;
    popPoints(n);
}
void giveGun(int g)
{
    for (int i = 0; i < me.slots; i++) if (me.gun[i].gun == g) { me.gun[i].mag = gunMag(&me.gun[i]); me.gun[i].reserve = gunReserve(&me.gun[i]); return; }
    int i = me.slots < 2 ? me.slots++ : me.cur;
    me.gun[i] = (Slot){ g, 0, guns[g].mag, guns[g].reserve };
    if (i == me.cur) { me.swap = .5f; me.next = -1; } else { me.next = i; me.swap = 1; }
    me.reloadT = 0;
    playSound(S_SLIDE, .6f, 1);
}
void fullAmmo(void) { for (int i = 0; i < me.slots; i++) me.gun[i].reserve = gunReserve(&me.gun[i]); me.grenades = 4; }

void hurtPlayer(float dmg, V3 from)
{
    if (!me.alive || me.safeT > 0) return;
    me.hp -= dmg; me.hurtT = 0; me.shake = 1;
    V3 d = sub(from, me.p);
    me.dirHurt = angleDiff(atan2f(d.x, -d.z), me.yaw); me.dirHurtT = 1;
    playSound(rnd() < .5f ? S_HURT1 : S_HURT2, .8f, rndIn(.95f, 1.05f));
    if (me.hp > 0) return;
    if (me.tonic[2]) {          // Second Wind: get up again
        me.tonic[2] = 0; me.hp = me.maxHp; me.downT = 2.6f; me.safeT = 4.5f;
        message("SECOND WIND", "You get back up", 2.5f);
        playSound(S_TONIC, .8f, .8f);
        for (int i = 0; i < MAX_Z; i++) if (zombies[i].state == Z_CHASE || zombies[i].state == Z_ATTACK) if (distXZ(zombies[i].p, me.p) < 2.5f) hurtZombie(i, 1e9f, 0, zombies[i].p, v3(0, 0, 1), HOW_SWEEP);
        return;
    }
    me.hp = 0; me.alive = 0;
}

// ---------- shooting ----------
static void lightning(V3 a, V3 b)
{
    V3 last = a; int n = 6;
    for (int i = 1; i <= n; i++) {
        V3 p = add(a, mul(sub(b, a), i / (float)n));
        if (i < n) p = add(p, v3(rndIn(-.16f, .16f), rndIn(-.16f, .16f), rndIn(-.16f, .16f)));
        V3 v = sub(p, last);
        particle(P_SPARK, p, mul(v, 38), .16f, .07f, RGB(130, 205, 255));       // a long, thin spark
        particle(P_GLOW, p, v3(0, 0, 0), .22f, .16f, RGBA(90, 170, 255, 170));
        last = p;
    }
}
static V3 muzzleAt(void)
{
    int g = me.gun[me.cur].gun;
    V3 m = add(gunPlace[g].hip, gunPlace[g].muzzle);
    if (me.aim > .5f) m = v3(0, -.03f, m.z);
    return add(camPos, add(add(mul(camR, m.x), mul(camU, m.y)), mul(camF, -m.z)));
}
static void fire(void)
{
    Slot *s = &me.gun[me.cur];
    const Gun *g = &guns[s->gun];
    float dmg = g->dmg * (s->up ? 2.5f : 1), spread = g->spread * lerp(1, g->pellets > 1 ? .8f : .15f, me.aim) * (1 + me.bobPower * .8f);
    s->mag--; me.fireT = g->rate; me.flash = 1;
    me.kick += g->kick * (me.aim > .5f ? .7f : 1); me.kickSide += rndIn(-.5f, .5f) * g->kick;
    muzzleLight = 1; muzzleColor = s->gun == G_ARC ? v3(.35f, .7f, 1) : s->up ? v3(.75f, .5f, 1) : v3(1, .74f, .42f);
    playSound(g->sound, .85f, rndIn(.96f, 1.04f) * (s->up ? .88f : 1));
    V3 from = camPos, muzzle = muzzleAt();
    if (s->gun == G_ARC) {      // jumps from zombie to zombie
        int head; float d; V3 n;
        float far = hitWorld(from, camF, 25, &n);
        int hit = shootZombies(from, camF, far, &head, &d);
        if (hit < 0) {          // helps a little: the nearest one around the middle
            float best = .965f;
            for (int i = 0; i < MAX_Z; i++) if (zombies[i].state > Z_NONE && zombies[i].state < Z_DEAD) {
                V3 e = sub(add(zombies[i].p, v3(0, 1.1f, 0)), from); float l = len(e), q = dot(e, camF) / l;
                if (q > best && l < 14) { V3 nn; if (hitWorld(from, norm(e), l, &nn) > l - .3f) { best = q; hit = i; } }
            }
        }
        if (hit < 0) { lightning(muzzle, add(from, mul(camF, d))); return; }
        char used[MAX_Z] = { 0 };
        V3 at = muzzle;
        for (int k = 0; k < (s->up ? 12 : 7) && hit >= 0; k++) {
            V3 c = add(zombies[hit].p, v3(0, 1.1f, 0));
            lightning(at, c); used[hit] = 1; at = c;
            hurtZombie(hit, dmg, 0, c, camF, HOW_ARC);
            hit = -1; float near = 3.6f;
            for (int i = 0; i < MAX_Z; i++) if (!used[i] && zombies[i].state > Z_NONE && zombies[i].state < Z_DEAD) {
                float l = distXZ(zombies[i].p, at);
                if (l < near) { near = l; hit = i; }
            }
        }
        return;
    }
    for (int k = 0; k < g->pellets; k++) {
        float a = rnd() * 6.283f, r = sqrtf(rnd()) * spread;
        V3 d = norm(add(camF, add(mul(camR, cosf(a) * r), mul(camU, sinf(a) * r)))), n, o = from;
        float power = dmg, start = 0, wall = hitWorld(from, d, 40, &n);
        int through = g->pellets > 1 ? 2 : s->gun == G_PISTOL || s->gun == G_STEN ? 2 : 3;
        char used[MAX_Z] = { 0 };
        for (int j = 0; j < through; j++) {         // a bullet can go through more than one
            int head; float t;
            int hit = shootZombies(o, d, wall - start, &head, &t);
            if (hit < 0) break;
            V3 at = add(o, mul(d, t));
            float fall = g->pellets > 1 ? clampf(1.25f - (start + t) / 12, .25f, 1) : 1;
            if (!used[hit]) { used[hit] = 1; hurtZombie(hit, power * fall * (head ? (g->pellets > 1 ? 1.5f : 3) : 1), head, at, d, HOW_GUN); }
            power *= .6f; start += t + .45f; o = add(o, mul(d, t + .45f));
            if (start >= wall) break;
        }
        V3 at = add(from, mul(d, wall));
        if (wall < 39) {
            int in = roomAt(at) >= 0 || fabsf(n.y) > .5f;
            if (in) addDecal(at, n, rndIn(.07f, .11f), DEC_HOLE, rnd() * 6);
            for (int j = 0; j < (g->pellets > 1 ? 1 : 4); j++) particle(P_SPARK, at, add(mul(n, rndIn(1, 3)), v3(rndIn(-1, 1), rndIn(-.5f, 1.5f), rndIn(-1, 1))), .25f, .014f, RGB(255, 200, 120));
            particle(P_SMOKE, at, mul(n, .4f), .7f, .08f, RGBA(140, 130, 115, 130));
        }
        if (k < 3) particle(P_SPARK, add(muzzle, mul(d, fminf(wall * .5f, 3))), mul(d, 60), .05f, .012f, fade(RGB(255, 220, 150), .7f));
    }
    if (s->gun == G_ENFIELD || s->gun == G_LEVER) playSound(S_BOLT, .45f, s->gun == G_LEVER ? 1.25f : 1);
    V3 v = add(mul(camR, rndIn(1, 1.8f)), v3(0, rndIn(1, 2), 0));         // the empty case flies away
    particle(P_WOOD, add(muzzle, mul(camF, -.25f)), v, .8f, .012f, RGB(210, 160, 60));
}

static void startReload(void)
{
    Slot *s = &me.gun[me.cur];
    if (me.reloadT > 0 || me.swap > 0 || me.knifeT > 0 || me.drinkT > 0 || s->mag >= gunMag(s)) return;
    if (s->reserve <= 0) return;
    me.reloadLen = guns[s->gun].reload * (me.tonic[1] ? .55f : 1);
    me.reloadT = me.reloadLen; me.magOut = 0;
}

static void stab(void)
{
    me.knifeT = .5f; me.reloadT = 0; me.knifed = 0;
    playSound(S_SWING, .7f, rndIn(.95f, 1.08f));
}
static void stabHit(void)
{
    // the nearest zombie in front
    int best = -1; float bd = 1.75f;
    for (int i = 0; i < MAX_Z; i++) {
        Zombie *z = &zombies[i];
        if (z->state == Z_NONE || z->state == Z_DEAD) continue;
        V3 d = sub(z->p, me.p); d.y = 0; float l = len(d);
        if (l < bd && l > 0 && (d.x * sinf(me.yaw) - d.z * cosf(me.yaw)) / l > .6f) { bd = l; best = i; }
    }
    if (best < 0) return;
    V3 at = add(camPos, mul(camF, bd * .7f));
    playSound(S_STAB, .8f, 1);
    hurtZombie(best, 150, 0, at, camF, HOW_KNIFE);
    me.shake = .35f;
}

// ---------- grenades ----------
static void throwBomb(void)
{
    for (int i = 0; i < 4; i++) if (!bombs[i].on) {
        bombs[i] = (Bomb){ add(camPos, add(mul(camF, .35f), mul(camR, -.12f))), add(mul(camF, 9.5f), v3(0, 2.6f, 0)), 2.4f, 1 };
        me.grenades--;
        return;
    }
}
void updateBombs(float dt)
{
    for (int i = 0; i < 4; i++) {
        Bomb *b = &bombs[i];
        if (!b->on) continue;
        b->t -= dt; b->v.y -= 11 * dt;
        float l = len(b->v) * dt; V3 n;
        if (l > .0001f) {
            V3 d = norm(b->v);
            float t = hitWorld(b->p, d, l + .06f, &n);
            if (t < l + .05f) {
                float k = dot(b->v, n);
                if (k < -1.2f) playAt(S_DRY, b->p, .5f, .7f);
                b->v = mul(sub(b->v, mul(n, k * 1.4f)), .62f);
            } else b->p = add(b->p, mul(b->v, dt));
        }
        if (b->p.y < .05f) b->p.y = .05f;
        if (b->t < 0) {
            b->on = 0;
            explosionLook(b->p);
            playAt(S_BOOM, b->p, 1.6f, rndIn(.95f, 1.05f)); playAt(S_DEBRIS, b->p, .7f, 1);
            if (roomAt(b->p) >= 0) addDecal(v3(b->p.x, 0, b->p.z), v3(0, 1, 0), 1.7f, DEC_SCORCH, rnd() * 6);
            blastZombies(b->p, 4.2f, 260 + roundNum * 45);
            float d = len(sub(add(me.p, v3(0, .8f, 0)), b->p));
            me.shake = clampf(1.6f - d * .2f, 0, 1.5f);
            if (d < 2.6f) hurtPlayer(60 * (1.2f - d / 2.6f), b->p);
        }
    }
}
void drawBombs(void)
{
    for (int i = 0; i < 4; i++) if (bombs[i].on) {
        float a = bombs[i].t * 9, s = sinf(a), c = cosf(a);
        useTexture(T_BENCH); sceGuEnable(GU_FRAGMENT_2X);
        setLight(bombs[i].p, 8, 0);
        modelMatrix(v3(c, s, 0), v3(-s, c, 0), v3(0, 0, 1), bombs[i].p);
        drawMesh(M_GRENADE);
        sceGuDisable(GU_FRAGMENT_2X); sceGuDisable(GU_LIGHTING);
    }
}

// ---------- every step ----------
static float stick(int v)
{
    float f = (v - 128) / 127.0f, a = fabsf(f);
    if (a < .22f) return 0;
    a = (a - .22f) / .72f; if (a > 1) a = 1;
    return f < 0 ? -a : a;
}

void updatePlayer(float dt, const SceCtrlData *pad, unsigned int pressed)
{
    static float turnSpeed, lookSpeed;
    unsigned int b = pad->Buttons;
    float mx, mz, lx, ly;
    if (scheme == 0) {          // stick walks, the four buttons look
        mx = stick(pad->Lx); mz = -stick(pad->Ly);
        lx = ((b & PSP_CTRL_CIRCLE) != 0) - ((b & PSP_CTRL_SQUARE) != 0);
        ly = ((b & PSP_CTRL_TRIANGLE) != 0) - ((b & PSP_CTRL_CROSS) != 0);
    } else {                    // stick looks, D-pad walks
        mx = ((b & PSP_CTRL_RIGHT) != 0) - ((b & PSP_CTRL_LEFT) != 0);
        mz = ((b & PSP_CTRL_UP) != 0) - ((b & PSP_CTRL_DOWN) != 0);
        lx = stick(pad->Lx); ly = -stick(pad->Ly);
        lx *= fabsf(lx); ly *= fabsf(ly);
    }
    if (invert) ly = -ly;
    int bAim = b & PSP_CTRL_LTRIGGER, bFire = b & PSP_CTRL_RTRIGGER, pFire = pressed & PSP_CTRL_RTRIGGER;
    int pSwap  = pressed & (scheme ? PSP_CTRL_TRIANGLE : PSP_CTRL_UP);
    int pKnife = pressed & (scheme ? PSP_CTRL_CIRCLE : PSP_CTRL_RIGHT);
    int pLoad  = pressed & (scheme ? PSP_CTRL_SQUARE : PSP_CTRL_LEFT);
    int pBomb  = pressed & (scheme ? PSP_CTRL_CROSS : PSP_CTRL_SELECT);
    if (scheme && prompt[0] && (b & PSP_CTRL_SQUARE)) pLoad = 0;

    if (me.hurtT < 100) me.hurtT += dt;
    if (me.alive && me.hurtT > 4 && me.hp < me.maxHp) me.hp = fminf(me.maxHp, me.hp + dt * me.maxHp * .5f);
    if (me.safeT > 0) me.safeT -= dt;
    if (me.hitT > 0) me.hitT -= dt;
    if (me.killT > 0) me.killT -= dt;
    if (me.dirHurtT > 0) me.dirHurtT -= dt;
    if (me.downT > 0) me.downT -= dt;
    me.shake -= dt * 3; if (me.shake < 0) me.shake = 0;
    me.kick -= me.kick * fminf(1, dt * 9); me.kickSide -= me.kickSide * fminf(1, dt * 9);
    me.flash -= dt * 22; if (me.flash < 0) me.flash = 0;

    if (!me.alive) {            // fall down
        me.eye += (.28f - me.eye) * fminf(1, dt * 3.5f);
        me.pitch += (.35f - me.pitch) * fminf(1, dt * 2); me.aim = 0;
        return;
    }
    float want = me.downT > .6f ? .5f : 1.62f;
    me.eye += (want - me.eye) * fminf(1, dt * 6);

    // ----- look: starts slow, gets faster, so you can aim well with buttons -----
    float sens = .55f + sensitivity * .09f, ax = lx * lx > .001f ? 1 : 0;
    turnSpeed = ax ? fminf(1, turnSpeed + dt * (me.aim > .5f ? 1.6f : 2.8f)) : 0;
    lookSpeed = ly * ly > .001f ? fminf(1, lookSpeed + dt * 2.8f) : 0;
    float slow = lerp(1, .42f, me.aim);
    // the turn is slower while a zombie is in the middle of the view
    float friction = 1; int target = -1; float bestDot = .93f, tl = 0; V3 td = { 0, 0, 0 };
    if (aimAssist) for (int i = 0; i < MAX_Z; i++) {
        const Zombie *z = &zombies[i];
        if (z->state == Z_NONE || z->state == Z_DEAD) continue;
        V3 e = zombieHead(z); e.y -= .16f; e = sub(e, camPos);
        float l = len(e), q = l > .01f ? dot(e, camF) / l : 0;
        if (l > 16 || q < bestDot) continue;
        V3 n; if (hitWorld(camPos, mul(e, 1 / l), l, &n) < l - .4f) continue;
        bestDot = q; target = i; td = mul(e, 1 / l); tl = l;
    }
    if (target >= 0 && bestDot > 1 - .012f / clampf(tl * .4f, .5f, 3)) friction = .55f;
    me.yaw += lx * (scheme ? 2.9f : lerp(.75f, 3.1f, turnSpeed)) * sens * slow * friction * dt;
    me.pitch += ly * (scheme ? 1.8f : lerp(.5f, 1.9f, lookSpeed)) * sens * slow * friction * dt;
    if (target >= 0 && ((pressed & PSP_CTRL_LTRIGGER) || (me.aim > 0 && me.aim < .95f && bAim))) {     // L snaps to the nearest zombie
        float dy = angleDiff(atan2f(td.x, -td.z), me.yaw), dp = asinf(clampf(td.y, -1, 1)) - me.pitch, k = fminf(1, dt * 14);
        me.yaw += dy * k; me.pitch += dp * k;
    }
    if (me.yaw > PI) me.yaw -= 2 * PI;
    if (me.yaw < -PI) me.yaw += 2 * PI;
    me.pitch = clampf(me.pitch, -1.3f, 1.3f);
    me.swayX += (lx * .02f - me.swayX) * fminf(1, dt * 8); me.swayY += (ly * .014f - me.swayY) * fminf(1, dt * 8);

    // ----- walk; push forward for a moment and you run -----
    float l = sqrtf(mx * mx + mz * mz);
    if (l > 1) { mx /= l; mz /= l; l = 1; }
    int run = mz > .92f && fabsf(mx) < .4f && !bAim && !bFire && me.reloadT <= 0 && me.knifeT <= 0 && me.canSprint;
    me.sprint = clampf(me.sprint + (run ? dt * 2.2f : -dt * 5), 0, 1);
    if (mz < .5f) me.canSprint = 1;
    float sp = (3.1f + me.sprint * 1.7f) * lerp(1, .55f, me.aim) * (me.downT > 0 ? .35f : 1);
    V3 f = v3(sinf(me.yaw), 0, -cosf(me.yaw)), r = v3(cosf(me.yaw), 0, sinf(me.yaw)), go = mul(add(mul(f, mz), mul(r, mx)), sp);
    me.vel = add(me.vel, mul(sub(go, me.vel), fminf(1, dt * 10)));
    V3 old = me.p;
    me.p = add(me.p, mul(me.vel, dt));
    for (int i = 0; i < MAX_Z; i++) {           // zombies are in the way
        const Zombie *z = &zombies[i];
        if (z->state != Z_CHASE && z->state != Z_ATTACK) continue;
        float dx = me.p.x - z->p.x, dz = me.p.z - z->p.z, d2 = dx * dx + dz * dz;
        if (d2 < .3f && d2 > .0001f) { float d = sqrtf(d2); me.p.x += dx / d * (.55f - d) * .5f; me.p.z += dz / d * (.55f - d) * .5f; }
    }
    blockedCircle(&me.p, .3f, 0); blockedCircle(&me.p, .3f, 0);
    float moved = distXZ(old, me.p);
    me.bobPower += (clampf(moved / dt / 4.6f, 0, 1) - me.bobPower) * fminf(1, dt * 8);
    me.bob += moved * 2.25f;
    if (me.bob > me.stepAt + PI) { me.stepAt = me.bob; if (me.bobPower > .2f) playSound(S_STEP1 + (int)(rnd() * 3.99f), .22f + me.sprint * .15f, rndIn(.9f, 1.1f)); }

    // ----- the gun -----
    Slot *s = &me.gun[me.cur];
    const Gun *g = &guns[s->gun];
    int busy = me.swap > 0 || me.knifeT > 0 || me.drinkT > 0 || me.downT > .8f;
    me.aim = clampf(me.aim + (bAim && !busy && me.reloadT <= 0 && me.sprint < .3f ? dt * 6 : -dt * 7), 0, 1);
    if (me.fireT > 0) me.fireT -= dt;
    if (me.throwT > 0) { me.throwT -= dt; if (me.throwT < .35f && !me.thrown) { me.thrown = 1; throwBomb(); } }
    if (me.knifeT > 0) { me.knifeT -= dt; if (me.knifeT < .36f && !me.knifed) { me.knifed = 1; stabHit(); } }
    if (me.drinkT > 0) me.drinkT -= dt;
    if (me.swap > 0) {
        float before = me.swap;
        me.swap -= dt * 2.6f;
        if (before > .5f && me.swap <= .5f && me.next >= 0) { me.cur = me.next; me.next = -1; }
        return;
    }
    if (pSwap && me.slots > 1 && !busy) { me.next = 1 - me.cur; me.swap = 1; me.reloadT = 0; playSound(S_SLIDE, .3f, 1.3f); return; }
    if (pKnife && !busy) stab();
    if (pBomb && !busy && me.grenades > 0 && me.throwT <= 0) { me.throwT = .6f; me.thrown = 0; me.reloadT = 0; }
    if (pLoad) startReload();
    if (me.reloadT > 0) {
        float before = me.reloadT / me.reloadLen;
        me.reloadT -= dt;
        float now = me.reloadT / me.reloadLen;
        if (before > .75f && now <= .75f) playSound(s->gun == G_LEVER || g->pellets > 1 ? S_SHELL : S_MAGOUT, .7f, 1);
        if (before > .38f && now <= .38f) playSound(s->gun == G_LEVER || g->pellets > 1 ? S_SHELL : S_MAGIN, .8f, 1);
        if (before > .16f && now <= .16f) playSound(s->gun == G_PISTOL ? S_SLIDE : S_BOLT, .6f, 1.1f);
        if (me.reloadT <= 0) { int n = gunMag(s) - s->mag; if (n > s->reserve) n = s->reserve; s->mag += n; s->reserve -= n; }
    }
    if ((g->automatic ? bFire : pFire) && me.fireT <= 0 && !busy && me.throwT <= 0) {
        if (s->mag > 0) { me.reloadT = 0; me.sprint = 0; fire(); me.pitch += guns[s->gun].kick * .0045f; }
        else if (pFire) { playSound(S_DRY, .7f, 1); startReload(); }
    }
    if (s->mag == 0 && me.fireT <= 0 && s->reserve > 0 && !bFire) startReload();
}

// ---------- the gun in your hands ----------
void drawGunModel(int g, int up, int parts)
{
    useTexture(T_G_PISTOL + g);
    for (int k = 0; k < 4; k++) if (parts & (1 << k)) drawMesh(M_G_PISTOL_0 + g * 4 + k);
}

static V3 gX, gY, gZ, gP;           // directions and place of the gun, seen from the eye
static void gunMatrix(V3 move)      // move: in the direction of the gun
{
    // from "seen from the eye" to the world
    #define TO(v) add(add(mul(camR, (v).x), mul(camU, (v).y)), mul(camF, -(v).z))
    V3 p = add(gP, add(add(mul(gX, move.x), mul(gY, move.y)), mul(gZ, move.z)));
    modelMatrix(TO(gX), TO(gY), TO(gZ), add(camPos, TO(p)));
}
static void turnGun(float pitch, float yaw, float roll)
{
    float cp = cosf(pitch), sp = sinf(pitch), cy = cosf(yaw), sy = sinf(yaw), cr = cosf(roll), sr = sinf(roll);
    V3 x = v3(cy, 0, -sy), z = v3(sy * cp, -sp, cy * cp), y = cross(z, x);
    gX = add(mul(x, cr), mul(y, sr)); gY = sub(mul(y, cr), mul(x, sr)); gZ = z;
}
static void drawArm(int g, int side, V3 move)
{
    gunMatrix(move);
    int m = M_A_PISTOL_R + g * 4 + side * 2;
    if (!meshInfo[m].ni) return;
    useTexture(T_ARMS); drawMesh(m);
    useTexture(T_SLEEVE); drawMesh(m + 1);
}

void drawGunInHand(void)
{
    if (!me.alive && me.eye < .5f) return;
    // its own depth, so the gun never goes through a wall
    begin3D();
    sceGuClear(GU_DEPTH_BUFFER_BIT);
    sceGumMatrixMode(GU_PROJECTION);
    sceGumLoadIdentity();
    sceGumPerspective(lerp(52, 44, me.aim), 16.0f / 9.0f, .03f, 5.0f);
    sceGuEnable(GU_FRAGMENT_2X);
    static const V3 none = { 0, 0, 0 };
    V3 here = add(camPos, mul(camF, .3f));

    float t = worldTime, bx = sinf(me.bob) * .012f * me.bobPower, by = -fabsf(cosf(me.bob)) * .012f * me.bobPower, calm = 1 - me.aim * .85f;
    if (me.knifeT > 0) {            // only the knife
        float k = 1 - me.knifeT / .5f, a = smooth(k / .3f), out = smooth((k - .5f) / .5f), ang = lerp(.9f, -.75f, a);
        lightTint(1, 1, 1); setLight(here, 12, 1);
        gP = v3(lerp(.30f, -.06f, a), lerp(-.10f, -.13f, a) - out * .3f, lerp(-.36f, -.46f, a));
        turnGun(.1f, ang, -.5f + a * .6f);
        gunMatrix(none); drawGunModel(8, 0, 15); drawArm(8, 0, none);
    } else {
        Slot *s = &me.gun[me.cur];
        int g = s->gun;
        float A = smooth(me.aim), kick = me.kick * .016f, load = 0, magDown = 0, bolt = 0, tilt = 0;
        V3 hip = gunPlace[g].hip, aim = v3(0, -gunPlace[g].sight, gunPlace[g].aimZ);
        gP = add(mul(hip, 1 - A), mul(aim, A));
        gP.x += (bx + sinf(t * .9f) * .0022f) * calm - me.swayX * calm; gP.y += (by + sinf(t * 1.4f) * .0022f) * calm - me.swayY * calm;
        gP.z += kick * 1.5f; gP.y -= me.sprint * .055f; gP.x -= me.sprint * .05f;
        if (me.swap > 0) gP.y -= smooth(1 - fabsf(me.swap - .5f) * 2) * .34f;
        if (me.throwT > 0) gP.y -= smooth(sinf(clampf(me.throwT / .6f, 0, 1) * PI)) * .16f;
        if (me.drinkT > 0) gP.y -= .4f * smooth(fminf(me.drinkT * 4, (1.6f - me.drinkT) * 5));
        if (me.downT > .6f) gP.y -= .3f;
        if (me.reloadT > 0) {
            float k = 1 - me.reloadT / me.reloadLen;        // 0 ... 1
            load = smooth(k / .18f) * smooth((1 - k) / .16f);
            magDown = smooth((k - .18f) / .17f) * (1 - smooth((k - .45f) / .17f));
            bolt = smooth((k - .74f) / .07f) * (1 - smooth((k - .84f) / .06f));
            tilt = load;
        }
        if ((g == G_ENFIELD || g == G_LEVER) && me.fireT > 0) { float k = 1 - me.fireT / guns[g].rate; bolt = smooth((k - .25f) / .2f) * (1 - smooth((k - .55f) / .25f)); tilt += bolt * .35f; }
        if (g == G_PISTOL && me.flash > 0) bolt = me.flash;
        turnGun(kick * 2.2f - me.swayY * 2 * calm + tilt * .24f - me.sprint * .28f, me.swayX * 2.5f * calm + me.sprint * .75f + load * .10f + me.kickSide * .006f, -tilt * .42f + me.sprint * .1f);
        gP.y -= load * .025f;
        if (s->up) lightTint(1.15f, .85f, 1.5f); else lightTint(1, 1, 1);
        setLight(here, 12 + me.flash * 40, 1);
        gunMatrix(none); drawGunModel(g, s->up, 1);
        gunMatrix(v3(0, 0, bolt * (g == G_PISTOL ? .028f : .06f))); drawGunModel(g, s->up, 2);
        gunMatrix(v3(-magDown * .03f, -magDown * .22f, magDown * .04f)); drawGunModel(g, s->up, 4);
        if (g == G_ARC) { float q = .7f + .3f * sinf(t * 17) * sinf(t * 7) + me.flash; lightTint(q, q, q); setLight(here, 90, 1); }
        gunMatrix(none); drawGunModel(g, s->up, 8);
        lightTint(.74f, .72f, .74f); setLight(here, 8 + me.flash * 45, 0);
        float handOut = fmaxf(magDown, 0);
        if (me.throwT <= 0) drawArm(g, 1, v3(-handOut * .05f, -handOut * .24f, handOut * .06f + (g == G_LEVER ? 0 : 0)));
        V3 low = v3(0, g == G_PISTOL ? 0 : -.045f * A, g == G_PISTOL ? 0 : .03f * A);     // the right hand goes out of the way when you aim
        drawArm(g, 0, bolt > 0 && g == G_ENFIELD ? add(low, v3(.02f * bolt, .03f * bolt, .05f * bolt)) : low);
        lightTint(1, 1, 1);
        // flash
        if (me.flash > .3f) {
            sceGuDisable(GU_LIGHTING); sceGuDisable(GU_FRAGMENT_2X);
            V3 m = gunPlace[g].muzzle, e = add(gP, add(add(mul(gX, m.x), mul(gY, m.y)), mul(gZ, m.z - .03f)));
            V3 p = add(camPos, TO(e));
            VtxTC *v = sceGuGetMemory(12 * sizeof(VtxTC)), *o = v;
            float w = (guns[g].pellets > 1 ? .17f : .115f) * rndIn(.8f, 1.15f);
            unsigned int c = g == G_ARC ? RGB(110, 190, 255) : s->up ? RGB(210, 150, 255) : WHITE;
            o = billboard(o, p, w, w, rnd() * 6, rnd() < .5f ? SPR_FLASH1 : SPR_FLASH2, c);
            o = billboard(o, p, w * 1.7f, w * 1.7f, 0, SPR_GLOW, fade(c, .5f));
            sceGumMatrixMode(GU_MODEL); sceGumLoadIdentity();
            sceGuEnable(GU_BLEND); sceGuDepthMask(GU_TRUE); clampTexture(1); blendLight();
            drawBillboards(v, o);
            blendNormal(); sceGuDepthMask(GU_FALSE); sceGuDisable(GU_BLEND);
        }
    }
    if (me.drinkT > 0) {            // a bottle comes up to your mouth
        float k = 1.6f - me.drinkT, up = smooth(k / .45f) * smooth(me.drinkT / .3f), tip = smooth((k - .45f) / .4f);
        static const float col[3][3] = { { 1.6f, .3f, .25f }, { .3f, .6f, 1.6f }, { .3f, 1.5f, .45f } };
        gP = v3(lerp(.16f, .035f, up), lerp(-.35f, -.075f + tip * .05f, up), -.27f); turnGun(-tip * 1.1f + .2f, 0, .15f);
        sceGuEnable(GU_FRAGMENT_2X);
        lightTint(col[me.drink][0], col[me.drink][1], col[me.drink][2]); setLight(here, 0, 1);
        gunMatrix(none); useTexture(T_WHITE); drawMesh(M_BOTTLE);
        lightTint(1, 1, 1);
    }
    sceGuDisable(GU_LIGHTING); sceGuDisable(GU_FRAGMENT_2X);
}
