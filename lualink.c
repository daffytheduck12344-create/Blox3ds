#include "ro3ds.h"
#include <lua.h>
#include <lauxlib.h>
#include <lualib.h>

static lua_State *L = NULL, *co = NULL;
static double wakeAt = 0;
static bool running = false;

static double nowS(void) { return osGetTime() / 1000.0; }
bool lua_active(void) { return running; }

static int pushv(lua_State *s, V3 v) {
    lua_createtable(s, 0, 3);
    lua_pushnumber(s, v.x); lua_setfield(s, -2, "X");
    lua_pushnumber(s, v.y); lua_setfield(s, -2, "Y");
    lua_pushnumber(s, v.z); lua_setfield(s, -2, "Z");
    luaL_setmetatable(s, "V3");
    return 1;
}

static void readxyz(lua_State *s, int i, const char *a, const char *b, const char *c, float *o) {
    luaL_checktype(s, i, LUA_TTABLE);
    lua_getfield(s, i, a); o[0] = (float)lua_tonumber(s, -1);
    lua_getfield(s, i, b); o[1] = (float)lua_tonumber(s, -1);
    lua_getfield(s, i, c); o[2] = (float)lua_tonumber(s, -1);
    lua_pop(s, 3);
}

static V3 readv(lua_State *s, int i) {
    float o[3];
    readxyz(s, i, "X", "Y", "Z", o);
    return (V3){o[0], o[1], o[2]};
}

static int v_new(lua_State *s) {
    return pushv(s, (V3){(float)luaL_optnumber(s, 1, 0), (float)luaL_optnumber(s, 2, 0),
                         (float)luaL_optnumber(s, 3, 0)});
}
static int v_add(lua_State *s) {
    V3 a = readv(s, 1), b = readv(s, 2);
    return pushv(s, (V3){a.x + b.x, a.y + b.y, a.z + b.z});
}
static int v_sub(lua_State *s) {
    V3 a = readv(s, 1), b = readv(s, 2);
    return pushv(s, (V3){a.x - b.x, a.y - b.y, a.z - b.z});
}
static int v_mul(lua_State *s) {
    V3 a = readv(s, 1);
    float k = (float)luaL_checknumber(s, 2);
    return pushv(s, (V3){a.x * k, a.y * k, a.z * k});
}

static int pushc(lua_State *s, float r, float g, float b) {
    lua_createtable(s, 0, 3);
    lua_pushnumber(s, r); lua_setfield(s, -2, "R");
    lua_pushnumber(s, g); lua_setfield(s, -2, "G");
    lua_pushnumber(s, b); lua_setfield(s, -2, "B");
    return 1;
}
static int c_new(lua_State *s) {
    return pushc(s, (float)luaL_optnumber(s, 1, 0), (float)luaL_optnumber(s, 2, 0), (float)luaL_optnumber(s, 3, 0));
}
static int c_rgb(lua_State *s) {
    return pushc(s, (float)luaL_optnumber(s, 1, 0) / 255.0f, (float)luaL_optnumber(s, 2, 0) / 255.0f,
                 (float)luaL_optnumber(s, 3, 0) / 255.0f);
}

/* Instance proxy: userdata holding a part index (-1 = workspace) */
static int pushinst(lua_State *s, int i) {
    int *u = lua_newuserdata(s, sizeof(int));
    *u = i;
    luaL_setmetatable(s, "Inst");
    return 1;
}
static int getidx(lua_State *s, int i) {
    int *u = luaL_checkudata(s, i, "Inst");
    return *u;
}
static Part *getpart(lua_State *s, int i) {
    if (i < 0 || i >= MAX_PARTS || !parts[i].used) luaL_error(s, "part was destroyed");
    return &parts[i];
}

static int inst_destroy(lua_State *s) {
    int i = getidx(s, 1);
    if (i >= 0) part_free(i);
    return 0;
}

static int inst_index(lua_State *s) {
    int i = getidx(s, 1);
    const char *k = luaL_checkstring(s, 2);
    if (i < 0) {
        if (!strcmp(k, "Name")) lua_pushstring(s, "Workspace");
        else if (!strcmp(k, "ClassName")) lua_pushstring(s, "Workspace");
        else lua_pushnil(s);
        return 1;
    }
    Part *p = getpart(s, i);
    if (!strcmp(k, "Position")) return pushv(s, p->pos);
    if (!strcmp(k, "Size")) return pushv(s, p->size);
    if (!strcmp(k, "Color")) return pushc(s, p->r, p->g, p->b);
    if (!strcmp(k, "Anchored")) { lua_pushboolean(s, p->anchored); return 1; }
    if (!strcmp(k, "Name")) { lua_pushstring(s, p->name); return 1; }
    if (!strcmp(k, "ClassName")) { lua_pushstring(s, "Part"); return 1; }
    if (!strcmp(k, "Parent")) { if (p->active) pushinst(s, -1); else lua_pushnil(s); return 1; }
    if (!strcmp(k, "Destroy")) { lua_pushcfunction(s, inst_destroy); return 1; }
    lua_pushnil(s);
    return 1;
}

