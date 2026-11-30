#include "ro3ds.h"
#include <dirent.h>
#include <sys/stat.h>

#define DIR_ROOT "sdmc:/3ds/ro3ds"
#define DIR_PLACES DIR_ROOT "/places"
#define WHITE COL(255, 255, 255)
#define INK COL(34, 34, 34)

char username[24] = "Player1";
char scriptSrc[SRC_MAX];
char logLines[6][64];

enum { S_NAME, S_MENU, S_PLAY, S_STUDIO, S_TUT, S_PLACES };
static int state, retState = S_MENU, placesMode, tutPage, sel = -1, colorIdx;
static float stateT;
static bool quit;
static touchPosition tp, lastTp;
static u32 kd, kh, ku;
static circlePosition cp, cs;
static Part snap[MAX_PARTS];
static Player snapPl;
static const char *splash = "Hello, world!";
static char status[48] = "";
static char plist[8][64];
static int pn;

static const char DEFAULT_SCRIPT[] =
    "-- Ro3ds demo script\n"
    "local p = Instance.new(\"Part\")\n"
    "p.Name = \"Spinner\"\n"
    "p.Size = Vector3.new(4, 1, 4)\n"
    "p.Color = Color3.fromRGB(255, 170, 0)\n"
    "p.Anchored = true\n"
    "p.Parent = workspace\n"
    "print(\"Hello, \" .. game.Players.LocalPlayer.Name)\n"
    "local t = 0\n"
    "while true do\n"
    "  t = t + 0.1\n"
    "  p.Position = Vector3.new(math.sin(t) * 10, 6, math.cos(t) * 10)\n"
    "  wait(0.03)\n"
    "end\n";

static const char *SPLASHES[] = {
    "Now with Lua!", "Also try Studio!", "Stud-ly!", "Don't stack too high!", "Runs at 60 FPS*",
    "Powered by homebrew!", "Hello, world!", "Made for a tiny screen!", "Respawning...",
    "Part.Anchored = true", "Try the 3D slider!", "Blocks all the way down!", "100% studs",
    "print(\"hi\")", "Build, script, play!"};

static const float PAL[6][3] = {{.77f, .16f, .11f}, {.05f, .41f, .67f}, {.96f, .8f, .19f},
                                {.29f, .59f, .29f}, {.64f, .64f, .64f}, {.9f, .5f, .1f}};

static const char *TUT[][6] = {
    {"Welcome to Ro3ds!", "Circle Pad: walk", "A: jump", "L / R: turn the camera", "START: back to menu", NULL},
    {"Studio", "Build and script places.", "Pad: orbit   L / R: zoom", "D-pad: move part   X / Y: up / down", "A / B: pick next / previous part", NULL},
    {"Add parts", "Tap Add part, then use Color,", "Size + / Size - and Anchor.", "Unanchored parts fall when you", "press Run.", NULL},
    {"Lua scripts", "Tap Edit script to type code:", "local p = Instance.new(\"Part\")", "p.Parent = workspace", "print(\"hi\")  wait(1)", NULL},
    {"Save and share", "Save writes an .rbxlx file to", "sdmc:/3ds/ro3ds/places/", "Import place plays any .rbxlx", "(parts and scripts only).", NULL}};
#define TUT_N 5

void logmsg(const char *s) {
    for (int i = 0; i < 5; i++) memcpy(logLines[i], logLines[i + 1], 64);
    snprintf(logLines[5], 64, "%s", s ? s : "");
}

static void go(int s) { state = s; stateT = 0; }

static float ease(float t) {
    if (t < 0) t = 0;
    if (t > 1) t = 1;
    float u = t - 1, c1 = 1.70158f, c3 = c1 + 1;
    return 1 + c3 * u * u * u + c1 * u * u;
}

static bool hit(touchPosition t, float x, float y, float w, float h) {
    return t.px >= x && t.px < x + w && t.py >= y && t.py < y + h;
}

static bool validName(const char *s) {
    int n = (int)strlen(s);
    if (n < 3 || n > 20) return false;
    for (int i = 0; i < n; i++)
        if (!((s[i] >= 'a' && s[i] <= 'z') || (s[i] >= 'A' && s[i] <= 'Z') || (s[i] >= '0' && s[i] <= '9') || s[i] == '_'))
            return false;
    return true;
}

