/* SPDX-License-Identifier: Apache-2.0
 * Copyright 2026 jjalv922 - ASCII Engine (https://github.com/jjalv922/ascii_engine) */
/*
 * ae.h - ASCII Engine: motor 3D por software cuyo unico "pixel" es un caracter ASCII.
 *
 * Libreria estatica en C99, utilizable desde C++ (todo el API es extern "C").
 * Documentacion completa: carpeta docs/ (boveda de Obsidian), nota "00 Inicio".
 *
 * Flujo tipico por frame:
 *     ae_begin_frame(ctx);                 // eventos, input, tiempo, limpiar buffers
 *     ae_set_camera(ctx, &cam);
 *     ae_draw_mesh(ctx, mesh, model, &mat); // 3D -> buffer de sub-muestras
 *     ae_print(ctx, 1, 1, color, "HUD");   // capa de texto, siempre encima del 3D
 *     ae_end_frame(ctx);                   // 3D -> ASCII, texto encima, glifos estirados a la ventana
 * El orden entre 3D y texto dentro del frame es libre (desde 0.1.1).
 */
#ifndef AE_H
#define AE_H

#include <stddef.h>
#include <stdint.h>
#include "ae_math.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Version (SemVer). UNICA fuente de verdad: CMake la lee de aqui. Ver CHANGELOG.md y docs/Versiones.md */
#define AE_VERSION_MAJOR 0
#define AE_VERSION_MINOR 1
#define AE_VERSION_PATCH 2
#define AE_VERSION_STRING "0.1.2"
#define AE_VERSION_NUMBER (AE_VERSION_MAJOR * 10000 + AE_VERSION_MINOR * 100 + AE_VERSION_PATCH)

/* Version de la libreria enlazada (puede diferir de la cabecera si se mezclan builds) */
int ae_version(void);                 /* AE_VERSION_NUMBER con el que se compilo la libreria */
const char* ae_version_string(void);  /* "MAJOR.MINOR.PATCH" */

typedef struct ae_context ae_context;
typedef struct ae_mesh ae_mesh;
typedef struct ae_texture ae_texture;
typedef struct ae_sound ae_sound;

/* ======================================================================
 *  Configuracion
 * ====================================================================== */

/* Como se calcula la rejilla de caracteres a partir de la ventana.
 * En TODOS los modos la rejilla cubre la ventana completa: los glifos se
 * estiran (fraccionalmente) para que nunca quede un hueco. */
typedef enum ae_grid_mode {
    AE_GRID_FIT_FONT = 0,   /* cols/rows = ventana / tamano de fuente (densidad = tamano de fuente) */
    AE_GRID_FIXED_COLS = 1, /* cols fijas, rows segun aspecto de la fuente: las letras escalan con la ventana */
    AE_GRID_FIXED = 2       /* cols y rows fijas: las letras se deforman para llenar la ventana */
} ae_grid_mode;

/* Como se elige el caracter de cada celda. */
typedef enum ae_glyph_mode {
    AE_GLYPH_SHAPE = 0,   /* vector de forma 2x3 medido sobre la fuente real (mas fiel) */
    AE_GLYPH_DENSITY = 1  /* rampa de densidad clasica, medida sobre la fuente real */
} ae_glyph_mode;

typedef enum ae_color_mode {
    AE_COLOR_HUE = 0,  /* color de la celda normalizado; el brillo lo aporta el glifo (por defecto) */
    AE_COLOR_FULL = 1, /* color medio real (doble codificacion del brillo, mas contraste) */
    AE_COLOR_MONO = 2  /* un unico color (fosforo verde, ambar...) */
} ae_color_mode;

