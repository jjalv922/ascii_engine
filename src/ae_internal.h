/* SPDX-License-Identifier: Apache-2.0
 * Copyright 2026 jjalv922 - ASCII Engine (https://github.com/jjalv922/ascii_engine) */
/*
 * ae_internal.h - Estructuras internas compartidas entre modulos (y tests).
 * No forma parte del API publico: puede cambiar sin aviso.
 */
#ifndef AE_INTERNAL_H
#define AE_INTERNAL_H

#include "ae/ae.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

#define AE_UNUSED(x) ((void)(x))

/* 1 si el valor es finito (ni NaN ni infinito). Se miran los bits: la libreria compila con
 * /fp:fast, y ahi las comparaciones con NaN (x != x, x - x == 0) no son fiables. */
AE_INLINE int ae__finite(float v)
{
    uint32_t u;
    memcpy(&u, &v, sizeof(u));
    return (u & 0x7F800000u) != 0x7F800000u;
}
/* Satura a [0,1]; NaN -> 0, +inf -> 1 (ae_clampf deja pasar NaN y un NaN convertido a int es UB). */
AE_INLINE float ae__sat(float v)
{
    if (!ae__finite(v)) {
        uint32_t u;
        memcpy(&u, &v, sizeof(u));
        return (u & 0x007FFFFFu) == 0u && !(u & 0x80000000u) ? 1.0f : 0.0f;
    }
    return v > 0.0f ? (v < 1.0f ? v : 1.0f) : 0.0f;
}

/* Limite de sub-muestras del raster (16 M muestras, ~520 MB de G-buffer): por encima se reducen sx/sy. */
#define AE_MAX_RASTER_SAMPLES (16 * 1024 * 1024)

/* ----------------------------------------------------------------------
 * Fuente y glifos (ae_glyph.c)
 * ---------------------------------------------------------------------- */
#define AE_GLYPH_FIRST 32
#define AE_GLYPH_COUNT 95                 /* ' ' .. '~' */
#define AE_SHAPE_RX 2                     /* regiones del vector de forma */
#define AE_SHAPE_RY 3
#define AE_SHAPE_DIM (AE_SHAPE_RX * AE_SHAPE_RY)
#define AE_SHAPE_LEVELS 8                 /* cuantizacion de la cache (8^6 = 262144 entradas) */
#define AE_SHAPE_LUT_SIZE 262144
#define AE_LUT_EMPTY 0xFF

typedef struct ae_font {
    int cw, ch;                           /* tamano de celda nativo (pixeles) */
    uint8_t* alpha;                       /* AE_GLYPH_COUNT * cw * ch, tinta 0..255 */
    float raw_shape[AE_GLYPH_COUNT][AE_SHAPE_DIM]; /* cobertura media por region 0..1 */
    float raw_density[AE_GLYPH_COUNT];
    float shape[AE_GLYPH_COUNT][AE_SHAPE_DIM];     /* normalizado sobre el charset activo */
    float density[AE_GLYPH_COUNT];
    float line_angle[AE_GLYPH_COUNT];     /* angulo (rad, y hacia arriba) de la tinta en pixeles de atlas */
    uint8_t allowed[AE_GLYPH_COUNT];
    uint8_t* lut;                         /* cache forma -> indice de glifo */
    uint8_t density_lut[256];
    int synthetic;                        /* 1 = fuente de respaldo (plataforma sin rasterizador) */
} ae_font;

/* Construye un ae_font a partir de mapas alpha ya rasterizados (copia los datos). */
int  ae__font_init(ae_font* f, int cw, int ch, const uint8_t* alpha);
void ae__font_free(ae_font* f);
void ae__font_set_charset(ae_font* f, const char* charset);
char ae__match_shape(ae_font* f, const float features[AE_SHAPE_DIM]);
char ae__match_shape_exact(const ae_font* f, const float features[AE_SHAPE_DIM]); /* sin cache */
char ae__match_density(const ae_font* f, float lum);
float ae__shape_distance(const ae_font* f, const float features[AE_SHAPE_DIM], char c); /* 1e30 si no permitido */
void ae__enhance_contrast(float* features, int n, float exponent);
/* Fuente sintetica de emergencia (bloques) para cuando la plataforma no puede rasterizar. */
int  ae__font_init_fallback(ae_font* f, int cw, int ch);

/* ----------------------------------------------------------------------
 * Input (ae_input.c)
 * ---------------------------------------------------------------------- */
#define AE_MAX_PADS 4
typedef struct ae__pad {
    int connected;
    uint16_t buttons, prev_buttons;
    float axis[AE_PAD_AXIS_COUNT];
} ae__pad;

typedef struct ae__input {
    uint8_t down[AE_KEY_COUNT], pressed[AE_KEY_COUNT], released[AE_KEY_COUNT];
    uint8_t mdown[AE_MOUSE_BUTTON_COUNT], mpressed[AE_MOUSE_BUTTON_COUNT], mreleased[AE_MOUSE_BUTTON_COUNT];
    float mx, my, mdx, mdy, wheel;
    char text[64];
    int text_len;
    int mouse_locked;
    ae__pad pads[AE_MAX_PADS];
} ae__input;

void ae__input_begin_frame(ae__input* in);
void ae__input_release_all(ae__input* in);

/* ----------------------------------------------------------------------
 * Audio (ae_audio.c)
 * ---------------------------------------------------------------------- */
typedef struct ae__audio ae__audio;
ae__audio* ae__audio_create(int open_device);
void ae__audio_destroy(ae__audio* a);
void ae__audio_mix(ae__audio* a, float* out_stereo, int frames);
void ae__audio_update_listener(ae__audio* a, ae_vec3 pos, ae_vec3 fwd, ae_vec3 up, int from_camera);
int  ae__wav_decode(const void* data, size_t size, float** out_samples, int* frames, int* channels, int* rate);

