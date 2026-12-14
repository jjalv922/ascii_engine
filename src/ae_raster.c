/* SPDX-License-Identifier: Apache-2.0
 * Copyright 2026 jjalv922 - ASCII Engine (https://github.com/jjalv922/ascii_engine) */
/*
 * ae_raster.c - Rasterizador por software hacia el buffer de sub-muestras.
 *
 * Pipeline: vertices -> clip space -> recorte contra los 6 planos del frustum
 * (Sutherland-Hodgman) -> division perspectiva -> funciones de arista con
 * interpolacion perspectiva-correcta -> sombreado Blinn-Phong por muestra -> z-test.
 * Cada muestra guarda color, profundidad, normal y glifo forzado (material).
 */
#include "ae_internal.h"
#include <math.h>

/* layout de un vertice transformado */
enum { V_CX, V_CY, V_CZ, V_CW, V_WX, V_WY, V_WZ, V_NX, V_NY, V_NZ, V_U, V_V, V_R, V_G, V_B, V_A, V_COUNT };
#define V_ATTR_FIRST V_WX
#define MAX_POLY 12

typedef struct { float v[V_COUNT]; } rvert;

typedef struct {
    const ae_material* mat;
    ae_vec3 eye;
    int lit;
    ae_light lights[AE_MAX_LIGHTS];
    int nlights;
    ae_color ambient;
    int fog;
    ae_color fog_color;
    float fog_start, fog_inv;
} shade_ctx;

void ae__clear_raster(ae_context* ctx)
{
    int i, n = ctx->rw * ctx->rh;
    float r = ctx->clear_color.r, g = ctx->clear_color.g, b = ctx->clear_color.b;
    float* c = ctx->rgb;
    for (i = 0; i < n; ++i) { c[0] = r; c[1] = g; c[2] = b; c += 3; }
    for (i = 0; i < n; ++i) ctx->depth[i] = 1.0f;
    memset(ctx->nrm, 0, (size_t)n * 3 * sizeof(float));
    memset(ctx->hint, 0, (size_t)n);
}

static void setup_shade(ae_context* ctx, shade_ctx* s, const ae_material* mat)
{
    int i;
    s->mat = mat;
    s->eye = ctx->eye;
    s->lit = !mat->unlit;
    s->nlights = ctx->nlights;
    for (i = 0; i < ctx->nlights; ++i) {
        s->lights[i] = ctx->lights[i];
        if (s->lights[i].type == AE_LIGHT_DIRECTIONAL)
            s->lights[i].direction = ae_v3_neg(ae_v3_normalize(s->lights[i].direction)); /* hacia la luz */
    }
    s->ambient = ctx->ambient;
    s->fog = ctx->fog_end > ctx->fog_start;
    s->fog_color = ctx->fog_color;
    s->fog_start = ctx->fog_start;
    s->fog_inv = s->fog ? 1.0f / (ctx->fog_end - ctx->fog_start) : 0.0f;
}

