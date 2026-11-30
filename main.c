// Battle Royale PSP - fan-made third-person BR for PSP homebrew (original assets)
#include <pspkernel.h>
#include <pspdisplay.h>
#include <pspctrl.h>
#include <pspgu.h>
#include <pspgum.h>
#include <math.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

PSP_MODULE_INFO("BattleRoyalePSP", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU);

static int running = 1;
static int exit_cb(int a, int b, void *c) { running = 0; return 0; }
static int cb_thread(SceSize s, void *a) {
    sceKernelRegisterExitCallback(sceKernelCreateCallback("exit", exit_cb, NULL));
    sceKernelSleepThreadCB(); return 0;
}

#define RGB(r,g,b) (0xff000000u|((b)<<16)|((g)<<8)|(r))
#define DT (1.0f/60.0f)
#define MAXW 40
#define NB 8
#define NT 110
#define NH 15
#define NC 28
#define VD 85.0f          // draw distance (keeps the big map light for PSP)
#define SKY RGB(120,190,255)
#define SHIPY 140.0f

typedef struct { float x, z; } V2;
typedef struct { float x, z, hp, cd; int alive; } Bot;
typedef struct { float x, z; int open; } Chest;
typedef struct { int type, rar, ammo; } Slot;
typedef struct { const char *name, *sn; float dmg, cd, range; int pellets; float spread; int give; } Wpn;

static const Wpn wt[6] = {
    {"PICKAXE", "PICK", 20, 0.50f,   3.5f, 1, 0.00f,  0},
    {"PISTOL",  "PIST", 16, 0.35f,  45.0f, 1, 0.02f, 30},
    {"ASSAULT RIFLE", "AR", 11, 0.13f, 55.0f, 1, 0.04f, 60},
    {"SHOTGUN", "SHOT",  9, 0.90f,  20.0f, 6, 0.12f, 16},
    {"SMG",     "SMG",   6, 0.07f,  38.0f, 1, 0.07f, 90},
    {"SNIPER",  "SNIP", 75, 1.40f, 100.0f, 1, 0.00f, 10}};
static const unsigned rcol[5] = {RGB(170,170,170), RGB(80,200,80), RGB(60,140,255), RGB(180,80,230), RGB(255,190,30)};
static const unsigned skins[5] = {RGB(40,90,230), RGB(230,60,60), RGB(60,200,90), RGB(240,190,40), RGB(180,70,220)};
static const char *tname[5] = {"FROST PEAK", "DUST GULCH", "LAKESIDE", "PINE HOLLOW", "CENTRAL CITY"};
static const float tpos[5][2] = {{-55,50}, {55,-50}, {48,12}, {-45,-38}, {-8,-8}};
static const int modebots[3] = {8, 5, 3};
static const char *modename[3] = {"SOLO", "DUO", "SQUAD"};
static const int ulv[3] = {1, 2, 3}, shopcost[4] = {100, 200, 40, 60}, chgoal[4] = {3, 5, 10, 1};
static const char *shopname[4] = {"GOLD SKIN", "PURPLE SKIN", "HEAL PACK", "SHIELD PACK"};
static const char *chname[4] = {"OPEN 3 CHESTS", "ELIMINATE 5 BOTS", "BUILD 10 WALLS", "WIN A MATCH"};
static const float mtn[3][2] = {{-72,12}, {68,58}, {-18,-74}};          // mountains (solid)
static const float ruin[3][2] = {{-20,-45}, {40,-25}, {70,10}};         // abandoned ruins
static const float sec[6][2] = {{-72,27}, {68,73}, {-18,-60}, {-20,-45}, {40,-25}, {70,10}};  // secret chests

static char list[0x80000] __attribute__((aligned(64)));
static float cube[36][3];
static V2 trees[NT], houses[NH], walls[MAXW];
static Chest chests[NC];
static Bot bots[NB];
static Slot inv[4];
static int nwalls, wallnext, cur, msgtype, msgrar;
static float px, py, pz, pvy, hp, cam, storm, shootcd, buildcd, flash, msgt, tx, tz, mt, cfx, cfz;
static int level = 1, xp, matchxp, bandage, medkit, curtown = -1;
static float walkph, spd;
static int phase; static float shipx, shipz, shipdx, shipdz;
static int state, menu = 1, tab, mode, nbots = 8, skin, mapopen;
static int coins, matches, wins, kills, chestsopened, wallsbuilt, chp[4], chdone, skinown, packheal, packshield;
static int camspeed = 2, fogon = 1, shieldp, paused, pausesel, invopen, invsel, shopsel, setsel, resetarm, lastcoins, laststorm = 120;
static float shield, shopmt; static const char *shopmsg = "";
typedef struct { char t[32]; unsigned col; float ttl; } Ntf;
static Ntf ntf[4];

// 5x7 pixel font: A-Z then 0-9
static const unsigned char font[36][7] = {
{0x0E,0x11,0x11,0x1F,0x11,0x11,0x11},{0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E},{0x0E,0x11,0x10,0x10,0x10,0x11,0x0E},
{0x1E,0x11,0x11,0x11,0x11,0x11,0x1E},{0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F},{0x1F,0x10,0x10,0x1E,0x10,0x10,0x10},
{0x0E,0x11,0x10,0x17,0x11,0x11,0x0F},{0x11,0x11,0x11,0x1F,0x11,0x11,0x11},{0x0E,0x04,0x04,0x04,0x04,0x04,0x0E},
{0x07,0x02,0x02,0x02,0x02,0x12,0x0C},{0x11,0x12,0x14,0x18,0x14,0x12,0x11},{0x10,0x10,0x10,0x10,0x10,0x10,0x1F},
{0x11,0x1B,0x15,0x15,0x11,0x11,0x11},{0x11,0x19,0x15,0x13,0x11,0x11,0x11},{0x0E,0x11,0x11,0x11,0x11,0x11,0x0E},
{0x1E,0x11,0x11,0x1E,0x10,0x10,0x10},{0x0E,0x11,0x11,0x11,0x15,0x12,0x0D},{0x1E,0x11,0x11,0x1E,0x14,0x12,0x11},
{0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E},{0x1F,0x04,0x04,0x04,0x04,0x04,0x04},{0x11,0x11,0x11,0x11,0x11,0x11,0x0E},
{0x11,0x11,0x11,0x11,0x11,0x0A,0x04},{0x11,0x11,0x11,0x15,0x15,0x15,0x0A},{0x11,0x11,0x0A,0x04,0x0A,0x11,0x11},
{0x11,0x11,0x0A,0x04,0x04,0x04,0x04},{0x1F,0x01,0x02,0x04,0x08,0x10,0x1F},
{0x0E,0x11,0x13,0x15,0x19,0x11,0x0E},{0x04,0x0C,0x04,0x04,0x04,0x04,0x0E},{0x0E,0x11,0x01,0x02,0x04,0x08,0x1F},
{0x1F,0x02,0x04,0x02,0x01,0x11,0x0E},{0x02,0x06,0x0A,0x12,0x1F,0x02,0x02},{0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E},
{0x06,0x08,0x10,0x1E,0x11,0x11,0x0E},{0x1F,0x01,0x02,0x04,0x08,0x08,0x08},{0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E},
{0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C}};