static void saveUser(void) {
    FILE *f = fopen(DIR_ROOT "/user.txt", "w");
    if (f) { fputs(username, f); fclose(f); }
}

static bool loadUser(void) {
    FILE *f = fopen(DIR_ROOT "/user.txt", "r");
    if (!f) return false;
    char b[24] = "";
    if (fgets(b, sizeof b, f)) {
        b[strcspn(b, "\r\n")] = 0;
        if (validName(b)) { strcpy(username, b); fclose(f); return true; }
    }
    fclose(f);
    return false;
}

static bool askText(const char *hint, char *buf, int n, const char *init, bool multi) {
    SwkbdState s;
    swkbdInit(&s, SWKBD_TYPE_NORMAL, 2, n - 1);
    swkbdSetHintText(&s, hint);
    if (init) swkbdSetInitialText(&s, init);
    if (multi) swkbdSetFeatures(&s, SWKBD_MULTILINE);
    else swkbdSetValidation(&s, SWKBD_NOTEMPTY_NOTBLANK, 0, 0);
    return swkbdInputText(&s, buf, n) == SWKBD_BUTTON_CONFIRM;
}

static void randomName(void) { snprintf(username, sizeof username, "Builder_%04d", rand() % 10000); }

static void scanPlaces(void) {
    pn = 0;
    DIR *d = opendir(DIR_PLACES);
    if (!d) return;
    struct dirent *e;
    while ((e = readdir(d)) && pn < 8) {
        size_t l = strlen(e->d_name);
        if (l > 6 && l < 60 && (!strcmp(e->d_name + l - 6, ".rbxlx") || !strcmp(e->d_name + l - 7, ".rblxlx")))
            strcpy(plist[pn++], e->d_name);
    }
    closedir(d);
}

static void startPlay(void) {
    memcpy(snap, parts, sizeof parts);
    snapPl = pl;
    memset(logLines, 0, sizeof logLines);
    if (scriptSrc[0]) lua_run(scriptSrc);
    pl.pos = (V3){0, 0, 14};
    pl.vy = 0;
    cam.yaw = 0; cam.pitch = 0.5f; cam.dist = 16;
    retState = state;
    go(S_PLAY);
}

static void endPlay(void) {
    lua_stop();
    memcpy(parts, snap, sizeof parts);
    pl = snapPl;
    go(retState);
}

/* ---------- buttons ---------- */
typedef struct { float x, y, w, h; const char *l; int k; } Btn;

static void drawBtn(const Btn *b, float dx, float dy) {
    bool pr = (kh & KEY_TOUCH) && hit(lastTp, b->x + dx, b->y + dy, b->w, b->h);
    u32 base, dark, light, txt = WHITE;
    if (b->k == 0) { base = COL(61, 158, 61); dark = COL(44, 122, 44); light = COL(86, 181, 86); }
    else if (b->k == 1) { base = COL(27, 117, 188); dark = COL(20, 89, 143); light = COL(66, 150, 215); }
    else { base = COL(184, 184, 184); dark = COL(140, 140, 140); light = COL(210, 210, 210); txt = INK; }
    ui_button(b->x + dx, b->y + dy, b->w, b->h, b->l, base, dark, light, txt, pr, b->h > 40 ? 0.8f : 0.5f);
}

static int tapped(const Btn *b, int n) {
    if (!(ku & KEY_TOUCH)) return -1;
    for (int i = 0; i < n; i++)
        if (hit(lastTp, b[i].x, b[i].y, b[i].w, b[i].h)) return i;
    return -1;
}

static void shadowText(float x, float y, float s, u32 c, int al, const char *t) {
    ui_text(x + 2, y + 2, s, COL(18, 59, 107), al, "%s", t);
    ui_text(x, y, s, c, al, "%s", t);
}

/* ---------- name screen ---------- */
static const Btn NAMEB[] = {{10, 70, 300, 34, "Type your name", 1}, {10, 112, 147, 34, "Randomize", 2}, {163, 112, 147, 34, "Confirm", 0}};