/* Devuelve 0 si la muestra se descarta (alpha test). */
static int shade(const shade_ctx* s, const float* a, int backface, float* out_rgb, float* out_n)
{
    const ae_material* m = s->mat;
    float br = m->color.r * a[V_R], bg = m->color.g * a[V_G], bb = m->color.b * a[V_B];
    float ba = m->color.a * a[V_A];
    float r, g, b;
    ae_vec3 n = ae_v3(a[V_NX], a[V_NY], a[V_NZ]);
    if (m->texture) {
        ae_color t = ae_texture_sample(m->texture, a[V_U], a[V_V]);
        br *= t.r; bg *= t.g; bb *= t.b; ba *= t.a;
    }
    if (ba < 0.5f) return 0;
    n = ae_v3_normalize(n);
    if (backface) n = ae_v3_neg(n);
    out_n[0] = n.x; out_n[1] = n.y; out_n[2] = n.z;
    if (!s->lit) {
        r = br; g = bg; b = bb;
    } else {
        ae_vec3 wp = ae_v3(a[V_WX], a[V_WY], a[V_WZ]);
        ae_vec3 v = ae_v3_normalize(ae_v3_sub(s->eye, wp));
        int i;
        r = s->ambient.r * br; g = s->ambient.g * bg; b = s->ambient.b * bb;
        for (i = 0; i < s->nlights; ++i) {
            const ae_light* L = &s->lights[i];
            ae_vec3 ld; float att = L->intensity, ndl;
            if (L->type == AE_LIGHT_DIRECTIONAL) {
                ld = L->direction;
            } else {
                ae_vec3 d = ae_v3_sub(L->position, wp);
                float dist = ae_v3_length(d), k;
                if (L->range > 0.0f && dist >= L->range) continue;
                ld = dist > 1e-6f ? ae_v3_scale(d, 1.0f / dist) : ae_v3(0, 1, 0);
                k = L->range > 0.0f ? 1.0f - dist / L->range : 1.0f;
                att *= k * k;
            }
            ndl = ae_v3_dot(n, ld);
            if (ndl <= 0.0f) continue;
            r += br * L->color.r * ndl * att;
            g += bg * L->color.g * ndl * att;
            b += bb * L->color.b * ndl * att;
            if (m->specular > 0.0f) {
                ae_vec3 h = ae_v3_normalize(ae_v3_add(ld, v));
                float sp = powf(ae_maxf(ae_v3_dot(n, h), 0.0f), m->shininess > 1.0f ? m->shininess : 1.0f) * m->specular * att;
                r += L->color.r * sp; g += L->color.g * sp; b += L->color.b * sp;
            }
        }
    }
    r += m->emissive.r; g += m->emissive.g; b += m->emissive.b;
    if (s->fog) {
        float d = ae_v3_dist(s->eye, ae_v3(a[V_WX], a[V_WY], a[V_WZ]));
        float f = ae_clampf((d - s->fog_start) * s->fog_inv, 0.0f, 1.0f);
        r = ae_lerpf(r, s->fog_color.r, f); g = ae_lerpf(g, s->fog_color.g, f); b = ae_lerpf(b, s->fog_color.b, f);
    }
    out_rgb[0] = r; out_rgb[1] = g; out_rgb[2] = b;
    return 1;
}

static float plane_dist(const rvert* p, int plane)
{
    const float* v = p->v;
    switch (plane) {
    case 0: return v[V_CW] + v[V_CX];
    case 1: return v[V_CW] - v[V_CX];
    case 2: return v[V_CW] + v[V_CY];
    case 3: return v[V_CW] - v[V_CY];
    case 4: return v[V_CW] + v[V_CZ];
    default: return v[V_CW] - v[V_CZ];
    }
}

static void lerp_vert(rvert* out, const rvert* a, const rvert* b, float t)
{
    int k;
    for (k = 0; k < V_COUNT; ++k) out->v[k] = a->v[k] + (b->v[k] - a->v[k]) * t;
}

static int clip_polygon(rvert* poly, int n, rvert* tmp)
{
    int plane, i;
    for (plane = 0; plane < 6 && n > 0; ++plane) {
        int m = 0;
        for (i = 0; i < n; ++i) {
            const rvert* a = &poly[i];
            const rvert* b = &poly[(i + 1) % n];
            float da = plane_dist(a, plane), db = plane_dist(b, plane);
            if (da >= 0.0f) { if (m < MAX_POLY) tmp[m++] = *a; }
            if ((da >= 0.0f) != (db >= 0.0f)) {
                if (m < MAX_POLY) lerp_vert(&tmp[m++], a, b, da / (da - db));
            }
        }
        memcpy(poly, tmp, sizeof(rvert) * (size_t)m);
        n = m;
    }
    return n;
}

typedef struct { float x, y, z, iw; float attr[V_COUNT]; } svert;

static void to_screen(const ae_context* ctx, const rvert* in, svert* out)
{
    float iw = 1.0f / in->v[V_CW];
    int k;
    out->x = (in->v[V_CX] * iw * 0.5f + 0.5f) * ctx->rw;
    out->y = (0.5f - in->v[V_CY] * iw * 0.5f) * ctx->rh;
    out->z = in->v[V_CZ] * iw * 0.5f + 0.5f;
    out->iw = iw;
    for (k = V_ATTR_FIRST; k < V_COUNT; ++k) out->attr[k] = in->v[k] * iw; /* pre-divididos */
}

