/* SPDX-License-Identifier: Apache-2.0
 * Copyright 2026 jjalv922 - ASCII Engine (https://github.com/jjalv922/ascii_engine) */
/*
 * ae_core.c - Contexto, configuracion, bucle de frame, layout de la rejilla y ajustes en caliente.
 */
#include "ae_internal.h"
#include <stdarg.h>
#include <math.h>

static char g_error[512];

void ae__set_error(const char* fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(g_error, sizeof(g_error), fmt, ap);
    va_end(ap);
}

const char* ae_last_error(void) { return g_error; }

ae_rgb8 ae__to_rgb8(ae_color c)
{
    ae_rgb8 r;
    r.r = (uint8_t)(ae__sat(c.r) * 255.0f + 0.5f);
    r.g = (uint8_t)(ae__sat(c.g) * 255.0f + 0.5f);
    r.b = (uint8_t)(ae__sat(c.b) * 255.0f + 0.5f);
    return r;
}

ae_config ae_default_config(void)
{
    ae_config c;
    memset(&c, 0, sizeof(c));
    c.title = "ASCII Engine";
    c.width = 1280; c.height = 720;
    c.resizable = 1;
    c.enable_audio = 1;
    c.font_face = "Consolas";
    c.font_size = 16;
    c.font_weight = 400;
    c.grid_mode = AE_GRID_FIT_FONT;
    c.cols = 160; c.rows = 50;
    c.subsamples_x = 4; c.subsamples_y = 8;
    c.glyph_mode = AE_GLYPH_SHAPE;
    c.edges = 1;
    c.edge_threshold = 0.1f;
    c.shape_contrast = 1.6f;
    c.color_mode = AE_COLOR_HUE;
    c.mono_color = ae_rgb(0.3f, 1.0f, 0.4f);
    c.gamma = 1.0f; c.brightness = 0.0f; c.contrast = 1.0f;
    c.smooth_glyphs = 1;
    c.target_fps = 60;
    c.temporal_stability = 0.6f;
    return c;
}

ae_camera ae_default_camera(void)
{
    ae_camera c;
    c.position = ae_v3(0, 1.5f, 5.0f);
    c.target = ae_v3(0, 0, 0);
    c.up = ae_v3(0, 1, 0);
    c.fov_y = 60.0f;
    c.near_plane = 0.1f; c.far_plane = 200.0f;
    return c;
}

ae_material ae_default_material(void)
{
    ae_material m;
    memset(&m, 0, sizeof(m));
    m.color = ae_rgb(1, 1, 1);
    m.emissive = ae_rgb(0, 0, 0);
    m.specular = 0.3f; m.shininess = 24.0f;
    return m;
}

static void copy_str(char* dst, size_t cap, const char* src)
{
    if (!src) { dst[0] = 0; return; }
    strncpy(dst, src, cap - 1);
    dst[cap - 1] = 0;
}

/* ---------------------------------------------------------------- layout */

void ae__compute_grid(ae_grid_mode mode, int win_w, int win_h, int cw, int ch,
                      int req_cols, int req_rows, int* cols, int* rows)
{
    int c, r;
    if (win_w < 1) win_w = 1;
    if (win_h < 1) win_h = 1;
    if (cw < 1) cw = 1;
    if (ch < 1) ch = 1;
    switch (mode) {
    case AE_GRID_FIXED_COLS:
        c = req_cols > 0 ? req_cols : 80;
        r = (int)floor((double)win_h * c * cw / ((double)win_w * ch) + 0.5);
        break;
    case AE_GRID_FIXED:
        c = req_cols > 0 ? req_cols : 80;
        r = req_rows > 0 ? req_rows : 25;
        break;
    case AE_GRID_FIT_FONT:
    default:
        c = (win_w + cw / 2) / cw;
        r = (win_h + ch / 2) / ch;
        break;
    }
    if (c < 1) c = 1;
    if (r < 1) r = 1;
    if (c > 1000) c = 1000;
    if (r > 1000) r = 1000;
    *cols = c; *rows = r;
}