static void make_cube(void) {
    static const int f[6][4] = {{0,1,2,3},{5,4,7,6},{4,0,3,7},{1,5,6,2},{3,2,6,7},{4,5,1,0}};
    static const int q[6] = {0,1,2,0,2,3};
    int n = 0;
    for (int i = 0; i < 6; i++) for (int k = 0; k < 6; k++) {
        int c = f[i][q[k]];
        cube[n][0] = (c & 1 ? 0.5f : -0.5f); cube[n][1] = (c & 2 ? 0.5f : -0.5f); cube[n][2] = (c & 4 ? 0.5f : -0.5f);
        n++;
    }
}
static void box(float x, float y, float z, float sx, float sy, float sz, unsigned col) {
    ScePspFVector3 t = {x, y, z}, s = {sx, sy, sz};
    sceGumMatrixMode(GU_MODEL); sceGumLoadIdentity();
    sceGumTranslate(&t); sceGumScale(&s);
    sceGuColor(col);
    sceGumDrawArray(GU_TRIANGLES, GU_VERTEX_32BITF | GU_TRANSFORM_3D, 36, 0, cube);
}
static void boxship(float yaw, float lx, float ly, float lz, float sx, float sy, float sz, unsigned col) {
    ScePspFVector3 t = {shipx, SHIPY, shipz}, l = {lx, ly, lz}, s = {sx, sy, sz};
    sceGumMatrixMode(GU_MODEL); sceGumLoadIdentity();
    sceGumTranslate(&t); sceGumRotateY(yaw); sceGumTranslate(&l); sceGumScale(&s);
    sceGuColor(col);
    sceGumDrawArray(GU_TRIANGLES, GU_VERTEX_32BITF | GU_TRANSFORM_3D, 36, 0, cube);
}
static void rect(float x, float y, float w, float h, unsigned col) {
    float *v = sceGuGetMemory(6 * sizeof(float));
    v[0]=x; v[1]=y; v[2]=0; v[3]=x+w; v[4]=y+h; v[5]=0;
    sceGuColor(col);
    sceGuDrawArray(GU_SPRITES, GU_VERTEX_32BITF | GU_TRANSFORM_2D, 2, 0, v);
}
static void text_raw(float x, float y, float sc, const char *t, unsigned col) {
    for (; *t; t++, x += 6 * sc) {
        int g = -1;
        if (*t >= 'A' && *t <= 'Z') g = *t - 'A'; else if (*t >= '0' && *t <= '9') g = 26 + *t - '0';
        if (g < 0) continue;
        for (int r = 0; r < 7; r++) {
            int c = 0;
            while (c < 5) {
                if (font[g][r] & (0x10 >> c)) {
                    int e = c; while (e < 5 && (font[g][r] & (0x10 >> e))) e++;
                    rect(x + c * sc, y + r * sc, (e - c) * sc, sc, col);
                    c = e;
                } else c++;
            }
        }
    }
}
static void text(float x, float y, float sc, const char *t, unsigned col) {
    text_raw(x + sc, y + sc, sc, t, 0xaa000000); text_raw(x, y, sc, t, col);
}
static float rnd(float a, float b) { return a + (b - a) * (rand() / (float)RAND_MAX); }

static void notify(const char *t, unsigned col) {
    for (int i = 3; i > 0; i--) ntf[i] = ntf[i - 1];
    strncpy(ntf[0].t, t, 31); ntf[0].t[31] = 0; ntf[0].col = col; ntf[0].ttl = 3;
}
typedef struct { int magic, level, xp, skin, coins, matches, wins, kills, chests, walls, chp[4], chdone, skinown, packheal, packshield, camspeed, fogon; } Save;
static void save_game(void) {
    Save v = {0x42525031, level, xp, skin, coins, matches, wins, kills, chestsopened, wallsbuilt, {chp[0], chp[1], chp[2], chp[3]}, chdone, skinown, packheal, packshield, camspeed, fogon};
    FILE *f = fopen("brpsp.sav", "wb"); if (f) { fwrite(&v, sizeof v, 1, f); fclose(f); }
}
static void load_game(void) {
    Save v; FILE *f = fopen("brpsp.sav", "rb"); if (!f) return;
    if (fread(&v, sizeof v, 1, f) == 1 && v.magic == 0x42525031 && v.level >= 1 && v.level < 1000) {
        level = v.level; xp = v.xp; skin = (v.skin >= 0 && v.skin < 5) ? v.skin : 0; coins = v.coins; matches = v.matches;
        wins = v.wins; kills = v.kills; chestsopened = v.chests; wallsbuilt = v.walls;
        for (int i = 0; i < 4; i++) chp[i] = v.chp[i];
        chdone = v.chdone; skinown = v.skinown; packheal = v.packheal; packshield = v.packshield;
        camspeed = (v.camspeed >= 1 && v.camspeed <= 3) ? v.camspeed : 2; fogon = v.fogon ? 1 : 0;
    }
    fclose(f);
}
static void add_xp(int n) {
    xp += n; matchxp += n;
    while (xp >= 100 * level) { xp -= 100 * level; level++; coins += 25; notify("LEVEL UP", RGB(255,225,20)); }
    save_game();
}
static void add_prog(int i, int n) {            // daily challenge progress
    if (chdone & (1 << i)) return;
    chp[i] += n;
    if (chp[i] >= chgoal[i]) { chp[i] = chgoal[i]; chdone |= 1 << i; notify("CHALLENGE COMPLETE", RGB(255,225,20)); add_xp(100); }
}
static void draw_char(float x, float y, float z, float fx, float fz, unsigned sk, float ph, float sp, int air, unsigned gun, int hasgun) {
    float rx = -fz, rz = fx, bob = sinf(mt * 2) * 0.03f * (1 - sp);
    float sw = air ? 0 : sinf(ph) * 0.45f * sp, ly = air ? 0.7f : 0.4f, ay = air ? 0.5f : 0;
    box(x + rx * 0.22f + fx * sw, y + ly, z + rz * 0.22f + fz * sw, 0.38f, 0.8f, 0.38f, RGB(50,50,70));   // legs
    box(x - rx * 0.22f - fx * sw, y + ly, z - rz * 0.22f - fz * sw, 0.38f, 0.8f, 0.38f, RGB(50,50,70));
    box(x, y + 1.3f + bob, z, 0.9f, 1.0f, 0.7f, sk);                                                         // torso
    box(x, y + 2.1f + bob, z, 0.7f, 0.7f, 0.7f, RGB(240,200,160));                                          // head
    box(x, y + 2.35f + bob, z, 0.78f, 0.18f, 0.78f, RGB(40,40,50));                                         // headband
    box(x - fx * 0.5f, y + 1.35f + bob, z - fz * 0.5f, 0.6f, 0.9f, 0.5f, RGB(90,70,40));                    // backpack
    box(x - rx * 0.62f + fx * sw * 0.8f, y + 1.3f + bob + ay, z - rz * 0.62f + fz * sw * 0.8f, 0.3f, 0.9f, 0.3f, sk);
    if (hasgun) box(x + rx * 0.5f + fx * 0.7f, y + 1.3f + bob, z + rz * 0.5f + fz * 0.7f, 0.2f, 0.2f, 0.9f, gun);
    box(x + rx * 0.62f - fx * sw * 0.8f, y + 1.3f + bob + ay, z + rz * 0.62f - fz * sw * 0.8f, 0.3f, 0.9f, 0.3f, sk);
}