static void nameTop(void) {
    shadowText(200, 14, 1.0f, WHITE, 1, "Welcome to Ro3ds");
    ui_rect(150, 62, 100, 18, COL(28, 28, 28));
    ui_text(200, 64, 0.45f, WHITE, 1, "%s", username);
}
static void nameBot(void) {
    ui_rect(0, 0, 320, 26, COL(27, 117, 188));
    ui_text(10, 3, 0.55f, WHITE, 0, "Choose your username");
    ui_rect(10, 34, 300, 28, WHITE);
    ui_text(18, 36, 0.6f, INK, 0, "%s", username);
    for (int i = 0; i < 3; i++) drawBtn(&NAMEB[i], 0, 0);
    ui_text(160, 160, 0.45f, COL(85, 85, 85), 1, "3 to 20 letters, numbers or _");
    ui_text(160, 180, 0.45f, validName(username) ? COL(40, 130, 40) : COL(190, 40, 40), 1, "%s",
            validName(username) ? "Name looks good" : status);
    ui_rect(0, 214, 320, 26, COL(43, 43, 43));
}
static void nameUpdate(void) {
    int t = tapped(NAMEB, 3);
    char b[24];
    if (t == 0 && askText("Username", b, 24, username, false)) { strcpy(username, b); status[0] = 0; }
    else if (t == 1) randomName();
    else if (t == 2) {
        if (validName(username)) { saveUser(); go(S_MENU); }
        else snprintf(status, sizeof status, "Try 3 to 20 valid characters");
    }
    cam.yaw += 0.003f; cam.pitch = 0.4f; cam.dist = 20; cam.tgt = (V3){0, 3, 8};
}

/* ---------- main menu ---------- */
static const Btn MENUB[] = {{10, 72, 300, 48, "Play", 0}, {10, 128, 147, 32, "Studio", 1},
                            {163, 128, 147, 32, "Import place", 2}, {10, 168, 147, 32, "Tutorial", 2},
                            {163, 168, 147, 32, "Exit", 2}};
static const Btn EDITB = {258, 38, 44, 20, "Edit", 2};

static void menuTop(void) {
    float e = ease(stateT / 0.8f);
    shadowText(200, 10 - (1 - e) * 90, 1.5f, WHITE, 1, "Ro3ds");
    if (stateT > 0.6f) {
        float sc = 0.5f + 0.05f * sinf(gfx_time * 6.0f);
        ui_text(300, 58, sc, COL(74, 58, 0), 1, "%s", splash);
        ui_text(299, 57, sc, COL(255, 233, 77), 1, "%s", splash);
    }
}
static void menuBot(void) {
    float sx = (1 - ease(stateT / 0.45f)) * 320;
    ui_rect(sx, 0, 320, 26, COL(27, 117, 188));
    ui_text(sx + 10, 3, 0.6f, WHITE, 0, "Ro3ds");
    ui_rect(sx + 10, 34, 300, 30, WHITE);
    ui_rect(sx + 16, 38, 22, 22, COL(245, 205, 48));
    ui_text(sx + 46, 36, 0.5f, INK, 0, "%s", username);
    ui_text(sx + 46, 50, 0.38f, COL(100, 100, 100), 0, "New builder");
    drawBtn(&EDITB, sx, 0);
    for (int i = 0; i < 5; i++) {
        float e = ease((stateT - 0.08f * i - 0.15f) / 0.35f);
        if (e > 0) drawBtn(&MENUB[i], 0, (1 - e) * 30);
    }
    ui_rect(0, 214, 320, 26, COL(43, 43, 43));
    ui_text(10, 218, 0.45f, COL(127, 209, 127), 0, "Welcome, %s", username);
}
static void menuUpdate(float dt) {
    cam.yaw += dt * 0.25f; cam.pitch = 0.45f; cam.dist = 24; cam.tgt = (V3){0, 3, 0};
    pl.pos = (V3){4, 0, 8}; pl.moving = false;
    int t = tapped(MENUB, 5);
    if (t == 0) startPlay();
    else if (t == 1) { sel = -1; go(S_STUDIO); }
    else if (t == 2) { placesMode = 0; scanPlaces(); go(S_PLACES); }
    else if (t == 3) { tutPage = 0; go(S_TUT); }
    else if (t == 4) quit = true;
    if (tapped(&EDITB, 1) == 0) {
        char b[24];
        if (askText("Username", b, 24, username, false) && validName(b)) { strcpy(username, b); saveUser(); }
    }
}