static void update_projection(ae_context* ctx)
{
    if (!ctx->custom_vp) {
        const ae_camera* c = &ctx->camera;
        float aspect = (float)ctx->win_w / (float)(ctx->win_h > 0 ? ctx->win_h : 1);
        /* parametros invalidos (near <= 0, far <= near, fov fuera de (0,180)) dejarian la pantalla
         * vacia o con NaN: se corrigen a valores utilizables */
        float zn = ae__finite(c->near_plane) && c->near_plane > 1e-4f ? c->near_plane : 0.01f;
        float zf = ae__finite(c->far_plane) && c->far_plane > zn * 1.001f ? c->far_plane : zn * 2000.0f;
        float fov = !ae__finite(c->fov_y) ? 60.0f :
                    c->fov_y >= 1.0f ? (c->fov_y <= 179.0f ? c->fov_y : 179.0f) : (c->fov_y > 0.0f ? 1.0f : 60.0f);
        ctx->view = ae_mat4_look_at(c->position, c->target, c->up);
        ctx->proj = ae_mat4_perspective(ae_radians(fov), aspect, zn, zf);
        ctx->eye = c->position;
        ctx->znear = zn; ctx->zfar = zf;
    }
    ctx->viewproj = ae_mat4_mul(ctx->proj, ctx->view);
}

/* Reserva los buffers del raster para npx muestras. Todo o nada: si algo falla, no toca nada. */
static int alloc_raster(ae_context* ctx, size_t npx)
{
    float *rgb, *nrm, *depth, *lin;
    char* hint;
    if (npx <= (size_t)ctx->raster_cap) return 1;
    rgb = (float*)malloc(npx * 3 * sizeof(float));
    nrm = (float*)malloc(npx * 3 * sizeof(float));
    depth = (float*)malloc(npx * sizeof(float));
    lin = (float*)malloc(npx * sizeof(float));
    hint = (char*)malloc(npx);
    if (!rgb || !nrm || !depth || !lin || !hint) {
        free(rgb); free(nrm); free(depth); free(lin); free(hint);
        return 0;
    }
    free(ctx->rgb); free(ctx->depth); free(ctx->nrm); free(ctx->hint); free(ctx->lin);
    ctx->rgb = rgb; ctx->nrm = nrm; ctx->depth = depth; ctx->lin = lin; ctx->hint = hint;
    ctx->raster_cap = (int)npx;
    return 1;
}

static int alloc_cells(ae_context* ctx, size_t ncell)
{
    ae_cell *cells, *overlay;
    float* cdepth;
    char *ha, *hb;
    uint8_t* oflags;
    if (ncell <= (size_t)ctx->cell_cap) return 1;
    cells = (ae_cell*)calloc(ncell, sizeof(ae_cell));
    overlay = (ae_cell*)calloc(ncell, sizeof(ae_cell));
    cdepth = (float*)malloc(ncell * sizeof(float));
    ha = (char*)calloc(ncell, 1);
    hb = (char*)calloc(ncell, 1);
    oflags = (uint8_t*)calloc(ncell, 1);
    if (!cells || !overlay || !cdepth || !ha || !hb || !oflags) {
        free(cells); free(overlay); free(cdepth); free(ha); free(hb); free(oflags);
        return 0;
    }
    free(ctx->cells); free(ctx->overlay); free(ctx->cell_depth);
    free(ctx->prev_glyph); free(ctx->next_glyph); free(ctx->overlay_flags);
    ctx->cells = cells; ctx->overlay = overlay; ctx->cell_depth = cdepth;
    ctx->prev_glyph = ha; ctx->next_glyph = hb; ctx->overlay_flags = oflags;
    ctx->cell_cap = (int)ncell;
    ctx->history_written = 0;
    ctx->overlay_used = 0;
    return 1;
}