static int in_wall(float x, float z, float r) {
    for (int i = 0; i < nwalls; i++)
        if (fabsf(x - walls[i].x) < 1.5f + r && fabsf(z - walls[i].z) < 1.5f + r) return 1;
    return 0;
}
static int in_house(float x, float z, float r) {
    for (int i = 0; i < NH; i++)
        if (fabsf(x - houses[i].x) < 3 + r && fabsf(z - houses[i].z) < 3 + r) return 1;
    for (int i = 0; i < 3; i++)
        if (fabsf(x - mtn[i][0]) < 11 + r && fabsf(z - mtn[i][1]) < 11 + r) return 1;
    return 0;
}
static int blocked(float x, float z) { return in_wall(x, z, 0) || in_house(x, z, 0); }
static int los_blocked(float x1, float z1, float x2, float z2) {
    float dx = x2 - x1, dz = z2 - z1, d = sqrtf(dx*dx + dz*dz);
    for (float t = 0; t < d; t += 0.5f) if (blocked(x1 + dx*t/d, z1 + dz*t/d)) return 1;
    return 0;
}
static int vis(float x, float z) {          // distance + behind-camera culling
    float dx = x - px, dz = z - pz;
    return dx*dx + dz*dz < VD*VD && dx*cfx + dz*cfz > -8;
}
static int near_chest(void) {
    for (int i = 0; i < NC; i++)
        if (!chests[i].open && (chests[i].x-px)*(chests[i].x-px) + (chests[i].z-pz)*(chests[i].z-pz) < 9) return i;
    return -1;
}

static void give_weapon(int t, int r) {
    { char nb[40]; sprintf(nb, "GOT %s", wt[t].name); notify(nb, rcol[r]); }
    for (int i = 1; i < 4; i++) if (inv[i].type == t) {
        if (r > inv[i].rar) inv[i].rar = r; inv[i].ammo += wt[t].give; return; }
    int s = -1;
    for (int i = 1; i < 4; i++) if (inv[i].type < 0) { s = i; break; }
    if (s < 0) s = cur ? cur : 1;
    inv[s].type = t; inv[s].rar = r; inv[s].ammo = wt[t].give; cur = s;
}
static void open_chest(int c) {
    chests[c].open = 1; add_xp(20);
    if (rand() % 100 < 45) bandage += 1 + rand() % 3;
    if (rand() % 100 < 15) medkit++;
    if (rand() % 100 < 35) shieldp++;
    chestsopened++; add_prog(0, 1);
    int r = rand() % 100, rar = r < 45 ? 0 : r < 75 ? 1 : r < 92 ? 2 : r < 98 ? 3 : 4;
    if (c >= 22 && rar < 2) rar = 2 + rand() % 3;      // secret chests: better loot
    give_weapon(1 + rand() % 5, rar);
    for (int i = 1; i < 4; i++) if (inv[i].type > 0) inv[i].ammo += wt[inv[i].type].give / 2;
}
static void fire(void) {
    Slot *s = &inv[cur]; const Wpn *w = &wt[s->type];
    if (s->type && s->ammo <= 0) return;
    if (s->type) s->ammo--;
    shootcd = w->cd; flash = 0.08f;
    float dmg = w->dmg * (1 + 0.15f * s->rar);
    for (int p = 0; p < w->pellets; p++) {
        float a = cam + rnd(-w->spread, w->spread), dx = sinf(a), dz = cosf(a);
        tx = px; tz = pz;
        for (float t = 1; t < w->range; t += 0.5f) {
            float x = px + dx * t, z = pz + dz * t; tx = x; tz = z;
            if (blocked(x, z)) break;
            int hit = 0;
            for (int i = 0; i < nbots; i++) if (bots[i].alive && (bots[i].x-x)*(bots[i].x-x) + (bots[i].z-z)*(bots[i].z-z) < 1.2f) {
                bots[i].hp -= dmg; if (bots[i].hp <= 0) { bots[i].alive = 0; add_xp(50); kills++; add_prog(1, 1); notify("ELIMINATED BOT", RGB(255,120,120)); } hit = 1; break; }
            if (hit) break;
        }
    }
}

static void reset(void) {
    srand(sceKernelGetSystemTimeLow());
    nwalls = wallnext = mapopen = 0; hp = 100; storm = 120; state = 0; flash = msgt = 0;
    px = pz = py = pvy = cam = 0;
    for (int i = 0; i < 4; i++) { inv[i].type = -1; inv[i].rar = 0; inv[i].ammo = 0; }
    inv[0].type = 0; cur = 0;
    for (int i = 0; i < NH; i++) {                      // houses grouped into named towns
        static const float off[3][2] = {{-9,-3}, {9,-3}, {0,10}};
        houses[i].x = tpos[i / 3][0] + off[i % 3][0] + rnd(-1.5f, 1.5f);
        houses[i].z = tpos[i / 3][1] + off[i % 3][1] + rnd(-1.5f, 1.5f);
    }
    matchxp = bandage = medkit = shieldp = paused = invopen = 0; shield = 0; laststorm = 120;
    for (int i = 0; i < NC; i++) {
        chests[i].open = 0;
        if (i < NH) { chests[i].x = houses[i].x + 4.6f; chests[i].z = houses[i].z; }
        else if (i >= 22) { chests[i].x = sec[i - 22][0]; chests[i].z = sec[i - 22][1]; }
        else do { chests[i].x = rnd(-80,80); chests[i].z = rnd(-80,80); } while (in_house(chests[i].x, chests[i].z, 2));
    }
    for (int i = 0; i < NT; i++) { trees[i].x = rnd(-86,86); trees[i].z = rnd(-86,86); }
    for (int i = 0; i < nbots; i++) {
        do { bots[i].x = rnd(-80,80); bots[i].z = rnd(-80,80); } while (in_house(bots[i].x, bots[i].z, 1) || (fabsf(bots[i].x) < 20 && fabsf(bots[i].z) < 20));
        bots[i].hp = 60; bots[i].cd = rnd(1,3); bots[i].alive = 1;
    }
    // drop ship flies across the island on a random line
    float a = rnd(0, 6.2832f), off = rnd(-35, 35);
    shipdx = cosf(a) * 16; shipdz = sinf(a) * 16;
    shipx = -cosf(a) * 105 - sinf(a) * off; shipz = -sinf(a) * 105 + cosf(a) * off;
    cam = atan2f(shipdx, shipdz); px = shipx; pz = shipz; py = SHIPY; phase = 1;
}

