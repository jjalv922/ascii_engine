/* SPDX-License-Identifier: Apache-2.0
 * Copyright 2026 jjalv922 - ASCII Engine (https://github.com/jjalv922/ascii_engine) */
/* test_glyph_layout.c - Seleccion de glifos y rejilla/estirado sin huecos. */
#include "test_framework.h"
#include "ae_internal.h"
#include <string.h>

/* ------------------------------------------------------------------ fuente sintetica */
static void build_synthetic(ae_font* f)
{
    enum { W = 4, H = 6 };
    uint8_t alpha[AE_GLYPH_COUNT * W * H];
    int x, y;
    memset(alpha, 0, sizeof(alpha));
    for (y = 0; y < H; ++y)
        for (x = 0; x < W; ++x) {
            alpha[('#' - 32) * W * H + y * W + x] = 255;
            if (x < 2) alpha[('L' - 32) * W * H + y * W + x] = 255;
            if (x >= 2) alpha[('R' - 32) * W * H + y * W + x] = 255;
            if (y < 3) alpha[('T' - 32) * W * H + y * W + x] = 255;
            if (y >= 4) alpha[('_' - 32) * W * H + y * W + x] = 255;
        }
    CHECK(ae__font_init(f, W, H, alpha));
    ae__font_set_charset(f, " #LRT_");
}

static void test_shape_synthetic(void)
{
    ae_font f;
    float zero[6] = {0, 0, 0, 0, 0, 0}, full[6] = {1, 1, 1, 1, 1, 1};
    float left[6] = {1, 0, 1, 0, 1, 0}, right[6] = {0, 1, 0, 1, 0, 1};
    float top[6] = {1, 1, 0.5f, 0.5f, 0, 0}, bottom[6] = {0, 0, 0, 0, 1, 1};
    build_synthetic(&f);
    CHECK(ae__match_shape(&f, zero) == ' ');
    CHECK(ae__match_shape(&f, full) == '#');
    CHECK(ae__match_shape(&f, left) == 'L');
    CHECK(ae__match_shape(&f, right) == 'R');
    CHECK(ae__match_shape(&f, top) == 'T');
    CHECK(ae__match_shape(&f, bottom) == '_');
    /* glifos fuera del charset nunca se eligen */
    CHECK(ae__match_shape_exact(&f, full) != 'A');
    ae__font_free(&f);
}

static float ink(const ae_font* f, char c, int region)
{
    return f->raw_shape[c - AE_GLYPH_FIRST][region];
}

