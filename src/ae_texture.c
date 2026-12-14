/* SPDX-License-Identifier: Apache-2.0
 * Copyright 2026 jjalv922 - ASCII Engine (https://github.com/jjalv922/ascii_engine) */
/*
 * ae_texture.c - Texturas RGBA8, muestreo con repeticion (nearest o bilineal), cargador BMP.
 * Convencion UV: (0,0) abajo-izquierda, (1,1) arriba-derecha (como OBJ/OpenGL).
 */
#include "ae_internal.h"
#include <math.h>

struct ae_texture { int w, h, bilinear; uint8_t* rgba; };

ae_texture* ae_texture_create(int w, int h, const uint8_t* rgba)
{
    ae_texture* t;
    if (w <= 0 || h <= 0) return NULL;
    t = (ae_texture*)calloc(1, sizeof(ae_texture));
    if (!t) return NULL;
    t->rgba = (uint8_t*)malloc((size_t)w * h * 4);
    if (!t->rgba) { free(t); return NULL; }
    if (rgba) memcpy(t->rgba, rgba, (size_t)w * h * 4);
    else memset(t->rgba, 255, (size_t)w * h * 4);
    t->w = w; t->h = h;
    return t;
}

ae_texture* ae_texture_checker(int w, int h, int cells, ae_color a, ae_color b)
{
    ae_texture* t = ae_texture_create(w, h, NULL);
    int x, y;
    ae_rgb8 ca = ae__to_rgb8(a), cb = ae__to_rgb8(b);
    if (!t) return NULL;
    if (cells < 1) cells = 1;
    for (y = 0; y < h; ++y)
        for (x = 0; x < w; ++x) {
            int odd = ((x * cells / w) + (y * cells / h)) & 1;
            uint8_t* p = &t->rgba[((size_t)y * w + x) * 4];
            ae_rgb8 c = odd ? cb : ca;
            p[0] = c.r; p[1] = c.g; p[2] = c.b; p[3] = 255;
        }
    return t;
}

void ae_texture_destroy(ae_texture* t)
{
    if (!t) return;
    free(t->rgba);
    free(t);
}

void ae_texture_set_bilinear(ae_texture* t, int b) { if (t) t->bilinear = b; }

static ae_color texel(const ae_texture* t, int x, int y)
{
    const uint8_t* p;
    x %= t->w; if (x < 0) x += t->w;
    y %= t->h; if (y < 0) y += t->h;
    p = &t->rgba[((size_t)y * t->w + x) * 4];
    return ae_rgba(p[0] / 255.0f, p[1] / 255.0f, p[2] / 255.0f, p[3] / 255.0f);
}

ae_color ae_texture_sample(const ae_texture* t, float u, float v)
{
    float fx, fy;
    if (!t) return ae_rgb(1, 1, 1);
    if (!ae__finite(u)) u = 0.0f; /* NaN o infinito */
    if (!ae__finite(v)) v = 0.0f;
    u -= floorf(u);
    v -= floorf(v);
    fx = u * t->w;
    fy = (1.0f - v) * t->h;
    if (!t->bilinear) return texel(t, (int)fx, (int)fy);
    {
        float x = fx - 0.5f, y = fy - 0.5f;
        int x0 = (int)floorf(x), y0 = (int)floorf(y);
        float ax = x - x0, ay = y - y0;
        ae_color c00 = texel(t, x0, y0), c10 = texel(t, x0 + 1, y0), c01 = texel(t, x0, y0 + 1), c11 = texel(t, x0 + 1, y0 + 1);
        return ae_color_lerp(ae_color_lerp(c00, c10, ax), ae_color_lerp(c01, c11, ax), ay);
    }
}

static uint32_t rd32(const uint8_t* p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }
static uint16_t rd16(const uint8_t* p) { return (uint16_t)(p[0] | (p[1] << 8)); }

ae_texture* ae_texture_load_bmp(const char* path)
{
    FILE* f = fopen(path, "rb");
    uint8_t hdr[54];
    ae_texture* t = NULL;
    uint8_t* row = NULL;
    int w, h, bpp, flip, stride, x, y;
    uint32_t off, uw, uh;
    if (!f) { ae__set_error("no se pudo abrir '%s'", path); return NULL; }
    if (fread(hdr, 1, 54, f) != 54 || hdr[0] != 'B' || hdr[1] != 'M') goto fail;
    off = rd32(hdr + 10);
    uw = rd32(hdr + 18);
    uh = rd32(hdr + 22);
    bpp = rd16(hdr + 28);
    if (rd32(hdr + 30) != 0 && rd32(hdr + 30) != 3) goto fail; /* solo BI_RGB / BITFIELDS */
    /* el alto es con signo (negativo = de arriba abajo); limites para que w*bpp y w*h no desborden */
    flip = (uh & 0x80000000u) == 0;
    if (!flip) uh = 0u - uh;
    if ((bpp != 24 && bpp != 32) || uw == 0 || uh == 0 || uw > 32768u || uh > 32768u) goto fail;
    w = (int)uw; h = (int)uh;
    stride = ((w * bpp / 8) + 3) & ~3;
    t = ae_texture_create(w, h, NULL);
    row = (uint8_t*)malloc((size_t)stride);
    if (!t || !row) goto fail;
    fseek(f, (long)off, SEEK_SET);
    for (y = 0; y < h; ++y) {
        int dy = flip ? h - 1 - y : y;
        if (fread(row, 1, (size_t)stride, f) != (size_t)stride) goto fail;
        for (x = 0; x < w; ++x) {
            const uint8_t* s = row + x * (bpp / 8);
            uint8_t* d = &t->rgba[((size_t)dy * w + x) * 4];
            d[0] = s[2]; d[1] = s[1]; d[2] = s[0]; d[3] = bpp == 32 ? s[3] : 255;
        }
    }
    free(row);
    fclose(f);
    if (bpp == 32) { /* muchos BMP de 32 bits traen alpha = 0: tratarlos como opacos */
        size_t i, n = (size_t)w * h; int any = 0;
        for (i = 0; i < n && !any; ++i) any = t->rgba[i * 4 + 3] != 0;
        if (!any) for (i = 0; i < n; ++i) t->rgba[i * 4 + 3] = 255;
    }
    return t;
fail:
    ae__set_error("BMP no soportado: '%s'", path);
    free(row);
    ae_texture_destroy(t);
    fclose(f);
    return NULL;
}
