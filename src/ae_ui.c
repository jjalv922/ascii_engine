/* SPDX-License-Identifier: Apache-2.0
 * Copyright 2026 jjalv922 - ASCII Engine (https://github.com/jjalv922/ascii_engine) */
/*
 * ae_ui.c - Capa de texto/HUD sobre la rejilla, texto gigante y captura del frame.
 *
 * El texto se escribe en una capa propia (overlay), no en las celdas del 3D: asi el 3D dibujado
 * despues de un ae_print sigue apareciendo. La capa se aplica encima al final (ae__finalize_cells).
 */
#include "ae_internal.h"
#include <stdarg.h>
#include <math.h>

int ae_cols(ae_context* ctx) { return ctx->cols; }
int ae_rows(ae_context* ctx) { return ctx->rows; }

void ae__finalize_cells(ae_context* ctx)
{
    int i, n;
    ae__ensure_resolved(ctx);
    if (ctx->overlay_applied) return;
    ctx->overlay_applied = 1;
    if (!ctx->overlay_used) return;
    n = ctx->cols * ctx->rows;
    for (i = 0; i < n; ++i) {
        const uint8_t f = ctx->overlay_flags[i];
        if (!f) continue;
        ctx->cells[i].ch = ctx->overlay[i].ch;
        ctx->cells[i].fg = ctx->overlay[i].fg;
        if (f & 2) ctx->cells[i].bg = ctx->overlay[i].bg;
    }
}

ae_cell ae_get_cell(ae_context* ctx, int x, int y)
{
    ae_cell empty;
    memset(&empty, 0, sizeof(empty));
    empty.ch = ' ';
    if (x < 0 || y < 0 || x >= ctx->cols || y >= ctx->rows) return empty;
    ae__finalize_cells(ctx);
    return ctx->cells[y * ctx->cols + x];
}

void ae_put_char(ae_context* ctx, int x, int y, char ch, ae_color fg, ae_color bg)
{
    int i;
    if (x < 0 || y < 0 || x >= ctx->cols || y >= ctx->rows) return;
    i = y * ctx->cols + x;
    ctx->overlay[i].ch = ch;
    ctx->overlay[i].fg = ae__to_rgb8(fg);
    ctx->overlay_flags[i] |= 1;
    if (bg.a > 0.0f) { ctx->overlay[i].bg = ae__to_rgb8(bg); ctx->overlay_flags[i] |= 2; }
    ctx->overlay_used = 1;
    ctx->overlay_applied = 0;
}

void ae_print(ae_context* ctx, int x, int y, ae_color fg, const char* text)
{
    int cx = x;
    ae_color none = ae_rgba(0, 0, 0, 0);
    if (!text) return;
    for (; *text; ++text) {
        if (*text == '\n') { ++y; cx = x; continue; }
        ae_put_char(ctx, cx++, y, *text, fg, none);
    }
}

void ae_printf(ae_context* ctx, int x, int y, ae_color fg, const char* fmt, ...)
{
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    ae_print(ctx, x, y, fg, buf);
}

void ae_print_centered(ae_context* ctx, int y, ae_color fg, const char* text)
{
    int len = text ? (int)strlen(text) : 0;
    ae_print(ctx, (ctx->cols - len) / 2, y, fg, text);
}

void ae_fill_rect(ae_context* ctx, int x, int y, int w, int h, char ch, ae_color fg, ae_color bg)
{
    int i, j;
    for (j = 0; j < h; ++j)
        for (i = 0; i < w; ++i) ae_put_char(ctx, x + i, y + j, ch, fg, bg);
}

void ae_draw_box(ae_context* ctx, int x, int y, int w, int h, ae_color fg, int dbl)
{
    int i;
    ae_color none = ae_rgba(0, 0, 0, 0);
    char hz = dbl ? '=' : '-', vt = dbl ? 'H' : '|', cr = dbl ? '#' : '+';
    if (w < 2 || h < 2) return;
    for (i = 1; i < w - 1; ++i) { ae_put_char(ctx, x + i, y, hz, fg, none); ae_put_char(ctx, x + i, y + h - 1, hz, fg, none); }
    for (i = 1; i < h - 1; ++i) { ae_put_char(ctx, x, y + i, vt, fg, none); ae_put_char(ctx, x + w - 1, y + i, vt, fg, none); }
    ae_put_char(ctx, x, y, cr, fg, none);
    ae_put_char(ctx, x + w - 1, y, cr, fg, none);
    ae_put_char(ctx, x, y + h - 1, cr, fg, none);
    ae_put_char(ctx, x + w - 1, y + h - 1, cr, fg, none);
}

/* ---------------------------------------------------------------- texto gigante */

static void ensure_big_font(ae_context* ctx, int scale)
{
    int cw = 0, ch = 0; uint8_t* alpha = NULL;
    if (ctx->big_alpha && ctx->big_scale == scale) return;
    free(ctx->big_alpha); ctx->big_alpha = NULL; ctx->big_scale = 0;
    if (ae__plat_rasterize_font(ctx->font_face, ctx->font_file, ctx->cfg.font_size * scale,
                                ctx->cfg.font_weight, &cw, &ch, &alpha)) {
        ctx->big_alpha = alpha; ctx->big_cw = cw; ctx->big_ch = ch; ctx->big_scale = scale;
    }
}