typedef struct ae_config {
    const char* title;
    int width, height;        /* tamano del area cliente en pixeles */
    int resizable;            /* 1 = ventana redimensionable */
    int headless;             /* 1 = sin ventana ni dispositivo de audio (tests, servidores, offline) */
    int enable_audio;         /* 1 = crea el mezclador (y el dispositivo si no es headless) */

    /* --- fuente --- */
    const char* font_face;    /* familia, p.ej. "Consolas" */
    const char* font_file;    /* opcional: .ttf/.otf a cargar en privado (font_face = nombre de su familia) */
    int font_size;            /* alto de celda en pixeles */
    int font_weight;          /* 400 normal, 700 negrita */

    /* --- rejilla --- */
    ae_grid_mode grid_mode;
    int cols, rows;           /* usados por AE_GRID_FIXED_COLS (cols) y AE_GRID_FIXED (ambos) */
    int subsamples_x;         /* muestras de raster por celda en X (precision de forma) */
    int subsamples_y;         /* muestras de raster por celda en Y */

    /* --- seleccion de glifos --- */
    ae_glyph_mode glyph_mode;
    const char* charset;      /* caracteres permitidos; NULL = todo el ASCII imprimible */
    int edges;                /* 1 = siluetas y aristas con | / - \ _ orientados con precision */
    float edge_threshold;     /* sensibilidad de aristas (0.02 .. 0.5) */
    float shape_contrast;     /* >= 1 realza el contraste dentro de la celda antes de elegir forma */

    /* --- color y tono --- */
    ae_color_mode color_mode;
    ae_color mono_color;
    float background_strength;/* 0 = fondo negro; >0 tinta el fondo de cada celda con su color */
    float gamma, brightness, contrast;
    int smooth_glyphs;        /* 1 = escalado bilineal de los glifos; 0 = pixel nitido */

    int target_fps;           /* 0 = sin limite */

    /* --- estabilidad temporal --- */
    float temporal_stability; /* 0 = off; >0 conserva el glifo del frame anterior si es casi igual de bueno
                                 (evita el parpadeo en objetos que se mueven despacio). Defecto 0.6 */
} ae_config;

ae_config ae_default_config(void);

/* ======================================================================
 *  Contexto y bucle
 * ====================================================================== */
ae_context* ae_create(const ae_config* cfg);    /* NULL si falla (ver ae_last_error) */
void        ae_destroy(ae_context* ctx);
const char* ae_last_error(void);

int    ae_running(ae_context* ctx);              /* 0 cuando se cierra la ventana o ae_quit */
void   ae_quit(ae_context* ctx);
void   ae_begin_frame(ae_context* ctx);
void   ae_end_frame(ae_context* ctx);
double ae_time(ae_context* ctx);                 /* segundos desde ae_create */
float  ae_delta_time(ae_context* ctx);           /* segundos del frame anterior (limitado a 0.25) */

typedef struct ae_stats {
    float fps;
    float frame_ms, raster_ms, resolve_ms, present_ms;
    int triangles, pixels_shaded, cells;
    int glyph_changes;        /* celdas cuyo glifo cambio respecto al frame anterior (medida de parpadeo) */
    int glyph_kept;           /* celdas donde la histeresis conservo el glifo anterior */
    int cols, rows, raster_w, raster_h, window_w, window_h, cell_w, cell_h;
} ae_stats;
const ae_stats* ae_get_stats(ae_context* ctx);

/* ======================================================================
 *  Ajustes en caliente (todos seguros en cualquier momento entre frames)
 * ====================================================================== */
const ae_config* ae_get_config(ae_context* ctx);
int  ae_set_font(ae_context* ctx, const char* face, int size_px, int weight); /* 0 si falla */
void ae_set_grid(ae_context* ctx, ae_grid_mode mode, int cols, int rows);
void ae_set_subsamples(ae_context* ctx, int sx, int sy);
void ae_set_glyph_mode(ae_context* ctx, ae_glyph_mode mode);
void ae_set_charset(ae_context* ctx, const char* charset);
void ae_set_edges(ae_context* ctx, int enabled, float threshold);
void ae_set_shape_contrast(ae_context* ctx, float contrast);
void ae_set_color_mode(ae_context* ctx, ae_color_mode mode, ae_color mono);
void ae_set_background_strength(ae_context* ctx, float s);
void ae_set_tone(ae_context* ctx, float gamma, float brightness, float contrast);
void ae_set_smooth_glyphs(ae_context* ctx, int smooth);
void ae_set_target_fps(ae_context* ctx, int fps);
void ae_set_temporal_stability(ae_context* ctx, float stability); /* 0..2 */