void ae__layout_update(ae_context* ctx)
{
    int cols, rows, sx, sy;
    ae__compute_grid(ctx->cfg.grid_mode, ctx->win_w, ctx->win_h, ctx->font.cw, ctx->font.ch,
                     ctx->cfg.cols, ctx->cfg.rows, &cols, &rows);
    sx = ctx->cfg.subsamples_x < 1 ? 1 : (ctx->cfg.subsamples_x > 16 ? 16 : ctx->cfg.subsamples_x);
    sy = ctx->cfg.subsamples_y < 1 ? 1 : (ctx->cfg.subsamples_y > 16 ? 16 : ctx->cfg.subsamples_y);
    ctx->cfg.subsamples_x = sx; ctx->cfg.subsamples_y = sy;
    /* rejillas enormes: reducir las sub-muestras efectivas (no las pedidas) hasta caber en el limite */
    while ((double)cols * sx * rows * sy > AE_MAX_RASTER_SAMPLES && (sx > 1 || sy > 1)) {
        if (sy >= sx && sy > 1) --sy; else --sx;
    }
    if (!alloc_cells(ctx, (size_t)cols * rows) ||
        (!alloc_raster(ctx, (size_t)cols * sx * rows * sy) &&
         !(sx = 1, sy = 1, alloc_raster(ctx, (size_t)cols * rows)))) {
        /* sin memoria: conservar la rejilla anterior (sus buffers siguen siendo validos) */
        ae__set_error("sin memoria para una rejilla de %dx%d celdas", cols, rows);
        if (ctx->cols > 0) { ctx->layout_dirty = 0; return; }
        cols = rows = 1; sx = sy = 1;
        if (!alloc_cells(ctx, 1) || !alloc_raster(ctx, 1)) { ctx->quit = 1; ctx->layout_dirty = 0; return; }
    }
    if (cols != ctx->cols || rows != ctx->rows) ctx->history_reset = 1; /* las celdas ya no corresponden */
    ctx->cols = cols; ctx->rows = rows; ctx->sx = sx; ctx->sy = sy; ctx->rw = cols * sx; ctx->rh = rows * sy;
    ctx->layout_dirty = 0;
    ctx->resolved = 0;
    ae__invalidate_present_maps(ctx);
    update_projection(ctx);
}

/* ---------------------------------------------------------------- crear / destruir */

static int load_font(ae_context* ctx, ae_font* out)
{
    int cw = 0, ch = 0; uint8_t* alpha = NULL; int ok;
    if (ae__plat_rasterize_font(ctx->font_face, ctx->font_file, ctx->cfg.font_size, ctx->cfg.font_weight,
                                &cw, &ch, &alpha)) {
        ok = ae__font_init(out, cw, ch, alpha);
        free(alpha);
        return ok;
    }
    /* plataforma sin rasterizador: fuente sintetica del tamano pedido */
    return ae__font_init_fallback(out, (ctx->cfg.font_size + 1) / 2, ctx->cfg.font_size);
}