static float camrate(void) { return 1.0f + 0.7f * camspeed; }
static int skin_owned(int i) { return i < 3 ? level >= ulv[i] : (skinown >> i) & 1; }
static void damage(float d) {                       // shield absorbs damage first
    if (shield > 0) { float t = d < shield ? d : shield; shield -= t; d -= t; }
    hp -= d;
}
static void use_item(int k) {
    if (k == 4 && bandage && hp < 100) { bandage--; hp += 15; }
    else if (k == 5 && medkit && hp < 100) { medkit--; hp += 50; }
    else if (k == 6 && shieldp && shield < 100) { shieldp--; shield += 50; }
    if (hp > 100) hp = 100;
    if (shield > 100) shield = 100;
}
static void start_match(void) {
    nbots = modebots[mode]; reset(); matches++;
    if (chdone == 15) { for (int i = 0; i < 4; i++) chp[i] = 0; chdone = 0; }   // new daily set
    if (packheal > 0) { bandage = 3; packheal--; }
    if (packshield > 0) { shield = 50; packshield--; }
    menu = 0; save_game();
}
static void end_match(int win) {
    state = win ? 1 : 2;
    if (win) { wins++; add_xp(200); add_prog(3, 1); }
    lastcoins = matchxp / 2; coins += lastcoins; save_game();
}
static void reset_progress(void) {
    level = 1; xp = 0; skin = 0; coins = matches = wins = kills = chestsopened = wallsbuilt = chdone = skinown = packheal = packshield = 0;
    for (int i = 0; i < 4; i++) chp[i] = 0;
    save_game();
}
static void menu_input(unsigned p) {
    if (p & PSP_CTRL_LTRIGGER) { tab = (tab + 6) % 7; resetarm = 0; }
    if (p & PSP_CTRL_RTRIGGER) { tab = (tab + 1) % 7; resetarm = 0; }
    int ud = ((p & PSP_CTRL_DOWN) ? 1 : 0) - ((p & PSP_CTRL_UP) ? 1 : 0);
    int lr = ((p & PSP_CTRL_RIGHT) ? 1 : 0) - ((p & PSP_CTRL_LEFT) ? 1 : 0);
    if (tab == 0) {
        mode = (mode + 3 + ud) % 3;
        if (p & PSP_CTRL_CROSS) start_match();
    } else if (tab == 3) {
        if (lr) { int n = skin; do n = (n + 5 + lr) % 5; while (!skin_owned(n)); skin = n; save_game(); }
    } else if (tab == 4) {
        shopsel = (shopsel + 4 + ud) % 4;
        if (p & PSP_CTRL_CROSS) {
            shopmt = 2;
            if (shopsel < 2 && ((skinown >> (3 + shopsel)) & 1)) shopmsg = "OWNED";
            else if (coins < shopcost[shopsel]) shopmsg = "NOT ENOUGH COINS";
            else {
                coins -= shopcost[shopsel]; shopmsg = "BOUGHT";
                if (shopsel < 2) skinown |= 1 << (3 + shopsel); else if (shopsel == 2) packheal++; else packshield++;
                save_game();
            }
        }
    } else if (tab == 6) {
        setsel = (setsel + 3 + ud) % 3;
        if (ud) resetarm = 0;
        if (lr && setsel == 0) { camspeed += lr; if (camspeed < 1) camspeed = 1; if (camspeed > 3) camspeed = 3; save_game(); }
        if (lr && setsel == 1) { fogon ^= 1; save_game(); }
        if ((p & PSP_CTRL_CROSS) && setsel == 2) { if (resetarm) { reset_progress(); resetarm = 0; } else resetarm = 1; }
    }
}

static void update(SceCtrlData *pad, SceCtrlData *old) {
    unsigned p = pad->Buttons & ~old->Buttons;
    int ud = ((p & PSP_CTRL_DOWN) ? 1 : 0) - ((p & PSP_CTRL_UP) ? 1 : 0);
    if (menu) { if (shopmt > 0) shopmt -= DT; menu_input(p); return; }
    if (p & PSP_CTRL_SELECT) mapopen ^= 1;
    if (state) { if (p & PSP_CTRL_CROSS) start_match(); if (p & PSP_CTRL_CIRCLE) menu = 1; return; }
    if (paused) {
        pausesel = (pausesel + 3 + ud) % 3;
        if (p & (PSP_CTRL_START | PSP_CTRL_CIRCLE)) paused = 0;
        if (p & PSP_CTRL_CROSS) { if (pausesel == 1) mapopen = 1; if (pausesel == 2) menu = 1; paused = 0; }
        return;
    }
    if (invopen) {
        invsel = (invsel + 7 + ud) % 7;
        if (p & (PSP_CTRL_CIRCLE | PSP_CTRL_TRIANGLE)) invopen = 0;
        if (p & PSP_CTRL_CROSS) { if (invsel < 4) { if (inv[invsel].type >= 0) cur = invsel; } else use_item(invsel); }
        return;
    }
    if (p & PSP_CTRL_START) { paused = 1; pausesel = 0; return; }
    if (p & PSP_CTRL_TRIANGLE) { invopen = 1; invsel = cur; return; }
    for (int i = 0; i < 4; i++) if (ntf[i].ttl > 0) ntf[i].ttl -= DT;
    if (pad->Buttons & PSP_CTRL_LEFT)  cam -= camrate() * DT;
    if (pad->Buttons & PSP_CTRL_RIGHT) cam += camrate() * DT;
    float lx = (pad->Lx - 128) / 128.0f, ly = (pad->Ly - 128) / 128.0f;
    if (fabsf(lx) < 0.2f) lx = 0;
    if (fabsf(ly) < 0.2f) ly = 0;
    float fx = sinf(cam), fz = cosf(cam), rx = -cosf(cam), rz = sinf(cam);

    if (phase) {                                   // drop ship / freefall / glider
        if (phase == 1) {
            shipx += shipdx * DT; shipz += shipdz * DT;
            px = shipx; pz = shipz; py = SHIPY;
            if ((p & PSP_CTRL_CROSS) || (shipx * shipdx + shipz * shipdz) / 16 > 100) phase = 2;
        } else {
            float sp = phase == 2 ? 16 : 11;
            px += (fx * -ly + rx * lx) * sp * DT; pz += (fz * -ly + rz * lx) * sp * DT;
            if (px > 95) px = 95; if (px < -95) px = -95;
            if (pz > 95) pz = 95; if (pz < -95) pz = -95;
            py -= (phase == 2 ? 40 : 6) * DT;
            if (phase == 2 && ((p & PSP_CTRL_CROSS) || py < 35)) phase = 3;
            if (py <= 0) {
                py = 0; pvy = 0; phase = 0;
                if (px > 88) px = 88; if (px < -88) px = -88;
                if (pz > 88) pz = 88; if (pz < -88) pz = -88;
                while (in_house(px, pz, 0.6f)) px += 1;
            }
        }
        return;
    }

    float mx = (fx * -ly + rx * lx) * 9 * DT, mz = (fz * -ly + rz * lx) * 9 * DT;
    spd = sqrtf(lx*lx + ly*ly); if (spd > 1) spd = 1; walkph += spd * 12 * DT;
    if (!in_wall(px + mx, pz, 0.6f) && !in_house(px + mx, pz, 0.6f)) px += mx;
    if (!in_wall(px, pz + mz, 0.6f) && !in_house(px, pz + mz, 0.6f)) pz += mz;
    if (px > 88) px = 88; if (px < -88) px = -88; if (pz > 88) pz = 88; if (pz < -88) pz = -88;
    curtown = -1;
    for (int t = 0; t < 5; t++) if ((tpos[t][0]-px)*(tpos[t][0]-px) + (tpos[t][1]-pz)*(tpos[t][1]-pz) < 22*22) curtown = t;
    if ((pad->Buttons & PSP_CTRL_CROSS) && py <= 0.01f) pvy = 8;
    pvy -= 22 * DT; py += pvy * DT; if (py < 0) { py = 0; pvy = 0; }
    shootcd -= DT; buildcd -= DT; if (flash > 0) flash -= DT;

    if (ud) { int d = ud < 0 ? 1 : 3; do cur = (cur + d) % 4; while (inv[cur].type < 0); }
    if (p & PSP_CTRL_SQUARE) { int c = near_chest(); if (c >= 0) open_chest(c); }
    if ((pad->Buttons & PSP_CTRL_LTRIGGER) && buildcd <= 0) {          // L: build wall
        float bx = floorf((px + fx * 4) / 3 + 0.5f) * 3, bz = floorf((pz + fz * 4) / 3 + 0.5f) * 3;
        if (!in_wall(bx, bz, 0) && !in_house(bx, bz, 0) && fabsf(bx - px) > 2.2f) {
            walls[wallnext].x = bx; walls[wallnext].z = bz;
            wallnext = (wallnext + 1) % MAXW; if (nwalls < MAXW) nwalls++;
            buildcd = 0.3f; wallsbuilt++; add_prog(2, 1);
        }
    }
    if ((pad->Buttons & PSP_CTRL_RTRIGGER) && shootcd <= 0) fire();     // R: fire

    if (storm > 6) storm -= 0.8f * DT;
    if ((int)storm / 20 < laststorm / 20) notify("STORM CLOSING", RGB(200,100,255));
    laststorm = (int)storm;
    if (sqrtf(px*px + pz*pz) > storm) damage(3 * DT);
    int left = 0;
    for (int i = 0; i < nbots; i++) {
        Bot *b = &bots[i]; if (!b->alive) continue; left++;
        float dx = px - b->x, dz = pz - b->z, d = sqrtf(dx*dx + dz*dz) + 0.001f;
        int out = sqrtf(b->x*b->x + b->z*b->z) > storm;
        if (out) { dx = -b->x; dz = -b->z; d = sqrtf(dx*dx + dz*dz) + 0.001f; }
        if (d > 9 || out) {
            float nx = b->x + dx / d * 4 * DT, nz = b->z + dz / d * 4 * DT;
            if (!blocked(nx, nz) && fabsf(nx) < 88 && fabsf(nz) < 88) { b->x = nx; b->z = nz; }
        }
        b->cd -= DT;
        float dp = sqrtf((px-b->x)*(px-b->x) + (pz-b->z)*(pz-b->z));
        if (b->cd <= 0 && dp < 28) {
            b->cd = rnd(1.0f, 2.0f);
            if (!los_blocked(b->x, b->z, px, pz) && rand() % 2) damage(8);
        }
    }
    if (hp <= 0) end_match(0); else if (left == 0) end_match(1);
}