/* Ventana */
void ae_window_size(ae_context* ctx, int* w, int* h);
void ae_set_title(ae_context* ctx, const char* title);
void ae_set_fullscreen(ae_context* ctx, int fullscreen);
int  ae_is_fullscreen(ae_context* ctx);
/* Solo headless: simula un cambio de tamano de ventana. */
void ae_resize_headless(ae_context* ctx, int w, int h);

/* ======================================================================
 *  Escena 3D
 * ====================================================================== */
typedef struct ae_camera {
    ae_vec3 position, target, up;
    float fov_y;              /* grados */
    float near_plane, far_plane;
} ae_camera;

ae_camera ae_default_camera(void);
void ae_set_camera(ae_context* ctx, const ae_camera* cam);
void ae_set_view_projection(ae_context* ctx, ae_mat4 view, ae_mat4 proj, ae_vec3 eye);
ae_mat4 ae_get_view(ae_context* ctx);
ae_mat4 ae_get_projection(ae_context* ctx);
/* Proyecta un punto del mundo a coordenadas de celda. Devuelve 0 si queda detras de la camara. */
int ae_world_to_cell(ae_context* ctx, ae_vec3 p, float* cx, float* cy);

typedef enum ae_light_type { AE_LIGHT_DIRECTIONAL = 0, AE_LIGHT_POINT = 1 } ae_light_type;
typedef struct ae_light {
    ae_light_type type;
    ae_vec3 direction;        /* direccional: hacia donde viaja la luz */
    ae_vec3 position;         /* puntual */
    ae_color color;
    float intensity;
    float range;              /* puntual: distancia donde la luz llega a 0 */
} ae_light;

#define AE_MAX_LIGHTS 8
void ae_clear_lights(ae_context* ctx);
int  ae_add_light(ae_context* ctx, const ae_light* light); /* indice o -1 */
void ae_set_ambient(ae_context* ctx, ae_color ambient);
void ae_set_fog(ae_context* ctx, ae_color color, float start, float end); /* end <= start desactiva */
void ae_set_clear_color(ae_context* ctx, ae_color color);

typedef struct ae_material {
    ae_color color;           /* multiplica textura y color de vertice */
    ae_texture* texture;      /* opcional */
    ae_color emissive;
    float specular, shininess;
    int unlit;                /* 1 = ignora luces */
    int double_sided;         /* 1 = no descarta caras traseras */
    char glyph;               /* !=0: fuerza este caracter donde el material domina la celda ('~' agua...) */
} ae_material;
ae_material ae_default_material(void);

typedef struct ae_vertex {
    ae_vec3 position, normal;
    ae_vec2 uv;
    ae_color color;
} ae_vertex;

/* Mallas (no dependen del contexto) */
ae_mesh* ae_mesh_create(const ae_vertex* vertices, int vertex_count, const uint32_t* indices, int index_count);
ae_mesh* ae_mesh_cube(float size);
ae_mesh* ae_mesh_box(ae_vec3 size);
ae_mesh* ae_mesh_plane(float width, float depth, int subdivisions);
ae_mesh* ae_mesh_sphere(float radius, int segments, int rings);
ae_mesh* ae_mesh_cylinder(float radius, float height, int segments);
ae_mesh* ae_mesh_cone(float radius, float height, int segments);
ae_mesh* ae_mesh_torus(float radius, float tube, int segments, int sides);
ae_mesh* ae_mesh_load_obj(const char* path);
ae_mesh* ae_mesh_parse_obj(const char* text);
void     ae_mesh_destroy(ae_mesh* mesh);
int      ae_mesh_vertex_count(const ae_mesh* mesh);
int      ae_mesh_index_count(const ae_mesh* mesh);
const ae_vertex* ae_mesh_vertices(const ae_mesh* mesh);
const uint32_t*  ae_mesh_indices(const ae_mesh* mesh);
void     ae_mesh_bounds(const ae_mesh* mesh, ae_vec3* min, ae_vec3* max);
void     ae_mesh_recompute_normals(ae_mesh* mesh);
void     ae_mesh_set_color(ae_mesh* mesh, ae_color color);

