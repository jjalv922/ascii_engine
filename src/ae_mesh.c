/* SPDX-License-Identifier: Apache-2.0
 * Copyright 2026 jjalv922 - ASCII Engine (https://github.com/jjalv922/ascii_engine) */
/*
 * ae_mesh.c - Mallas: creacion, primitivas procedurales y cargador OBJ.
 * Winding: caras frontales en sentido antihorario vistas desde fuera (CCW).
 */
#include "ae_internal.h"
#include <math.h>
#include <ctype.h>

struct ae_mesh {
    ae_vertex* v; int nv, cap_v;
    uint32_t* idx; int ni, cap_i;
};

static ae_mesh* mesh_new(void) { return (ae_mesh*)calloc(1, sizeof(ae_mesh)); }

static int push_v(ae_mesh* m, ae_vec3 p, ae_vec3 n, float u, float v)
{
    ae_vertex* x;
    if (m->nv >= m->cap_v) {
        int cap = m->cap_v ? m->cap_v * 2 : 64;
        ae_vertex* nvp = (ae_vertex*)realloc(m->v, sizeof(ae_vertex) * (size_t)cap);
        if (!nvp) return -1;
        m->v = nvp; m->cap_v = cap;
    }
    x = &m->v[m->nv];
    x->position = p; x->normal = n; x->uv = ae_v2(u, v); x->color = ae_rgb(1, 1, 1);
    return m->nv++;
}

static void push_tri(ae_mesh* m, int a, int b, int c)
{
    if (a < 0 || b < 0 || c < 0) return;
    if (m->ni + 3 > m->cap_i) {
        int cap = m->cap_i ? m->cap_i * 2 : 96;
        uint32_t* ni = (uint32_t*)realloc(m->idx, sizeof(uint32_t) * (size_t)cap);
        if (!ni) return;
        m->idx = ni; m->cap_i = cap;
    }
    m->idx[m->ni++] = (uint32_t)a; m->idx[m->ni++] = (uint32_t)b; m->idx[m->ni++] = (uint32_t)c;
}

ae_mesh* ae_mesh_create(const ae_vertex* vertices, int nv, const uint32_t* indices, int ni)
{
    ae_mesh* m;
    if (!vertices || nv <= 0) return NULL;
    m = mesh_new();
    if (!m) return NULL;
    m->v = (ae_vertex*)malloc(sizeof(ae_vertex) * (size_t)nv);
    m->nv = m->cap_v = nv;
    if (!m->v) { free(m); return NULL; }
    memcpy(m->v, vertices, sizeof(ae_vertex) * (size_t)nv);
    if (indices && ni > 0) {
        m->idx = (uint32_t*)malloc(sizeof(uint32_t) * (size_t)ni);
        if (!m->idx) { ae_mesh_destroy(m); return NULL; }
        memcpy(m->idx, indices, sizeof(uint32_t) * (size_t)ni);
        m->ni = m->cap_i = ni;
    } else {
        int i;
        m->idx = (uint32_t*)malloc(sizeof(uint32_t) * (size_t)nv);
        if (!m->idx) { ae_mesh_destroy(m); return NULL; }
        for (i = 0; i < nv; ++i) m->idx[i] = (uint32_t)i;
        m->ni = m->cap_i = nv - nv % 3;
    }
    return m;
}

void ae_mesh_destroy(ae_mesh* m)
{
    if (!m) return;
    free(m->v); free(m->idx); free(m);
}

int ae_mesh_vertex_count(const ae_mesh* m) { return m ? m->nv : 0; }
int ae_mesh_index_count(const ae_mesh* m) { return m ? m->ni : 0; }
const ae_vertex* ae_mesh_vertices(const ae_mesh* m) { return m ? m->v : NULL; }
const uint32_t* ae_mesh_indices(const ae_mesh* m) { return m ? m->idx : NULL; }