/* ---------- play ---------- */
static void playBot(void) {
    ui_rect(0, 0, 320, 26, COL(61, 158, 61));
    ui_text(10, 3, 0.6f, WHITE, 0, "Playing");
    ui_rect(10, 34, 300, 160, COL(30, 30, 30));
    for (int i = 0; i < 6; i++) ui_text(16, 38 + i * 24, 0.42f, COL(143, 209, 143), 0, "%s", logLines[i]);
    ui_rect(0, 214, 320, 26, COL(43, 43, 43));
    ui_text(10, 218, 0.42f, WHITE, 0, "START: back   A: jump   L/R: camera");
}
static void playUpdate(float dt) {
    if (kh & KEY_L) cam.yaw += 2 * dt;
    if (kh & KEY_R) cam.yaw -= 2 * dt;
    cam.yaw -= cs.dx / 156.0f * 2.5f * dt;
    float mx = abs(cp.dx) > 20 ? cp.dx / 156.0f : 0, mz = abs(cp.dy) > 20 ? cp.dy / 156.0f : 0;
    world_update(dt, mx, mz, kd & KEY_A, cam.yaw);
    lua_step();
    cam.tgt = (V3){pl.pos.x, pl.pos.y + 3, pl.pos.z};
    if (kd & KEY_START) endPlay();
}

/* ---------- studio ---------- */
static const Btn STB[12] = {
    {10, 34, 94, 28, "Add part", 1}, {113, 34, 94, 28, "Delete", 2}, {216, 34, 94, 28, "Color", 1},
    {10, 68, 94, 28, "Size +", 1}, {113, 68, 94, 28, "Size -", 1}, {216, 68, 94, 28, "Anchor", 1},
    {10, 102, 94, 28, "Edit script", 1}, {113, 102, 94, 28, "Run", 0}, {216, 102, 94, 28, "New place", 2},
    {10, 136, 94, 28, "Save", 1}, {113, 136, 94, 28, "Load", 1}, {216, 136, 94, 28, "Back", 2}};

static int nextPart(int from, int dir) {
    for (int k = 1; k <= MAX_PARTS; k++) {
        int i = ((from + dir * k) % MAX_PARTS + MAX_PARTS) % MAX_PARTS;
        if (parts[i].used && parts[i].active) return i;
    }
    return -1;
}

