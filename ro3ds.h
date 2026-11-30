#pragma once
#include <3ds.h>
#include <citro3d.h>
#include <citro2d.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdarg.h>

#define MAX_PARTS 256
#define SRC_MAX 4096
#define COL(r,g,b) C2D_Color32(r,g,b,255)

typedef struct { float x, y, z; } V3;

typedef struct {
    bool used, active, anchored;
    char name[32];
    V3 pos, size;
    float r, g, b, vy;
} Part;

typedef struct { V3 pos; float vy, yaw; bool ground, moving; } Player;
typedef struct { float yaw, pitch, dist; V3 tgt; } Cam;

extern Part parts[MAX_PARTS];
extern Player pl;
extern Cam cam;
extern float gfx_time;
extern char scriptSrc[SRC_MAX];
extern char username[24];
extern char logLines[6][64];

/* world.c */
int  part_new(void);
void part_free(int i);
void world_reset(void);
void world_defaults(void);
void world_update(float dt, float mx, float mz, bool jump, float camYaw);

/* gfx.c */
void gfx_init(void);
void gfx_exit(void);
void gfx_render(bool world, int sel, bool avatar, void (*top)(void), void (*bot)(void));
void ui_rect(float x, float y, float w, float h, u32 c);
void ui_text(float x, float y, float s, u32 c, int align, const char *fmt, ...);
void ui_button(float x, float y, float w, float h, const char *label,
               u32 base, u32 dark, u32 light, u32 txt, bool pressed, float s);

/* lualink.c */
void lua_run(const char *src);
void lua_stop(void);
void lua_step(void);
bool lua_active(void);

/* rbxlx.c (reads .rbxlx and .rblxlx, writes .rbxlx) */
bool rbxlx_save(const char *path);
bool rbxlx_load(const char *path);

/* main.c */
void logmsg(const char *s);
