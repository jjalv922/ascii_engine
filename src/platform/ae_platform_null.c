/* SPDX-License-Identifier: Apache-2.0
 * Copyright 2026 jjalv922 - ASCII Engine (https://github.com/jjalv922/ascii_engine) */
/*
 * ae_platform_null.c - Plataforma minima para sistemas no Windows (POSIX).
 * Solo modo headless: sin ventana, sin audio de dispositivo, fuente sintetica.
 * Sirve para tests/servidores y como plantilla para portar (ver docs "Roadmap").
 */
#ifndef _WIN32

#define _POSIX_C_SOURCE 199309L
#include "../ae_internal.h"
#include <time.h>
#include <pthread.h>

double ae__plat_time(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + ts.tv_nsec * 1e-9;
}

void ae__plat_sleep(double s)
{
    struct timespec ts;
    if (s <= 0) return;
    ts.tv_sec = (time_t)s;
    ts.tv_nsec = (long)((s - (double)ts.tv_sec) * 1e9);
    nanosleep(&ts, NULL);
}

void* ae__plat_window_create(ae_context* ctx, const char* title, int w, int h, int resizable)
{
    AE_UNUSED(ctx); AE_UNUSED(title); AE_UNUSED(w); AE_UNUSED(h); AE_UNUSED(resizable);
    ae__set_error("ventanas no implementadas en esta plataforma: usa headless = 1");
    return NULL;
}
void ae__plat_window_destroy(void* win) { AE_UNUSED(win); }
void ae__plat_poll(void* win, ae_context* ctx) { AE_UNUSED(win); AE_UNUSED(ctx); }
void ae__plat_present(void* win, const uint32_t* p, int w, int h) { AE_UNUSED(win); AE_UNUSED(p); AE_UNUSED(w); AE_UNUSED(h); }
void ae__plat_set_title(void* win, const char* t) { AE_UNUSED(win); AE_UNUSED(t); }
void ae__plat_set_fullscreen(void* win, int fs) { AE_UNUSED(win); AE_UNUSED(fs); }
void ae__plat_set_mouse_locked(void* win, int l) { AE_UNUSED(win); AE_UNUSED(l); }

int ae__plat_rasterize_font(const char* face, const char* file, int size_px, int weight,
                            int* cw, int* ch, uint8_t** alpha)
{
    AE_UNUSED(face); AE_UNUSED(file); AE_UNUSED(size_px); AE_UNUSED(weight);
    AE_UNUSED(cw); AE_UNUSED(ch); AE_UNUSED(alpha);
    return 0; /* el nucleo usa la fuente sintetica */
}

void* ae__plat_audio_open(int rate, ae__audio_callback cb, void* user)
{
    AE_UNUSED(rate); AE_UNUSED(cb); AE_UNUSED(user);
    return NULL;
}
void ae__plat_audio_close(void* dev) { AE_UNUSED(dev); }

void* ae__plat_mutex_create(void)
{
    pthread_mutex_t* m = (pthread_mutex_t*)malloc(sizeof(pthread_mutex_t));
    if (m) pthread_mutex_init(m, NULL);
    return m;
}
void ae__plat_mutex_destroy(void* m) { if (m) { pthread_mutex_destroy((pthread_mutex_t*)m); free(m); } }
void ae__plat_mutex_lock(void* m) { pthread_mutex_lock((pthread_mutex_t*)m); }
void ae__plat_mutex_unlock(void* m) { pthread_mutex_unlock((pthread_mutex_t*)m); }

int ae__plat_gamepad_poll(int pad, ae__pad* out) { AE_UNUSED(pad); AE_UNUSED(out); return 0; }
void ae__plat_gamepad_rumble(int pad, float l, float h) { AE_UNUSED(pad); AE_UNUSED(l); AE_UNUSED(h); }

#endif /* !_WIN32 */
