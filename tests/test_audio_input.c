/* SPDX-License-Identifier: Apache-2.0
 * Copyright 2026 jjalv922 - ASCII Engine (https://github.com/jjalv922/ascii_engine) */
/* test_audio_input.c - Mezclador, sintetizador, WAV, tracker, input y robustez. */
#include "test_framework.h"
#include "ae_internal.h"
#include <string.h>

#define FRAMES 4096
static float g_buf[FRAMES * 2];

static double energy(const float* b, int frames, int channel)
{
    double e = 0; int i;
    for (i = 0; i < frames; ++i) e += (double)b[i * 2 + channel] * b[i * 2 + channel];
    return e;
}

static int in_range(const float* b, int n)
{
    int i;
    for (i = 0; i < n; ++i) if (!(b[i] >= -1.0f && b[i] <= 1.0f)) return 0;
    return 1;
}

static void test_synth_and_mix(void)
{
    ae_context* ctx = tf_headless(320, 200, 1);
    ae_synth_desc d = ae_synth_default();
    ae_sound* s;
    ae_voice v;
    int i;
    CHECK(ctx != NULL);
    if (!ctx) return;
    d.duration = 0.05f; d.attack = 0.01f; d.decay = 0.02f; d.release = 0.02f;
    s = ae_sound_synth(ctx, &d);
    CHECK(s != NULL);
    CHECK_NEAR(ae_sound_duration(s), 0.10, 0.002);
    ae_audio_render(ctx, g_buf, FRAMES);
    CHECK(energy(g_buf, FRAMES, 0) == 0.0);                      /* silencio sin voces */
    v = ae_play(ctx, s, 1.0f, 0.0f, 1.0f, 0);
    CHECK(v != 0 && ae_voice_playing(ctx, v));
    ae_audio_render(ctx, g_buf, FRAMES);
    CHECK(energy(g_buf, FRAMES, 0) > 1.0 && energy(g_buf, FRAMES, 1) > 1.0);
    ae_audio_render(ctx, g_buf, FRAMES);                         /* 0.1 s ya pasaron */
    CHECK(!ae_voice_playing(ctx, v));
    ae_audio_render(ctx, g_buf, FRAMES);
    CHECK(energy(g_buf, FRAMES, 0) == 0.0);

    /* pan totalmente a la izquierda: canal derecho mudo */
    v = ae_play(ctx, s, 1.0f, -1.0f, 1.0f, 0);
    ae_audio_render(ctx, g_buf, FRAMES);
    CHECK(energy(g_buf, FRAMES, 0) > 1.0 && energy(g_buf, FRAMES, 1) == 0.0);

    /* saturacion: 40 voces fuertes -> el limitador mantiene [-1, 1] y roba voces sin fallar */
    d.duration = 1.0f; d.volume = 1.0f; d.wave = AE_WAVE_SQUARE;
    s = ae_sound_synth(ctx, &d);
    for (i = 0; i < 40; ++i) ae_play(ctx, s, 2.0f, 0.0f, 1.0f + i * 0.01f, 0);
    ae_audio_render(ctx, g_buf, FRAMES);
    CHECK(in_range(g_buf, FRAMES * 2));
    ae_sound_destroy(ctx, s);                                    /* destruir con voces activas */
    ae_audio_render(ctx, g_buf, FRAMES);
    CHECK(energy(g_buf, FRAMES, 0) == 0.0);

    /* ids invalidos */
    ae_voice_stop(ctx, 0);
    ae_voice_stop(ctx, 0xFFFFFFFFu);
    CHECK(!ae_voice_playing(ctx, 12345));
    ae_destroy(ctx);
}