ae_context* ae_create(const ae_config* cfg_in)
{
    ae_context* ctx;
    ae_config cfg = cfg_in ? *cfg_in : ae_default_config();
    ae_light sun;

    ctx = (ae_context*)calloc(1, sizeof(ae_context));
    if (!ctx) { ae__set_error("sin memoria"); return NULL; }
    if (cfg.font_size < 4) cfg.font_size = 4;
    if (cfg.font_size > 256) cfg.font_size = 256;
    if (cfg.font_weight <= 0) cfg.font_weight = 400;
    if (cfg.width < 1) cfg.width = 1;
    if (cfg.height < 1) cfg.height = 1;
    if (cfg.gamma <= 0.0f) cfg.gamma = 1.0f;
    if (cfg.contrast <= 0.0f) cfg.contrast = 1.0f;
    if (cfg.shape_contrast < 1.0f) cfg.shape_contrast = 1.0f;
    cfg.temporal_stability = ae_clampf(cfg.temporal_stability, 0.0f, 2.0f);
    ctx->cfg = cfg;
    copy_str(ctx->title, sizeof(ctx->title), cfg.title ? cfg.title : "ASCII Engine");
    copy_str(ctx->font_face, sizeof(ctx->font_face), cfg.font_face ? cfg.font_face : "Consolas");
    copy_str(ctx->font_file, sizeof(ctx->font_file), cfg.font_file);
    copy_str(ctx->charset, sizeof(ctx->charset), cfg.charset);
    ctx->has_charset = cfg.charset != NULL;
    ctx->cfg.title = ctx->title;
    ctx->cfg.font_face = ctx->font_face;
    ctx->cfg.font_file = ctx->font_file[0] ? ctx->font_file : NULL;
    ctx->cfg.charset = ctx->has_charset ? ctx->charset : NULL;

    ctx->t0 = ae__plat_time();

    if (!load_font(ctx, &ctx->font)) {
        ae__set_error("no se pudo crear la fuente");
        free(ctx);
        return NULL;
    }
    ae__font_set_charset(&ctx->font, ctx->cfg.charset);

    ctx->win_w = cfg.width; ctx->win_h = cfg.height;
    if (!cfg.headless) {
        ctx->plat = ae__plat_window_create(ctx, ctx->title, cfg.width, cfg.height, cfg.resizable);
        if (!ctx->plat) {
            ae__font_free(&ctx->font);
            free(ctx);
            return NULL;
        }
    }

    ctx->camera = ae_default_camera();
    ctx->ambient = ae_rgb(0.12f, 0.12f, 0.14f);
    ctx->clear_color = ae_rgb(0, 0, 0);
    ctx->fog_color = ae_rgb(0, 0, 0);
    memset(&sun, 0, sizeof(sun));
    sun.type = AE_LIGHT_DIRECTIONAL;
    sun.direction = ae_v3(-0.4f, -1.0f, -0.6f);
    sun.color = ae_rgb(1, 1, 1);
    sun.intensity = 1.0f;
    ae_add_light(ctx, &sun);

    ae__layout_update(ctx);
    if (!ctx->rgb || !ctx->cells) {
        ae_destroy(ctx);
        return NULL;
    }
    ae__clear_raster(ctx);

    if (cfg.enable_audio) ctx->audio = ae__audio_create(!cfg.headless);

    ctx->last_frame = 0.0;
    ctx->dt = 1.0f / 60.0f;
    return ctx;
}

void ae_destroy(ae_context* ctx)
{
    if (!ctx) return;
    if (ctx->audio) ae__audio_destroy(ctx->audio);
    if (ctx->plat) ae__plat_window_destroy(ctx->plat);
    ae__font_free(&ctx->font);
    free(ctx->rgb); free(ctx->depth); free(ctx->nrm); free(ctx->hint); free(ctx->lin);
    free(ctx->cells); free(ctx->cell_depth); free(ctx->prev_glyph); free(ctx->next_glyph);
    free(ctx->overlay); free(ctx->overlay_flags);
    free(ctx->sprites); free(ctx->fb);
    free(ctx->map_x); free(ctx->map_y); free(ctx->frac_x); free(ctx->frac_y);
    free(ctx->vscratch); free(ctx->big_alpha); free(ctx->text_tmp);
    free(ctx);
}

/* ---------------------------------------------------------------- bucle */

int ae_running(ae_context* ctx) { return ctx && !ctx->quit; }
void ae_quit(ae_context* ctx) { if (ctx) ctx->quit = 1; }
double ae_time(ae_context* ctx) { return ctx->now; }
float ae_delta_time(ae_context* ctx) { return ctx->dt; }
const ae_stats* ae_get_stats(ae_context* ctx) { return &ctx->stats; }

