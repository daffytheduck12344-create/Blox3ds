#include "ro3ds.h"

Part parts[MAX_PARTS];
Player pl;

int part_new(void) {
    for (int i = 0; i < MAX_PARTS; i++) {
        if (parts[i].used) continue;
        memset(&parts[i], 0, sizeof(Part));
        parts[i].used = true;
        strcpy(parts[i].name, "Part");
        parts[i].size = (V3){4, 1, 2};
        parts[i].r = parts[i].g = parts[i].b = 0.64f;
        return i;
    }
    return -1;
}

void part_free(int i) {
    if (i < 0 || i >= MAX_PARTS) return;
    parts[i].used = false;
    parts[i].active = false;
}

void world_reset(void) {
    memset(parts, 0, sizeof parts);
    memset(&pl, 0, sizeof pl);
    pl.pos = (V3){0, 0, 14};
    pl.ground = true;
}

static void add(const char *n, float x, float y, float z, float sx, float sy, float sz,
                float r, float g, float b) {
    int i = part_new();
    if (i < 0) return;
    Part *p = &parts[i];
    snprintf(p->name, sizeof p->name, "%s", n);
    p->pos = (V3){x, y, z};
    p->size = (V3){sx, sy, sz};
    p->r = r; p->g = g; p->b = b;
    p->anchored = true;
    p->active = true;
}

void world_defaults(void) {
    world_reset();
    add("RedBrick", -8, 1, 0, 4, 2, 4, .77f, .16f, .11f);
    add("BlueBrick", 0, 1, -8, 4, 2, 4, .05f, .41f, .67f);
    add("YellowBrick", -8, 3, 0, 4, 2, 4, .96f, .80f, .19f);
    add("Step", 9, 0.5f, -4, 8, 1, 8, .64f, .64f, .64f);
}

static void collide(void) {
    const float pr = 0.8f, ph = 5.0f;
    for (int i = 0; i < MAX_PARTS; i++) {
        Part *p = &parts[i];
        if (!p->used || !p->active) continue;
        float hx = p->size.x / 2, hy = p->size.y / 2, hz = p->size.z / 2;
        float ox = (pr + hx) - fabsf(pl.pos.x - p->pos.x);
        float oz = (pr + hz) - fabsf(pl.pos.z - p->pos.z);
        float top = p->pos.y + hy, bot = p->pos.y - hy;
        if (ox <= 0 || oz <= 0 || pl.pos.y >= top || pl.pos.y + ph <= bot) continue;
        float oy = top - pl.pos.y;
        if (oy <= 1.5f || (oy < ox && oy < oz && pl.vy <= 0)) {
            pl.pos.y = top; pl.vy = 0; pl.ground = true;
        } else if (ox < oz) {
            pl.pos.x += (pl.pos.x < p->pos.x) ? -ox : ox;
        } else {
            pl.pos.z += (pl.pos.z < p->pos.z) ? -oz : oz;
        }
    }
}

void world_update(float dt, float mx, float mz, bool jump, float cy) {
    float vx = cosf(cy) * mx - sinf(cy) * mz;
    float vz = -sinf(cy) * mx - cosf(cy) * mz;
    pl.moving = (fabsf(mx) + fabsf(mz)) > 0.1f;
    if (pl.moving) {
        pl.pos.x += vx * 16.0f * dt;
        pl.pos.z += vz * 16.0f * dt;
        pl.yaw = atan2f(vx, vz);
    }
    if (jump && pl.ground) { pl.vy = 48.0f; }
    pl.vy -= 150.0f * dt;
    pl.pos.y += pl.vy * dt;
    pl.ground = false;
    if (pl.pos.y <= 0) { pl.pos.y = 0; pl.vy = 0; pl.ground = true; }
    collide();
    if (pl.pos.x > 23) pl.pos.x = 23;
    if (pl.pos.x < -23) pl.pos.x = -23;
    if (pl.pos.z > 23) pl.pos.z = 23;
    if (pl.pos.z < -23) pl.pos.z = -23;

    for (int i = 0; i < MAX_PARTS; i++) {
        Part *p = &parts[i];
        if (!p->used || !p->active || p->anchored) continue;
        p->vy -= 150.0f * dt;
        p->pos.y += p->vy * dt;
        float fl = p->size.y / 2;
        if (p->pos.y < fl) { p->pos.y = fl; p->vy = 0; }
    }
}
