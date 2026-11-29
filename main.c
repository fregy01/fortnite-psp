// Fortnite PSP - Chapter 1 (fan demo). Build: make  -> EBOOT.PBP
#include <pspkernel.h>
#include <pspdisplay.h>
#include <pspctrl.h>
#include <pspgu.h>
#include <pspgum.h>
#include <math.h>
#include <stdlib.h>

PSP_MODULE_INFO("FortnitePSP", 0, 1, 0);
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
#define NT 45

typedef struct { float x, z; } V2;
typedef struct { float x, z, hp, cd; int alive; } Bot;

static char list[0x40000] __attribute__((aligned(64)));
static float cube[36][3];
static V2 trees[NT], houses[6];
static V2 walls[MAXW]; static int nwalls, wallnext;
static Bot bots[NB];
static float px, py, pz, pvy, hp, cam, storm, shootcd, buildcd, flash;
static float tx, tz; static int state; // 0 play, 1 win, 2 dead

static void make_cube(void) {
    static const int f[6][4] = {{0,1,2,3},{5,4,7,6},{4,0,3,7},{1,5,6,2},{3,2,6,7},{4,5,1,0}};
    int n = 0;
    for (int i = 0; i < 6; i++) {
        static const int q[6] = {0,1,2,0,2,3};
        for (int k = 0; k < 6; k++) {
            int c = f[i][q[k]];
            cube[n][0] = (c & 1 ? 0.5f : -0.5f);
            cube[n][1] = (c & 2 ? 0.5f : -0.5f);
            cube[n][2] = (c & 4 ? 0.5f : -0.5f);
            n++;
        }
    }
}
static void box(float x, float y, float z, float sx, float sy, float sz, unsigned col) {
    ScePspFVector3 t = {x, y, z}, s = {sx, sy, sz};
    sceGumMatrixMode(GU_MODEL); sceGumLoadIdentity();
    sceGumTranslate(&t); sceGumScale(&s);
    sceGuColor(col);
    sceGumDrawArray(GU_TRIANGLES, GU_VERTEX_32BITF | GU_TRANSFORM_3D, 36, 0, cube);
}
static void rect(float x, float y, float w, float h, unsigned col) {
    float *v = sceGuGetMemory(6 * sizeof(float));
    v[0]=x; v[1]=y; v[2]=0; v[3]=x+w; v[4]=y+h; v[5]=0;
    sceGuColor(col);
    sceGuDrawArray(GU_SPRITES, GU_VERTEX_32BITF | GU_TRANSFORM_2D, 2, 0, v);
}
static float rnd(float a, float b) { return a + (b - a) * (rand() / (float)RAND_MAX); }

static int in_wall(float x, float z, float r) {
    for (int i = 0; i < nwalls; i++)
        if (fabsf(x - walls[i].x) < 1.5f + r && fabsf(z - walls[i].z) < 1.5f + r) return 1;
    return 0;
}
static int in_house(float x, float z, float r) {
    for (int i = 0; i < 6; i++)
        if (fabsf(x - houses[i].x) < 3 + r && fabsf(z - houses[i].z) < 3 + r) return 1;
    return 0;
}
static int blocked(float x, float z) { return in_wall(x, z, 0) || in_house(x, z, 0); }
static int los_blocked(float x1, float z1, float x2, float z2) {
    float dx = x2 - x1, dz = z2 - z1, d = sqrtf(dx*dx + dz*dz);
    for (float t = 0; t < d; t += 0.5f)
        if (blocked(x1 + dx*t/d, z1 + dz*t/d)) return 1;
    return 0;
}

static void reset(void) {
    srand(sceKernelGetSystemTimeLow());
    nwalls = wallnext = 0; hp = 100; storm = 75; state = 0; flash = 0;
    px = 0; pz = 0; py = 0; pvy = 0; cam = 0;
    for (int i = 0; i < 6; i++) { do { houses[i].x = rnd(-45,45); houses[i].z = rnd(-45,45); } while (fabsf(houses[i].x) < 8 && fabsf(houses[i].z) < 8); }
    for (int i = 0; i < NT; i++) { trees[i].x = rnd(-48,48); trees[i].z = rnd(-48,48); }
    for (int i = 0; i < NB; i++) {
        do { bots[i].x = rnd(-45,45); bots[i].z = rnd(-45,45); } while (in_house(bots[i].x, bots[i].z, 1) || (fabsf(bots[i].x) < 15 && fabsf(bots[i].z) < 15));
        bots[i].hp = 60; bots[i].cd = rnd(1,3); bots[i].alive = 1;
    }
}