static void studioTop(void) {
    ui_text(8, 4, 0.45f, WHITE, 0, "Studio %s", sel >= 0 && parts[sel].used ? parts[sel].name : "");
}
static void studioBot(void) {
    ui_rect(0, 0, 320, 26, COL(27, 117, 188));
    ui_text(10, 3, 0.6f, WHITE, 0, "Studio");
    for (int i = 0; i < 12; i++) drawBtn(&STB[i], 0, 0);
    if (sel >= 0 && parts[sel].used)
        ui_text(10, 172, 0.42f, INK, 0, "%s (%.0f, %.0f, %.0f) %s", parts[sel].name, parts[sel].pos.x,
                parts[sel].pos.y, parts[sel].pos.z, parts[sel].anchored ? "anchored" : "free");
    else ui_text(10, 172, 0.42f, COL(100, 100, 100), 0, "No part selected (A / B to pick)");
    for (int i = 0; i < 3; i++) ui_text(10, 186 + i * 9, 0.32f, COL(60, 60, 60), 0, "%s", logLines[3 + i]);
    ui_rect(0, 214, 320, 26, COL(43, 43, 43));
    ui_text(10, 218, 0.36f, WHITE, 0, "Pad: orbit  L/R: zoom  D-pad: move  X/Y: up/down");
}
static void studioUpdate(float dt) {
    cam.yaw -= cp.dx / 156.0f * 2 * dt;
    cam.pitch += cp.dy / 156.0f * 1.5f * dt;
    if (cam.pitch < 0.1f) cam.pitch = 0.1f;
    if (cam.pitch > 1.4f) cam.pitch = 1.4f;
    if (kh & KEY_L) cam.dist -= 20 * dt;
    if (kh & KEY_R) cam.dist += 20 * dt;
    if (cam.dist < 6) cam.dist = 6;
    if (cam.dist > 60) cam.dist = 60;
    if (kd & KEY_A) sel = nextPart(sel, 1);
    if (kd & KEY_B) sel = nextPart(sel, -1);
    if (sel >= 0 && !parts[sel].used) sel = -1;
    if (sel >= 0) {
        Part *p = &parts[sel];
        float s = 10 * dt;
        if (kh & KEY_DLEFT) p->pos.x -= s;
        if (kh & KEY_DRIGHT) p->pos.x += s;
        if (kh & KEY_DUP) p->pos.z -= s;
        if (kh & KEY_DDOWN) p->pos.z += s;
        if (kh & KEY_X) p->pos.y += s;
        if (kh & KEY_Y) p->pos.y -= s;
        cam.tgt = p->pos;
    } else cam.tgt = (V3){0, 2, 0};

    int t = tapped(STB, 12);
    if (t < 0) return;
    Part *p = (sel >= 0) ? &parts[sel] : NULL;
    char b[40];
    switch (t) {
    case 0: { int i = part_new(); if (i >= 0) { parts[i].active = true; parts[i].anchored = true; parts[i].pos = (V3){0, 3, 0}; sel = i; } else logmsg("Too many parts"); break; }
    case 1: if (p) { part_free(sel); sel = -1; } break;
    case 2: if (p) { colorIdx = (colorIdx + 1) % 6; p->r = PAL[colorIdx][0]; p->g = PAL[colorIdx][1]; p->b = PAL[colorIdx][2]; } break;
    case 3: if (p) { p->size.x += 1; p->size.y += 1; p->size.z += 1; } break;
    case 4: if (p && p->size.x > 1 && p->size.y > 1 && p->size.z > 1) { p->size.x -= 1; p->size.y -= 1; p->size.z -= 1; } break;
    case 5: if (p) p->anchored = !p->anchored; break;
    case 6: { static char buf[SRC_MAX]; strcpy(buf, scriptSrc); if (askText("Lua script", buf, SRC_MAX, buf, true)) { strcpy(scriptSrc, buf); logmsg("Script updated"); } break; }
    case 7: startPlay(); break;
    case 8: world_defaults(); sel = -1; scriptSrc[0] = 0; logmsg("New place"); break;
    case 9:
        if (askText("Place name", b, 32, "MyPlace", false)) {
            char path[128];
            for (int i = 0; b[i]; i++) if (!((b[i] >= 'a' && b[i] <= 'z') || (b[i] >= 'A' && b[i] <= 'Z') || (b[i] >= '0' && b[i] <= '9') || b[i] == '_')) b[i] = '_';
            snprintf(path, sizeof path, DIR_PLACES "/%s.rbxlx", b);
            logmsg(rbxlx_save(path) ? "Saved .rbxlx" : "Save failed");
        }
        break;
    case 10: placesMode = 1; scanPlaces(); go(S_PLACES); break;
    case 11: go(S_MENU); break;
    }
}

/* ---------- places list ---------- */
static void placesBot(void) {
    ui_rect(0, 0, 320, 26, COL(27, 117, 188));
    ui_text(10, 3, 0.6f, WHITE, 0, placesMode ? "Load place" : "Import place");
    if (!pn) ui_text(160, 80, 0.45f, COL(100, 100, 100), 1, "No .rbxlx files in sdmc:/3ds/ro3ds/places");
    for (int i = 0; i < pn; i++) {
        bool pr = (kh & KEY_TOUCH) && hit(lastTp, 10, 34 + i * 22, 300, 20);
        ui_rect(10, 34 + i * 22, 300, 20, pr ? COL(207, 227, 247) : WHITE);
        ui_text(16, 36 + i * 22, 0.45f, INK, 0, "%s", plist[i]);
    }
    Btn c = {10, 196, 300, 28, "Cancel", 2};
    drawBtn(&c, 0, 0);
}
static void placesUpdate(void) {
    if (!(ku & KEY_TOUCH)) return;
    if (hit(lastTp, 10, 196, 300, 28)) { go(placesMode ? S_STUDIO : S_MENU); return; }
    for (int i = 0; i < pn; i++)
        if (hit(lastTp, 10, 34 + i * 22, 300, 20)) {
            char path[128];
            snprintf(path, sizeof path, DIR_PLACES "/%s", plist[i]);
            if (rbxlx_load(path)) {
                logmsg("Place loaded");
                sel = -1;
                if (placesMode) go(S_STUDIO);
                else { retState = S_MENU; state = S_MENU; startPlay(); }
            } else logmsg("Could not read file");
            return;
        }
}

