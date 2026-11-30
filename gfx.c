#include "ro3ds.h"

extern const u8 shader_shbin[];
extern const u32 shader_shbin_size;

typedef struct { float x, y, z, s; } Vtx;

#define XFER (GX_TRANSFER_FLIP_VERT(0) | GX_TRANSFER_OUT_TILED(0) | GX_TRANSFER_RAW_COPY(0) | \
    GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGBA8) | GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGB8) | \
    GX_TRANSFER_SCALING(GX_TRANSFER_SCALE_NO))

Cam cam = { 0.6f, 0.45f, 18.0f, { 0, 2, 0 } };
float gfx_time = 0;

static DVLB_s *dvlb;
static shaderProgram_s prog;
static int uProj, uMv, uTint;
static C3D_Mtx proj, view;
static C3D_RenderTarget *tL, *tR, *tB;
static Vtx *cubeV, *studV;
static int studN;
static C3D_BufInfo cubeBuf, studBuf;
static C2D_TextBuf tbuf;

static const float F[6][4][3] = {
    {{-.5f, .5f, -.5f}, {-.5f, .5f, .5f}, {.5f, .5f, .5f}, {.5f, .5f, -.5f}},
    {{-.5f, -.5f, -.5f}, {.5f, -.5f, -.5f}, {.5f, -.5f, .5f}, {-.5f, -.5f, .5f}},
    {{-.5f, -.5f, .5f}, {.5f, -.5f, .5f}, {.5f, .5f, .5f}, {-.5f, .5f, .5f}},
    {{-.5f, -.5f, -.5f}, {-.5f, .5f, -.5f}, {.5f, .5f, -.5f}, {.5f, -.5f, -.5f}},
    {{.5f, -.5f, -.5f}, {.5f, .5f, -.5f}, {.5f, .5f, .5f}, {.5f, -.5f, .5f}},
    {{-.5f, -.5f, -.5f}, {-.5f, -.5f, .5f}, {-.5f, .5f, .5f}, {-.5f, .5f, -.5f}}};
static const float SH[6] = {1.0f, 0.45f, 0.8f, 0.8f, 0.65f, 0.65f};
static const int QI[6] = {0, 1, 2, 0, 2, 3};

static int buildCube(Vtx *v, int n, float ox, float oy, float oz, float sx, float sy, float sz) {
    for (int f = 0; f < 6; f++)
        for (int k = 0; k < 6; k++) {
            const float *c = F[f][QI[k]];
            v[n++] = (Vtx){ox + c[0] * sx, oy + c[1] * sy, oz + c[2] * sz, SH[f]};
        }
    return n;
}

void gfx_init(void) {
    gfxSet3D(true);
    C3D_Init(C3D_DEFAULT_CMDBUF_SIZE * 2);
    C2D_Init(C2D_DEFAULT_MAX_OBJECTS);
    C2D_Prepare();
    tL = C3D_RenderTargetCreate(240, 400, GPU_RB_RGBA8, GPU_RB_DEPTH24_STENCIL8);
    C3D_RenderTargetSetOutput(tL, GFX_TOP, GFX_LEFT, XFER);
    tR = C3D_RenderTargetCreate(240, 400, GPU_RB_RGBA8, GPU_RB_DEPTH24_STENCIL8);
    C3D_RenderTargetSetOutput(tR, GFX_TOP, GFX_RIGHT, XFER);
    tB = C3D_RenderTargetCreate(240, 320, GPU_RB_RGBA8, GPU_RB_DEPTH24_STENCIL8);
    C3D_RenderTargetSetOutput(tB, GFX_BOTTOM, GFX_LEFT, XFER);
    tbuf = C2D_TextBufNew(4096);

    dvlb = DVLB_ParseFile((u32 *)shader_shbin, shader_shbin_size);
    shaderProgramInit(&prog);
    shaderProgramSetVsh(&prog, &dvlb->DVLE[0]);
    uProj = shaderInstanceGetUniformLocation(prog.vertexShader, "projection");
    uMv = shaderInstanceGetUniformLocation(prog.vertexShader, "modelview");
    uTint = shaderInstanceGetUniformLocation(prog.vertexShader, "tint");

    cubeV = linearAlloc(36 * sizeof(Vtx));
    buildCube(cubeV, 0, 0, 0, 0, 1, 1, 1);
    studV = linearAlloc(576 * 36 * sizeof(Vtx));
    int n = 0;
    for (int gx = 0; gx < 24; gx++)
        for (int gz = 0; gz < 24; gz++)
            n = buildCube(studV, n, -23.0f + 2 * gx, 0.15f, -23.0f + 2 * gz, 1.2f, 0.3f, 1.2f);
    studN = n;
    BufInfo_Init(&cubeBuf);
    BufInfo_Add(&cubeBuf, cubeV, sizeof(Vtx), 2, 0x10);
    BufInfo_Init(&studBuf);
    BufInfo_Add(&studBuf, studV, sizeof(Vtx), 2, 0x10);
}