static void update(SceCtrlData *pad, SceCtrlData *old) {
    if (state) { if (pad->Buttons & PSP_CTRL_START) reset(); return; }
    float lx = (pad->Lx - 128) / 128.0f, ly = (pad->Ly - 128) / 128.0f;
    if (fabsf(lx) < 0.2f) lx = 0; if (fabsf(ly) < 0.2f) ly = 0;
    if (pad->Buttons & (PSP_CTRL_LTRIGGER | PSP_CTRL_LEFT))  cam -= 2.0f * DT;
    if (pad->Buttons & (PSP_CTRL_RTRIGGER | PSP_CTRL_RIGHT)) cam += 2.0f * DT;
    float fx = sinf(cam), fz = cosf(cam), rx = -cosf(cam), rz = sinf(cam);
    float mx = (fx * -ly + rx * lx) * 9 * DT, mz = (fz * -ly + rz * lx) * 9 * DT;
    if (!in_wall(px + mx, pz, 0.6f) && !in_house(px + mx, pz, 0.6f)) px += mx;
    if (!in_wall(px, pz + mz, 0.6f) && !in_house(px, pz + mz, 0.6f)) pz += mz;
    if ((pad->Buttons & PSP_CTRL_CROSS) && py <= 0.01f) pvy = 8;
    pvy -= 22 * DT; py += pvy * DT; if (py < 0) { py = 0; pvy = 0; }

    shootcd -= DT; buildcd -= DT; if (flash > 0) flash -= DT;
    if ((pad->Buttons & PSP_CTRL_TRIANGLE) && buildcd <= 0) {
        float bx = floorf((px + fx * 4) / 3 + 0.5f) * 3, bz = floorf((pz + fz * 4) / 3 + 0.5f) * 3;
        if (!in_wall(bx, bz, 0) && !in_house(bx, bz, 0) && fabsf(bx - px) > 2.2f + 0.0f) {
            walls[wallnext].x = bx; walls[wallnext].z = bz;
            wallnext = (wallnext + 1) % MAXW; if (nwalls < MAXW) nwalls++;
            buildcd = 0.3f;
        }
    }
    if ((pad->Buttons & PSP_CTRL_SQUARE) && shootcd <= 0) {
        shootcd = 0.25f; tx = px; tz = pz;
        for (float t = 1; t < 50; t += 0.5f) {
            float x = px + fx * t, z = pz + fz * t; tx = x; tz = z;
            if (blocked(x, z)) break;
            int hit = 0;
            for (int i = 0; i < NB; i++) if (bots[i].alive && (bots[i].x-x)*(bots[i].x-x) + (bots[i].z-z)*(bots[i].z-z) < 1.2f) {
                bots[i].hp -= 20; if (bots[i].hp <= 0) bots[i].alive = 0; hit = 1; break; }
            if (hit) break;
        }
        flash = 0.08f;
    }
    // storm
    if (storm > 6) storm -= 0.6f * DT;
    if (sqrtf(px*px + pz*pz) > storm) hp -= 3 * DT;
    // bots
    int left = 0;
    for (int i = 0; i < NB; i++) {
        Bot *b = &bots[i]; if (!b->alive) continue; left++;
        float dx = px - b->x, dz = pz - b->z, d = sqrtf(dx*dx + dz*dz) + 0.001f;
        if (sqrtf(b->x*b->x + b->z*b->z) > storm) { dx = -b->x; dz = -b->z; d = sqrtf(dx*dx+dz*dz)+0.001f; }
        if (d > 9 || sqrtf(b->x*b->x + b->z*b->z) > storm) {
            float nx = b->x + dx / d * 4 * DT, nz = b->z + dz / d * 4 * DT;
            if (!blocked(nx, nz)) { b->x = nx; b->z = nz; }
        }
        b->cd -= DT;
        float dp = sqrtf((px-b->x)*(px-b->x) + (pz-b->z)*(pz-b->z));
        if (b->cd <= 0 && dp < 28) {
            b->cd = rnd(1.0f, 2.0f);
            if (!los_blocked(b->x, b->z, px, pz) && rand() % 2) hp -= 8;
        }
    }
    if (hp <= 0) state = 2; else if (left == 0) state = 1;
    (void)old;
}

