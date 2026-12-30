// ============================================================
//  ZOMBIES - what they do, how they move and how they are drawn
// ============================================================
#include "game.h"

Zombie zombies[MAX_Z];
int zAlive, bloodGreen;

//                                   WALK_A WALK_B RUN ATTACK PULL CLIMB DIE_A DIE_B CRAWL FLINCH
static const float animSpeed[NUM_ANIM] = { 14, 14, 18, 15, 13, 11, 15, 14, 13, 15 };     // pictures per second
static const float animStep[NUM_ANIM]  = { 1.1f, 1.1f, 2.2f, 0, 0, 0, 0, 0, .75f, 0 };   // metres per round of the animation
static const char  animLoop[NUM_ANIM]  = { 1, 1, 1, 0, 1, 0, 0, 0, 1, 0 };

static float *headOf(int kind, int frame) { return (float *)(assets + bodyInfo[kind].heads) + frame * 6; }

static void setAnim(Zombie *z, int a)
{
    if (z->anim == a) return;
    z->lastFrame = z->frameA; z->blend = 1;      // mix softly from the old pose
    z->anim = a; z->animT = 0;
}
static int walkAnim(const Zombie *z) { return z->crawler ? AN_CRAWL : z->runner ? AN_RUN : z->outfit & 1 ? AN_WALK_B : AN_WALK_A; }

V3 zombieHead(const Zombie *z)
{
    float *h = headOf(z->kind, z->frameA), s = sinf(z->yaw), c = cosf(z->yaw);
    return v3(z->p.x + h[0] * c + h[2] * s, z->p.y + h[1], z->p.z - h[0] * s + h[2] * c);
}

void resetZombies(void) { memset(zombies, 0, sizeof(zombies)); zAlive = 0; }

static V3 winNormal(int w) { return v3(wins[w].nx, 0, wins[w].nz); }
static V3 winSpot(int w, float out, float side)     // out: metres outside (minus = inside)
{
    V3 n = winNormal(w);
    return v3(wins[w].x - n.x * out + n.z * side, 0, wins[w].z - n.z * out - n.x * side);
}

void spawnZombie(int kind, float hp, int runner)
{
    int i;
    for (i = 0; i < MAX_Z && zombies[i].state != Z_NONE; i++) ;
    if (i == MAX_Z) return;
    // choose a window of an open room: near the player is more likely, crowded is less likely
    int best = -1; float bs = 1e9f;
    for (int w = 0; w < NUM_WIN; w++) {
        if (!roomOpen[wins[w].room]) continue;
        float s = distXZ(v3(wins[w].x, 0, wins[w].z), me.p) * .55f + rnd() * 7;
        for (int k = 0; k < MAX_Z; k++) if (zombies[k].state >= Z_WALK && zombies[k].state <= Z_CLIMB && zombies[k].win == w) s += 3;
        if (s < bs) { bs = s; best = w; }
    }
    if (best < 0) return;
    Zombie *z = &zombies[i];
    memset(z, 0, sizeof(*z));
    z->state = Z_WALK; z->kind = kind; z->outfit = rnd() * 2.99f; z->win = best; z->hp = hp; z->runner = runner;
    z->p = winSpot(best, rndIn(6.5f, 9), rndIn(-2.5f, 2.5f));
    z->speed = runner ? rndIn(2.7f, 3.5f) : rndIn(.75f, 1.15f);
    if (kind) z->speed *= 1.1f;
    z->seed = rnd() * 100; z->voice = rndIn(1, 5); z->anim = walkAnim(z); z->animT = rnd() * 10;
    V3 d = sub(winSpot(best, 0, 0), z->p); z->yaw = atan2f(d.x, d.z);
    zAlive++;
}

static void turnTo(Zombie *z, float yaw, float speed) { float d = angleDiff(yaw, z->yaw); z->yaw += clampf(d, -speed, speed); }