void gfx_exit(void) {
    linearFree(cubeV);
    linearFree(studV);
    C2D_TextBufDelete(tbuf);
    shaderProgramFree(&prog);
    DVLB_Free(dvlb);
    C2D_Fini();
    C3D_Fini();
}

static void setup3d(void) {
    C3D_BindProgram(&prog);
    C3D_AttrInfo *ai = C3D_GetAttrInfo();
    AttrInfo_Init(ai);
    AttrInfo_AddLoader(ai, 0, GPU_FLOAT, 3);
    AttrInfo_AddLoader(ai, 1, GPU_FLOAT, 1);
    C3D_TexEnv *env = C3D_GetTexEnv(0);
    C3D_TexEnvInit(env);
    C3D_TexEnvSrc(env, C3D_Both, GPU_PRIMARY_COLOR, 0, 0);
    C3D_TexEnvFunc(env, C3D_Both, GPU_REPLACE);
    C3D_DepthTest(true, GPU_GREATER, GPU_WRITE_ALL);
    C3D_CullFace(GPU_CULL_NONE);
}

static void tint(float r, float g, float b) {
    C3D_FVUnifSet(GPU_VERTEX_SHADER, uTint, r, g, b, 1.0f);
}

static void box(float x, float y, float z, float w, float h, float d, float r, float g, float b) {
    C3D_Mtx m;
    Mtx_Copy(&m, &view);
    Mtx_Translate(&m, x, y, z, true);
    Mtx_Scale(&m, w, h, d);
    C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, uMv, &m);
    tint(r, g, b);
    C3D_DrawArrays(GPU_TRIANGLES, 0, 36);
}

/* Avatar piece hanging down from pivot (cx,cy,cz), swung around X by sw. */
static void piece(const C3D_Mtx *base, float cx, float cy, float cz, float w, float h, float d,
                  float sw, float r, float g, float b) {
    C3D_Mtx m;
    Mtx_Copy(&m, base);
    Mtx_Translate(&m, cx, cy, cz, true);
    Mtx_RotateX(&m, sw, true);
    Mtx_Translate(&m, 0, -h / 2, 0, true);
    Mtx_Scale(&m, w, h, d);
    C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, uMv, &m);
    tint(r, g, b);
    C3D_DrawArrays(GPU_TRIANGLES, 0, 36);
}

static void avatar(void) {
    C3D_Mtx base;
    Mtx_Copy(&base, &view);
    Mtx_Translate(&base, pl.pos.x, pl.pos.y, pl.pos.z, true);
    Mtx_RotateY(&base, pl.yaw, true);
    float sw = pl.moving ? sinf(gfx_time * 12.0f) * 0.7f : 0.0f;
    piece(&base, -0.5f, 2, 0, 1, 2, 1, sw, .29f, .59f, .29f);
    piece(&base, 0.5f, 2, 0, 1, 2, 1, -sw, .25f, .5f, .25f);
    piece(&base, 0, 4, 0, 2, 2, 1, 0, .05f, .41f, .67f);
    piece(&base, -1.5f, 4, 0, 1, 2, 1, -sw, .96f, .8f, .19f);
    piece(&base, 1.5f, 4, 0, 1, 2, 1, sw, .96f, .8f, .19f);
    piece(&base, 0, 5, 0, 2, 1, 1, 0, .96f, .8f, .19f);
    piece(&base, -0.35f, 4.7f, 0.52f, 0.2f, 0.2f, 0.05f, 0, .1f, .1f, .1f);
    piece(&base, 0.35f, 4.7f, 0.52f, 0.2f, 0.2f, 0.05f, 0, .1f, .1f, .1f);
    piece(&base, 0, 4.35f, 0.52f, 0.7f, 0.1f, 0.05f, 0, .1f, .1f, .1f);
}