void ae_mesh_bounds(const ae_mesh* m, ae_vec3* mn, ae_vec3* mx)
{
    int i;
    ae_vec3 a = ae_v3(0, 0, 0), b = ae_v3(0, 0, 0);
    if (m && m->nv > 0) {
        a = b = m->v[0].position;
        for (i = 1; i < m->nv; ++i) {
            ae_vec3 p = m->v[i].position;
            a.x = ae_minf(a.x, p.x); a.y = ae_minf(a.y, p.y); a.z = ae_minf(a.z, p.z);
            b.x = ae_maxf(b.x, p.x); b.y = ae_maxf(b.y, p.y); b.z = ae_maxf(b.z, p.z);
        }
    }
    if (mn) *mn = a;
    if (mx) *mx = b;
}

void ae_mesh_recompute_normals(ae_mesh* m)
{
    int i;
    if (!m) return;
    for (i = 0; i < m->nv; ++i) m->v[i].normal = ae_v3(0, 0, 0);
    for (i = 0; i + 2 < m->ni; i += 3) {
        ae_vertex *a, *b, *c;
        ae_vec3 n;
        /* indices fuera de rango (mallas de usuario): se ignoran igual que al dibujar */
        if (m->idx[i] >= (uint32_t)m->nv || m->idx[i + 1] >= (uint32_t)m->nv || m->idx[i + 2] >= (uint32_t)m->nv) continue;
        a = &m->v[m->idx[i]]; b = &m->v[m->idx[i + 1]]; c = &m->v[m->idx[i + 2]];
        n = ae_v3_cross(ae_v3_sub(b->position, a->position), ae_v3_sub(c->position, a->position));
        a->normal = ae_v3_add(a->normal, n); b->normal = ae_v3_add(b->normal, n); c->normal = ae_v3_add(c->normal, n);
    }
    for (i = 0; i < m->nv; ++i) m->v[i].normal = ae_v3_normalize(m->v[i].normal);
}

void ae_mesh_set_color(ae_mesh* m, ae_color c)
{
    int i;
    if (!m) return;
    for (i = 0; i < m->nv; ++i) m->v[i].color = c;
}

/* ---------------------------------------------------------------- primitivas */