/* ----------------------------------------------------------------------
 * Contexto
 * ---------------------------------------------------------------------- */
typedef struct ae__sprite { float x, y, depth; char ch; ae_rgb8 color; } ae__sprite;

struct ae_context {
    ae_config cfg;
    char title[128], font_face[64], font_file[260], charset[128];
    int has_charset;

    void* plat;                       /* ventana de plataforma (NULL en headless) */
    int win_w, win_h;
    int quit;
    int fullscreen;

    /* rejilla */
    int cols, rows, sx, sy, rw, rh;
    int layout_dirty;

    /* buffer de sub-muestras ("G-buffer" del raster) */
    float* rgb;                       /* rw*rh*3 */
    float* depth;                     /* rw*rh, 0..1 (1 = vacio) */
    float* nrm;                       /* rw*rh*3, normal en espacio mundo */
    char* hint;                       /* rw*rh, glifo forzado por material */

    /* celdas resueltas (3D -> ASCII) */
    ae_cell* cells;                   /* cols*rows */
    float* cell_depth;
    /* historia temporal: prev_glyph = frame anterior (lectura), next_glyph = este frame (escritura).
     * Se intercambian en ae_begin_frame, asi re-resolver varias veces en un frame es coherente. */
    char* prev_glyph;                 /* glifo | 0x80 si salio de aristas (0 = sin historia) */
    char* next_glyph;
    int history_written;
    int history_reset;                /* 1 = olvidar la historia en el proximo resolve */
    int resolved;                     /* 0 = el G-buffer cambio desde el ultimo resolve */
    /* capa de texto (HUD): independiente del 3D, se aplica encima al final */
    ae_cell* overlay;                 /* cols*rows */
    uint8_t* overlay_flags;           /* bit 0 = hay caracter, bit 1 = hay fondo */
    int overlay_used, overlay_applied;
    int raster_cap, cell_cap;

    ae_font font;

    float* lin;                       /* rw*rh, 1/profundidad lineal (aristas) */
    void* vscratch; int vscratch_cap; /* vertices transformados */

    /* fuente grande cacheada para ae_print_big */
    uint8_t* big_alpha; int big_cw, big_ch, big_scale;

    /* escena */
    ae_camera camera;
    int custom_vp;
    ae_mat4 view, proj, viewproj;
    ae_vec3 eye;
    float znear, zfar;
    ae_light lights[AE_MAX_LIGHTS];
    int nlights;
    ae_color ambient, fog_color, clear_color;
    float fog_start, fog_end;
    int listener_manual;

    ae__sprite* sprites;
    int nsprites, sprite_cap;

    /* presentacion */
    uint32_t* fb;
    int fb_w, fb_h, fb_cap;
    int* map_x; int* map_y;           /* por pixel: celda | (a0 << 12) | (a1 << 20) */
    uint8_t* frac_x; uint8_t* frac_y;
    int map_cap_x, map_cap_y;
    int map_valid;

    ae__input input;
    ae__audio* audio;

    /* tiempo */
    double t0, now, last_frame;
    float dt;
    double fps_timer; int fps_frames;
    double raster_acc;                /* segundos de raster reales en este frame */
    long frame_count;
    ae_stats stats;
    char* text_tmp;
};

/* modulos */
void ae__layout_update(ae_context* ctx);             /* ae_core.c */
void ae__compute_grid(ae_grid_mode mode, int win_w, int win_h, int cw, int ch,
                      int req_cols, int req_rows, int* cols, int* rows);
void ae__clear_raster(ae_context* ctx);              /* ae_raster.c */
void ae__resolve(ae_context* ctx);                   /* ae_resolve.c */
void ae__ensure_resolved(ae_context* ctx);
void ae__finalize_cells(ae_context* ctx);            /* resolve si hace falta + capa de texto encima */
void ae__compose(ae_context* ctx);                   /* ae_present.c */
void ae__invalidate_present_maps(ae_context* ctx);
ae_rgb8 ae__to_rgb8(ae_color c);
void ae__set_error(const char* fmt, ...);

/* ----------------------------------------------------------------------
 * Capa de plataforma (ae_platform_win32.c / ae_platform_null.c)
 * ---------------------------------------------------------------------- */
double ae__plat_time(void);
void   ae__plat_sleep(double seconds);
void*  ae__plat_window_create(ae_context* ctx, const char* title, int w, int h, int resizable);
void   ae__plat_window_destroy(void* win);
void   ae__plat_poll(void* win, ae_context* ctx);
void   ae__plat_present(void* win, const uint32_t* pixels, int w, int h);
void   ae__plat_set_title(void* win, const char* title);
void   ae__plat_set_fullscreen(void* win, int fullscreen);
void   ae__plat_set_mouse_locked(void* win, int locked);
/* Rasteriza ' '..'~' en celdas de cw x ch. *alpha se reserva con malloc. */
int    ae__plat_rasterize_font(const char* face, const char* file, int size_px, int weight,
                               int* cw, int* ch, uint8_t** alpha);
typedef void (*ae__audio_callback)(void* user, float* out_stereo, int frames);
void*  ae__plat_audio_open(int sample_rate, ae__audio_callback cb, void* user);
void   ae__plat_audio_close(void* dev);
void*  ae__plat_mutex_create(void);
void   ae__plat_mutex_destroy(void* m);
void   ae__plat_mutex_lock(void* m);
void   ae__plat_mutex_unlock(void* m);
int    ae__plat_gamepad_poll(int pad, ae__pad* out);
void   ae__plat_gamepad_rumble(int pad, float low, float high);

#ifdef __cplusplus
}
#endif

#endif /* AE_INTERNAL_H */