static void test_shape_real_font(void)
{
    ae_context* ctx = tf_headless(320, 200, 0);
    ae_font* f;
    float zero[6] = {0, 0, 0, 0, 0, 0}, full[6] = {1, 1, 1, 1, 1, 1};
    float left[6] = {1, 0, 1, 0, 1, 0}, top[6] = {1, 1, 0, 0, 0, 0};
    char c;
    int g, best = 0, i;
    CHECK(ctx != NULL);
    if (!ctx) return;
    f = &ctx->font;
    CHECK(f->cw > 0 && f->ch > f->cw);              /* fuente monoespaciada mas alta que ancha */
    CHECK(f->raw_density[0] == 0.0f);               /* espacio vacio */
    CHECK(f->raw_density['@' - 32] > f->raw_density['.' - 32]);
    CHECK(ae__match_shape(f, zero) == ' ');
    for (g = 1; g < AE_GLYPH_COUNT; ++g) if (f->density[g] > f->density[best]) best = g;
    c = ae__match_shape(f, full);
    CHECK(f->density[c - 32] > 0.6f * f->density[best]); /* blanco -> glifo muy denso */
    c = ae__match_shape(f, left);
    CHECK(ink(f, c, 0) + ink(f, c, 2) + ink(f, c, 4) > ink(f, c, 1) + ink(f, c, 3) + ink(f, c, 5));
    c = ae__match_shape(f, top);
    CHECK(ink(f, c, 0) + ink(f, c, 1) > ink(f, c, 4) + ink(f, c, 5));
    printf("    forma: blanco='%c' izquierda='%c' arriba='%c'\n", ae__match_shape(f, full), ae__match_shape(f, left), c);

    /* la cache cuantizada da exactamente el mismo resultado que la busqueda exacta en el centro del cubo */
    for (i = 0; i < 2000; ++i) {
        float v[6], q[6];
        int r;
        unsigned s = (unsigned)i * 2654435761u;
        for (r = 0; r < 6; ++r) {
            int l;
            s = s * 1103515245u + 12345u;
            v[r] = (float)((s >> 16) & 0x7FFF) / 32767.0f;
            l = (int)(v[r] * (AE_SHAPE_LEVELS - 1) + 0.5f);
            q[r] = l / (float)(AE_SHAPE_LEVELS - 1);
        }
        if (ae__match_shape(f, v) != ae__match_shape_exact(f, q)) { CHECK(!"cache != exacto"); break; }
    }

    /* rampa de densidad monotona */
    {
        float prev = -1.0f; int mono = 1;
        for (i = 0; i <= 255; ++i) {
            float d = f->density[f->density_lut[i]];
            if (d + 1e-6f < prev) mono = 0;
            prev = d;
        }
        CHECK(mono);
        CHECK(ae__match_density(f, 0.0f) == ' ');
    }

    /* angulos de tinta medidos en la fuente real */
    if (f->synthetic) printf("    (fuente sintetica: comprobaciones de angulos omitidas)\n");
    else {
        float a_bar = f->line_angle['|' - 32], a_dash = f->line_angle['-' - 32];
        float a_sl = f->line_angle['/' - 32], a_bs = f->line_angle['\\' - 32];
        printf("    angulos: |=%.0f -=%.0f /=%.0f \\=%.0f grados\n", ae_degrees(a_bar), ae_degrees(a_dash), ae_degrees(a_sl), ae_degrees(a_bs));
        CHECK(fabsf(fabsf(a_bar) - AE_PI * 0.5f) < 0.2f);
        CHECK(fabsf(a_dash) < 0.2f);
        CHECK(a_sl > 0.3f && a_sl < 1.45f);
        CHECK(a_bs < -0.3f && a_bs > -1.45f);
    }

    /* charset restringido */
    ae_set_charset(ctx, " .:#");
    for (i = 0; i < 200; ++i) {
        float v[6]; int r;
        for (r = 0; r < 6; ++r) v[r] = (float)((i * 7 + r * 13) % 11) / 10.0f;
        c = ae__match_shape(f, v);
        if (!strchr(" .:#", c)) { CHECK(!"glifo fuera del charset"); break; }
    }
    ae_destroy(ctx);
}

static void test_contrast(void)
{
    float v[4] = {0.2f, 0.8f, 0.5f, 0.0f};
    ae__enhance_contrast(v, 4, 2.0f);
    CHECK_NEAR(v[1], 0.8, 1e-6);            /* el maximo se conserva */
    CHECK(v[0] < 0.2f && v[2] < 0.5f);      /* el resto se oscurece */
    CHECK(v[0] < v[2] && v[2] < v[1]);      /* el orden se conserva */
    CHECK(v[3] == 0.0f);
}

/* ------------------------------------------------------------------ rejilla */
static void test_grid_math(void)
{
    int c, r;
    ae__compute_grid(AE_GRID_FIT_FONT, 1280, 720, 9, 16, 0, 0, &c, &r);
    CHECK(c == 142 && r == 45);
    ae__compute_grid(AE_GRID_FIXED_COLS, 1280, 720, 9, 16, 100, 0, &c, &r);
    CHECK(c == 100);
    /* la celda resultante conserva el aspecto de la fuente (9:16) */
    CHECK_NEAR((1280.0 / c) / (720.0 / r), 9.0 / 16.0, 0.02);
    ae__compute_grid(AE_GRID_FIXED, 1280, 720, 9, 16, 80, 25, &c, &r);
    CHECK(c == 80 && r == 25);
    ae__compute_grid(AE_GRID_FIT_FONT, 0, -5, 0, 0, 0, 0, &c, &r);
    CHECK(c >= 1 && r >= 1);
    ae__compute_grid(AE_GRID_FIXED, 100, 100, 8, 16, 50000, 50000, &c, &r);
    CHECK(c <= 1000 && r <= 1000);
}