static void draw_world(int sel, bool av) {
    Mtx_Identity(&view);
    Mtx_Translate(&view, 0, 0, -cam.dist, true);
    Mtx_RotateX(&view, cam.pitch, true);
    Mtx_RotateY(&view, -cam.yaw, true);
    Mtx_Translate(&view, -cam.tgt.x, -cam.tgt.y, -cam.tgt.z, true);

    C3D_SetBufInfo(&cubeBuf);
    box(0, -0.5f, 0, 48, 1, 48, .31f, .6f, .23f);
    for (int i = 0; i < MAX_PARTS; i++) {
        Part *p = &parts[i];
        if (!p->used || !p->active) continue;
        float k = (i == sel) ? 1.35f : 1.0f;
        float r = fminf(p->r * k, 1), g = fminf(p->g * k, 1), b = fminf(p->b * k, 1);
        box(p->pos.x, p->pos.y, p->pos.z, p->size.x, p->size.y, p->size.z, r, g, b);
        int nx = (int)ceilf(p->size.x / 2), nz = (int)ceilf(p->size.z / 2);
        if (nx > 6) nx = 6;
        if (nz > 6) nz = 6;
        for (int ix = 0; ix < nx; ix++)
            for (int iz = 0; iz < nz; iz++)
                box(p->pos.x - p->size.x / 2 + 1 + 2 * ix, p->pos.y + p->size.y / 2 + 0.15f,
                    p->pos.z - p->size.z / 2 + 1 + 2 * iz, 1.2f, 0.3f, 1.2f,
                    fminf(r * 1.1f, 1), fminf(g * 1.1f, 1), fminf(b * 1.1f, 1));
    }
    if (av) avatar();
    C3D_SetBufInfo(&studBuf);
    C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, uMv, &view);
    tint(.42f, .70f, .34f);
    C3D_DrawArrays(GPU_TRIANGLES, 0, studN);
}

void gfx_render(bool world, int sel, bool av, void (*top)(void), void (*bot)(void)) {
    float slider = osGet3DSliderState();
    float iod = slider * cam.dist * 0.03f;
    C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
    for (int e = 0; e < 2; e++) {
        if (e == 1 && slider <= 0.0f) break;
        C3D_RenderTarget *t = e ? tR : tL;
        C3D_RenderTargetClear(t, C3D_CLEAR_ALL, 0x55A2E3FF, 0);
        C3D_FrameDrawOn(t);
        if (world) {
            setup3d();
            Mtx_PerspStereoTilt(&proj, C3D_AngleFromDegrees(55.0f), C3D_AspectRatioTop, 0.5f, 300.0f,
                                e ? iod : -iod, cam.dist, false);
            C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, uProj, &proj);
            draw_world(sel, av);
        }
        C2D_Prepare();
        C3D_DepthTest(false, GPU_ALWAYS, GPU_WRITE_ALL);
        C2D_SceneBegin(t);
        C2D_TextBufClear(tbuf);
        if (top) top();
    }
    C2D_TargetClear(tB, C2D_Color32(227, 227, 227, 255));
    C2D_Prepare();
    C3D_DepthTest(false, GPU_ALWAYS, GPU_WRITE_ALL);
    C2D_SceneBegin(tB);
    C2D_TextBufClear(tbuf);
    if (bot) bot();
    C3D_FrameEnd(0);
}

void ui_rect(float x, float y, float w, float h, u32 c) {
    C2D_DrawRectSolid(x, y, 0.5f, w, h, c);
}

void ui_text(float x, float y, float s, u32 c, int align, const char *fmt, ...) {
    char b[160];
    va_list a;
    va_start(a, fmt);
    vsnprintf(b, sizeof b, fmt, a);
    va_end(a);
    C2D_Text t;
    C2D_TextParse(&t, tbuf, b);
    C2D_TextOptimize(&t);
    u32 fl = C2D_WithColor | (align == 1 ? C2D_AlignCenter : align == 2 ? C2D_AlignRight : 0);
    C2D_DrawText(&t, fl, x, y, 0.5f, s, s, c);
}

void ui_button(float x, float y, float w, float h, const char *label,
               u32 base, u32 dark, u32 light, u32 txt, bool pressed, float s) {
    float o = pressed ? 2.0f : 0.0f;
    ui_rect(x, y + 2, w, h, dark);
    ui_rect(x, y + o, w, h, base);
    ui_rect(x, y + o, w, h * 0.3f, light);
    ui_text(x + w / 2, y + o + (h - s * 30.0f) / 2 - 1, s, txt, 1, "%s", label);
}