static void raster_triangle(ae_context* ctx, const shade_ctx* sc, const svert* p0, const svert* p1, const svert* p2,
                            int backface)
{
    float area = (p1->x - p0->x) * (p2->y - p0->y) - (p1->y - p0->y) * (p2->x - p0->x);
    const svert* a = p0; const svert* b = p1; const svert* c = p2;
    int minx, maxx, miny, maxy, x, y, k;
    float inv_area, e0r, e1r, e2r, e0dx, e1dx, e2dx, e0dy, e1dy, e2dy, px, py;
    const int rw = ctx->rw;
    char glyph = sc->mat->glyph;
    if (area < 0.0f) { b = p2; c = p1; area = -area; }
    if (!(area > 0.0f) || !ae__finite(area)) return; /* degenerado o NaN */
    inv_area = 1.0f / area;

    minx = (int)floorf(ae_minf(a->x, ae_minf(b->x, c->x)));
    maxx = (int)ceilf(ae_maxf(a->x, ae_maxf(b->x, c->x)));
    miny = (int)floorf(ae_minf(a->y, ae_minf(b->y, c->y)));
    maxy = (int)ceilf(ae_maxf(a->y, ae_maxf(b->y, c->y)));
    if (minx < 0) minx = 0;
    if (miny < 0) miny = 0;
    if (maxx > ctx->rw - 1) maxx = ctx->rw - 1;
    if (maxy > ctx->rh - 1) maxy = ctx->rh - 1;
    if (minx > maxx || miny > maxy) return;

    /* E_ab(p) = (b.x-a.x)(p.y-a.y) - (b.y-a.y)(p.x-a.x); pesos: w_a = E_bc, w_b = E_ca, w_c = E_ab */
    e0dx = b->y - c->y; e0dy = c->x - b->x;
    e1dx = c->y - a->y; e1dy = a->x - c->x;
    e2dx = a->y - b->y; e2dy = b->x - a->x;
    px = minx + 0.5f; py = miny + 0.5f;
    e0r = (c->x - b->x) * (py - b->y) - (c->y - b->y) * (px - b->x);
    e1r = (a->x - c->x) * (py - c->y) - (a->y - c->y) * (px - c->x);
    e2r = (b->x - a->x) * (py - a->y) - (b->y - a->y) * (px - a->x);

    for (y = miny; y <= maxy; ++y) {
        float e0 = e0r, e1 = e1r, e2 = e2r;
        int row = y * rw;
        for (x = minx; x <= maxx; ++x, e0 += e0dx, e1 += e1dx, e2 += e2dx) {
            float w0, w1, w2, z, q0, q1, q2, qs, attr[V_COUNT], rgb[3], n[3];
            int idx;
            if (e0 < 0.0f || e1 < 0.0f || e2 < 0.0f) continue;
            w0 = e0 * inv_area; w1 = e1 * inv_area; w2 = e2 * inv_area;
            z = w0 * a->z + w1 * b->z + w2 * c->z;
            idx = row + x;
            if (z >= ctx->depth[idx] || z < 0.0f) continue;
            q0 = w0 * a->iw; q1 = w1 * b->iw; q2 = w2 * c->iw;
            qs = q0 + q1 + q2;
            if (qs <= 0.0f) continue;
            qs = 1.0f / qs;
            for (k = V_ATTR_FIRST; k < V_COUNT; ++k)
                attr[k] = (w0 * a->attr[k] + w1 * b->attr[k] + w2 * c->attr[k]) * qs;
            if (!shade(sc, attr, backface, rgb, n)) continue;
            ctx->depth[idx] = z;
            ctx->rgb[idx * 3 + 0] = rgb[0]; ctx->rgb[idx * 3 + 1] = rgb[1]; ctx->rgb[idx * 3 + 2] = rgb[2];
            ctx->nrm[idx * 3 + 0] = n[0]; ctx->nrm[idx * 3 + 1] = n[1]; ctx->nrm[idx * 3 + 2] = n[2];
            ctx->hint[idx] = glyph;
            ctx->stats.pixels_shaded++;
        }
        e0r += e0dy; e1r += e1dy; e2r += e2dy;
    }
}

