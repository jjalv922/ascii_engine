/* SPDX-License-Identifier: Apache-2.0
 * Copyright 2026 jjalv922 - ASCII Engine (https://github.com/jjalv922/ascii_engine) */
/*
 * ae_glyph.c - Medicion de la fuente real y seleccion de caracteres.
 *
 * Cada glifo rasterizado se resume en:
 *   - vector de forma: cobertura de tinta media en una rejilla 2x3 de regiones
 *   - densidad total
 *   - angulo de su tinta (para '|', '/', '-', '\' en las aristas)
 * La celda renderizada se resume igual (luminancia por region) y se elige el glifo
 * mas cercano (distancia euclidea). Los resultados se cachean en una LUT cuantizada.
 * Ver docs: "Seleccion de glifos".
 */
#include "ae_internal.h"
#include <math.h>

static void measure_glyphs(ae_font* f)
{
    int g, x, y, cw = f->cw, ch = f->ch;
    for (g = 0; g < AE_GLYPH_COUNT; ++g) {
        const uint8_t* a = f->alpha + (size_t)g * cw * ch;
        float sum[AE_SHAPE_DIM] = {0}, cnt[AE_SHAPE_DIM] = {0};
        float total = 0.0f, mx = 0.0f, my = 0.0f, cxx = 0.0f, cyy = 0.0f, cxy = 0.0f;
        int r;
        for (y = 0; y < ch; ++y) {
            int ry = y * AE_SHAPE_RY / ch;
            for (x = 0; x < cw; ++x) {
                int rx = x * AE_SHAPE_RX / cw;
                float v = a[y * cw + x] / 255.0f;
                sum[ry * AE_SHAPE_RX + rx] += v;
                cnt[ry * AE_SHAPE_RX + rx] += 1.0f;
                total += v;
                mx += v * x; my += v * y;
            }
        }
        for (r = 0; r < AE_SHAPE_DIM; ++r) f->raw_shape[g][r] = cnt[r] > 0 ? sum[r] / cnt[r] : 0.0f;
        f->raw_density[g] = total / (float)(cw * ch);
        /* orientacion principal de la tinta (PCA ponderado) */
        f->line_angle[g] = 0.0f;
        if (total > 0.0f) {
            mx /= total; my /= total;
            for (y = 0; y < ch; ++y)
                for (x = 0; x < cw; ++x) {
                    float v = a[y * cw + x] / 255.0f, dx = x - mx, dy = y - my;
                    cxx += v * dx * dx; cyy += v * dy * dy; cxy += v * dx * dy;
                }
            /* eje y hacia arriba: invertir el signo de la covarianza cruzada */
            f->line_angle[g] = 0.5f * atan2f(-2.0f * cxy, cxx - cyy);
        }
    }
}

int ae__font_init(ae_font* f, int cw, int ch, const uint8_t* alpha)
{
    size_t n;
    memset(f, 0, sizeof(*f));
    if (cw <= 0 || ch <= 0 || !alpha) return 0;
    n = (size_t)AE_GLYPH_COUNT * cw * ch;
    f->alpha = (uint8_t*)malloc(n);
    f->lut = (uint8_t*)malloc(AE_SHAPE_LUT_SIZE);
    if (!f->alpha || !f->lut) { ae__font_free(f); return 0; }
    memcpy(f->alpha, alpha, n);
    f->cw = cw; f->ch = ch;
    /* el espacio siempre vacio aunque la plataforma pinte algo */
    memset(f->alpha, 0, (size_t)cw * ch);
    measure_glyphs(f);
    ae__font_set_charset(f, NULL);
    return 1;
}

void ae__font_free(ae_font* f)
{
    free(f->alpha);
    free(f->lut);
    memset(f, 0, sizeof(*f));
}

int ae__font_init_fallback(ae_font* f, int cw, int ch)
{
    /* Patron determinista de densidad creciente: solo para plataformas sin rasterizador. */
    uint8_t* a; int g, x, y, ok;
    a = (uint8_t*)malloc((size_t)AE_GLYPH_COUNT * cw * ch);
    if (!a) return 0;
    for (g = 0; g < AE_GLYPH_COUNT; ++g)
        for (y = 0; y < ch; ++y)
            for (x = 0; x < cw; ++x)
                a[((size_t)g * ch + y) * cw + x] = (uint8_t)((((x * 7 + y * 13 + g * 31) % 97) < g) ? 255 : 0);
    ok = ae__font_init(f, cw, ch, a);
    f->synthetic = ok;
    free(a);
    return ok;
}

