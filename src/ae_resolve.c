/* SPDX-License-Identifier: Apache-2.0
 * Copyright 2026 jjalv922 - ASCII Engine (https://github.com/jjalv922/ascii_engine) */
/*
 * ae_resolve.c - Convierte el buffer de sub-muestras en celdas ASCII.
 *
 * Por celda (sx*sy muestras):
 *   1. luminancia con tono (contraste, brillo, gamma)
 *   2. aristas: muestras en discontinuidad de profundidad/normal -> PCA de sus posiciones
 *      (en pixeles reales de ventana) -> si forman una linea, se elige el glifo cuya
 *      tinta medida en la fuente tenga el angulo mas parecido ( - / | \ _ )
 *   3. glifo forzado por material si domina la celda
 *   4. si no: vector de forma 2x3 (+contraste) -> glifo mas parecido, o rampa de densidad
 *   5. color segun ae_color_mode
 */
#include "ae_internal.h"
#include <math.h>

typedef struct { char ch; float angle; } edge_glyph;

static float lin_depth(float d, float n, float f)
{
    float z = d * 2.0f - 1.0f;
    return (2.0f * n * f) / (f + n - z * (f - n));
}

static float ang_dist(float a, float b)
{
    float d = fmodf(fabsf(a - b), AE_PI);
    return d > AE_PI * 0.5f ? AE_PI - d : d;
}

void ae__ensure_resolved(ae_context* ctx)
{
    if (!ctx->resolved) ae__resolve(ctx);
}