static void die(Zombie *z, V3 dir, int how)
{
    if (z->state == Z_DEAD) return;
    // in a window: fall back outside
    if (z->state == Z_CLIMB) z->p = winSpot(z->win, z->t < .55f ? .7f : -.75f, 0);
    z->state = Z_DEAD; z->t = 0; z->p.y = 0;
    float front = sinf(z->yaw) * dir.x + cosf(z->yaw) * dir.z;
    setAnim(z, z->crawler ? AN_DIE_B : how == HOW_BLAST || how == HOW_ARC || (front < 0 && rnd() < .7f) ? AN_DIE_A : AN_DIE_B);
    if (z->crawler) z->animT = 11;
    zAlive--;
    playAt(S_DIE1 + (int)(rnd() * 2.99f), z->p, .9f, rndIn(.9f, 1.1f));
}

void hurtZombie(int i, float dmg, int head, V3 at, V3 dir, int how)
{
    Zombie *z = &zombies[i];
    if (z->state == Z_NONE || z->state == Z_DEAD) return;
    if (instaT > 0) dmg = 1e9f;
    z->hp -= dmg; z->flinch = .22f; z->hitT = .15f;
    if (how == HOW_GUN || how == HOW_KNIFE) {
        bloodBurst(at, dir, head ? 12 : 7);
        V3 n; float d = hitWorld(at, dir, 2.2f, &n);
        if (d < 2.2f && !bloodGreen && rnd() < .7f) addDecal(add(at, mul(dir, d)), n, rndIn(.35f, .8f), rnd() < .5f ? DEC_SPLAT2 : DEC_SPLAT3, rnd() * 6.3f);
        playAt(rnd() < .5f ? S_FLESH1 : S_FLESH2, z->p, .8f, rndIn(.9f, 1.15f));
    }
    if (z->hp > 0) {
        if (how == HOW_BLAST && !z->crawler && z->state >= Z_CHASE && z->hp < dmg * 1.2f) { z->crawler = 1; z->state = Z_CHASE; z->speed = z->runner ? 1.3f : .7f; bloodBurst(add(z->p, v3(0, .5f, 0)), v3(0, 1, 0), 14); }
        givePoints(10);
        me.hitT = .16f; me.headHit = 0;
        return;
    }
    me.hitT = .22f; me.killT = .25f; me.headHit = head;
    if (how != HOW_SWEEP) {
        me.kills++;
        givePoints(how == HOW_KNIFE ? 130 : head ? 100 : how == HOW_BLAST ? 50 : 60);
        if (head) me.heads++;
    }
    if ((head && how != HOW_KNIFE) || (how == HOW_BLAST && rnd() < .4f)) {
        z->headless = 1;
        V3 h = zombieHead(z);
        bloodBurst(h, v3(0, 1.2f, 0), 20);
        playAt(S_HEADPOP, h, 1, rndIn(.9f, 1.1f));
    }
    if (how == HOW_ARC) for (int k = 0; k < 8; k++) particle(P_SPARK, add(z->p, v3(rndIn(-.3f, .3f), rndIn(.2f, 1.6f), rndIn(-.3f, .3f))), v3(rndIn(-2, 2), rndIn(0, 3), rndIn(-2, 2)), .5f, .03f, RGB(120, 200, 255));
    int inside = z->state >= Z_CHASE;
    die(z, dir, how);
    if (z->kind == 1 && how != HOW_SWEEP) for (int k = 0; k < 9; k++)      // the suit bursts: poison
        particle(P_GAS, add(z->p, v3(rndIn(-.4f, .4f), rndIn(.2f, 1.2f), rndIn(-.4f, .4f))), v3(rndIn(-.8f, .8f), rndIn(-.1f, .4f), rndIn(-.8f, .8f)), rndIn(2.5f, 4), .5f, RGBA(120, 170, 40, 105));
    if (z->kind == 1) z->stuck = -4;        // poison time left (counts up to 0)
    if (inside && how != HOW_SWEEP) maybeDrop(z->p);
}