static void mrect2(float x0, float y0, float size, float cx, float cz, float w, float h, unsigned col) {
    float k = size / 200.0f;
    rect(x0 + size / 2 + (cx - w / 2) * k, y0 + size / 2 - (cz + h / 2) * k, w * k, h * k, col);
}
static void mrect(float x0, float y0, float size, float cx, float cz, float w, unsigned col) { mrect2(x0, y0, size, cx, cz, w, w, col); }
static void draw_map(float x0, float y0, float size) {
    rect(x0 - 2, y0 - 2, size + 4, size + 4, RGB(255,255,255));
    rect(x0, y0, size, size, RGB(30,70,160));
    mrect(x0, y0, size, 0, 0, 180, RGB(70,170,60));
    mrect(x0, y0, size, -55, 55, 60, RGB(235,240,255));
    mrect(x0, y0, size, 55, -55, 60, RGB(230,200,130));
    mrect(x0, y0, size, 30, 30, 24, RGB(40,110,220));
    mrect2(x0, y0, size, 30, 62, 6, 60, RGB(40,110,220));
    mrect2(x0, y0, size, 8, 30, 36, 6, RGB(40,110,220));
    mrect2(x0, y0, size, 0, 0, 120, 3, RGB(115,115,125));
    mrect2(x0, y0, size, 0, 0, 3, 100, RGB(115,115,125));
    mrect2(x0, y0, size, 30, 62, 60, 3, RGB(115,115,125));
    mrect2(x0, y0, size, 0, 30, 5, 8, RGB(140,95,50));
    mrect2(x0, y0, size, 30, 62, 8, 5, RGB(140,95,50));
    for (int i = 0; i < 3; i++) { mrect(x0, y0, size, mtn[i][0], mtn[i][1], 22, RGB(120,115,110)); mrect(x0, y0, size, ruin[i][0], ruin[i][1], 7, RGB(90,90,100)); }
    for (int i = 0; i < NH; i++) mrect(x0, y0, size, houses[i].x, houses[i].z, 9, RGB(150,100,60));
    for (int i = 0; i < NC; i++) if (!chests[i].open) mrect(x0, y0, size, chests[i].x, chests[i].z, 6, RGB(255,200,30));
    for (int i = 0; i < 56; i++) { float a = i * 6.2832f / 56; mrect(x0, y0, size, cosf(a) * storm, sinf(a) * storm, 6, RGB(190,70,230)); }
    if (phase == 1) mrect(x0, y0, size, shipx, shipz, 12, RGB(255,225,20));
    mrect(x0, y0, size, px, pz, 8, RGB(255,255,255));
    if (size > 150) for (int t = 0; t < 5; t++)
        text(x0 + size / 2 + tpos[t][0] * size / 200 - strlen(tname[t]) * 3, y0 + size / 2 - tpos[t][1] * size / 200 - 16, 1, tname[t], RGB(255,255,255));
}