static void draw_clip_triangle(ae_context* ctx, const shade_ctx* sc, const rvert* v0, const rvert* v1, const rvert* v2)
{
    rvert poly[MAX_POLY], tmp[MAX_POLY];
    svert s[MAX_POLY];
    int n = 3, i, out_all[6] = {1, 1, 1, 1, 1, 1}, inside = 1, p;
    const rvert* tri[3];
    tri[0] = v0; tri[1] = v1; tri[2] = v2;
    for (p = 0; p < 6; ++p)
        for (i = 0; i < 3; ++i) {
            float d = plane_dist(tri[i], p);
            if (d >= 0.0f) out_all[p] = 0;
            else inside = 0;
        }
    for (p = 0; p < 6; ++p) if (out_all[p]) return; /* rechazo trivial */
    poly[0] = *v0; poly[1] = *v1; poly[2] = *v2;
    if (!inside) n = clip_polygon(poly, n, tmp);
    if (n < 3) return;
    for (i = 0; i < n; ++i) {
        to_screen(ctx, &poly[i], &s[i]);
        if (!ae__finite(s[i].x) || !ae__finite(s[i].y) || !ae__finite(s[i].z)) return; /* NaN / inf */
    }
    {
        /* orientacion: en pantalla (y hacia abajo) las caras frontales CCW tienen area < 0.
         * Se usa el area de TODO el poligono recortado: sus 3 primeros vertices pueden coincidir
         * (un vertice justo sobre un plano de recorte se duplica) y dar area 0. */
        float area = 0.0f;
        int back;
        for (i = 0; i < n; ++i) {
            const svert* sa = &s[i];
            const svert* sb = &s[(i + 1) % n];
            area += sa->x * sb->y - sb->x * sa->y;
        }
        if (area == 0.0f) return;
        back = area > 0.0f;
        if (back && !sc->mat->double_sided) return;
        for (i = 1; i + 1 < n; ++i) raster_triangle(ctx, sc, &s[0], &s[i], &s[i + 1], back);
    }
    ctx->stats.triangles++;
}

static rvert* scratch(ae_context* ctx, int n)
{
    if (n > ctx->vscratch_cap) {
        free(ctx->vscratch);
        ctx->vscratch = malloc(sizeof(rvert) * (size_t)n);
        ctx->vscratch_cap = ctx->vscratch ? n : 0;
    }
    return (rvert*)ctx->vscratch;
}

static void transform_vertices(ae_context* ctx, const ae_vertex* in, int n, ae_mat4 model, rvert* out)
{
    ae_mat4 mvp = ae_mat4_mul(ctx->viewproj, model);
    ae_mat4 nm = ae_mat4_transpose(ae_mat4_inverse(model));
    int i;
    for (i = 0; i < n; ++i) {
        const ae_vertex* s = &in[i];
        ae_vec4 c = ae_mat4_mul_v4(mvp, ae_v4(s->position.x, s->position.y, s->position.z, 1.0f));
        ae_vec3 w = ae_mat4_transform_point(model, s->position);
        ae_vec3 nn = ae_mat4_transform_dir(nm, s->normal);
        float* v = out[i].v;
        v[V_CX] = c.x; v[V_CY] = c.y; v[V_CZ] = c.z; v[V_CW] = c.w;
        v[V_WX] = w.x; v[V_WY] = w.y; v[V_WZ] = w.z;
        v[V_NX] = nn.x; v[V_NY] = nn.y; v[V_NZ] = nn.z;
        v[V_U] = s->uv.x; v[V_V] = s->uv.y;
        v[V_R] = s->color.r; v[V_G] = s->color.g; v[V_B] = s->color.b; v[V_A] = s->color.a;
    }
}