void blastZombies(V3 p, float radius, float dmg)
{
    for (int i = 0; i < MAX_Z; i++) {
        Zombie *z = &zombies[i];
        if (z->state == Z_NONE || z->state == Z_DEAD) continue;
        V3 c = add(z->p, v3(0, .9f, 0)), d = sub(c, p);
        float l = len(d);
        if (l < radius) hurtZombie(i, dmg * (1.15f - l / radius), 0, c, norm(d), HOW_BLAST);
    }
}

// ---------- does a bullet hit a zombie? ----------
int shootZombies(V3 o, V3 d, float far, int *head, float *dist)
{
    int hit = -1;
    *head = 0;
    for (int i = 0; i < MAX_Z; i++) {
        const Zombie *z = &zombies[i];
        if (z->state == Z_NONE || z->state == Z_DEAD) continue;
        V3 h = zombieHead(z), e = sub(h, o);
        float t = dot(e, d), r2 = dot(e, e) - t * t;
        if (!z->headless && t > 0 && t < far && r2 < .150f * .150f) { far = t; hit = i; *head = 1; continue; }
        // body: a line from the feet to the neck with a thickness
        V3 a = z->crawler ? sub(z->p, v3(sinf(z->yaw) * .7f, -.18f, cosf(z->yaw) * .7f)) : add(z->p, v3(0, .15f, 0)), b = sub(h, v3(0, .16f, 0));
        V3 u = sub(b, a), w = sub(a, o);
        float uu = dot(u, u), ud = dot(u, d), wu = dot(w, u), wd = dot(w, d), den = uu - ud * ud;
        float s = den > .0001f ? clampf((wd * ud - wu) / den, 0, 1) : .5f;
        V3 q = add(a, mul(u, s)); e = sub(q, o); t = dot(e, d); r2 = dot(e, e) - t * t;
        float r = s < .45f ? .20f : .25f;
        if (t > 0 && t < far && r2 < r * r) { far = t - .1f; hit = i; *head = 0; }
    }
    *dist = far;
    return hit;
}

// ---------- behaviour ----------
static void walk(Zombie *z, V3 dir, float dt, int inside)
{
    // keep some distance from the others
    V3 push = { 0, 0, 0 };
    for (int k = 0; k < MAX_Z; k++) {
        const Zombie *o = &zombies[k];
        if (o == z || o->state == Z_NONE || o->state == Z_DEAD) continue;
        float dx = z->p.x - o->p.x, dz = z->p.z - o->p.z, d2 = dx * dx + dz * dz;
        if (d2 < .36f && d2 > .0001f) { float d = sqrtf(d2), f = (.6f - d) / d; push.x += dx * f; push.z += dz * f; }
    }
    if (dir.x != 0 || dir.z != 0) turnTo(z, atan2f(dir.x, dir.z), dt * (z->runner ? 7 : 4));
    float sp = z->speed * (z->flinch > 0 ? .35f : 1);
    // legs step fast and slow, so the feet don't slide
    float facing = clampf(sinf(z->yaw) * dir.x + cosf(z->yaw) * dir.z, 0, 1);
    z->p.x += (dir.x * sp * facing + clampf(push.x * 3, -1.2f, 1.2f)) * dt;
    z->p.z += (dir.z * sp * facing + clampf(push.z * 3, -1.2f, 1.2f)) * dt;
    if (inside && !z->crawler && me.alive) {        // not closer to the player than an arm's length
        float dx = z->p.x - me.p.x, dz = z->p.z - me.p.z, d = sqrtf(dx * dx + dz * dz);
        if (d < .92f && d > .01f) { float k = fminf(.92f - d, dt * 2.5f) / d; z->p.x += dx * k; z->p.z += dz * k; }
    }
    if (inside) blockedCircle(&z->p, .22f, 1);
}