static void panel(float x, float y, float w, float h) { rect(x, y, w, h, 0xaa000000); }
static void render_menu(void) {
    char buf[48];
    mt += DT;
    sceGuStart(GU_DIRECT, list);
    sceGuClearColor(RGB(12,22,60)); sceGuClearDepth(0);
    sceGuClear(GU_COLOR_BUFFER_BIT | GU_DEPTH_BUFFER_BIT);
    sceGuDisable(GU_CULL_FACE); sceGuDisable(GU_TEXTURE_2D); sceGuDisable(GU_DEPTH_TEST); sceGuDisable(GU_FOG);
    for (int i = 0; i < 17; i++) rect(0, i * 16, 480, 16, RGB(12 + i, 22 + i * 2, 60 + i * 4));
    sceGuClear(GU_DEPTH_BUFFER_BIT);
    sceGuEnable(GU_DEPTH_TEST);
    float a = sinf(mt * 0.6f) * 0.4f, bob = sinf(mt * 2.0f) * 0.04f;
    sceGumMatrixMode(GU_PROJECTION); sceGumLoadIdentity();
    sceGumPerspective(55.0f, 480.0f / 272.0f, 0.5f, 100.0f);
    ScePspFVector3 eye = {sinf(a) * 7, 2.4f, cosf(a) * 7}, ctr = {0, 1.4f, 0}, up = {0, 1, 0};
    sceGumMatrixMode(GU_VIEW); sceGumLoadIdentity(); sceGumLookAt(&eye, &ctr, &up);
    box(0, -0.15f, 0, 4.4f, 0.3f, 4.4f, RGB(60,70,90));
    box(0, 0.03f, 0, 3.2f, 0.06f, 3.2f, RGB(60,210,255));
    draw_char(0, bob, 0, 0, 1, skins[skin], mt * 3, 0, 0, RGB(60,60,60), 1);
    sceGuDisable(GU_DEPTH_TEST);
    sceGuEnable(GU_BLEND); sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, GU_ONE_MINUS_SRC_ALPHA, 0, 0);
    rect(0, 0, 480, 26, RGB(10,18,50));
    text(12, 6, 2, "BATTLE ROYALE", RGB(255,255,255));
    sprintf(buf, "COINS %d", coins); text(470 - strlen(buf) * 6, 10, 1, buf, RGB(255,225,20));
    rect(0, 26, 480, 22, RGB(14,26,70));
    static const char *tabs[7] = {"PLAY", "BATTLE PASS", "CHALLENGES", "LOCKER", "ITEM SHOP", "PROFILE", "SETTINGS"};
    float tx0 = 16;
    for (int i = 0; i < 7; i++) {
        float w = strlen(tabs[i]) * 6;
        if (i == tab) rect(tx0 - 6, 26, w + 12, 22, RGB(255,225,20));
        text(tx0, 33, 1, tabs[i], i == tab ? RGB(20,20,40) : RGB(220,225,245));
        tx0 += w + 14;
    }
    text(2, 33, 1, "L", RGB(150,170,230)); text(472, 33, 1, "R", RGB(150,170,230));
    int need = 100 * level;
    if (tab == 0) {                                                   // LOBBY
        panel(10, 56, 146, 126);
        rect(10, 56, 146, 18, RGB(70,90,140)); text(16, 60, 2, "SEASON 1", RGB(255,255,255));
        sprintf(buf, "LEVEL %d", level); text(18, 82, 3, buf, RGB(255,255,255));
        rect(18, 108, 120, 6, RGB(30,40,70)); rect(18, 108, 120.0f * xp / need, 6, RGB(150,240,50));
        sprintf(buf, "XP %d OF %d", xp, need); text(18, 117, 1, buf, RGB(220,225,245));
        rect(10, 128, 146, 14, RGB(70,90,140)); text(16, 132, 1, "DAILY CHALLENGES", RGB(255,255,255));
        for (int i = 0; i < 2; i++) {
            text(16, 147 + i * 17, 1, chname[i], RGB(255,255,255));
            rect(16, 156 + i * 17, 90, 3, RGB(30,40,70)); rect(16, 156 + i * 17, 90.0f * chp[i] / chgoal[i], 3, RGB(150,240,50));
        }
        text(204, 64, 2, "PLAYER", RGB(255,255,255));
        panel(320, 112, 150, 138);
        text(330, 118, 1, "GAME MODE", RGB(180,190,220));
        text(330, 130, 3, modename[mode], RGB(255,255,255));
        rect(326, 158, 138, 16, RGB(60,90,150)); text(332, 163, 1, "UP DOWN CHANGE MODE", RGB(255,255,255));
        sprintf(buf, "BOTS %d", modebots[mode]); text(330, 182, 2, buf, RGB(255,255,255));
        rect(326, 206, 138, 36, RGB(255,225,20));
        text(334, 216, 2, "X", RGB(20,20,40)); text(360, 213, 3, "READY", RGB(20,20,40));
    } else if (tab == 1) {                                            // BATTLE PASS
        panel(10, 56, 460, 196);
        text(18, 62, 2, "BATTLE PASS SEASON 1", RGB(255,225,20));
        for (int t = 1; t <= 10; t++) {
            float x = 18 + ((t - 1) % 5) * 90, y = 90 + ((t - 1) / 5) * 70;
            int got = level >= t;
            rect(x, y, 82, 58, got ? RGB(255,225,20) : RGB(30,45,90));
            unsigned fc = got ? RGB(20,20,40) : RGB(200,210,240);
            sprintf(buf, "TIER %d", t); text(x + 6, y + 6, 1, buf, fc);
            text(x + 6, y + 24, 2, (t == 2 || t == 3) ? "SKIN" : "25 C", fc);
            text(x + 6, y + 44, 1, got ? "UNLOCKED" : "LOCKED", fc);
        }
        sprintf(buf, "YOUR LEVEL %d  LEVEL UP GIVES 25 COINS", level); text(18, 234, 1, buf, RGB(220,225,245));
    } else if (tab == 2) {                                            // CHALLENGES
        panel(10, 56, 320, 196);
        text(18, 62, 2, "DAILY CHALLENGES", RGB(255,225,20));
        for (int i = 0; i < 4; i++) {
            float y = 88 + i * 40;
            text(18, y, 2, chname[i], RGB(255,255,255));
            rect(18, y + 20, 200, 6, RGB(30,40,70)); rect(18, y + 20, 200.0f * chp[i] / chgoal[i], 6, RGB(150,240,50));
            if (chdone & (1 << i)) strcpy(buf, "DONE"); else sprintf(buf, "%d OF %d", chp[i], chgoal[i]);
            text(226, y + 19, 1, buf, RGB(220,225,245));
            text(272, y + 19, 1, "100 XP", RGB(255,225,20));
        }
    } else if (tab == 3) {                                            // LOCKER
        panel(10, 56, 300, 120);
        text(18, 62, 2, "SKIN", RGB(200,200,220));
        for (int i = 0; i < 5; i++) {
            float x = 18 + i * 56;
            if (i == skin) rect(x - 3, 87, 46, 46, RGB(255,255,255));
            rect(x, 90, 40, 40, skins[i]);
            if (!skin_owned(i)) { rect(x, 90, 40, 40, 0xcc000000); if (i < 3) { sprintf(buf, "LVL %d", ulv[i]); text(x + 3, 105, 1, buf, RGB(255,255,255)); } else text(x + 3, 105, 1, "SHOP", RGB(255,255,255)); }
        }
        text(18, 146, 1, "LEFT RIGHT CHANGE", RGB(220,220,240));
    } else if (tab == 4) {                                            // ITEM SHOP
        panel(10, 56, 320, 196);
        text(18, 62, 2, "ITEM SHOP", RGB(255,225,20));
        for (int i = 0; i < 4; i++) {
            float y = 88 + i * 34;
            if (i == shopsel) rect(14, y - 4, 312, 30, RGB(60,90,150));
            text(22, y + 4, 2, shopname[i], RGB(255,255,255));
            if (i < 2 && ((skinown >> (3 + i)) & 1)) strcpy(buf, "OWNED"); else sprintf(buf, "%d C", shopcost[i]);
            text(300 - strlen(buf) * 6, y + 7, 1, buf, RGB(255,225,20));
        }
        text(18, 230, 1, "X BUY  HEAL PACK 3 BANDAGES  SHIELD PACK 50 SHIELD", RGB(220,220,240));
        if (shopmt > 0) text(18, 218, 2, shopmsg, RGB(150,240,50));
    } else if (tab == 5) {                                            // PROFILE
        panel(10, 56, 300, 196);
        text(18, 62, 2, "PROFILE", RGB(255,225,20));
        const char *nm[7] = {"LEVEL", "XP", "MATCHES", "WINS", "ELIMINATIONS", "CHESTS", "COINS"};
        int val[7] = {level, xp, matches, wins, kills, chestsopened, coins};
        for (int i = 0; i < 7; i++) {
            text(18, 88 + i * 22, 2, nm[i], RGB(220,225,245));
            sprintf(buf, "%d", val[i]); text(290 - strlen(buf) * 12, 88 + i * 22, 2, buf, RGB(255,255,255));
        }
    } else {                                                          // SETTINGS
        panel(10, 56, 320, 196);
        text(18, 62, 2, "SETTINGS", RGB(255,225,20));
        for (int i = 0; i < 3; i++) {
            float y = 88 + i * 34;
            if (i == setsel) rect(14, y - 4, 312, 30, RGB(60,90,150));
            if (i == 0) sprintf(buf, "CAMERA SPEED %d", camspeed);
            else if (i == 1) sprintf(buf, "FOG %s", fogon ? "ON" : "OFF");
            else strcpy(buf, resetarm ? "PRESS X AGAIN" : "RESET PROGRESS");
            text(22, y + 4, 2, buf, i == 2 && resetarm ? RGB(255,120,120) : RGB(255,255,255));
        }
        text(18, 200, 1, "LEFT RIGHT CHANGE  X CONFIRM", RGB(220,220,240));
    }
    rect(0, 262, 480, 10, RGB(10,18,50));
    text(8, 264, 1, "L R TABS  UP DOWN SELECT  X OK", RGB(180,190,220));
    sceGuDisable(GU_BLEND);
    sceGuFinish(); sceGuSync(0, 0);
    sceDisplayWaitVblankStart(); sceGuSwapBuffers();
}