void ae__resolve(ae_context* ctx)
{
    const int cols = ctx->cols, rows = ctx->rows, sx = ctx->sx, sy = ctx->sy, rw = ctx->rw, rh = ctx->rh;
    const int n = sx * sy;
    const ae_config* cfg = &ctx->cfg;
    ae_font* font = &ctx->font;
    int rmap[256];
    float rcount[AE_SHAPE_DIM] = {0};
    float cpw = (float)ctx->win_w / cols, cph = (float)ctx->win_h / rows;
    float pw = cpw / sx, ph = cph / sy;
    float inv_gamma = 1.0f / (cfg->gamma > 0.0f ? cfg->gamma : 1.0f);
    float thr = ae_clampf(cfg->edge_threshold, 0.005f, 2.0f);
    float ncos = ae_clampf(1.0f - thr * 5.0f, 0.2f, 0.97f);
    int min_edge = (sx < sy ? sx : sy); /* una linea que cruza la celda deja al menos min(sx,sy) muestras */
    edge_glyph eg[4];
    int neg = 0;
    int i, j, cx, cy, e, use_edges = cfg->edges && n >= 4;
    int allow_underscore = font->allowed['_' - AE_GLYPH_FIRST];
    /* estabilidad temporal: margen con el que el glifo anterior se conserva */
    const float stab = ae_clampf(cfg->temporal_stability, 0.0f, 2.0f);
    int changes = 0, kept = 0;
    double t0 = ae__plat_time();

    if (ctx->history_reset) {
        memset(ctx->prev_glyph, 0, (size_t)cols * rows);
        ctx->history_reset = 0;
    }
    if (!ctx->rgb || !ctx->cells) return;

    if (min_edge < 2) min_edge = 2;
    for (j = 0; j < sy; ++j)
        for (i = 0; i < sx; ++i) {
            int r = (j * AE_SHAPE_RY / sy) * AE_SHAPE_RX + (i * AE_SHAPE_RX / sx);
            rmap[j * sx + i] = r;
            rcount[r] += 1.0f;
        }

    /* angulos reales de los glifos de linea, escalados a la celda en pantalla */
    {
        const char lc[4] = {'-', '/', '|', '\\'};
        float scx = cpw / font->cw, scy = cph / font->ch;
        for (e = 0; e < 4; ++e) {
            float a = font->line_angle[lc[e] - AE_GLYPH_FIRST];
            if (!font->allowed[lc[e] - AE_GLYPH_FIRST]) continue; /* respetar el charset */
            eg[neg].ch = lc[e];
            eg[neg].angle = atan2f(sinf(a) * scy, cosf(a) * scx);
            neg++;
        }
        if (neg == 0) use_edges = 0;
    }

    if (use_edges) {
        int k, np = rw * rh;
        float zn = ctx->znear > 0 ? ctx->znear : 0.1f, zf = ctx->zfar > zn ? ctx->zfar : zn + 100.0f;
        for (k = 0; k < np; ++k) ctx->lin[k] = 1.0f / lin_depth(ctx->depth[k], zn, zf);
    }

    for (cy = 0; cy < rows; ++cy) {
        for (cx = 0; cx < cols; ++cx) {
            float feat[AE_SHAPE_DIM] = {0};
            float wr = 0, wg = 0, wb = 0, wsum = 0, pr = 0, pg = 0, pb = 0, lsum = 0;
            float mind = 1.0f;
            int hcount = 0; char hch = 0;
            int ne = 0; float sxp = 0, syp = 0, sxx = 0, syy = 0, sxy = 0;
            char ch = ' ';
            ae_color fg, bg;
            ae_cell* cell = &ctx->cells[cy * cols + cx];
            /* historia: bit 7 = el glifo anterior salio de la ruta de aristas */
            const unsigned char prev_raw = stab > 0.0f ? (unsigned char)ctx->prev_glyph[cy * cols + cx] : 0;
            const char prev = (char)(prev_raw & 0x7F);
            const int prev_edge = (prev_raw & 0x80) != 0;
            int from_edge = 0;
            int r;

            for (j = 0; j < sy; ++j) {
                int py = cy * sy + j;
                for (i = 0; i < sx; ++i) {
                    int px = cx * sx + i;
                    int idx = py * rw + px;
                    const float* c = &ctx->rgb[idx * 3];
                    float l = 0.2126f * c[0] + 0.7152f * c[1] + 0.0722f * c[2];
                    l = ae__sat((l - 0.5f) * cfg->contrast + 0.5f + cfg->brightness); /* NaN -> 0 */
                    if (inv_gamma != 1.0f) l = powf(l, inv_gamma);
                    feat[rmap[j * sx + i]] += l;
                    lsum += l;
                    wr += c[0] * l; wg += c[1] * l; wb += c[2] * l; wsum += l;
                    pr += c[0]; pg += c[1]; pb += c[2];
                    if (ctx->depth[idx] < mind) mind = ctx->depth[idx];
                    if (ctx->hint[idx]) { hcount++; hch = ctx->hint[idx]; }

                    if (use_edges && ctx->depth[idx] < 1.0f) {
                        const float* L = ctx->lin; /* 1/z lineal: afin en pantalla para cualquier plano */
                        const float w0 = L[idx];
                        const float* n0 = &ctx->nrm[idx * 3];
                        int edge = 0, axis;
                        /* siluetas: laplaciano de 1/z (vale 0 en planos aunque esten muy inclinados);
                         * solo la muestra mas cercana se queda la arista -> linea de 1 muestra */
                        for (axis = 0; axis < 2 && !edge; ++axis) {
                            int ax = axis == 0, ay = axis == 1;
                            int x0 = px - ax, y0 = py - ay, x1 = px + ax, y1 = py + ay;
                            float za, zb;
                            if (x0 < 0 || y0 < 0 || x1 >= rw || y1 >= rh) continue;
                            za = L[y0 * rw + x0]; zb = L[y1 * rw + x1];
                            if (fabsf(za + zb - 2.0f * w0) > thr * w0 &&
                                (za < w0 * (1.0f - thr) || zb < w0 * (1.0f - thr))) edge = 1;
                        }
                        /* pliegues: cambio brusco de normal con el vecino derecho/inferior de la misma superficie */
                        for (axis = 0; axis < 2 && !edge; ++axis) {
                            int qx = px + (axis == 0), qy = py + (axis == 1), qi;
                            const float* n1;
                            if (qx >= rw || qy >= rh) continue;
                            qi = qy * rw + qx;
                            if (ctx->depth[qi] >= 1.0f) continue;
                            n1 = &ctx->nrm[qi * 3];
                            if (n0[0] * n1[0] + n0[1] * n1[1] + n0[2] * n1[2] < ncos && fabsf(L[qi] - w0) < thr * w0 * 4.0f)
                                edge = 1;
                        }
                        if (edge) {
                            float x = (i + 0.5f) * pw, y = (j + 0.5f) * ph;
                            ne++; sxp += x; syp += y; sxx += x * x; syy += y * y; sxy += x * y;
                        }
                    }
                }
            }
            for (r = 0; r < AE_SHAPE_DIM; ++r) feat[r] = rcount[r] > 0 ? feat[r] / rcount[r] : 0.0f;

            /* 2. aristas (con histeresis: una celda que ya era arista lo sigue siendo con algo menos de evidencia) */
            if (ne >= (prev_edge ? ae_maxf(2.0f, (float)min_edge - 1.0f) : (float)min_edge) && ne < n) {
                float mx = sxp / ne, my = syp / ne;
                float cxx = sxx / ne - mx * mx, cyy = syy / ne - my * my, cxy = sxy / ne - mx * my;
                float tr = cxx + cyy, det = cxx * cyy - cxy * cxy;
                float disc = sqrtf(ae_maxf(tr * tr * 0.25f - det, 0.0f));
                float l1 = tr * 0.5f + disc, l2 = tr * 0.5f - disc;
                if (l1 > 1e-6f && l2 <= l1 * (prev_edge ? 0.2f + 0.33f * stab : 0.2f)) {
                    float ang = 0.5f * atan2f(-2.0f * cxy, cxx - cyy);
                    float best = 1e9f, dprev = 1e9f;
                    char pline = prev == '_' ? '-' : prev;
                    for (e = 0; e < neg; ++e) {
                        float d = ang_dist(ang, eg[e].angle);
                        if (d < best) { best = d; ch = eg[e].ch; }
                        if (eg[e].ch == pline) dprev = d;
                    }
                    /* conservar la orientacion anterior si casi encaja igual */
                    if (prev_edge && pline != ch && dprev <= best + stab * 0.5f && dprev <= 0.45f + stab * 0.3f) {
                        ch = pline; best = dprev; kept++;
                    }
                    /* una sola linea candidata no basta: exigir que encaje razonablemente */
                    if (best > (prev_edge ? 0.45f + stab * 0.3f : 0.45f)) ch = ' ';
                    if (ch == '-' && allow_underscore && my > cph * (prev == '_' ? 0.6f : (prev == '-' && prev_edge ? 0.8f : 0.7f))) ch = '_';
                    from_edge = ch != ' ';
                }
            }
            /* 3. glifo de material */
            if (ch == ' ' && hcount * 2 > n) ch = hch;
            /* 4. forma o densidad */
            if (ch == ' ') {
                if (cfg->glyph_mode == AE_GLYPH_DENSITY) {
                    float lum = lsum / n;
                    ch = ae__match_density(font, lum);
                    if (prev && prev != ch) {
                        int gp = (unsigned char)prev - AE_GLYPH_FIRST, gb = (unsigned char)ch - AE_GLYPH_FIRST;
                        if (gp > 0 && gp < AE_GLYPH_COUNT && font->allowed[gp] &&
                            fabsf(font->density[gp] - lum) <= fabsf(font->density[gb] - lum) + stab * 0.06f) {
                            ch = prev; kept++;
                        }
                    }
                } else {
                    ae__enhance_contrast(feat, AE_SHAPE_DIM, cfg->shape_contrast);
                    ch = ae__match_shape(font, feat);
                    if (prev && prev != ch) {
                        /* histeresis: el glifo anterior se queda si su error es casi el del mejor */
                        float db = ae__shape_distance(font, feat, ch);
                        float dp = ae__shape_distance(font, feat, prev);
                        if (dp <= db * (1.0f + stab) + stab * 0.02f) { ch = prev; kept++; }
                    }
                }
            }
            /* 5. color */
            {
                float ar, ag, ab;
                if (wsum > 1e-4f) { ar = wr / wsum; ag = wg / wsum; ab = wb / wsum; }
                else { ar = pr / n; ag = pg / n; ab = pb / n; }
                switch (cfg->color_mode) {
                case AE_COLOR_FULL:
                    fg = ae_rgb(pr / n, pg / n, pb / n);
                    if (ch != ' ' && ae_luminance(fg) < 0.25f) {
                        /* que el glifo siga siendo visible */
                        float m = ae_maxf(ar, ae_maxf(ag, ab));
                        if (m > 1e-4f) fg = ae_rgb(ar / m * 0.25f, ag / m * 0.25f, ab / m * 0.25f);
                    }
                    break;
                case AE_COLOR_MONO:
                    fg = cfg->mono_color;
                    break;
                case AE_COLOR_HUE:
                default: {
                    float m = ae_maxf(ar, ae_maxf(ag, ab));
                    fg = m > 1e-4f ? ae_rgb(ar / m, ag / m, ab / m) : ae_rgb(0, 0, 0);
                    break;
                }
                }
                bg = ae_rgb(0, 0, 0);
                if (cfg->background_strength > 0.0f)
                    bg = ae_rgb(pr / n * cfg->background_strength, pg / n * cfg->background_strength,
                                pb / n * cfg->background_strength);
            }
            if (ch != (char)(ctx->prev_glyph[cy * cols + cx] & 0x7F)) changes++;
            ctx->next_glyph[cy * cols + cx] = (char)((unsigned char)ch | (from_edge ? 0x80 : 0));
            cell->ch = ch;
            cell->fg = ae__to_rgb8(fg);
            cell->bg = ae__to_rgb8(bg);
            ctx->cell_depth[cy * cols + cx] = mind;
        }
    }

    /* glifos 3D con test de profundidad por celda */
    for (i = 0; i < ctx->nsprites; ++i) {
        const ae__sprite* s = &ctx->sprites[i];
        int x, y;
        if (!ae__finite(s->x) || !ae__finite(s->y) || !ae__finite(s->depth)) continue;
        if (!(s->x >= 0.0f && s->y >= 0.0f && s->x < (float)cols && s->y < (float)rows)) continue;
        x = (int)s->x; y = (int)s->y;
        if (s->depth <= ctx->cell_depth[y * cols + x] + 1e-5f) {
            ctx->cells[y * cols + x].ch = s->ch;
            ctx->cells[y * cols + x].fg = s->color;
            ctx->cell_depth[y * cols + x] = s->depth;
        }
    }
    ctx->stats.glyph_changes = changes;
    ctx->stats.glyph_kept = kept;
    ctx->history_written = 1;
    ctx->resolved = 1;
    ctx->overlay_applied = 0; /* las celdas se han reescrito: hay que volver a poner el HUD encima */
    ctx->stats.resolve_ms = (float)((ae__plat_time() - t0) * 1000.0);
}