static void draw_indexed(ae_context* ctx, const ae_vertex* verts, int nv, const uint32_t* idx, int ni,
                         ae_mat4 model, const ae_material* mat)
{
    shade_ctx sc;
    rvert* tv;
    int i;
    ae_material defm;
    double t0;
    if (!ctx || !verts || nv <= 0 || ctx->rw <= 0) return;
    if (!mat) { defm = ae_default_material(); mat = &defm; }
    tv = scratch(ctx, nv);
    if (!tv) return;
    t0 = ae__plat_time();
    ctx->resolved = 0; /* el G-buffer cambia: las celdas se recalcularan al consultarlas */
    transform_vertices(ctx, verts, nv, model, tv);
    setup_shade(ctx, &sc, mat);
    if (idx) {
        for (i = 0; i + 2 < ni; i += 3) {
            uint32_t a = idx[i], b = idx[i + 1], c = idx[i + 2];
            if (a >= (uint32_t)nv || b >= (uint32_t)nv || c >= (uint32_t)nv) continue;
            draw_clip_triangle(ctx, &sc, &tv[a], &tv[b], &tv[c]);
        }
    } else {
        for (i = 0; i + 2 < nv; i += 3) draw_clip_triangle(ctx, &sc, &tv[i], &tv[i + 1], &tv[i + 2]);
    }
    ctx->raster_acc += ae__plat_time() - t0;
}

void ae_draw_mesh(ae_context* ctx, const ae_mesh* mesh, ae_mat4 model, const ae_material* mat)
{
    if (!mesh) return;
    draw_indexed(ctx, ae_mesh_vertices(mesh), ae_mesh_vertex_count(mesh),
                 ae_mesh_indices(mesh), ae_mesh_index_count(mesh), model, mat);
}

void ae_draw_triangle(ae_context* ctx, const ae_vertex* a, const ae_vertex* b, const ae_vertex* c,
                      ae_mat4 model, const ae_material* mat)
{
    ae_vertex v[3];
    v[0] = *a; v[1] = *b; v[2] = *c;
    draw_indexed(ctx, v, 3, NULL, 0, model, mat);
}

/* ---------------------------------------------------------------- lineas y sprites */