static void render(void) {
    if (menu) { render_menu(); return; }
    char buf[32];
    mt += DT;
    cfx = sinf(cam); cfz = cosf(cam);
    sceGuStart(GU_DIRECT, list);
    sceGuClearColor(SKY); sceGuClearDepth(0);
    sceGuClear(GU_COLOR_BUFFER_BIT | GU_DEPTH_BUFFER_BIT);
    sceGumMatrixMode(GU_PROJECTION); sceGumLoadIdentity();
    sceGumPerspective(65.0f, 480.0f / 272.0f, 0.5f, phase ? 320.0f : 150.0f);
    float cd = phase == 1 ? 22.0f : 6.5f, ch = phase == 1 ? 9.0f : 4.2f;
    ScePspFVector3 eye = {px - cfx * cd, py + ch, pz - cfz * cd};
    ScePspFVector3 ctr = {px + cfx * 6, py + (phase == 1 ? 1.0f : phase ? -8.0f : 1.2f), pz + cfz * 6};
    ScePspFVector3 up = {0, 1, 0};
    sceGumMatrixMode(GU_VIEW); sceGumLoadIdentity(); sceGumLookAt(&eye, &ctr, &up);
    sceGuDisable(GU_CULL_FACE); sceGuDisable(GU_TEXTURE_2D);
    sceGuEnable(GU_DEPTH_TEST);
    if (fogon) { float fo = py > 3 ? py : 0; sceGuFog(35.0f + fo, 95.0f + fo * 1.5f, SKY); sceGuEnable(GU_FOG); } else sceGuDisable(GU_FOG);
    box(0, -0.6f, 0, 600, 0.2f, 600, RGB(40,110,220));
    box(0, -0.1f, 0, 190, 0.2f, 190, RGB(70,170,60));
    box(-55, 0.02f, 55, 60, 0.06f, 60, RGB(235,240,255));
    box(55, 0.02f, -55, 60, 0.06f, 60, RGB(230,200,130));
    box(30, 0.03f, 30, 24, 0.06f, 24, RGB(40,110,220));
    box(30, 0.03f, 62, 6, 0.06f, 60, RGB(40,110,220));         // river south
    box(8, 0.03f, 30, 36, 0.06f, 6, RGB(40,110,220));          // river west
    box(0, 0.05f, 0, 120, 0.05f, 3, RGB(115,115,125));         // road east-west
    box(0, 0.05f, 0, 3, 0.05f, 100, RGB(115,115,125));         // road north-south
    box(30, 0.05f, 62, 60, 0.05f, 3, RGB(115,115,125));        // road to the south river
    box(0, 0.14f, 30, 5, 0.12f, 8, RGB(140,95,50));            // bridge over west river
    box(30, 0.14f, 62, 8, 0.12f, 5, RGB(140,95,50));           // bridge over south river
    for (int i = 0; i < 3; i++) {
        float mx = mtn[i][0], mz = mtn[i][1];
        if (vis(mx, mz)) {                                      // mountains
            box(mx, 2.5f, mz, 22, 5, 22, RGB(110,105,100));
            box(mx, 7.0f, mz, 15, 4, 15, RGB(130,125,120));
            box(mx, 10.5f, mz, 8, 3, 8, RGB(235,240,255));
        }
        float rx = ruin[i][0], rz = ruin[i][1];
        if (vis(rx, rz)) {                                      // abandoned ruins (open to the south)
            box(rx - 3, 0.9f, rz, 0.8f, 1.8f, 6, RGB(120,120,125));
            box(rx + 3, 0.7f, rz, 0.8f, 1.4f, 6, RGB(120,120,125));
            box(rx, 0.9f, rz + 3, 6, 1.8f, 0.8f, RGB(120,120,125));
            box(rx + 2, 2.4f, rz + 3, 0.8f, 1.2f, 0.8f, RGB(100,100,105));
        }
    }
    for (int i = 0; i < NT; i++) if (vis(trees[i].x, trees[i].z)) {
        box(trees[i].x, 1.0f, trees[i].z, 0.5f, 2, 0.5f, RGB(110,70,30));
        box(trees[i].x, 3.0f, trees[i].z, 2.2f, 2.2f, 2.2f, RGB(20,120,30));
    }
    for (int i = 0; i < NH; i++) if (vis(houses[i].x, houses[i].z)) {
        box(houses[i].x, 1.5f, houses[i].z, 6, 3, 6, RGB(200,180,140));
        box(houses[i].x, 3.4f, houses[i].z, 6.6f, 0.8f, 6.6f, RGB(170,50,40));
    }
    for (int i = 0; i < NC; i++) if (vis(chests[i].x, chests[i].z)) {
        box(chests[i].x, 0.35f, chests[i].z, 1.3f, 0.7f, 0.9f, chests[i].open ? RGB(70,50,30) : RGB(130,85,35));
        if (!chests[i].open) {
            box(chests[i].x, 0.8f, chests[i].z, 1.4f, 0.25f, 1.0f, RGB(255,200,30));
            box(chests[i].x, 4.0f, chests[i].z, 0.25f, 6, 0.25f, i >= 22 ? RGB(210,130,255) : RGB(255,235,120));
        }
    }
    for (int i = 0; i < nwalls; i++) if (vis(walls[i].x, walls[i].z)) box(walls[i].x, 1.5f, walls[i].z, 3, 3, 3, RGB(190,140,80));
    for (int i = 0; i < nbots; i++) if (bots[i].alive && vis(bots[i].x, bots[i].z)) {
        box(bots[i].x, 1.0f, bots[i].z, 0.9f, 1.6f, 0.9f, RGB(200,40,40));
        box(bots[i].x, 2.1f, bots[i].z, 0.7f, 0.7f, 0.7f, RGB(240,200,160));
    }
    if (phase) {                                                  // drop ship
        float yaw = atan2f(shipdx, shipdz);
        boxship(yaw, 0, 3.2f, 0, 4.5f, 3.5f, 13, RGB(240,240,250));
        boxship(yaw, 0, 3.2f, 0, 4.7f, 0.9f, 9, RGB(60,140,255));
        boxship(yaw, 0, 0.3f, 0.5f, 2.4f, 1.6f, 6, RGB(130,85,35));
        boxship(yaw, 0, 4.2f, -6.5f, 0.4f, 3.5f, 3, RGB(255,200,30));
        boxship(yaw, 0, 3.2f, -6.5f, 7, 0.4f, 3, RGB(255,200,30));
        boxship(yaw, 0, 0.3f, -3.8f, 0.3f, 2.2f, 0.3f, RGB(60,60,60));
    }
    unsigned sk = skins[skin];
    if (phase != 1) draw_char(px, py, pz, cfx, cfz, sk, walkph, spd, py > 0.3f, cur ? rcol[inv[cur].rar] : RGB(150,150,160), 1);
    if (phase == 3) box(px, py + 3.8f, pz, 4.5f, 0.25f, 3.5f, sk);   // glider canopy
    if (flash > 0 && cur) box(tx, 1.3f, tz, 0.4f, 0.4f, 0.4f, RGB(255,230,50));
    for (int i = 0; i < 48; i++) {
        float a = i * 6.2832f / 48;
        box(cosf(a) * storm, 6, sinf(a) * storm, 1.8f, 12, 1.8f, RGB(170,60,220));
    }
    // HUD
    sceGuDisable(GU_FOG); sceGuDisable(GU_DEPTH_TEST);
    sceGuEnable(GU_BLEND); sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, GU_ONE_MINUS_SRC_ALPHA, 0, 0);
    rect(10, 244, 104, 14, 0xaa000000); rect(12, 246, hp > 0 ? hp : 0, 10, RGB(60,220,60));
    rect(10, 231, 104, 11, 0xaa000000); rect(12, 233, shield, 7, RGB(60,150,255));
    int left = 0; for (int i = 0; i < nbots; i++) if (bots[i].alive) left++;
    sprintf(buf, "PLAYERS %d", left + 1); text(10, 10, 1, buf, RGB(255,255,255));
    for (int i = 0; i < 4; i++) {
        float x = 130 + i * 48;
        rect(x - 2, 230, 44, 28, i == cur ? RGB(255,255,255) : 0xaa000000);
        rect(x, 232, 40, 24, inv[i].type >= 0 ? rcol[inv[i].rar] : 0xaa000000);
        if (inv[i].type >= 0) {
            text(x + 3, 235, 1, wt[inv[i].type].sn, RGB(20,20,30));
            if (inv[i].type) { sprintf(buf, "%d", inv[i].ammo); text(x + 3, 246, 1, buf, RGB(20,20,30)); }
        }
    }
    if (!phase && near_chest() >= 0) text(184, 200, 1, "SQUARE OPEN CHEST", RGB(255,225,20));
    sprintf(buf, "LVL %d", level); text(10, 26, 1, buf, RGB(255,255,255));
    sprintf(buf, "BAND %d MED %d SH %d", bandage, medkit, shieldp); text(10, 220, 1, buf, RGB(255,255,255));
    if (!phase && curtown >= 0) text(240 - strlen(tname[curtown]) * 6, 30, 2, tname[curtown], RGB(255,255,255));
    if (phase == 1) text(150, 196, 2, "X JUMP OFF", RGB(255,225,20));
    if (phase == 2) text(126, 196, 2, "X OPEN GLIDER", RGB(255,225,20));
    if (phase) { sprintf(buf, "ALT %d", (int)py); text(10, 209, 1, buf, RGB(255,255,255)); }
    for (int i = 0; i < 4; i++) if (ntf[i].ttl > 0) text(10, 42 + i * 10, 1, ntf[i].t, ntf[i].col);
    { float dd = sqrtf(px*px + pz*pz);
      if (dd > storm) text(10, 198, 1, "IN STORM", RGB(230,100,255));
      else { sprintf(buf, "ZONE %d", (int)(storm - dd)); text(10, 198, 1, buf, RGB(200,170,255)); } }
    if (paused) {
        rect(0, 0, 480, 272, 0x99000000);
        text(186, 70, 3, "PAUSED", RGB(255,255,255));
        static const char *pn[3] = {"RESUME", "MAP", "LEAVE"};
        for (int i = 0; i < 3; i++) {
            if (i == pausesel) rect(170, 116 + i * 28, 140, 24, RGB(255,225,20));
            text(182, 121 + i * 28, 2, pn[i], i == pausesel ? RGB(20,20,40) : RGB(255,255,255));
        }
    }
    if (invopen) {
        rect(0, 0, 480, 272, 0x99000000);
        text(170, 26, 2, "INVENTORY", RGB(255,255,255));
        for (int i = 0; i < 7; i++) {
            float y = 54 + i * 22; unsigned c = RGB(255,255,255);
            if (i == invsel) { rect(100, y - 3, 280, 20, RGB(255,225,20)); c = RGB(20,20,40); }
            if (i < 4) {
                if (inv[i].type < 0) { strcpy(buf, "EMPTY"); }
                else if (inv[i].type == 0) strcpy(buf, wt[0].name);
                else sprintf(buf, "%s %d", wt[inv[i].type].name, inv[i].ammo);
                if (i != invsel && inv[i].type >= 0) c = rcol[inv[i].rar];
                if (i == cur) strcat(buf, " E");
            } else if (i == 4) sprintf(buf, "BANDAGE %d", bandage);
            else if (i == 5) sprintf(buf, "MEDKIT %d", medkit);
            else sprintf(buf, "SHIELD POTION %d", shieldp);
            text(110, y, 2, buf, c);
        }
        text(150, 224, 1, "X USE OR EQUIP  O CLOSE", RGB(220,220,240));
    }
    if (mapopen && !state) {
        rect(0, 0, 480, 272, 0xcc000000);
        draw_map(115, 11, 250);
        text(190, 262, 1, "SELECT CLOSE MAP", RGB(255,255,255));
    } else draw_map(386, 8, 86);
    rect(238, 135, 4, 2, RGB(255,255,255)); rect(239, 131, 2, 10, RGB(255,255,255));
    if (sqrtf(px*px + pz*pz) > storm) rect(0, 0, 480, 6, 0xaadd22aa);
    if (state == 1) rect(0, 0, 480, 272, 0x8800cc00);
    if (state == 2) rect(0, 0, 480, 272, 0x880000cc);
    if (state == 1) text(135, 100, 5, "VICTORY", RGB(255,255,255));
    if (state == 2) text(120, 100, 4, "ELIMINATED", RGB(255,255,255));
    if (state) { sprintf(buf, "XP %d  LEVEL %d", matchxp, level); text(240 - strlen(buf) * 6, 140, 2, buf, RGB(255,255,255)); }
    if (state) { sprintf(buf, "COINS %d", lastcoins); text(240 - strlen(buf) * 6, 156, 2, buf, RGB(255,225,20)); text(174, 176, 2, "X RETRY", RGB(255,255,255)); text(174, 196, 2, "O LOBBY", RGB(255,255,255)); }
    sceGuDisable(GU_BLEND);
    sceGuFinish(); sceGuSync(0, 0);
    sceDisplayWaitVblankStart(); sceGuSwapBuffers();
}