static int inst_newindex(lua_State *s) {
    int i = getidx(s, 1);
    const char *k = luaL_checkstring(s, 2);
    if (i < 0) return 0;
    Part *p = getpart(s, i);
    if (!strcmp(k, "Position")) p->pos = readv(s, 3);
    else if (!strcmp(k, "Size")) p->size = readv(s, 3);
    else if (!strcmp(k, "Color")) {
        float o[3];
        readxyz(s, 3, "R", "G", "B", o);
        p->r = o[0]; p->g = o[1]; p->b = o[2];
    } else if (!strcmp(k, "Anchored")) p->anchored = lua_toboolean(s, 3);
    else if (!strcmp(k, "Name")) snprintf(p->name, sizeof p->name, "%s", luaL_checkstring(s, 3));
    else if (!strcmp(k, "Parent")) {
        if (lua_isuserdata(s, 3) && getidx(s, 3) < 0) p->active = true;
        else p->active = false;
    }
    return 0;
}

static int inst_new(lua_State *s) {
    const char *c = luaL_checkstring(s, 1);
    if (strcmp(c, "Part")) return luaL_error(s, "Only Part is supported");
    int i = part_new();
    if (i < 0) return luaL_error(s, "Too many parts");
    return pushinst(s, i);
}

static int l_print(lua_State *s) {
    int n = lua_gettop(s);
    char b[64] = "";
    for (int i = 1; i <= n; i++) {
        const char *t = luaL_tolstring(s, i, NULL);
        strncat(b, t, sizeof(b) - strlen(b) - 2);
        strncat(b, " ", sizeof(b) - strlen(b) - 1);
        lua_pop(s, 1);
    }
    logmsg(b);
    return 0;
}

static int l_wait(lua_State *s) {
    double t = luaL_optnumber(s, 1, 0.03);
    wakeAt = nowS() + t;
    return lua_yield(s, 0);
}

static void hook(lua_State *s, lua_Debug *d) {
    (void)d;
    luaL_error(s, "script ran too long without wait()");
}

static const luaL_Reg vm[] = {{"__add", v_add}, {"__sub", v_sub}, {"__mul", v_mul}, {NULL, NULL}};
static const luaL_Reg im[] = {{"__index", inst_index}, {"__newindex", inst_newindex}, {NULL, NULL}};

static void setup(void) {
    luaL_openlibs(L);
    const char *rm[] = {"io", "os", "package", "debug", "dofile", "loadfile", "require", NULL};
    for (int i = 0; rm[i]; i++) { lua_pushnil(L); lua_setglobal(L, rm[i]); }

    luaL_newmetatable(L, "V3"); luaL_setfuncs(L, vm, 0); lua_pop(L, 1);
    luaL_newmetatable(L, "Inst"); luaL_setfuncs(L, im, 0); lua_pop(L, 1);

    lua_register(L, "print", l_print);
    lua_register(L, "wait", l_wait);

    lua_newtable(L); lua_pushcfunction(L, l_wait); lua_setfield(L, -2, "wait"); lua_setglobal(L, "task");
    lua_newtable(L); lua_pushcfunction(L, v_new); lua_setfield(L, -2, "new"); lua_setglobal(L, "Vector3");
    lua_newtable(L);
    lua_pushcfunction(L, c_new); lua_setfield(L, -2, "new");
    lua_pushcfunction(L, c_rgb); lua_setfield(L, -2, "fromRGB");
    lua_setglobal(L, "Color3");
    lua_newtable(L); lua_pushcfunction(L, inst_new); lua_setfield(L, -2, "new"); lua_setglobal(L, "Instance");

    pushinst(L, -1); lua_setglobal(L, "workspace");
    lua_newtable(L);
    pushinst(L, -1); lua_setfield(L, -2, "Workspace");
    lua_newtable(L);
    lua_newtable(L);
    lua_pushstring(L, username); lua_setfield(L, -2, "Name");
    lua_setfield(L, -2, "LocalPlayer");
    lua_setfield(L, -2, "Players");
    lua_setglobal(L, "game");
}

void lua_stop(void) {
    if (L) { lua_close(L); L = NULL; co = NULL; }
    running = false;
}

void lua_run(const char *src) {
    lua_stop();
    L = luaL_newstate();
    if (!L) return;
    setup();
    if (luaL_loadstring(L, src) != LUA_OK) {
        logmsg(lua_tostring(L, -1));
        lua_close(L);
        L = NULL;
        return;
    }
    co = lua_newthread(L);
    lua_pushvalue(L, -2);
    lua_xmove(L, co, 1);
    luaL_ref(L, LUA_REGISTRYINDEX);
    lua_pop(L, 1);
    running = true;
    wakeAt = 0;
    logmsg("Script started");
}

void lua_step(void) {
    if (!running || nowS() < wakeAt) return;
    lua_sethook(co, hook, LUA_MASKCOUNT, 200000);
    int nres = 0;
#if LUA_VERSION_NUM >= 504
    int st = lua_resume(co, L, 0, &nres);
#else
    int st = lua_resume(co, L, 0);
#endif
    (void)nres;
    if (st == LUA_YIELD) {
        lua_settop(co, 0);
    } else if (st == LUA_OK) {
        running = false;
        logmsg("Script finished");
    } else {
        logmsg(lua_tostring(co, -1));
        running = false;
    }
}