void ae_draw_line3d(ae_context* ctx, ae_vec3 pa, ae_vec3 pb, ae_color color)
{
    ae_vec4 a = ae_mat4_mul_v4(ctx->viewproj, ae_v4(pa.x, pa.y, pa.z, 1.0f));
    ae_vec4 b = ae_mat4_mul_v4(ctx->viewproj, ae_v4(pb.x, pb.y, pb.z, 1.0f));
    float t0 = 0.0f, t1 = 1.0f, x0, y0, z0, x1, y1, z1, dx, dy, steps, i;
    int p;
    if (!ae__finite(a.x + a.y + a.z + a.w) || !ae__finite(b.x + b.y + b.z + b.w)) return;
    ctx->resolved = 0;
    for (p = 0; p < 6; ++p) {
        float da, db, t;
        switch (p) {
        case 0: da = a.w + a.x; db = b.w + b.x; break;
        case 1: da = a.w - a.x; db = b.w - b.x; break;
        case 2: da = a.w + a.y; db = b.w + b.y; break;
        case 3: da = a.w - a.y; db = b.w - b.y; break;
        case 4: da = a.w + a.z; db = b.w + b.z; break;
        default: da = a.w - a.z; db = b.w - b.z; break;
        }
        if (da < 0.0f && db < 0.0f) return;
        if (da < 0.0f) { t = da / (da - db); if (t > t0) t0 = t; }
        else if (db < 0.0f) { t = da / (da - db); if (t < t1) t1 = t; }
    }
    if (t0 > t1) return;
    {
        ae_vec4 ca = ae_v4(a.x + (b.x - a.x) * t0, a.y + (b.y - a.y) * t0, a.z + (b.z - a.z) * t0, a.w + (b.w - a.w) * t0);
        ae_vec4 cb = ae_v4(a.x + (b.x - a.x) * t1, a.y + (b.y - a.y) * t1, a.z + (b.z - a.z) * t1, a.w + (b.w - a.w) * t1);
        if (ca.w <= 0.0f || cb.w <= 0.0f) return;
        x0 = (ca.x / ca.w * 0.5f + 0.5f) * ctx->rw; y0 = (0.5f - ca.y / ca.w * 0.5f) * ctx->rh; z0 = ca.z / ca.w * 0.5f + 0.5f;
        x1 = (cb.x / cb.w * 0.5f + 0.5f) * ctx->rw; y1 = (0.5f - cb.y / cb.w * 0.5f) * ctx->rh; z1 = cb.z / cb.w * 0.5f + 0.5f;
    }
    dx = x1 - x0; dy = y1 - y0;
    steps = ceilf(ae_maxf(fabsf(dx), fabsf(dy)));
    if (steps < 1.0f) steps = 1.0f;
    for (i = 0.0f; i <= steps; i += 1.0f) {
        float t = i / steps;
        int x = (int)(x0 + dx * t), y = (int)(y0 + dy * t), idx;
        float z = z0 + (z1 - z0) * t - 1e-5f;
        if (x < 0 || y < 0 || x >= ctx->rw || y >= ctx->rh) continue;
        idx = y * ctx->rw + x;
        if (z >= ctx->depth[idx]) continue;
        ctx->depth[idx] = z;
        ctx->rgb[idx * 3 + 0] = color.r; ctx->rgb[idx * 3 + 1] = color.g; ctx->rgb[idx * 3 + 2] = color.b;
        ctx->nrm[idx * 3 + 0] = 0.0f; ctx->nrm[idx * 3 + 1] = 0.0f; ctx->nrm[idx * 3 + 2] = 0.0f;
        ctx->hint[idx] = 0;
    }
}

void ae_draw_glyph3d(ae_context* ctx, ae_vec3 p, char ch, ae_color color)
{
    ae_vec4 c = ae_mat4_mul_v4(ctx->viewproj, ae_v4(p.x, p.y, p.z, 1.0f));
    ae__sprite* s;
    float z;
    if (!ae__finite(c.x) || !ae__finite(c.y) || !ae__finite(c.z) || !ae__finite(c.w) || !(c.w > 1e-6f)) return;
    /* escrito en positivo para que un NaN tambien se descarte */
    if (!(c.x >= -c.w && c.x <= c.w && c.y >= -c.w && c.y <= c.w && c.z >= -c.w && c.z <= c.w)) return;
    ctx->resolved = 0;
    z = c.z / c.w * 0.5f + 0.5f;
    if (ctx->nsprites >= ctx->sprite_cap) {
        int cap = ctx->sprite_cap ? ctx->sprite_cap * 2 : 256;
        ae__sprite* ns = (ae__sprite*)realloc(ctx->sprites, sizeof(ae__sprite) * (size_t)cap);
        if (!ns) return;
        ctx->sprites = ns; ctx->sprite_cap = cap;
    }
    s = &ctx->sprites[ctx->nsprites++];
    s->x = (c.x / c.w * 0.5f + 0.5f) * ctx->cols;
    s->y = (0.5f - c.y / c.w * 0.5f) * ctx->rows;
    s->depth = z;
    s->ch = ch;
    s->color = ae__to_rgb8(color);
}

void ae_draw_text3d(ae_context* ctx, ae_vec3 p, const char* text, ae_color color)
{
    int i, n, start = ctx->nsprites;
    if (!text) return;
    n = (int)strlen(text);
    ae_draw_glyph3d(ctx, p, text[0], color);
    if (ctx->nsprites == start) return;
    for (i = 1; i < n; ++i) {
        ae__sprite base = ctx->sprites[start];
        ae_draw_glyph3d(ctx, p, text[i], color);
        if (ctx->nsprites > start + i) {
            ae__sprite* s = &ctx->sprites[ctx->nsprites - 1];
            s->x = base.x + (float)i; s->y = base.y;
        }
    }
}