int ae_version(void) { return AE_VERSION_NUMBER; }
const char* ae_version_string(void) { return AE_VERSION_STRING; }

void ae_begin_frame(ae_context* ctx)
{
    int i;
    double now = ae__plat_time() - ctx->t0, tc;
    float dt = (float)(now - ctx->now);
    if (dt < 0.0f) dt = 0.0f;
    if (dt > 0.25f) dt = 0.25f;
    /* el primer frame no hereda el tiempo de carga de recursos como delta */
    if (ctx->frame_count == 0) dt = 1.0f / 60.0f;
    ctx->frame_count++;
    ctx->dt = dt;
    ctx->now = now;
    ctx->last_frame = now;

    ae__input_begin_frame(&ctx->input);
    if (ctx->plat) ae__plat_poll(ctx->plat, ctx);
    for (i = 0; i < AE_MAX_PADS; ++i) {
        ae__pad* p = &ctx->input.pads[i];
        p->prev_buttons = p->buttons;
        if (!ae__plat_gamepad_poll(i, p)) {
            p->connected = 0; p->buttons = 0;
            memset(p->axis, 0, sizeof(p->axis));
        }
    }
    if (ctx->layout_dirty) ae__layout_update(ctx);
    else update_projection(ctx);

    /* historia temporal: lo escrito en el frame anterior pasa a ser la referencia */
    if (ctx->history_written) {
        char* t = ctx->prev_glyph; ctx->prev_glyph = ctx->next_glyph; ctx->next_glyph = t;
        ctx->history_written = 0;
    }
    /* capa de texto vacia */
    if (ctx->overlay_used) {
        memset(ctx->overlay_flags, 0, (size_t)ctx->cell_cap);
        ctx->overlay_used = 0;
    }
    ctx->overlay_applied = 0;

    tc = ae__plat_time();
    ae__clear_raster(ctx);
    ctx->raster_acc = ae__plat_time() - tc;
    ctx->resolved = 0;
    ctx->nsprites = 0;
    ctx->stats.triangles = 0;
    ctx->stats.pixels_shaded = 0;

    if (ctx->audio && !ctx->listener_manual) {
        ae_mat4 inv = ae_mat4_inverse(ctx->view);
        ae_vec3 fwd = ae_v3_neg(ae_v3(inv.m[8], inv.m[9], inv.m[10]));
        ae_vec3 up = ae_v3(inv.m[4], inv.m[5], inv.m[6]);
        ae__audio_update_listener(ctx->audio, ctx->eye, fwd, up, 1);
    }
}

void ae_end_frame(ae_context* ctx)
{
    double t1, t2, t3;
    ae__finalize_cells(ctx);
    ctx->stats.raster_ms = (float)(ctx->raster_acc * 1000.0); /* solo dibujo, sin la logica del juego */
    t1 = ae__plat_time();
    ae__compose(ctx);
    if (ctx->plat) ae__plat_present(ctx->plat, ctx->fb, ctx->fb_w, ctx->fb_h);
    t2 = ae__plat_time();
    ctx->stats.present_ms = (float)((t2 - t1) * 1000.0);
    ctx->stats.frame_ms = (float)((t2 - ctx->t0 - ctx->last_frame) * 1000.0);

    ctx->fps_frames++;
    if (ctx->now - ctx->fps_timer >= 0.5) {
        ctx->stats.fps = (float)(ctx->fps_frames / (ctx->now - ctx->fps_timer));
        ctx->fps_timer = ctx->now;
        ctx->fps_frames = 0;
    }
    ctx->stats.cols = ctx->cols; ctx->stats.rows = ctx->rows;
    ctx->stats.cells = ctx->cols * ctx->rows;
    ctx->stats.raster_w = ctx->rw; ctx->stats.raster_h = ctx->rh;
    ctx->stats.window_w = ctx->win_w; ctx->stats.window_h = ctx->win_h;
    ctx->stats.cell_w = ctx->font.cw; ctx->stats.cell_h = ctx->font.ch;

    /* limitador de FPS */
    if (ctx->cfg.target_fps > 0 && !ctx->cfg.headless) {
        double target = ctx->last_frame + 1.0 / ctx->cfg.target_fps;
        t3 = ae__plat_time() - ctx->t0;
        if (t3 < target) ae__plat_sleep(target - t3);
    }
}