static void test_spatial(void)
{
    ae_context* ctx = tf_headless(320, 200, 1);
    ae_synth_desc d = ae_synth_default();
    ae_sound* s;
    CHECK(ctx != NULL);
    if (!ctx) return;
    d.duration = 1.0f; d.wave = AE_WAVE_SINE;
    s = ae_sound_synth(ctx, &d);
    ae_audio_set_listener(ctx, ae_v3(0, 0, 0), ae_v3(0, 0, -1), ae_v3(0, 1, 0));
    ae_audio_set_3d_range(ctx, 1.0f, 20.0f);
    ae_play_3d(ctx, s, ae_v3(5, 0, 0), 1.0f, 0);                 /* a la derecha */
    ae_audio_render(ctx, g_buf, FRAMES);
    CHECK(energy(g_buf, FRAMES, 1) > energy(g_buf, FRAMES, 0) * 2.0);
    ae_audio_stop_all(ctx);
    ae_play_3d(ctx, s, ae_v3(0, 0, -50), 1.0f, 0);               /* fuera de rango: mudo */
    ae_audio_render(ctx, g_buf, FRAMES);
    CHECK(energy(g_buf, FRAMES, 0) == 0.0);
    ae_destroy(ctx);
}

static void put32(unsigned char* p, unsigned v) { p[0] = (unsigned char)v; p[1] = (unsigned char)(v >> 8); p[2] = (unsigned char)(v >> 16); p[3] = (unsigned char)(v >> 24); }
static void put16(unsigned char* p, unsigned v) { p[0] = (unsigned char)v; p[1] = (unsigned char)(v >> 8); }

static size_t make_wav(unsigned char* out, int fmt, int ch, int bits, int frames)
{
    int bps = bits / 8, i;
    unsigned data = (unsigned)(frames * ch * bps);
    memcpy(out, "RIFF", 4); put32(out + 4, 36 + data); memcpy(out + 8, "WAVE", 4);
    memcpy(out + 12, "fmt ", 4); put32(out + 16, 16); put16(out + 20, (unsigned)fmt); put16(out + 22, (unsigned)ch);
    put32(out + 24, 22050); put32(out + 28, 22050u * ch * bps); put16(out + 32, (unsigned)(ch * bps)); put16(out + 34, (unsigned)bits);
    memcpy(out + 36, "data", 4); put32(out + 40, data);
    for (i = 0; i < frames * ch; ++i) {
        unsigned char* p = out + 44 + i * bps;
        if (bits == 16) put16(p, (unsigned)(int16_t)(i % 2 ? -16384 : 16384));
        else if (bits == 8) p[0] = (unsigned char)(i % 2 ? 64 : 192);
        else { float f = i % 2 ? -0.5f : 0.5f; memcpy(p, &f, 4); }
    }
    return 44 + data;
}

static void test_wav(void)
{
    unsigned char buf[44 + 64 * 2 * 4];
    float* s = NULL;
    int frames, ch, rate;
    size_t n = make_wav(buf, 1, 2, 16, 32);
    CHECK(ae__wav_decode(buf, n, &s, &frames, &ch, &rate));
    CHECK(frames == 32 && ch == 2 && rate == 22050);
    if (s) { CHECK_NEAR(s[0], 0.5, 1e-4); CHECK_NEAR(s[1], -0.5, 1e-4); free(s); s = NULL; }
    n = make_wav(buf, 1, 1, 8, 16);
    CHECK(ae__wav_decode(buf, n, &s, &frames, &ch, &rate) && ch == 1);
    if (s) { CHECK_NEAR(s[0], 0.5, 1e-2); free(s); s = NULL; }
    n = make_wav(buf, 3, 1, 32, 16);
    CHECK(ae__wav_decode(buf, n, &s, &frames, &ch, &rate));
    if (s) { CHECK_NEAR(s[1], -0.5, 1e-6); free(s); s = NULL; }
    CHECK(!ae__wav_decode(buf, 20, &s, &frames, &ch, &rate));    /* truncado */
    buf[0] = 'X';
    CHECK(!ae__wav_decode(buf, n, &s, &frames, &ch, &rate));     /* cabecera invalida */
    n = make_wav(buf, 1, 6, 16, 4);
    CHECK(!ae__wav_decode(buf, n, &s, &frames, &ch, &rate));     /* 6 canales: no soportado */
}