/* Texturas (RGBA8) */
ae_texture* ae_texture_create(int w, int h, const uint8_t* rgba);
ae_texture* ae_texture_checker(int w, int h, int cells, ae_color a, ae_color b);
ae_texture* ae_texture_load_bmp(const char* path);   /* BMP 24/32 bits sin comprimir */
void        ae_texture_destroy(ae_texture* tex);
void        ae_texture_set_bilinear(ae_texture* tex, int bilinear);
ae_color    ae_texture_sample(const ae_texture* tex, float u, float v);

/* Dibujo 3D */
void ae_draw_mesh(ae_context* ctx, const ae_mesh* mesh, ae_mat4 model, const ae_material* mat);
void ae_draw_triangle(ae_context* ctx, const ae_vertex* a, const ae_vertex* b, const ae_vertex* c,
                      ae_mat4 model, const ae_material* mat);
void ae_draw_line3d(ae_context* ctx, ae_vec3 a, ae_vec3 b, ae_color color);
/* Caracter literal anclado a un punto 3D (particulas, estrellas, etiquetas); con test de profundidad. */
void ae_draw_glyph3d(ae_context* ctx, ae_vec3 p, char ch, ae_color color);
void ae_draw_text3d(ae_context* ctx, ae_vec3 p, const char* text, ae_color color);

/* ======================================================================
 *  Capa de texto / HUD (coordenadas en celdas). Se dibuja encima del 3D, en cualquier orden:
 *  el texto vive en su propia capa y se borra en cada ae_begin_frame.
 *  ae_get_cell devuelve la celda final (3D resuelto + texto encima).
 * ====================================================================== */
typedef struct ae_rgb8 { uint8_t r, g, b; } ae_rgb8;
typedef struct ae_cell { char ch; ae_rgb8 fg, bg; } ae_cell;

int  ae_cols(ae_context* ctx);
int  ae_rows(ae_context* ctx);
ae_cell ae_get_cell(ae_context* ctx, int x, int y);
/* bg con alpha 0 conserva el fondo existente */
void ae_put_char(ae_context* ctx, int x, int y, char ch, ae_color fg, ae_color bg);
void ae_print(ae_context* ctx, int x, int y, ae_color fg, const char* text);
void ae_printf(ae_context* ctx, int x, int y, ae_color fg, const char* fmt, ...);
void ae_print_centered(ae_context* ctx, int y, ae_color fg, const char* text);
void ae_fill_rect(ae_context* ctx, int x, int y, int w, int h, char ch, ae_color fg, ae_color bg);
void ae_draw_box(ae_context* ctx, int x, int y, int w, int h, ae_color fg, int double_line);
/* Texto gigante: rasteriza la fuente a 'scale' celdas por letra y lo convierte a ASCII
 * con el mismo selector de forma que el 3D. Devuelve el ancho en celdas. */
int  ae_print_big(ae_context* ctx, int x, int y, int scale, ae_color fg, const char* text);
int  ae_big_text_width(ae_context* ctx, int scale, const char* text);
void ae_draw_stats(ae_context* ctx, int x, int y);

/* Captura del frame como texto. ae_frame_to_text devuelve bytes necesarios (incl. '\0'). */
int ae_frame_to_text(ae_context* ctx, char* buffer, int buffer_size);
int ae_save_frame_text(ae_context* ctx, const char* path, int ansi_color);
/* Captura de la imagen final compuesta (glifos ya dibujados) como BMP de 24 bits. */
int ae_save_screenshot_bmp(ae_context* ctx, const char* path);

/* ======================================================================
 *  Input
 * ====================================================================== */