static int check_axis(const int* map, int screen, int cells)
{
    int p, ok = 1, prev = 0, minw = 1 << 30, maxw = 0, run = 0;
    for (p = 0; p < screen; ++p) {
        int c = map[p * 3];
        if (c < 0 || c >= cells) return 0;
        if (c < prev || c > prev + 1) ok = 0;   /* monotono y sin saltar celdas */
        if (c != prev) { if (run < minw) minw = run; if (run > maxw) maxw = run; run = 0; }
        run++;
        prev = c;
    }
    if (run < minw) minw = run;
    if (run > maxw) maxw = run;
    if (map[0] != 0 || map[(screen - 1) * 3] != cells - 1) ok = 0;
    if (screen >= cells && (minw < 1 || maxw - minw > 1)) ok = 0;  /* estirado uniforme (+-1 px) */
    return ok;
}

static void test_no_gaps(void)
{
    static const int sizes[][2] = {{640, 360}, {1001, 613}, {1920, 1080}, {333, 777}, {64, 48}, {2560, 1080}};
    static const ae_grid_mode modes[] = {AE_GRID_FIT_FONT, AE_GRID_FIXED_COLS, AE_GRID_FIXED};
    ae_context* ctx = tf_headless(640, 360, 0);
    int s, m;
    CHECK(ctx != NULL);
    if (!ctx) return;
    for (m = 0; m < 3; ++m)
        for (s = 0; s < (int)(sizeof(sizes) / sizeof(sizes[0])); ++s) {
            int W = sizes[s][0], H = sizes[s][1], k, sentinel_left = 0;
            ae_set_grid(ctx, modes[m], 40, 20);
            ae_resize_headless(ctx, W, H);
            ae_begin_frame(ctx);
            ae_end_frame(ctx);
            CHECK(ctx->fb_w == W && ctx->fb_h == H);
            CHECK(check_axis(ctx->map_x, W, ctx->cols));
            CHECK(check_axis(ctx->map_y, H, ctx->rows));
            /* cada pixel de la ventana se escribe en la composicion */
            for (k = 0; k < W * H; ++k) ctx->fb[k] = 0xDEADBEEFu;
            ae__compose(ctx);
            for (k = 0; k < W * H; ++k) if (ctx->fb[k] == 0xDEADBEEFu) { sentinel_left = 1; break; }
            CHECK(!sentinel_left);
        }
    ae_destroy(ctx);
}

static void test_runtime_settings(void)
{
    ae_context* ctx = tf_headless(800, 480, 0);
    int c0, c1, r0;
    CHECK(ctx != NULL);
    if (!ctx) return;
    ae_begin_frame(ctx); ae_end_frame(ctx);
    c0 = ae_cols(ctx); r0 = ae_rows(ctx);
    CHECK(ae_set_font(ctx, NULL, 32, 0));            /* letras mas grandes -> menos densidad */
    ae_begin_frame(ctx); ae_end_frame(ctx);
    c1 = ae_cols(ctx);
    CHECK(c1 < c0 && ae_rows(ctx) < r0);
    ae_set_grid(ctx, AE_GRID_FIXED, 120, 40);
    ae_begin_frame(ctx); ae_end_frame(ctx);
    CHECK(ae_cols(ctx) == 120 && ae_rows(ctx) == 40);
    ae_set_subsamples(ctx, 2, 3);
    ae_begin_frame(ctx); ae_end_frame(ctx);
    CHECK(ae_get_stats(ctx)->raster_w == 240 && ae_get_stats(ctx)->raster_h == 120);
    ae_set_subsamples(ctx, 99, -4);                  /* valores absurdos se acotan */
    ae_begin_frame(ctx); ae_end_frame(ctx);
    CHECK(ctx->sx == 16 && ctx->sy == 1);
    ae_destroy(ctx);
}

void run_glyph_tests(void)
{
    RUN(test_shape_synthetic);
    RUN(test_shape_real_font);
    RUN(test_contrast);
}

void run_layout_tests(void)
{
    RUN(test_grid_math);
    RUN(test_no_gaps);
    RUN(test_runtime_settings);
}