/* ---------- tutorial ---------- */
static const Btn TUTB[] = {{10, 176, 147, 32, "Back", 2}, {163, 176, 147, 32, "Next", 1}};
static void tutTop(void) { shadowText(200, 14, 1.0f, WHITE, 1, TUT[tutPage][0]); }
static void tutBot(void) {
    ui_rect(0, 0, 320, 26, COL(27, 117, 188));
    ui_text(10, 3, 0.6f, WHITE, 0, "Tutorial %d / %d", tutPage + 1, TUT_N);
    for (int i = 1; i < 6 && TUT[tutPage][i]; i++) ui_text(12, 34 + (i - 1) * 24, 0.45f, INK, 0, "%s", TUT[tutPage][i]);
    for (int i = 0; i < 2; i++) drawBtn(&TUTB[i], 0, 0);
}
static void tutUpdate(float dt) {
    cam.yaw += dt * 0.2f; cam.pitch = 0.45f; cam.dist = 24; cam.tgt = (V3){0, 3, 0};
    pl.moving = false;
    int t = tapped(TUTB, 2);
    if (t == 0) { if (tutPage == 0) go(S_MENU); else tutPage--; }
    else if (t == 1) { if (tutPage == TUT_N - 1) go(S_MENU); else tutPage++; }
}

/* ---------- main ---------- */
int main(void) {
    gfxInitDefault();
    mkdir("sdmc:/3ds", 0777);
    mkdir(DIR_ROOT, 0777);
    mkdir(DIR_PLACES, 0777);
    srand((unsigned)osGetTime());
    gfx_init();
    world_defaults();
    strcpy(scriptSrc, DEFAULT_SCRIPT);
    splash = SPLASHES[rand() % (sizeof SPLASHES / sizeof *SPLASHES)];

    DIR *d = opendir(DIR_PLACES);
    bool empty = true;
    if (d) { struct dirent *e; while ((e = readdir(d))) if (e->d_name[0] != '.') empty = false; closedir(d); }
    if (empty) rbxlx_save(DIR_PLACES "/Welcome.rbxlx");

    if (loadUser()) go(S_MENU);
    else { randomName(); go(S_NAME); }

    u64 last = osGetTime();
    while (aptMainLoop() && !quit) {
        hidScanInput();
        kd = hidKeysDown(); kh = hidKeysHeld(); ku = hidKeysUp();
        hidTouchRead(&tp);
        if (kh & KEY_TOUCH) lastTp = tp;
        hidCircleRead(&cp);
        hidCstickRead(&cs);
        u64 now = osGetTime();
        float dt = (now - last) / 1000.0f;
        last = now;
        if (dt > 0.05f) dt = 0.05f;
        gfx_time += dt;
        stateT += dt;

        switch (state) {
        case S_NAME: nameUpdate(); gfx_render(true, -1, true, nameTop, nameBot); break;
        case S_MENU: menuUpdate(dt); gfx_render(true, -1, true, menuTop, menuBot); break;
        case S_PLAY: playUpdate(dt); gfx_render(true, -1, true, NULL, playBot); break;
        case S_STUDIO: studioUpdate(dt); gfx_render(true, sel, false, studioTop, studioBot); break;
        case S_TUT: tutUpdate(dt); gfx_render(true, -1, true, tutTop, tutBot); break;
        case S_PLACES: placesUpdate(); gfx_render(true, -1, false, NULL, placesBot); break;
        }
    }
    lua_stop();
    gfx_exit();
    gfxExit();
    return 0;
}