/* Teclas: codigos virtuales (letras 'A'..'Z' y digitos '0'..'9' valen su ASCII). */
enum {
    AE_KEY_BACKSPACE = 0x08, AE_KEY_TAB = 0x09, AE_KEY_ENTER = 0x0D, AE_KEY_SHIFT = 0x10,
    AE_KEY_CONTROL = 0x11, AE_KEY_ALT = 0x12, AE_KEY_PAUSE = 0x13, AE_KEY_ESCAPE = 0x1B,
    AE_KEY_SPACE = 0x20, AE_KEY_PAGE_UP = 0x21, AE_KEY_PAGE_DOWN = 0x22, AE_KEY_END = 0x23,
    AE_KEY_HOME = 0x24, AE_KEY_LEFT = 0x25, AE_KEY_UP = 0x26, AE_KEY_RIGHT = 0x27, AE_KEY_DOWN = 0x28,
    AE_KEY_INSERT = 0x2D, AE_KEY_DELETE = 0x2E,
    AE_KEY_F1 = 0x70, AE_KEY_F2, AE_KEY_F3, AE_KEY_F4, AE_KEY_F5, AE_KEY_F6,
    AE_KEY_F7, AE_KEY_F8, AE_KEY_F9, AE_KEY_F10, AE_KEY_F11, AE_KEY_F12,
    AE_KEY_PLUS = 0xBB, AE_KEY_COMMA = 0xBC, AE_KEY_MINUS = 0xBD, AE_KEY_PERIOD = 0xBE,
    AE_KEY_NUMPAD_ADD = 0x6B, AE_KEY_NUMPAD_SUBTRACT = 0x6D,
    AE_KEY_COUNT = 256
};
enum { AE_MOUSE_LEFT = 0, AE_MOUSE_RIGHT = 1, AE_MOUSE_MIDDLE = 2, AE_MOUSE_BUTTON_COUNT = 3 };
enum {
    AE_PAD_A = 0, AE_PAD_B, AE_PAD_X, AE_PAD_Y, AE_PAD_LB, AE_PAD_RB, AE_PAD_BACK, AE_PAD_START,
    AE_PAD_LSTICK, AE_PAD_RSTICK, AE_PAD_UP, AE_PAD_DOWN, AE_PAD_LEFT, AE_PAD_RIGHT, AE_PAD_BUTTON_COUNT
};
enum { AE_PAD_LX = 0, AE_PAD_LY, AE_PAD_RX, AE_PAD_RY, AE_PAD_LT, AE_PAD_RT, AE_PAD_AXIS_COUNT };

int  ae_key_down(ae_context* ctx, int key);
int  ae_key_pressed(ae_context* ctx, int key);   /* flanco de bajada en este frame */
int  ae_key_released(ae_context* ctx, int key);
const char* ae_text_input(ae_context* ctx);      /* caracteres tecleados este frame */

void ae_mouse_position(ae_context* ctx, float* x, float* y); /* pixeles */
void ae_mouse_cell(ae_context* ctx, int* cx, int* cy);       /* celda bajo el raton */
void ae_mouse_delta(ae_context* ctx, float* dx, float* dy);  /* movimiento relativo (raw) */
float ae_mouse_wheel(ae_context* ctx);
int  ae_mouse_down(ae_context* ctx, int button);
int  ae_mouse_pressed(ae_context* ctx, int button);
int  ae_mouse_released(ae_context* ctx, int button);
void ae_set_mouse_locked(ae_context* ctx, int locked);       /* oculta y captura (camara FPS) */

int   ae_gamepad_connected(ae_context* ctx, int pad);
int   ae_gamepad_down(ae_context* ctx, int pad, int button);
int   ae_gamepad_pressed(ae_context* ctx, int pad, int button);
float ae_gamepad_axis(ae_context* ctx, int pad, int axis);  /* -1..1 (gatillos 0..1), con zona muerta */
void  ae_gamepad_rumble(ae_context* ctx, int pad, float low, float high);