/* ---------------------------------------------------------------- ajustes */

const ae_config* ae_get_config(ae_context* ctx) { return &ctx->cfg; }

int ae_set_font(ae_context* ctx, const char* face, int size_px, int weight)
{
    ae_font nf;
    char old_face[64]; int old_size = ctx->cfg.font_size, old_weight = ctx->cfg.font_weight;
    memcpy(old_face, ctx->font_face, sizeof(old_face));
    if (face) copy_str(ctx->font_face, sizeof(ctx->font_face), face);
    if (size_px > 0) ctx->cfg.font_size = size_px < 4 ? 4 : (size_px > 256 ? 256 : size_px);
    if (weight > 0) ctx->cfg.font_weight = weight;
    if (!load_font(ctx, &nf)) {
        memcpy(ctx->font_face, old_face, sizeof(old_face));
        ctx->cfg.font_size = old_size; ctx->cfg.font_weight = old_weight;
        ae__set_error("no se pudo cargar la fuente '%s'", face ? face : "");
        return 0;
    }
    ae__font_free(&ctx->font);
    ctx->font = nf;
    ae__font_set_charset(&ctx->font, ctx->cfg.charset);
    free(ctx->big_alpha); ctx->big_alpha = NULL; ctx->big_scale = 0;
    ctx->layout_dirty = 1;
    ctx->history_reset = 1;
    ae__invalidate_present_maps(ctx);
    return 1;
}

void ae_set_grid(ae_context* ctx, ae_grid_mode mode, int cols, int rows)
{
    ctx->cfg.grid_mode = mode;
    if (cols > 0) ctx->cfg.cols = cols;
    if (rows > 0) ctx->cfg.rows = rows;
    ctx->layout_dirty = 1;
}

void ae_set_subsamples(ae_context* ctx, int sx, int sy)
{
    ctx->cfg.subsamples_x = sx; ctx->cfg.subsamples_y = sy;
    ctx->layout_dirty = 1;
}

void ae_set_glyph_mode(ae_context* ctx, ae_glyph_mode mode)
{
    if (mode != ctx->cfg.glyph_mode) ctx->history_reset = 1;
    ctx->cfg.glyph_mode = mode;
}

void ae_set_charset(ae_context* ctx, const char* charset)
{
    copy_str(ctx->charset, sizeof(ctx->charset), charset);
    ctx->has_charset = charset != NULL;
    ctx->cfg.charset = ctx->has_charset ? ctx->charset : NULL;
    ae__font_set_charset(&ctx->font, ctx->cfg.charset);
    ctx->history_reset = 1;
}

void ae_set_edges(ae_context* ctx, int enabled, float threshold)
{
    ctx->cfg.edges = enabled;
    if (threshold > 0.0f) ctx->cfg.edge_threshold = threshold;
}
void ae_set_shape_contrast(ae_context* ctx, float c) { ctx->cfg.shape_contrast = c < 1.0f ? 1.0f : c; }
void ae_set_color_mode(ae_context* ctx, ae_color_mode mode, ae_color mono)
{
    ctx->cfg.color_mode = mode;
    ctx->cfg.mono_color = mono;
}
void ae_set_background_strength(ae_context* ctx, float s) { ctx->cfg.background_strength = ae_clampf(s, 0.0f, 1.0f); }
void ae_set_tone(ae_context* ctx, float gamma, float brightness, float contrast)
{
    ctx->cfg.gamma = gamma > 0.0f ? gamma : 1.0f;
    ctx->cfg.brightness = brightness;
    ctx->cfg.contrast = contrast > 0.0f ? contrast : 1.0f;
}
void ae_set_smooth_glyphs(ae_context* ctx, int smooth)
{
    ctx->cfg.smooth_glyphs = smooth;
    ae__invalidate_present_maps(ctx);
}
void ae_set_target_fps(ae_context* ctx, int fps) { ctx->cfg.target_fps = fps < 0 ? 0 : fps; }
void ae_set_temporal_stability(ae_context* ctx, float s) { ctx->cfg.temporal_stability = ae_clampf(s, 0.0f, 2.0f); }