static void render(void) {
    float fx = sinf(cam), fz = cosf(cam);
    sceGuStart(GU_DIRECT, list);
    sceGuClearColor(RGB(120,190,255)); sceGuClearDepth(0);
    sceGuClear(GU_COLOR_BUFFER_BIT | GU_DEPTH_BUFFER_BIT);
    sceGumMatrixMode(GU_PROJECTION); sceGumLoadIdentity();
    sceGumPerspective(65.0f, 480.0f / 272.0f, 0.5f, 220.0f);
    ScePspFVector3 eye = {px - fx * 6.5f, py + 4.2f, pz - fz * 6.5f};
    ScePspFVector3 ctr = {px + fx * 6, py + 1.2f, pz + fz * 6};
    ScePspFVector3 up = {0, 1, 0};
    sceGumMatrixMode(GU_VIEW); sceGumLoadIdentity(); sceGumLookAt(&eye, &ctr, &up);
    sceGuDisable(GU_CULL_FACE); sceGuDisable(GU_TEXTURE_2D);
    sceGuEnable(GU_DEPTH_TEST);
    box(0, -0.6f, 0, 500, 0.2f, 500, RGB(40,110,220));        // water
    box(0, -0.1f, 0, 110, 0.2f, 110, RGB(70,170,60));         // island
    for (int i = 0; i < NT; i++) {
        box(trees[i].x, 1.0f, trees[i].z, 0.5f, 2, 0.5f, RGB(110,70,30));
        box(trees[i].x, 3.0f, trees[i].z, 2.2f, 2.2f, 2.2f, RGB(20,120,30));
    }
    for (int i = 0; i < 6; i++) {
        box(houses[i].x, 1.5f, houses[i].z, 6, 3, 6, RGB(200,180,140));
        box(houses[i].x, 3.4f, houses[i].z, 6.6f, 0.8f, 6.6f, RGB(170,50,40));
    }
    for (int i = 0; i < nwalls; i++) box(walls[i].x, 1.5f, walls[i].z, 3, 3, 3, RGB(190,140,80));
    for (int i = 0; i < NB; i++) if (bots[i].alive) {
        box(bots[i].x, 1.0f, bots[i].z, 0.9f, 1.6f, 0.9f, RGB(200,40,40));
        box(bots[i].x, 2.1f, bots[i].z, 0.7f, 0.7f, 0.7f, RGB(240,200,160));
    }
    box(px, py + 1.0f, pz, 0.9f, 1.6f, 0.9f, RGB(40,90,230));   // player
    box(px, py + 2.1f, pz, 0.7f, 0.7f, 0.7f, RGB(240,200,160));
    box(px + fx * 0.8f, py + 1.3f, pz + fz * 0.8f, 0.2f, 0.2f, 0.9f, RGB(60,60,60));
    if (flash > 0) box(tx, 1.3f, tz, 0.4f, 0.4f, 0.4f, RGB(255,230,50));
    for (int i = 0; i < 40; i++) {                                // storm wall
        float a = i * 6.2832f / 40;
        box(cosf(a) * storm, 6, sinf(a) * storm, 1.5f, 12, 1.5f, RGB(170,60,220));
    }
    // HUD
    sceGuDisable(GU_DEPTH_TEST);
    sceGuEnable(GU_BLEND); sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, GU_ONE_MINUS_SRC_ALPHA, 0, 0);
    rect(10, 244, 104, 14, 0xaa000000); rect(12, 246, hp > 0 ? hp : 0, 10, RGB(60,220,60));
    int left = 0; for (int i = 0; i < NB; i++) if (bots[i].alive) left++;
    for (int i = 0; i < left; i++) rect(10 + i * 14, 10, 10, 10, RGB(230,50,50));
    rect(238, 135, 4, 2, RGB(255,255,255)); rect(239, 131, 2, 10, RGB(255,255,255));
    if (sqrtf(px*px + pz*pz) > storm) { rect(0,0,480,6,0xaadd22aa); }
    if (state == 1) rect(0, 0, 480, 272, 0x8800cc00);   // Victory Royale
    if (state == 2) rect(0, 0, 480, 272, 0x880000cc);   // eliminated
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
    reset();
    SceCtrlData pad, old = {0};
    while (running) {
        sceCtrlPeekBufferPositive(&pad, 1);
        update(&pad, &old); render(); old = pad;
    }
    sceGuTerm(); sceKernelExitGame(); return 0;
}