static void add_face(ae_mesh* m, ae_vec3 n, ae_vec3 u, ae_vec3 v, ae_vec3 half)
{
    /* esquinas = n + (+-u) + (+-v), escaladas por half; u x v = n -> CCW desde fuera */
    ae_vec3 c[4];
    int b, i;
    c[0] = ae_v3_sub(ae_v3_sub(n, u), v);
    c[1] = ae_v3_sub(ae_v3_add(n, u), v);
    c[2] = ae_v3_add(ae_v3_add(n, u), v);
    c[3] = ae_v3_add(ae_v3_sub(n, u), v);
    b = m->nv;
    for (i = 0; i < 4; ++i) {
        static const float uv[4][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
        push_v(m, ae_v3_mul(c[i], half), n, uv[i][0], uv[i][1]);
    }
    push_tri(m, b, b + 1, b + 2);
    push_tri(m, b, b + 2, b + 3);
}

ae_mesh* ae_mesh_box(ae_vec3 size)
{
    ae_mesh* m = mesh_new();
    ae_vec3 h = ae_v3_scale(size, 0.5f);
    if (!m) return NULL;
    add_face(m, ae_v3(1, 0, 0), ae_v3(0, 0, -1), ae_v3(0, 1, 0), h);
    add_face(m, ae_v3(-1, 0, 0), ae_v3(0, 0, 1), ae_v3(0, 1, 0), h);
    add_face(m, ae_v3(0, 1, 0), ae_v3(1, 0, 0), ae_v3(0, 0, -1), h);
    add_face(m, ae_v3(0, -1, 0), ae_v3(1, 0, 0), ae_v3(0, 0, 1), h);
    add_face(m, ae_v3(0, 0, 1), ae_v3(1, 0, 0), ae_v3(0, 1, 0), h);
    add_face(m, ae_v3(0, 0, -1), ae_v3(-1, 0, 0), ae_v3(0, 1, 0), h);
    return m;
}

ae_mesh* ae_mesh_cube(float size) { return ae_mesh_box(ae_v3(size, size, size)); }

ae_mesh* ae_mesh_plane(float w, float d, int n)
{
    ae_mesh* m = mesh_new();
    int i, j;
    if (!m) return NULL;
    if (n < 1) n = 1;
    for (j = 0; j <= n; ++j)
        for (i = 0; i <= n; ++i)
            push_v(m, ae_v3(-w * 0.5f + w * i / n, 0.0f, -d * 0.5f + d * j / n), ae_v3(0, 1, 0),
                   (float)i / n, 1.0f - (float)j / n);
    for (j = 0; j < n; ++j)
        for (i = 0; i < n; ++i) {
            int a = j * (n + 1) + i, b = (j + 1) * (n + 1) + i, c = b + 1, e = a + 1;
            push_tri(m, a, b, c);
            push_tri(m, a, c, e);
        }
    return m;
}

ae_mesh* ae_mesh_sphere(float radius, int seg, int rings)
{
    ae_mesh* m = mesh_new();
    int r, s;
    if (!m) return NULL;
    if (seg < 3) seg = 3;
    if (rings < 2) rings = 2;
    for (r = 0; r <= rings; ++r) {
        float th = AE_PI * r / rings;
        for (s = 0; s <= seg; ++s) {
            float ph = 2.0f * AE_PI * s / seg;
            ae_vec3 n = ae_v3(sinf(th) * cosf(ph), cosf(th), sinf(th) * sinf(ph));
            push_v(m, ae_v3_scale(n, radius), n, (float)s / seg, 1.0f - (float)r / rings);
        }
    }
    for (r = 0; r < rings; ++r)
        for (s = 0; s < seg; ++s) {
            int a = r * (seg + 1) + s, b = (r + 1) * (seg + 1) + s, c = b + 1, d = a + 1;
            if (r != rings - 1) push_tri(m, a, c, b); /* degenerado en el polo inferior */
            if (r != 0) push_tri(m, a, d, c);         /* degenerado en el polo superior */
        }
    return m;
}

static void add_cap(ae_mesh* m, float y, float radius, int seg, int top)
{
    int s, center = push_v(m, ae_v3(0, y, 0), ae_v3(0, top ? 1.0f : -1.0f, 0), 0.5f, 0.5f);
    int first = m->nv;
    for (s = 0; s <= seg; ++s) {
        float ph = 2.0f * AE_PI * s / seg;
        push_v(m, ae_v3(cosf(ph) * radius, y, sinf(ph) * radius), ae_v3(0, top ? 1.0f : -1.0f, 0),
               0.5f + 0.5f * cosf(ph), 0.5f + 0.5f * sinf(ph));
    }
    for (s = 0; s < seg; ++s) {
        if (top) push_tri(m, center, first + s + 1, first + s);
        else push_tri(m, center, first + s, first + s + 1);
    }
}

ae_mesh* ae_mesh_cylinder(float radius, float height, int seg)
{
    ae_mesh* m = mesh_new();
    int s;
    float hh = height * 0.5f;
    if (!m) return NULL;
    if (seg < 3) seg = 3;
    for (s = 0; s <= seg; ++s) {
        float ph = 2.0f * AE_PI * s / seg;
        ae_vec3 n = ae_v3(cosf(ph), 0, sinf(ph));
        push_v(m, ae_v3(n.x * radius, -hh, n.z * radius), n, (float)s / seg, 0.0f);
        push_v(m, ae_v3(n.x * radius, hh, n.z * radius), n, (float)s / seg, 1.0f);
    }
    for (s = 0; s < seg; ++s) {
        int b0 = s * 2, t0 = s * 2 + 1, b1 = (s + 1) * 2, t1 = (s + 1) * 2 + 1;
        push_tri(m, b0, t0, t1);
        push_tri(m, b0, t1, b1);
    }
    add_cap(m, hh, radius, seg, 1);
    add_cap(m, -hh, radius, seg, 0);
    return m;
}

ae_mesh* ae_mesh_cone(float radius, float height, int seg)
{
    ae_mesh* m = mesh_new();
    int s;
    float hh = height * 0.5f;
    if (!m) return NULL;
    if (seg < 3) seg = 3;
    for (s = 0; s < seg; ++s) {
        float p0 = 2.0f * AE_PI * s / seg, p1 = 2.0f * AE_PI * (s + 1) / seg, pm = (p0 + p1) * 0.5f;
        ae_vec3 n0 = ae_v3_normalize(ae_v3(cosf(p0) * height, radius, sinf(p0) * height));
        ae_vec3 n1 = ae_v3_normalize(ae_v3(cosf(p1) * height, radius, sinf(p1) * height));
        ae_vec3 nm = ae_v3_normalize(ae_v3(cosf(pm) * height, radius, sinf(pm) * height));
        int a = push_v(m, ae_v3(cosf(p0) * radius, -hh, sinf(p0) * radius), n0, (float)s / seg, 0.0f);
        int b = push_v(m, ae_v3(cosf(p1) * radius, -hh, sinf(p1) * radius), n1, (float)(s + 1) / seg, 0.0f);
        int apex = push_v(m, ae_v3(0, hh, 0), nm, (s + 0.5f) / seg, 1.0f);
        push_tri(m, a, apex, b);
    }
    add_cap(m, -hh, radius, seg, 0);
    return m;
}

ae_mesh* ae_mesh_torus(float R, float r, int seg, int sides)
{
    ae_mesh* m = mesh_new();
    int i, j;
    if (!m) return NULL;
    if (seg < 3) seg = 3;
    if (sides < 3) sides = 3;
    for (i = 0; i <= seg; ++i) {
        float ph = 2.0f * AE_PI * i / seg;
        for (j = 0; j <= sides; ++j) {
            float th = 2.0f * AE_PI * j / sides;
            ae_vec3 n = ae_v3(cosf(th) * cosf(ph), sinf(th), cosf(th) * sinf(ph));
            ae_vec3 p = ae_v3((R + r * cosf(th)) * cosf(ph), r * sinf(th), (R + r * cosf(th)) * sinf(ph));
            push_v(m, p, n, (float)i / seg, (float)j / sides);
        }
    }
    for (i = 0; i < seg; ++i)
        for (j = 0; j < sides; ++j) {
            int a = i * (sides + 1) + j, b = (i + 1) * (sides + 1) + j, c = b + 1, d = a + 1;
            push_tri(m, a, d, c);
            push_tri(m, a, c, b);
        }
    return m;
}

/* ---------------------------------------------------------------- OBJ */

typedef struct { float* d; int n, cap; } fbuf;
static int fpush(fbuf* b, float* v, int k)
{
    int i;
    for (i = 0; i < k; ++i) if (!ae__finite(v[i])) v[i] = 0.0f; /* "nan"/"inf" en el fichero */
    if (b->n + k > b->cap) {
        int cap = b->cap ? b->cap * 2 : 256;
        float* nd;
        while (cap < b->n + k) cap *= 2;
        nd = (float*)realloc(b->d, sizeof(float) * (size_t)cap);
        if (!nd) return 0;
        b->d = nd; b->cap = cap;
    }
    for (i = 0; i < k; ++i) b->d[b->n++] = v[i];
    return 1;
}

static int resolve_index(int idx, int count)
{
    if (idx > 0) return idx - 1 < count ? idx - 1 : -1;
    if (idx < 0) return count + idx >= 0 ? count + idx : -1;
    return -1;
}

ae_mesh* ae_mesh_parse_obj(const char* text)
{
    fbuf P = {0}, T = {0}, N = {0};
    ae_mesh* m;
    const char* s = text;
    int any_normal_missing = 0;
    if (!text) return NULL;
    m = mesh_new();
    if (!m) return NULL;
    while (*s) {
        const char* eol = s;
        char line[1024];
        size_t len;
        while (*eol && *eol != '\n') ++eol;
        len = (size_t)(eol - s);
        if (len >= sizeof(line)) len = sizeof(line) - 1;
        memcpy(line, s, len);
        line[len] = 0;
        s = *eol ? eol + 1 : eol;
        {
            char* p = line;
            while (*p == ' ' || *p == '\t') ++p;
            if (p[0] == 'v' && (p[1] == ' ' || p[1] == '\t')) {
                float v[3] = {0, 0, 0};
                sscanf(p + 2, "%f %f %f", &v[0], &v[1], &v[2]);
                fpush(&P, v, 3);
            } else if (p[0] == 'v' && p[1] == 't') {
                float v[2] = {0, 0};
                sscanf(p + 2, "%f %f", &v[0], &v[1]);
                fpush(&T, v, 2);
            } else if (p[0] == 'v' && p[1] == 'n') {
                float v[3] = {0, 0, 0};
                sscanf(p + 2, "%f %f %f", &v[0], &v[1], &v[2]);
                fpush(&N, v, 3);
            } else if (p[0] == 'f' && (p[1] == ' ' || p[1] == '\t')) {
                int corners[64], nc = 0, k;
                char* q = p + 1;
                while (*q && nc < 64) {
                    int vi = 0, ti = 0, ni = 0, pi, tt, nn, vid;
                    ae_vec3 pos, nor = ae_v3(0, 0, 0);
                    float u = 0, v = 0;
                    while (*q == ' ' || *q == '\t' || *q == '\r') ++q;
                    if (!*q) break;
                    vi = (int)strtol(q, &q, 10);
                    if (*q == '/') {
                        ++q;
                        if (*q != '/') ti = (int)strtol(q, &q, 10);
                        if (*q == '/') { ++q; ni = (int)strtol(q, &q, 10); }
                    }
                    while (*q && *q != ' ' && *q != '\t') ++q;
                    pi = resolve_index(vi, P.n / 3);
                    if (pi < 0) continue;
                    pos = ae_v3(P.d[pi * 3], P.d[pi * 3 + 1], P.d[pi * 3 + 2]);
                    tt = resolve_index(ti, T.n / 2);
                    if (tt >= 0) { u = T.d[tt * 2]; v = T.d[tt * 2 + 1]; }
                    nn = resolve_index(ni, N.n / 3);
                    if (nn >= 0) nor = ae_v3(N.d[nn * 3], N.d[nn * 3 + 1], N.d[nn * 3 + 2]);
                    else any_normal_missing = 1;
                    vid = push_v(m, pos, nor, u, v);
                    if (vid >= 0) corners[nc++] = vid;
                }
                for (k = 1; k + 1 < nc; ++k) push_tri(m, corners[0], corners[k], corners[k + 1]);
            }
        }
    }
    free(P.d); free(T.d); free(N.d);
    if (m->ni == 0) { ae_mesh_destroy(m); ae__set_error("OBJ sin caras"); return NULL; }
    if (any_normal_missing) ae_mesh_recompute_normals(m);
    return m;
}

ae_mesh* ae_mesh_load_obj(const char* path)
{
    FILE* f = fopen(path, "rb");
    long size;
    char* buf;
    ae_mesh* m;
    if (!f) { ae__set_error("no se pudo abrir '%s'", path); return NULL; }
    fseek(f, 0, SEEK_END);
    size = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (size < 0) { fclose(f); return NULL; }
    buf = (char*)malloc((size_t)size + 1);
    if (!buf) { fclose(f); return NULL; }
    size = (long)fread(buf, 1, (size_t)size, f);
    buf[size] = 0;
    fclose(f);
    m = ae_mesh_parse_obj(buf);
    free(buf);
    return m;
}
