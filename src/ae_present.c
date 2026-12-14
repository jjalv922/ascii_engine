/* SPDX-License-Identifier: Apache-2.0
 * Copyright 2026 jjalv922 - ASCII Engine (https://github.com/jjalv922/ascii_engine) */
/*
 * ae_present.c - Composicion final: dibuja cada celda con el atlas de la fuente,
 * estirando los glifos (escala fraccional) para que la rejilla cubra exactamente
 * todo el area cliente. Cada pixel de la ventana pertenece a una unica celda:
 * no hay huecos ni bordes sin pintar.
 */
#include "ae_internal.h"
#include <math.h>

void ae__invalidate_present_maps(ae_context* ctx) { ctx->map_valid = 0; }

/* Para cada pixel de pantalla en un eje: celda, muestra a0/a1 del atlas y fraccion. */
static void build_axis(int screen, int cells, int glyph, int smooth, int* map, uint8_t* frac)
{
    int p;
    for (p = 0; p < screen; ++p) {
        double u = (p + 0.5) * cells / (double)screen;
        int c = (int)u;
        double local;
        int a0, a1;
        if (c >= cells) c = cells - 1;
        local = (u - c) * glyph - 0.5;
        if (local < 0.0) local = 0.0;
        if (local > glyph - 1) local = glyph - 1;
        if (smooth) {
            a0 = (int)local;
            a1 = a0 + 1 < glyph ? a0 + 1 : a0;
            frac[p] = (uint8_t)((local - a0) * 255.0 + 0.5);
        } else {
            a0 = a1 = (int)(local + 0.5);
            frac[p] = 0;
        }
        map[p * 3 + 0] = c;
        map[p * 3 + 1] = a0;
        map[p * 3 + 2] = a1;
    }
}

static int ensure_maps(ae_context* ctx)
{
    int W = ctx->win_w, H = ctx->win_h;
    if (ctx->map_valid && ctx->fb_w == W && ctx->fb_h == H) return 1;
    if (W > ctx->map_cap_x) {
        free(ctx->map_x); free(ctx->frac_x);
        ctx->map_x = (int*)malloc(sizeof(int) * 3 * (size_t)W);
        ctx->frac_x = (uint8_t*)malloc((size_t)W);
        ctx->map_cap_x = (ctx->map_x && ctx->frac_x) ? W : 0;
    }
    if (H > ctx->map_cap_y) {
        free(ctx->map_y); free(ctx->frac_y);
        ctx->map_y = (int*)malloc(sizeof(int) * 3 * (size_t)H);
        ctx->frac_y = (uint8_t*)malloc((size_t)H);
        ctx->map_cap_y = (ctx->map_y && ctx->frac_y) ? H : 0;
    }
    if ((size_t)W * H > (size_t)ctx->fb_cap) {
        free(ctx->fb);
        ctx->fb = (uint32_t*)malloc(sizeof(uint32_t) * (size_t)W * H);
        ctx->fb_cap = ctx->fb ? W * H : 0;
    }
    if (!ctx->map_cap_x || !ctx->map_cap_y || !ctx->fb_cap) {
        ctx->fb_w = ctx->fb_h = 0; /* sin memoria: no presentar un buffer a medias */
        ctx->map_valid = 0;
        return 0;
    }
    build_axis(W, ctx->cols, ctx->font.cw, ctx->cfg.smooth_glyphs, ctx->map_x, ctx->frac_x);
    build_axis(H, ctx->rows, ctx->font.ch, ctx->cfg.smooth_glyphs, ctx->map_y, ctx->frac_y);
    ctx->fb_w = W; ctx->fb_h = H;
    ctx->map_valid = 1;
    return 1;
}

void ae__compose(ae_context* ctx)
{
    const int W = ctx->win_w, H = ctx->win_h, cols = ctx->cols, cw = ctx->font.cw, chh = ctx->font.ch;
    const size_t gsize = (size_t)cw * chh;
    int x, y;
    if (!ensure_maps(ctx)) return;
    for (y = 0; y < H; ++y) {
        const int* my = &ctx->map_y[y * 3];
        const ae_cell* row = &ctx->cells[my[0] * cols];
        const int ro0 = my[1] * cw, ro1 = my[2] * cw;
        const int fy = ctx->frac_y[y];
        uint32_t* out = &ctx->fb[(size_t)y * W];
        for (x = 0; x < W; ++x) {
            const int* mx = &ctx->map_x[x * 3];
            const ae_cell* c = &row[mx[0]];
            int code = (unsigned char)c->ch;
            int br = c->bg.r, bgc = c->bg.g, bb = c->bg.b;
            if (code > AE_GLYPH_FIRST && code < AE_GLYPH_FIRST + AE_GLYPH_COUNT) {
                const uint8_t* g = ctx->font.alpha + (size_t)(code - AE_GLYPH_FIRST) * gsize;
                int fx = ctx->frac_x[x];
                int a00 = g[ro0 + mx[1]], a01 = g[ro0 + mx[2]], a10 = g[ro1 + mx[1]], a11 = g[ro1 + mx[2]];
                int top = a00 * 255 + (a01 - a00) * fx;
                int bot = a10 * 255 + (a11 - a10) * fx;
                int a = (top * 255 + (bot - top) * fy) / (255 * 255); /* 0..255 */
                if (a > 0) {
                    br += ((c->fg.r - br) * a) / 255;
                    bgc += ((c->fg.g - bgc) * a) / 255;
                    bb += ((c->fg.b - bb) * a) / 255;
                }
            }
            out[x] = (uint32_t)((br << 16) | (bgc << 8) | bb);
        }
    }
}

int ae_save_screenshot_bmp(ae_context* ctx, const char* path)
{
    FILE* f;
    int W, H, y, x, stride;
    uint8_t hdr[54];
    uint8_t* row;
    ae__finalize_cells(ctx);
    ae__compose(ctx);
    W = ctx->fb_w; H = ctx->fb_h;
    if (!ctx->fb || W <= 0 || H <= 0) return 0;
    f = fopen(path, "wb");
    if (!f) return 0;
    stride = (W * 3 + 3) & ~3;
    memset(hdr, 0, sizeof(hdr));
    hdr[0] = 'B'; hdr[1] = 'M';
#define AE_PUT32(o, v) do { uint32_t v_ = (uint32_t)(v); hdr[o] = (uint8_t)v_; hdr[o + 1] = (uint8_t)(v_ >> 8); hdr[o + 2] = (uint8_t)(v_ >> 16); hdr[o + 3] = (uint8_t)(v_ >> 24); } while (0)
    AE_PUT32(2, 54 + stride * H);
    AE_PUT32(10, 54);
    AE_PUT32(14, 40);
    AE_PUT32(18, W);
    AE_PUT32(22, H);
    hdr[26] = 1; hdr[28] = 24;
    AE_PUT32(34, stride * H);
#undef AE_PUT32
    fwrite(hdr, 1, 54, f);
    row = (uint8_t*)calloc(1, (size_t)stride);
    if (!row) { fclose(f); return 0; }
    for (y = H - 1; y >= 0; --y) {
        const uint32_t* src = &ctx->fb[(size_t)y * W];
        for (x = 0; x < W; ++x) {
            row[x * 3 + 0] = (uint8_t)(src[x] & 0xFF);
            row[x * 3 + 1] = (uint8_t)((src[x] >> 8) & 0xFF);
            row[x * 3 + 2] = (uint8_t)((src[x] >> 16) & 0xFF);
        }
        fwrite(row, 1, (size_t)stride, f);
    }
    free(row);
    fclose(f);
    return 1;
}