/* cobertura media de un rectangulo [x0,x1)x[y0,y1) (pixeles fraccionales) del glifo */
static float area_coverage(const uint8_t* g, int gw, int gh, float x0, float y0, float x1, float y1)
{
    const int S = 4;
    float sum = 0.0f;
    int i, j;
    for (j = 0; j < S; ++j)
        for (i = 0; i < S; ++i) {
            int px = (int)(x0 + (x1 - x0) * (i + 0.5f) / S);
            int py = (int)(y0 + (y1 - y0) * (j + 0.5f) / S);
            if (px >= 0 && py >= 0 && px < gw && py < gh) sum += g[py * gw + px];
        }
    return sum / (S * S * 255.0f);
}

int ae_big_text_width(ae_context* ctx, int scale, const char* text)
{
    AE_UNUSED(ctx);
    if (!text || scale < 1) return 0;
    return (int)strlen(text) * scale;
}

int ae_print_big(ae_context* ctx, int x, int y, int scale, ae_color fg, const char* text)
{
    const uint8_t* atlas; int gw, gh, n, k, bx, by, r;
    ae_color none = ae_rgba(0, 0, 0, 0);
    if (!text || scale < 1) return 0;
    if (scale == 1) { ae_print(ctx, x, y, fg, text); return (int)strlen(text); }
    ensure_big_font(ctx, scale);
    if (ctx->big_alpha) { atlas = ctx->big_alpha; gw = ctx->big_cw; gh = ctx->big_ch; }
    else { atlas = ctx->font.alpha; gw = ctx->font.cw; gh = ctx->font.ch; }
    n = (int)strlen(text);
    for (k = 0; k < n; ++k) {
        int code = (unsigned char)text[k];
        const uint8_t* g;
        if (code <= AE_GLYPH_FIRST || code >= AE_GLYPH_FIRST + AE_GLYPH_COUNT) continue;
        g = atlas + (size_t)(code - AE_GLYPH_FIRST) * gw * gh;
        for (by = 0; by < scale; ++by)
            for (bx = 0; bx < scale; ++bx) {
                float cx0 = (float)gw * bx / scale, cx1 = (float)gw * (bx + 1) / scale;
                float cy0 = (float)gh * by / scale, cy1 = (float)gh * (by + 1) / scale;
                float feat[AE_SHAPE_DIM];
                char c;
                for (r = 0; r < AE_SHAPE_DIM; ++r) {
                    int rx = r % AE_SHAPE_RX, ry = r / AE_SHAPE_RX;
                    float x0 = cx0 + (cx1 - cx0) * rx / AE_SHAPE_RX, x1 = cx0 + (cx1 - cx0) * (rx + 1) / AE_SHAPE_RX;
                    float y0 = cy0 + (cy1 - cy0) * ry / AE_SHAPE_RY, y1 = cy0 + (cy1 - cy0) * (ry + 1) / AE_SHAPE_RY;
                    feat[r] = area_coverage(g, gw, gh, x0, y0, x1, y1);
                }
                ae__enhance_contrast(feat, AE_SHAPE_DIM, ctx->cfg.shape_contrast);
                c = ae__match_shape(&ctx->font, feat);
                if (c != ' ') ae_put_char(ctx, x + k * scale + bx, y + by, c, fg, none);
            }
    }
    return n * scale;
}

void ae_draw_stats(ae_context* ctx, int x, int y)
{
    const ae_stats* s = &ctx->stats;
    ae_color c = ae_rgb(1.0f, 1.0f, 0.4f);
    ae_printf(ctx, x, y, c, "%5.1f fps  %5.2f ms", s->fps, s->frame_ms);
    ae_printf(ctx, x, y + 1, c, "raster %4.2f  ascii %4.2f  present %4.2f", s->raster_ms, s->resolve_ms, s->present_ms);
    ae_printf(ctx, x, y + 2, c, "%dx%d celdas  %dx%d muestras  %d tris", s->cols, s->rows, s->raster_w, s->raster_h, s->triangles);
}

/* ---------------------------------------------------------------- captura */

int ae_frame_to_text(ae_context* ctx, char* buf, int size)
{
    int need = ctx->rows * (ctx->cols + 1) + 1, x, y, k = 0;
    if (!buf || size < need) return need;
    ae__finalize_cells(ctx);
    for (y = 0; y < ctx->rows; ++y) {
        for (x = 0; x < ctx->cols; ++x) {
            char c = ctx->cells[y * ctx->cols + x].ch;
            buf[k++] = (c >= 32 && c < 127) ? c : ' ';
        }
        buf[k++] = '\n';
    }
    buf[k] = 0;
    return need;
}

int ae_save_frame_text(ae_context* ctx, const char* path, int ansi)
{
    FILE* f = fopen(path, "wb");
    int x, y;
    if (!f) return 0;
    ae__finalize_cells(ctx);
    for (y = 0; y < ctx->rows; ++y) {
        int lr = -1, lg = -1, lb = -1;
        for (x = 0; x < ctx->cols; ++x) {
            const ae_cell* c = &ctx->cells[y * ctx->cols + x];
            char ch = (c->ch >= 32 && c->ch < 127) ? c->ch : ' ';
            if (ansi && ch != ' ' && (c->fg.r != lr || c->fg.g != lg || c->fg.b != lb)) {
                lr = c->fg.r; lg = c->fg.g; lb = c->fg.b;
                fprintf(f, "\x1b[38;2;%d;%d;%dm", lr, lg, lb);
            }
            fputc(ch, f);
        }
        if (ansi) fputs("\x1b[0m", f);
        fputc('\n', f);
    }
    fclose(f);
    return 1;
}