static void test_music(void)
{
    ae_context* ctx = tf_headless(320, 200, 1);
    CHECK(ctx != NULL);
    if (!ctx) return;
    CHECK(ae_music_play(ctx, "bpm 200 steps 4\nsquare 0.5: C4 E4 G4 C5\nnoise 0.3: x . x .\n", 0));
    CHECK(ae_music_playing(ctx));
    ae_audio_render(ctx, g_buf, FRAMES);
    CHECK(energy(g_buf, FRAMES, 0) > 1.0);
    CHECK(in_range(g_buf, FRAMES * 2));
    {
        int i;
        for (i = 0; i < 20; ++i) ae_audio_render(ctx, g_buf, FRAMES); /* ~1.8 s: termina sin loop */
    }
    CHECK(!ae_music_playing(ctx));
    CHECK(!ae_music_play(ctx, "square: H9 Q", 1));               /* nota invalida */
    CHECK(!ae_music_play(ctx, "violin: C4", 1));                 /* onda invalida */
    CHECK(!ae_music_play(ctx, "bpm 120", 1));                    /* sin pistas */
    CHECK(ae_music_play(ctx, "tri: C#4 Db4 - . | A0 C8", 1));
    ae_music_stop(ctx);
    CHECK(!ae_music_playing(ctx));
    ae_destroy(ctx);
}

static void test_input(void)
{
    ae_context* ctx = tf_headless(800, 400, 0);
    int cx, cy;
    CHECK(ctx != NULL);
    if (!ctx) return;
    ae_begin_frame(ctx);
    ae_inject_key(ctx, 'W', 1);
    CHECK(ae_key_down(ctx, 'W') && ae_key_pressed(ctx, 'W') && !ae_key_released(ctx, 'W'));
    ae_end_frame(ctx);
    ae_begin_frame(ctx);
    CHECK(ae_key_down(ctx, 'W') && !ae_key_pressed(ctx, 'W'));   /* el flanco dura un frame */
    ae_inject_key(ctx, 'W', 0);
    CHECK(!ae_key_down(ctx, 'W') && ae_key_released(ctx, 'W'));
    ae_end_frame(ctx);
    ae_begin_frame(ctx);
    ae_inject_key(ctx, AE_KEY_SPACE, 1);                         /* pulsacion mas corta que un frame */
    ae_inject_key(ctx, AE_KEY_SPACE, 0);
    CHECK(ae_key_pressed(ctx, AE_KEY_SPACE) && ae_key_released(ctx, AE_KEY_SPACE) && !ae_key_down(ctx, AE_KEY_SPACE));
    CHECK(!ae_key_down(ctx, -1) && !ae_key_down(ctx, 999));     /* claves invalidas */
    ae_inject_mouse_move(ctx, 400, 200);
    ae_mouse_cell(ctx, &cx, &cy);
    CHECK(cx == (int)(400.0f * ae_cols(ctx) / 800) && cy == (int)(200.0f * ae_rows(ctx) / 400));
    ae_inject_mouse_button(ctx, AE_MOUSE_LEFT, 1);
    CHECK(ae_mouse_pressed(ctx, AE_MOUSE_LEFT) && ae_mouse_down(ctx, AE_MOUSE_LEFT));
    {
        int i;
        for (i = 0; i < 200; ++i) ae_inject_char(ctx, 'a');      /* desbordamiento controlado */
        CHECK(strlen(ae_text_input(ctx)) == 63);
    }
    ae__input_release_all(&ctx->input);
    CHECK(!ae_mouse_down(ctx, AE_MOUSE_LEFT) && ae_mouse_released(ctx, AE_MOUSE_LEFT));
    ae_end_frame(ctx);
    ae_begin_frame(ctx);
    CHECK(ae_text_input(ctx)[0] == 0);
    CHECK(!ae_gamepad_connected(ctx, 7) && ae_gamepad_axis(ctx, 0, 99) == 0.0f);
    ae_end_frame(ctx);
    ae_destroy(ctx);
}

/* ------------------------------------------------------------------ robustez (fuzz ligero) */
static unsigned g_seed = 0xC0FFEEu;
static unsigned rnd(void) { g_seed = g_seed * 1664525u + 1013904223u; return g_seed >> 8; }

