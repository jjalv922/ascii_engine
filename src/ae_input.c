/* SPDX-License-Identifier: Apache-2.0
 * Copyright 2026 jjalv922 - ASCII Engine (https://github.com/jjalv922/ascii_engine) */
/*
 * ae_input.c - Estado de teclado, raton y mandos. La plataforma (o ae_inject_*) escribe
 * eventos; aqui se exponen como estados (down) y flancos (pressed/released) por frame.
 * Los flancos se registran por evento, asi una pulsacion mas corta que un frame no se pierde.
 */
#include "ae_internal.h"
#include <math.h>

void ae__input_begin_frame(ae__input* in)
{
    memset(in->pressed, 0, sizeof(in->pressed));
    memset(in->released, 0, sizeof(in->released));
    memset(in->mpressed, 0, sizeof(in->mpressed));
    memset(in->mreleased, 0, sizeof(in->mreleased));
    in->mdx = in->mdy = 0.0f;
    in->wheel = 0.0f;
    in->text_len = 0;
    in->text[0] = 0;
}

void ae__input_release_all(ae__input* in)
{
    int i;
    for (i = 0; i < AE_KEY_COUNT; ++i)
        if (in->down[i]) { in->down[i] = 0; in->released[i] = 1; }
    for (i = 0; i < AE_MOUSE_BUTTON_COUNT; ++i)
        if (in->mdown[i]) { in->mdown[i] = 0; in->mreleased[i] = 1; }
}

/* ---------------------------------------------------------------- teclado */
static int key_ok(int k) { return k >= 0 && k < AE_KEY_COUNT; }

int ae_key_down(ae_context* ctx, int key) { return key_ok(key) && ctx->input.down[key]; }
int ae_key_pressed(ae_context* ctx, int key) { return key_ok(key) && ctx->input.pressed[key]; }
int ae_key_released(ae_context* ctx, int key) { return key_ok(key) && ctx->input.released[key]; }
const char* ae_text_input(ae_context* ctx) { return ctx->input.text; }

void ae_inject_key(ae_context* ctx, int key, int down)
{
    ae__input* in = &ctx->input;
    if (!key_ok(key)) return;
    if (down) {
        if (!in->down[key]) in->pressed[key] = 1;
        in->down[key] = 1;
    } else {
        if (in->down[key]) in->released[key] = 1;
        in->down[key] = 0;
    }
}

void ae_inject_char(ae_context* ctx, char c)
{
    ae__input* in = &ctx->input;
    if (in->text_len < (int)sizeof(in->text) - 1) {
        in->text[in->text_len++] = c;
        in->text[in->text_len] = 0;
    }
}

/* ---------------------------------------------------------------- raton */
static int btn_ok(int b) { return b >= 0 && b < AE_MOUSE_BUTTON_COUNT; }

void ae_mouse_position(ae_context* ctx, float* x, float* y)
{
    if (x) *x = ctx->input.mx;
    if (y) *y = ctx->input.my;
}

void ae_mouse_cell(ae_context* ctx, int* cx, int* cy)
{
    int x = (int)(ctx->input.mx * ctx->cols / (ctx->win_w > 0 ? ctx->win_w : 1));
    int y = (int)(ctx->input.my * ctx->rows / (ctx->win_h > 0 ? ctx->win_h : 1));
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x >= ctx->cols) x = ctx->cols - 1;
    if (y >= ctx->rows) y = ctx->rows - 1;
    if (cx) *cx = x;
    if (cy) *cy = y;
}

void ae_mouse_delta(ae_context* ctx, float* dx, float* dy)
{
    if (dx) *dx = ctx->input.mdx;
    if (dy) *dy = ctx->input.mdy;
}
float ae_mouse_wheel(ae_context* ctx) { return ctx->input.wheel; }
int ae_mouse_down(ae_context* ctx, int b) { return btn_ok(b) && ctx->input.mdown[b]; }
int ae_mouse_pressed(ae_context* ctx, int b) { return btn_ok(b) && ctx->input.mpressed[b]; }
int ae_mouse_released(ae_context* ctx, int b) { return btn_ok(b) && ctx->input.mreleased[b]; }

void ae_set_mouse_locked(ae_context* ctx, int locked)
{
    ctx->input.mouse_locked = locked ? 1 : 0;
    if (ctx->plat) ae__plat_set_mouse_locked(ctx->plat, ctx->input.mouse_locked);
}

void ae_inject_mouse_move(ae_context* ctx, float x, float y)
{
    ctx->input.mdx += x - ctx->input.mx;
    ctx->input.mdy += y - ctx->input.my;
    ctx->input.mx = x; ctx->input.my = y;
}

void ae_inject_mouse_button(ae_context* ctx, int b, int down)
{
    ae__input* in = &ctx->input;
    if (!btn_ok(b)) return;
    if (down) { if (!in->mdown[b]) in->mpressed[b] = 1; in->mdown[b] = 1; }
    else { if (in->mdown[b]) in->mreleased[b] = 1; in->mdown[b] = 0; }
}

/* ---------------------------------------------------------------- mandos */
static const ae__pad* pad_get(ae_context* ctx, int pad)
{
    if (pad < 0 || pad >= AE_MAX_PADS) return NULL;
    return &ctx->input.pads[pad];
}

int ae_gamepad_connected(ae_context* ctx, int pad)
{
    const ae__pad* p = pad_get(ctx, pad);
    return p && p->connected;
}

int ae_gamepad_down(ae_context* ctx, int pad, int button)
{
    const ae__pad* p = pad_get(ctx, pad);
    if (!p || button < 0 || button >= AE_PAD_BUTTON_COUNT) return 0;
    return (p->buttons >> button) & 1;
}

int ae_gamepad_pressed(ae_context* ctx, int pad, int button)
{
    const ae__pad* p = pad_get(ctx, pad);
    if (!p || button < 0 || button >= AE_PAD_BUTTON_COUNT) return 0;
    return ((p->buttons >> button) & 1) && !((p->prev_buttons >> button) & 1);
}

float ae_gamepad_axis(ae_context* ctx, int pad, int axis)
{
    const ae__pad* p = pad_get(ctx, pad);
    if (!p || axis < 0 || axis >= AE_PAD_AXIS_COUNT) return 0.0f;
    return p->axis[axis];
}

void ae_gamepad_rumble(ae_context* ctx, int pad, float low, float high)
{
    AE_UNUSED(ctx);
    ae__plat_gamepad_rumble(pad, ae_clampf(low, 0, 1), ae_clampf(high, 0, 1));
}