static void updateOne(Zombie *z, float dt)
{
    int a = z->anim, frames = animCount[a];
    float speed = animSpeed[a];
    if (animStep[a] > 0) speed = z->speed / animStep[a] * frames;
    if (z->flinch > 0) z->flinch -= dt;
    if (z->hitT > 0) z->hitT -= dt;
    if (z->blend > 0) z->blend -= dt * 6;
    z->animT += speed * dt;
    if (animLoop[a]) while (z->animT >= frames) z->animT -= frames;
    else if (z->animT > frames - 1) z->animT = frames - 1;
    int f = z->animT;
    z->mix = z->animT - f;
    z->frameA = animFirst[a] + f;
    z->frameB = animFirst[a] + (f + 1 < frames ? f + 1 : animLoop[a] ? 0 : f);
    if (z->blend > 0) { z->frameB = z->frameA; z->frameA = z->lastFrame; z->mix = 1 - z->blend; }

    z->t += dt;
    if (z->state != Z_DEAD) {
        z->voice -= dt;
        if (z->voice < 0) {
            z->voice = rndIn(4, 10);
            if (z->runner && z->state == Z_CHASE) playAt(rnd() < .5f ? S_SCREAM1 : S_SCREAM2, z->p, .7f, rndIn(.88f, 1.1f));
            else playAt(S_MOAN1 + (int)(rnd() * 5.99f), z->p, .8f, rndIn(.85f, 1.12f));
        }
    }
    switch (z->state) {
    case Z_WALK: {              // outside, on the way to the window
        int queue = 0;          // who is there already?
        for (int k = 0; k < MAX_Z; k++) if (&zombies[k] != z && zombies[k].win == z->win && zombies[k].state >= Z_WAIT && zombies[k].state <= Z_CLIMB) queue++;
        V3 to = winSpot(z->win, .62f + queue * .55f, queue ? (queue & 1 ? .42f : -.42f) : 0), d = sub(to, z->p);
        float l = distXZ(to, z->p);
        setAnim(z, walkAnim(z));
        if (l < .16f + queue * .1f) { z->state = Z_WAIT; z->t = 0; break; }
        walk(z, norm(v3(d.x, 0, d.z)), dt, 0);
        break; }
    case Z_WAIT: {              // the first one in the row works on the boards
        int first = 1;
        V3 n = winNormal(z->win); float mine = distXZ(z->p, winSpot(z->win, 0, 0));
        for (int k = 0; k < MAX_Z; k++) {
            const Zombie *o = &zombies[k];
            if (o == z || o->win != z->win) continue;
            if (o->state == Z_TEAR || o->state == Z_CLIMB || (o->state == Z_WAIT && distXZ(o->p, winSpot(z->win, 0, 0)) < mine)) first = 0;
        }
        setAnim(z, AN_PULL);
        z->animT = fmodf(z->animT, 3);
        turnTo(z, atan2f(n.x, n.z), dt * 4);
        if (first) {
            V3 to = winSpot(z->win, .62f, 0);
            z->p.x += clampf(to.x - z->p.x, -dt, dt); z->p.z += clampf(to.z - z->p.z, -dt, dt);
            if (distXZ(to, z->p) < .06f) { z->state = boards[z->win] > 0 ? Z_TEAR : Z_CLIMB; z->t = 0; z->animT = 0; }
        }
        break; }
    case Z_TEAR: {
        V3 n = winNormal(z->win);
        turnTo(z, atan2f(n.x, n.z), dt * 5);
        // hits you through the hole when you stand too close
        V3 in = winSpot(z->win, -.55f, 0);
        if (z->anim != AN_ATTACK && boards[z->win] < 4 && distXZ(in, me.p) < .85f && me.alive && z->didHit <= 0 && rnd() < dt * 3) { setAnim(z, AN_ATTACK); z->didHit = 0; z->t = 0; }
        if (z->anim == AN_ATTACK) {
            if (z->t > .36f && !z->didHit) { z->didHit = 1; if (distXZ(in, me.p) < 1.0f) hurtPlayer(30, z->p); }
            if (z->t > .72f) { setAnim(z, AN_PULL); z->didHit = 0; z->t = 0; }
            break;
        }
        setAnim(z, AN_PULL);
        if (boards[z->win] == 0) { z->state = Z_CLIMB; z->t = 0; break; }
        if (z->t > (z->runner ? 1.05f : 1.7f)) {
            z->t = 0;
            int b = --boards[z->win];
            boardFly[z->win][b] = .01f;
            V3 p = winSpot(z->win, -.1f, 0); p.y = WIN_Y0 + .13f + b * .26f;
            for (int k = 0; k < 9; k++) particle(P_WOOD, add(p, mul(v3(n.z, 0, -n.x), rndIn(-.6f, .6f))), add(mul(n, rndIn(.5f, 2)), v3(rndIn(-.5f, .5f), rndIn(0, 1.5f), rndIn(-.5f, .5f))), .7f, rndIn(.012f, .03f), lightColor(p));
            playAt(S_BREAK1 + (int)(rnd() * 2.99f), p, 1, rndIn(.9f, 1.1f));
        }
        break; }
    case Z_CLIMB: {
        float T = z->runner ? .95f : 1.35f, k = z->t / T;
        setAnim(z, AN_CLIMB);
        z->animT = clampf(k, 0, .999f) * (animCount[AN_CLIMB] - 1);
        V3 a = winSpot(z->win, .62f, 0), b = winSpot(z->win, -.72f, 0);
        float s = smooth(clampf((k - .12f) / .8f, 0, 1));
        z->p = v3(lerp(a.x, b.x, s), .22f * sinf(clampf(k, 0, 1) * PI), lerp(a.z, b.z, s));
        V3 n = winNormal(z->win); turnTo(z, atan2f(n.x, n.z), dt * 5);
        if (k >= 1) { z->p.y = 0; z->state = Z_CHASE; z->t = 0; z->voice = .1f; }
        break; }
    case Z_CHASE: {
        V3 d = sub(me.p, z->p); d.y = 0;
        float l = len(d);
        setAnim(z, walkAnim(z));
        if (l < (z->crawler ? 1.0f : 1.2f) && me.alive && clearLine(z->p, me.p, .1f)) { z->state = Z_ATTACK; z->t = 0; z->didHit = 0; if (!z->crawler) setAnim(z, AN_ATTACK); break; }
        V3 dir = l < 3.5f && clearLine(z->p, me.p, .2f) ? norm(d) : pathDir(z->p);
        if (!me.alive) dir = v3(sinf(z->seed + worldTime * .3f), 0, cosf(z->seed + worldTime * .3f));
        walk(z, dir, dt, 1);
        break; }
    case Z_ATTACK: {
        V3 d = sub(me.p, z->p); d.y = 0;
        float l = len(d), hitAt = z->crawler ? .45f : .34f;
        turnTo(z, atan2f(d.x, d.z), dt * 5);
        if (!z->crawler) walk(z, l > 1.0f ? norm(d) : v3(0, 0, 0), dt * .5f, 1);
        if (z->t > hitAt && !z->didHit) {
            z->didHit = 1;
            playAt(S_BITE1 + (int)(rnd() * 2.99f), z->p, .8f, rndIn(.9f, 1.1f));
            if (l < 1.45f) hurtPlayer(z->crawler ? 30 : 45, z->p);
        }
        if (z->t > .78f) { z->state = Z_CHASE; z->t = 0; if (l < 1.3f && me.alive) { z->state = Z_ATTACK; z->t = -.15f; z->didHit = 0; z->anim = -1; z->lastFrame = z->frameA; z->anim = AN_ATTACK; z->animT = 0; z->blend = 1; if (z->crawler) z->anim = AN_CRAWL; } }
        break; }
    case Z_DEAD:
        if (z->kind == 1 && z->stuck < 0) {
            z->stuck += dt;
            if (distXZ(z->p, me.p) < 1.5f && me.alive && fmodf(z->t, .5f) < dt) hurtPlayer(8, z->p);
        }
        if (z->t > .75f && z->sink == 0) {
            z->sink = .0001f;
            if (roomAt(z->p) >= 0 && !bloodGreen) addDecal(v3(z->p.x, 0, z->p.z), v3(0, 1, 0), rndIn(.7f, 1.2f), DEC_POOL, rnd() * 6.3f);
        }
        if (z->t > 7) { z->sink += dt * .25f; if (z->sink > .5f) z->state = Z_NONE; }
        break;
    }
    // stuck somewhere for a long time inside? go back to a window
    if (z->state == Z_CHASE) {
        if (z->t > 45) { z->t = 0; z->state = Z_WALK; z->p = winSpot(z->win, 6, 0); setAnim(z, walkAnim(z)); }
    }
}