/* Inyeccion de eventos: automatizacion, repeticiones y tests. */
void ae_inject_key(ae_context* ctx, int key, int down);
void ae_inject_char(ae_context* ctx, char c);
void ae_inject_mouse_move(ae_context* ctx, float x, float y);
void ae_inject_mouse_button(ae_context* ctx, int button, int down);

/* ======================================================================
 *  Audio: mezclador software 44.1 kHz estereo, sintetizador y tracker
 * ====================================================================== */
typedef enum ae_waveform {
    AE_WAVE_SINE = 0, AE_WAVE_SQUARE, AE_WAVE_SAW, AE_WAVE_TRIANGLE, AE_WAVE_NOISE
} ae_waveform;

typedef struct ae_synth_desc {
    ae_waveform wave;
    float freq_start, freq_end;   /* Hz; barrido exponencial */
    float duration;               /* segundos de sustain (sin contar release) */
    float attack, decay, sustain, release; /* ADSR (sustain = nivel 0..1) */
    float volume;
    float duty;                   /* ciclo de trabajo del cuadrado (0.05..0.95) */
    float vibrato_rate, vibrato_depth; /* Hz, semitonos */
    float noise_mix;              /* 0..1 mezcla de ruido sobre cualquier onda */
    float lowpass;                /* 0 = off; Hz de corte de un filtro 1 polo */
} ae_synth_desc;
ae_synth_desc ae_synth_default(void);

typedef uint32_t ae_voice;        /* 0 = invalida */

ae_sound* ae_sound_synth(ae_context* ctx, const ae_synth_desc* desc);
ae_sound* ae_sound_load_wav(ae_context* ctx, const char* path);
ae_sound* ae_sound_from_wav_memory(ae_context* ctx, const void* data, size_t size);
ae_sound* ae_sound_from_samples(ae_context* ctx, const float* samples, int frames, int channels, int sample_rate);
void      ae_sound_destroy(ae_context* ctx, ae_sound* snd);  /* detiene sus voces */
float     ae_sound_duration(const ae_sound* snd);

ae_voice ae_play(ae_context* ctx, ae_sound* snd, float volume, float pan, float pitch, int loop);
ae_voice ae_play_3d(ae_context* ctx, ae_sound* snd, ae_vec3 position, float volume, int loop);
void ae_voice_stop(ae_context* ctx, ae_voice v);
int  ae_voice_playing(ae_context* ctx, ae_voice v);
void ae_voice_set(ae_context* ctx, ae_voice v, float volume, float pan, float pitch);
void ae_voice_set_position(ae_context* ctx, ae_voice v, ae_vec3 position);
void ae_audio_stop_all(ae_context* ctx);
void ae_audio_set_master_volume(ae_context* ctx, float volume);
/* Por defecto el oyente sigue a la camara; llamar a esto lo fija manualmente. */
void ae_audio_set_listener(ae_context* ctx, ae_vec3 position, ae_vec3 forward, ae_vec3 up);
void ae_audio_set_3d_range(ae_context* ctx, float min_distance, float max_distance);

/* Tracker de texto. Formato (una pista por linea, se repiten las pistas cortas):
 *   "bpm 140 steps 4\n"
 *   "square 0.3: C4 . E4 . G4 - - . | C5 . . ."
 *   "triangle 0.5: C2 - - - G1 - - -"
 *   "noise 0.4: x . x . x . xx"
 * Notas: C D E F G A B (+ # o b) y octava 0-8. '.' = silencio, '-' = mantener, 'x' = golpe, '|' ignorado. */
int  ae_music_play(ae_context* ctx, const char* song, int loop); /* 0 si el texto no es valido */
void ae_music_stop(ae_context* ctx);
void ae_music_set_volume(ae_context* ctx, float volume);
int  ae_music_playing(ae_context* ctx);

/* Renderiza audio offline al buffer (estereo intercalado). Solo si no hay dispositivo
 * (headless): util para tests o para exportar a WAV. */
void ae_audio_render(ae_context* ctx, float* out_stereo, int frames);
int  ae_audio_sample_rate(void);

#ifdef __cplusplus
}
#endif

#endif /* AE_H */