void ae_window_size(ae_context* ctx, int* w, int* h)
{
    if (w) *w = ctx->win_w;
    if (h) *h = ctx->win_h;
}

void ae_set_title(ae_context* ctx, const char* title)
{
    copy_str(ctx->title, sizeof(ctx->title), title);
    if (ctx->plat) ae__plat_set_title(ctx->plat, ctx->title);
}

void ae_set_fullscreen(ae_context* ctx, int fs)
{
    ctx->fullscreen = fs ? 1 : 0;
    if (ctx->plat) ae__plat_set_fullscreen(ctx->plat, ctx->fullscreen);
}
int ae_is_fullscreen(ae_context* ctx) { return ctx->fullscreen; }

void ae_resize_headless(ae_context* ctx, int w, int h)
{
    if (ctx->plat) return;
    ctx->win_w = w < 1 ? 1 : w;
    ctx->win_h = h < 1 ? 1 : h;
    ctx->layout_dirty = 1;
}

/* ---------------------------------------------------------------- escena */

void ae_set_camera(ae_context* ctx, const ae_camera* cam)
{
    ctx->camera = *cam;
    ctx->custom_vp = 0;
    update_projection(ctx);
}

void ae_set_view_projection(ae_context* ctx, ae_mat4 view, ae_mat4 proj, ae_vec3 eye)
{
    ctx->view = view; ctx->proj = proj; ctx->eye = eye;
    ctx->custom_vp = 1;
    /* recuperar near/far de la proyeccion (perspectiva estandar) para linealizar profundidad */
    if (proj.m[11] != 0.0f) {
        float a = proj.m[10], b = proj.m[14];
        ctx->znear = b / (a - 1.0f);
        ctx->zfar = b / (a + 1.0f);
    }
    update_projection(ctx);
}

ae_mat4 ae_get_view(ae_context* ctx) { return ctx->view; }
ae_mat4 ae_get_projection(ae_context* ctx) { return ctx->proj; }

int ae_world_to_cell(ae_context* ctx, ae_vec3 p, float* cx, float* cy)
{
    ae_vec4 c = ae_mat4_mul_v4(ctx->viewproj, ae_v4(p.x, p.y, p.z, 1.0f));
    if (c.w <= 1e-6f) return 0;
    if (cx) *cx = (c.x / c.w * 0.5f + 0.5f) * ctx->cols;
    if (cy) *cy = (0.5f - c.y / c.w * 0.5f) * ctx->rows;
    return 1;
}

void ae_clear_lights(ae_context* ctx) { ctx->nlights = 0; }
int ae_add_light(ae_context* ctx, const ae_light* l)
{
    if (ctx->nlights >= AE_MAX_LIGHTS) return -1;
    ctx->lights[ctx->nlights] = *l;
    return ctx->nlights++;
}
void ae_set_ambient(ae_context* ctx, ae_color a) { ctx->ambient = a; }
void ae_set_fog(ae_context* ctx, ae_color color, float start, float end)
{
    ctx->fog_color = color; ctx->fog_start = start; ctx->fog_end = end;
}
void ae_set_clear_color(ae_context* ctx, ae_color c) { ctx->clear_color = c; }