void updateZombies(float dt)
{
    static float pathT;
    pathT -= dt;
    if (pathT <= 0) { pathT = .22f; updatePaths(me.p); }
    for (int i = 0; i < MAX_Z; i++) if (zombies[i].state != Z_NONE) updateOne(&zombies[i], dt);
}

// ---------- drawing ----------
static void drawParts(const Zombie *z, const VtxM *v, int far)
{
    const BodyInfo *b = &bodyInfo[z->kind];
    static const char nearParts[3] = { 1, 0, 2 };
    for (int k = 0; k < 3; k++) {
        int p = nearParts[k];
        if (p == 0 && z->headless) continue;
        if (p == 2 && !z->headless) continue;
        if (far && p < 2) p += 3;
        sceGumDrawArray(GU_TRIANGLES, FMT_M | GU_INDEX_16BIT, b->count[p], assets + b->part[p], v);
        statTris += b->count[p] / 3;
    }
}

void drawZombies(void)
{
    static const V3 up = { 0, 1, 0 };
    sceGuEnable(GU_FRAGMENT_2X);
    sceGuEnable(GU_FOG);
    sceGuFog(9, 40, RGB(12, 18, 28));
    VtxTC *eyes = sceGuGetMemory(MAX_Z * 2 * 6 * sizeof(VtxTC)), *e = eyes;
    VtxTC *shadows = sceGuGetMemory(MAX_Z * 6 * sizeof(VtxTC)), *s = shadows;
    // only the nearest ones get the detailed model
    float limit = 6.5f, near[MAX_Z];
    int num = 0;
    for (int i = 0; i < MAX_Z; i++) {
        if (zombies[i].state == Z_NONE) continue;
        float d = len(sub(add(zombies[i].p, v3(0, .9f, 0)), camPos));
        int k = num++;
        while (k > 0 && near[k - 1] > d) { near[k] = near[k - 1]; k--; }
        near[k] = d;
    }
    if (num > 6 && near[6] < limit) limit = near[6];
    int order[4] = { T_Z_CITY0, T_Z_CITY1, T_Z_CITY2, T_Z_HAZ };
    for (int t = 0; t < 4; t++) {
        int ready = 0;
        for (int i = 0; i < MAX_Z; i++) {
            Zombie *z = &zombies[i];
            if (z->state == Z_NONE || (z->kind ? 3 : z->outfit) != t) continue;
            V3 mid = add(z->p, v3(0, .9f, 0));
            if (!ballVisible(mid, 1.15f, 40) || !seesBall(mid, 1)) continue;
            float d = len(sub(mid, camPos)), sy = sinf(z->yaw), cy = cosf(z->yaw);
            if (!ready) { useTexture(order[t]); sceGuTexScale(.5f, .5f); ready = 1; }
            setLight(v3(z->p.x, 1.2f, z->p.z), z->hitT > 0 ? 14 : 5, 0);
            modelMatrix(v3(cy, 0, -sy), up, v3(sy, 0, cy), v3(z->p.x, z->p.y - z->sink, z->p.z));
            const BodyInfo *b = &bodyInfo[z->kind];
            const VtxM *va = (const VtxM *)(assets + b->frames + b->step * z->frameA), *vb = (const VtxM *)(assets + b->frames + b->step * z->frameB);
            int n = b->nv, k = z->mix * 256;
            if (d < 11 && k > 8 && va != vb) {       // close: make the pose between two saved poses
                VtxM *o = sceGuGetMemory((n * sizeof(VtxM) + 15) & ~15);
                for (int j = 0; j < n; j++) {
                    unsigned int *w = (unsigned int *)&o[j];
                    const VtxM *p = &va[j], *q = &vb[j];
                    w[0] = (p->u | p->v << 8) | ((p->nx + ((q->nx - p->nx) * k >> 8)) & 255) << 16 | (unsigned int)((p->ny + ((q->ny - p->ny) * k >> 8)) & 255) << 24;
                    w[1] = ((p->nz + ((q->nz - p->nz) * k >> 8)) & 255) | (unsigned int)((p->x + ((q->x - p->x) * k >> 8)) & 0xFFFF) << 16;
                    w[2] = ((p->y + ((q->y - p->y) * k >> 8)) & 0xFFFF) | (unsigned int)((p->z + ((q->z - p->z) * k >> 8)) & 0xFFFF) << 16;
                }
                drawParts(z, o, d >= limit);
            } else drawParts(z, z->mix > .5f ? vb : va, d >= limit);
            // glowing eyes
            if (!z->headless && z->state != Z_DEAD) {
                const float *h1 = headOf(z->kind, z->frameA), *h2 = headOf(z->kind, z->frameB); float h[6];
                for (int j = 0; j < 6; j++) h[j] = lerp(h1[j], h2[j], z->mix);
                V3 c = v3(z->p.x + h[0] * cy + h[2] * sy, z->p.y + h[1], z->p.z - h[0] * sy + h[2] * cy);
                V3 f = v3(h[3] * cy + h[5] * sy, h[4], -h[3] * sy + h[5] * cy), r = norm(cross(up, f)), q = cross(f, r);
                float look = dot(norm(sub(camPos, c)), f);
                if (look > .15f && z->kind == 0) for (int j = -1; j < 2; j += 2) {
                    V3 p = add(add(c, mul(f, .106f)), add(mul(r, j * .034f), mul(q, -.010f)));
                    float w = .026f + d * .0022f;
                    e = billboard(e, p, w, w, 0, SPR_EYE, RGBA(255, 210, 160, (int)(clampf(look * 1.6f, 0, 1) * 235)));
                }
            }
            if (z->p.y < .02f && z->sink < .2f) {   // soft shadow on the floor
                float w = z->state == Z_DEAD || z->crawler ? .75f : .48f, y = .012f;
                float u0 = (SPR_SHADOW.x + .5f) / 256, v0 = (SPR_SHADOW.y + .5f) / 256, u1 = u0 + 63 / 256.0f, v1 = v0 + 63 / 256.0f;
                V3 c = z->state == Z_DEAD ? add(z->p, mul(v3(sy, 0, cy), z->anim == AN_DIE_A ? -.4f : .3f)) : z->p;
                VtxTC a = { u0, v0, 0xE0000000, c.x - w, y, c.z - w }, b2 = { u1, v0, 0xE0000000, c.x + w, y, c.z - w }, c2 = { u1, v1, 0xE0000000, c.x + w, y, c.z + w }, d2 = { u0, v1, 0xE0000000, c.x - w, y, c.z + w };
                s[0] = a; s[1] = b2; s[2] = c2; s[3] = a; s[4] = c2; s[5] = d2; s += 6;
            }
        }
    }
    sceGuDisable(GU_LIGHTING); sceGuDisable(GU_FRAGMENT_2X); sceGuDisable(GU_FOG);
    sceGumMatrixMode(GU_MODEL); sceGumLoadIdentity();
    sceGuEnable(GU_BLEND); sceGuDepthMask(GU_TRUE);
    blendNormal(); sceGuDepthOffset(20);
    drawBillboards(shadows, s);
    blendLight(); sceGuDepthOffset(0);
    drawBillboards(eyes, e);
    blendNormal(); sceGuDisable(GU_BLEND); sceGuDepthMask(GU_FALSE);
}