int main(void) {
    int th = sceKernelCreateThread("cb", cb_thread, 0x11, 0xFA0, 0, NULL);
    if (th >= 0) sceKernelStartThread(th, 0, NULL);
    make_cube(); sceKernelDcacheWritebackAll();
    sceGuInit(); sceGuStart(GU_DIRECT, list);
    sceGuDrawBuffer(GU_PSM_8888, (void*)0, 512);
    sceGuDispBuffer(480, 272, (void*)0x88000, 512);
    sceGuDepthBuffer((void*)0x110000, 512);
    sceGuOffset(2048 - 240, 2048 - 136); sceGuViewport(2048, 2048, 480, 272);
    sceGuDepthRange(65535, 0); sceGuScissor(0, 0, 480, 272);
    sceGuEnable(GU_SCISSOR_TEST); sceGuDepthFunc(GU_GEQUAL); sceGuEnable(GU_DEPTH_TEST);
    sceGuShadeModel(GU_SMOOTH);
    sceGuFinish(); sceGuSync(0, 0); sceDisplayWaitVblankStart(); sceGuDisplay(GU_TRUE);
    sceCtrlSetSamplingCycle(0); sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);
    load_game(); reset();
    SceCtrlData pad, old = {0};
    while (running) {
        sceCtrlPeekBufferPositive(&pad, 1);
        update(&pad, &old); render(); old = pad;
    }
    sceGuTerm(); sceKernelExitGame(); return 0;
}
