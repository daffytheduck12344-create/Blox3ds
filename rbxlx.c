#include "ro3ds.h"

static void clean(const char *in, char *out, int n) {
    int j = 0;
    for (int i = 0; in[i] && j < n - 1; i++) {
        char c = in[i];
        out[j++] = (c == '<' || c == '>' || c == '&' || c == '"') ? '_' : c;
    }
    out[j] = 0;
}

bool rbxlx_save(const char *path) {
    FILE *f = fopen(path, "w");
    if (!f) return false;
    fprintf(f, "<roblox version=\"4\">\n");
    fprintf(f, "<Item class=\"Workspace\" referent=\"RBX0\"><Properties><string name=\"Name\">Workspace</string></Properties>\n");
    for (int i = 0; i < MAX_PARTS; i++) {
        Part *p = &parts[i];
        if (!p->used || !p->active) continue;
        char nm[32];
        clean(p->name, nm, sizeof nm);
        unsigned c = ((unsigned)(p->r * 255.0f + 0.5f) << 16) | ((unsigned)(p->g * 255.0f + 0.5f) << 8) |
                     (unsigned)(p->b * 255.0f + 0.5f);
        fprintf(f, "<Item class=\"Part\" referent=\"RBX%d\"><Properties>\n", i + 1);
        fprintf(f, "<string name=\"Name\">%s</string>\n", nm);
        fprintf(f, "<bool name=\"Anchored\">%s</bool>\n", p->anchored ? "true" : "false");
        fprintf(f, "<Vector3 name=\"size\"><X>%g</X><Y>%g</Y><Z>%g</Z></Vector3>\n", p->size.x, p->size.y, p->size.z);
        fprintf(f, "<CoordinateFrame name=\"CFrame\"><X>%g</X><Y>%g</Y><Z>%g</Z>"
                   "<R00>1</R00><R01>0</R01><R02>0</R02><R10>0</R10><R11>1</R11><R12>0</R12>"
                   "<R20>0</R20><R21>0</R21><R22>1</R22></CoordinateFrame>\n", p->pos.x, p->pos.y, p->pos.z);
        fprintf(f, "<Color3uint8 name=\"Color3uint8\">%u</Color3uint8>\n", 0xFF000000u | c);
        fprintf(f, "</Properties></Item>\n");
    }
    fprintf(f, "</Item>\n");
    fprintf(f, "<Item class=\"ServerScriptService\" referent=\"RBXS\"><Properties><string name=\"Name\">ServerScriptService</string></Properties>\n");
    fprintf(f, "<Item class=\"Script\" referent=\"RBXSC\"><Properties><string name=\"Name\">Script</string>\n");
    fprintf(f, "<ProtectedString name=\"Source\"><![CDATA[%s]]></ProtectedString></Properties></Item>\n", scriptSrc);
    fprintf(f, "</Item>\n</roblox>\n");
    fclose(f);
    return true;
}

static const char *find(const char *s, const char *e, const char *m) {
    const char *p = strstr(s, m);
    return (p && p < e) ? p : NULL;
}

static bool num(const char *s, const char *e, const char *base, const char *tag, float *o) {
    const char *b = find(s, e, base);
    if (!b) return false;
    const char *t = find(b, e, tag);
    if (!t) return false;
    *o = strtof(t + strlen(tag), NULL);
    return true;
}

bool rbxlx_load(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    if (n <= 0 || n > 400000) { fclose(f); return false; }
    rewind(f);
    char *b = malloc(n + 1);
    if (!b) { fclose(f); return false; }
    if (fread(b, 1, n, f) != (size_t)n) { fclose(f); free(b); return false; }
    b[n] = 0;
    fclose(f);

    memset(parts, 0, sizeof parts);
    const char *p = b;
    while ((p = strstr(p, "<Item class=\"Part\"")) != NULL) {
        const char *e = strstr(p, "</Item>");
        if (!e) break;
        int i = part_new();
        if (i < 0) break;
        Part *q = &parts[i];
        q->active = true;
        q->anchored = true;

        const char *nm = "<string name=\"Name\">";
        const char *t = find(p, e, nm);
        if (t) {
            t += strlen(nm);
            int j = 0;
            while (*t && *t != '<' && j < 31) q->name[j++] = *t++;
            q->name[j] = 0;
        }
        const char *an = "<bool name=\"Anchored\">";
        t = find(p, e, an);
        if (t) q->anchored = !strncmp(t + strlen(an), "true", 4);

        float x = 4, y = 1, z = 2;
        const char *sz = find(p, e, "<Vector3 name=\"size\">") ? "<Vector3 name=\"size\">" : "<Vector3 name=\"Size\">";
        num(p, e, sz, "<X>", &x); num(p, e, sz, "<Y>", &y); num(p, e, sz, "<Z>", &z);
        q->size = (V3){x, y, z};

        const char *cf = "<CoordinateFrame name=\"CFrame\">";
        num(p, e, cf, "<X>", &q->pos.x); num(p, e, cf, "<Y>", &q->pos.y); num(p, e, cf, "<Z>", &q->pos.z);

        const char *co = "<Color3uint8 name=\"Color3uint8\">";
        t = find(p, e, co);
        if (t) {
            unsigned long c = strtoul(t + strlen(co), NULL, 10);
            q->r = ((c >> 16) & 255) / 255.0f;
            q->g = ((c >> 8) & 255) / 255.0f;
            q->b = (c & 255) / 255.0f;
        }
        p = e + 7;
    }

    const char *m = "<ProtectedString name=\"Source\"><![CDATA[";
    const char *s = strstr(b, m);
    if (s) {
        s += strlen(m);
        const char *end = strstr(s, "]]>");
        if (end) {
            size_t l = end - s;
            if (l >= SRC_MAX) l = SRC_MAX - 1;
            memcpy(scriptSrc, s, l);
            scriptSrc[l] = 0;
        }
    }
    free(b);
    return true;
}