void ae__font_set_charset(ae_font* f, const char* charset)
{
    int g, r, i;
    float maxs[AE_SHAPE_DIM] = {0}, maxd = 0.0f;
    if (!f->alpha) return;
    for (g = 0; g < AE_GLYPH_COUNT; ++g) f->allowed[g] = charset ? 0 : 1;
    if (charset)
        for (; *charset; ++charset) {
            int c = (unsigned char)*charset;
            if (c >= AE_GLYPH_FIRST && c < AE_GLYPH_FIRST + AE_GLYPH_COUNT) f->allowed[c - AE_GLYPH_FIRST] = 1;
        }
    f->allowed[0] = 1; /* espacio */
    for (g = 0; g < AE_GLYPH_COUNT; ++g) {
        if (!f->allowed[g]) continue;
        for (r = 0; r < AE_SHAPE_DIM; ++r) maxs[r] = ae_maxf(maxs[r], f->raw_shape[g][r]);
        maxd = ae_maxf(maxd, f->raw_density[g]);
    }
    for (g = 0; g < AE_GLYPH_COUNT; ++g) {
        for (r = 0; r < AE_SHAPE_DIM; ++r) f->shape[g][r] = maxs[r] > 0 ? f->raw_shape[g][r] / maxs[r] : 0.0f;
        f->density[g] = maxd > 0 ? f->raw_density[g] / maxd : 0.0f;
    }
    memset(f->lut, AE_LUT_EMPTY, AE_SHAPE_LUT_SIZE);
    for (i = 0; i < 256; ++i) {
        float l = i / 255.0f, best = 1e9f; int bi = 0;
        for (g = 0; g < AE_GLYPH_COUNT; ++g) {
            float d;
            if (!f->allowed[g]) continue;
            d = fabsf(f->density[g] - l);
            if (d < best) { best = d; bi = g; }
        }
        f->density_lut[i] = (uint8_t)bi;
    }
}

void ae__enhance_contrast(float* v, int n, float exponent)
{
    float m = 0.0f; int i;
    if (exponent <= 1.0001f) return;
    for (i = 0; i < n; ++i) m = ae_maxf(m, ae__sat(v[i]));
    if (m <= 1e-6f) return;
    for (i = 0; i < n; ++i) v[i] = m * powf(ae__sat(v[i] / m), exponent);
}

static int match_index(const ae_font* f, const float* v)
{
    int g, r, best_g = 0;
    float best = 1e30f;
    for (g = 0; g < AE_GLYPH_COUNT; ++g) {
        float d = 0.0f;
        if (!f->allowed[g]) continue;
        for (r = 0; r < AE_SHAPE_DIM; ++r) { float e = v[r] - f->shape[g][r]; d += e * e; }
        if (d < best) { best = d; best_g = g; }
    }
    return best_g;
}

char ae__match_shape_exact(const ae_font* f, const float features[AE_SHAPE_DIM])
{
    return (char)(AE_GLYPH_FIRST + match_index(f, features));
}

char ae__match_shape(ae_font* f, const float features[AE_SHAPE_DIM])
{
    int r, key = 0;
    float q[AE_SHAPE_DIM];
    for (r = AE_SHAPE_DIM - 1; r >= 0; --r) {
        int l = (int)(ae__sat(features[r]) * (AE_SHAPE_LEVELS - 1) + 0.5f); /* NaN -> 0: indice siempre valido */
        q[r] = l / (float)(AE_SHAPE_LEVELS - 1);
        key = key * AE_SHAPE_LEVELS + l;
    }
    if (f->lut[key] == AE_LUT_EMPTY) f->lut[key] = (uint8_t)match_index(f, q); /* determinista: centro del cubo */
    return (char)(AE_GLYPH_FIRST + f->lut[key]);
}

char ae__match_density(const ae_font* f, float lum)
{
    int i = (int)(ae__sat(lum) * 255.0f + 0.5f);
    return (char)(AE_GLYPH_FIRST + f->density_lut[i]);
}

float ae__shape_distance(const ae_font* f, const float v[AE_SHAPE_DIM], char c)
{
    int g = (unsigned char)c - AE_GLYPH_FIRST, r;
    float d = 0.0f;
    if (g < 0 || g >= AE_GLYPH_COUNT || !f->allowed[g]) return 1e30f;
    for (r = 0; r < AE_SHAPE_DIM; ++r) { float e = v[r] - f->shape[g][r]; d += e * e; }
    return d;
}