static void test_fuzz_parsers(void)
{
    static const char alphabet[] = "vtnf /0123456789-.#\n\r:x|ABCDEFG#b.sqrtiangle";
    char text[512];
    unsigned char bin[256];
    int it, i;
    ae_context* ctx = tf_headless(320, 200, 1);
    CHECK(ctx != NULL);
    if (!ctx) return;
    for (it = 0; it < 3000; ++it) {
        int len = (int)(rnd() % (sizeof(text) - 1));
        ae_mesh* m;
        float* s = NULL; int fr, ch, rate;
        for (i = 0; i < len; ++i) text[i] = alphabet[rnd() % (sizeof(alphabet) - 1)];
        text[len] = 0;
        m = ae_mesh_parse_obj(text);
        if (m) {
            const uint32_t* id = ae_mesh_indices(m);
            int k;
            for (k = 0; k < ae_mesh_index_count(m); ++k)
                if (id[k] >= (uint32_t)ae_mesh_vertex_count(m)) { CHECK(!"OBJ fuzz: indice invalido"); break; }
            ae_mesh_destroy(m);
        }
        ae_music_play(ctx, text, 0);
        len = (int)(rnd() % sizeof(bin));
        for (i = 0; i < len; ++i) bin[i] = (unsigned char)rnd();
        if (len > 12) { memcpy(bin, "RIFF", 4); memcpy(bin + 8, "WAVE", 4); }
        if (ae__wav_decode(bin, (size_t)len, &s, &fr, &ch, &rate)) free(s);
    }
    ae_audio_render(ctx, g_buf, 256);
    CHECK(in_range(g_buf, 512));
    ae_destroy(ctx);
}

static void test_null_safety(void)
{
    ae_mesh_destroy(NULL);
    ae_texture_destroy(NULL);
    ae_destroy(NULL);
    CHECK(ae_mesh_create(NULL, 0, NULL, 0) == NULL);
    CHECK(ae_mesh_vertex_count(NULL) == 0);
    CHECK(ae_texture_create(0, 5, NULL) == NULL);
    CHECK(ae_sound_synth(NULL, NULL) == NULL);
    {
        ae_context* ctx = tf_headless(200, 100, 0);              /* audio desactivado */
        ae_synth_desc d = ae_synth_default();
        CHECK(ctx != NULL);
        if (ctx) {
            CHECK(ae_sound_synth(ctx, &d) == NULL);
            CHECK(ae_play(ctx, NULL, 1, 0, 1, 0) == 0);
            CHECK(!ae_music_play(ctx, "sq: C4", 1));
            ae_draw_mesh(ctx, NULL, ae_mat4_identity(), NULL);
            ae_destroy(ctx);
        }
    }
}

static void test_many_frames(void)
{
    /* 300 frames con redimensiones y cambios de ajustes: sin fugas ni cuelgues (ver ASan) */
    ae_context* ctx = tf_headless(400, 240, 1);
    ae_mesh* s = ae_mesh_sphere(1.0f, 16, 8);
    ae_material m = ae_default_material();
    int f;
    CHECK(ctx && s);
    if (!ctx || !s) return;
    for (f = 0; f < 300; ++f) {
        if (f % 37 == 0) ae_resize_headless(ctx, 200 + (f * 13) % 700, 120 + (f * 7) % 400);
        if (f % 50 == 0) ae_set_subsamples(ctx, 1 + f % 5, 2 + f % 7);
        if (f % 90 == 0) ae_set_font(ctx, NULL, 10 + f % 20, 0);
        ae_begin_frame(ctx);
        ae_draw_mesh(ctx, s, ae_mat4_rotate_y(f * 0.05f), &m);
        ae_draw_line3d(ctx, ae_v3(-3, -1, 0), ae_v3(3, 1, 0), ae_rgb(1, 1, 1));
        ae_draw_text3d(ctx, ae_v3(0, 1.5f, 0), "hola", ae_rgb(1, 1, 1));
        ae_printf(ctx, 0, 0, ae_rgb(1, 1, 1), "frame %d", f);
        ae_end_frame(ctx);
    }
    CHECK(ae_running(ctx));
    ae_mesh_destroy(s);
    ae_destroy(ctx);
}

void run_audio_tests(void)
{
    RUN(test_synth_and_mix);
    RUN(test_spatial);
    RUN(test_wav);
    RUN(test_music);
}

void run_input_tests(void)
{
    RUN(test_input);
}

void run_robustness_tests(void)
{
    RUN(test_fuzz_parsers);
    RUN(test_null_safety);
    RUN(test_many_frames);
}
