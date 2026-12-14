/* SPDX-License-Identifier: Apache-2.0
 * Copyright 2026 jjalv922 - ASCII Engine (https://github.com/jjalv922/ascii_engine) */
/*
 * ae_audio.c - Mezclador software (44.1 kHz, estereo, float), sintetizador estilo sfxr,
 * decodificador WAV, audio posicional 3D y tracker de musica por texto.
 * El dispositivo (hilo de plataforma) llama a ae__audio_mix; todo el estado compartido
 * se protege con un mutex.
 */
#include "ae_internal.h"
#include <math.h>
#include <ctype.h>

#define AE_RATE 44100
#define MAX_VOICES 32
#define MUS_TRACKS 8
#define MUS_STEPS 512
#define STEP_REST (-1)
#define STEP_HOLD (-2)
#define STEP_HIT (-3)

struct ae_sound {
    float* data;      /* intercalado */
    int frames, channels, rate;
    ae_sound* next;
};

typedef struct {
    ae_sound* snd;
    double pos;
    float vol, pan, pitch;
    float gl, gr;     /* ganancias actuales (rampa anti-click) */
    int loop, active, spatial;
    uint32_t gen;
    ae_vec3 p;
} voice;

typedef struct {
    ae_waveform wave;
    float vol;
    int nsteps;
    int16_t steps[MUS_STEPS];
    /* estado */
    float phase, freq, env, held;
    int stage;        /* 0 off, 1 attack, 2 decay/sustain, 3 release */
    uint32_t rng;
    float noise_val;
} mtrack;

typedef struct {
    mtrack tr[MUS_TRACKS];
    int ntracks, total_steps, step, playing, loop;
    double samples_per_step, acc;
    float vol;
} music;

struct ae__audio {
    void* dev;
    void* mtx;
    voice v[MAX_VOICES];
    ae_sound* sounds;
    music mus;
    float master;
    ae_vec3 lpos, lfwd, lup, lright;
    float min_d, max_d;
    uint32_t gen;
};

int ae_audio_sample_rate(void) { return AE_RATE; }

static void lock(ae__audio* a) { if (a->mtx) ae__plat_mutex_lock(a->mtx); }
static void unlock(ae__audio* a) { if (a->mtx) ae__plat_mutex_unlock(a->mtx); }

static void device_cb(void* user, float* out, int frames) { ae__audio_mix((ae__audio*)user, out, frames); }

ae__audio* ae__audio_create(int open_device)
{
    ae__audio* a = (ae__audio*)calloc(1, sizeof(ae__audio));
    if (!a) return NULL;
    a->mtx = ae__plat_mutex_create();
    a->master = 1.0f;
    a->lfwd = ae_v3(0, 0, -1); a->lup = ae_v3(0, 1, 0); a->lright = ae_v3(1, 0, 0);
    a->min_d = 2.0f; a->max_d = 60.0f;
    a->mus.vol = 1.0f;
    if (open_device) a->dev = ae__plat_audio_open(AE_RATE, device_cb, a);
    return a;
}

void ae__audio_destroy(ae__audio* a)
{
    ae_sound* s;
    if (!a) return;
    if (a->dev) ae__plat_audio_close(a->dev);
    s = a->sounds;
    while (s) { ae_sound* n = s->next; free(s->data); free(s); s = n; }
    if (a->mtx) ae__plat_mutex_destroy(a->mtx);
    free(a);
}

void ae__audio_update_listener(ae__audio* a, ae_vec3 pos, ae_vec3 fwd, ae_vec3 up, int from_camera)
{
    AE_UNUSED(from_camera);
    lock(a);
    a->lpos = pos;
    a->lfwd = ae_v3_normalize(fwd);
    a->lup = ae_v3_normalize(up);
    a->lright = ae_v3_normalize(ae_v3_cross(a->lfwd, a->lup));
    unlock(a);
}

/* ---------------------------------------------------------------- osciladores */

static float rand01(uint32_t* s)
{
    *s = *s * 1664525u + 1013904223u;
    return (float)((*s >> 8) & 0xFFFFFF) / 16777215.0f;
}

static float osc(ae_waveform w, float phase, float duty, uint32_t* rng, float* noise_val, int wrapped)
{
    switch (w) {
    case AE_WAVE_SQUARE: return phase < duty ? 1.0f : -1.0f;
    case AE_WAVE_SAW: return 2.0f * phase - 1.0f;
    case AE_WAVE_TRIANGLE: return 1.0f - 4.0f * fabsf(phase - 0.5f);
    case AE_WAVE_NOISE:
        if (wrapped) *noise_val = rand01(rng) * 2.0f - 1.0f;
        return *noise_val;
    case AE_WAVE_SINE:
    default: return sinf(2.0f * AE_PI * phase);
    }
}

/* ---------------------------------------------------------------- sonidos */

static ae_sound* register_sound(ae_context* ctx, float* data, int frames, int channels, int rate)
{
    ae_sound* s;
    if (!ctx || !ctx->audio || !data) { free(data); return NULL; }
    s = (ae_sound*)calloc(1, sizeof(ae_sound));
    if (!s) { free(data); return NULL; }
    s->data = data; s->frames = frames; s->channels = channels; s->rate = rate;
    lock(ctx->audio);
    s->next = ctx->audio->sounds;
    ctx->audio->sounds = s;
    unlock(ctx->audio);
    return s;
}

ae_synth_desc ae_synth_default(void)
{
    ae_synth_desc d;
    memset(&d, 0, sizeof(d));
    d.wave = AE_WAVE_SQUARE;
    d.freq_start = 440.0f; d.freq_end = 440.0f;
    d.duration = 0.1f;
    d.attack = 0.005f; d.decay = 0.05f; d.sustain = 0.7f; d.release = 0.1f;
    d.volume = 0.5f;
    d.duty = 0.5f;
    return d;
}

ae_sound* ae_sound_synth(ae_context* ctx, const ae_synth_desc* d)
{
    static const ae_synth_desc zero_desc = {AE_WAVE_SINE, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    const ae_synth_desc* dd = (ctx && ctx->audio && d) ? d : &zero_desc;
    float A = ae_maxf(dd->attack, 0.0f), D = ae_maxf(dd->decay, 0.0f), S = ae_clampf(dd->sustain, 0.0f, 1.0f);
    float R = ae_maxf(dd->release, 0.0f), dur = ae_maxf(dd->duration, 0.0f);
    float total = A + D + dur + R;
    int frames = (int)(total * AE_RATE) + 1, i;
    float* data;
    float phase = 0.0f, lp = 0.0f, noise_val = 0.0f;
    float fs = dd->freq_start > 1.0f ? dd->freq_start : 1.0f;
    float fe = dd->freq_end > 1.0f ? dd->freq_end : fs;
    float lpa = dd->lowpass > 0.0f ? 1.0f - expf(-2.0f * AE_PI * dd->lowpass / AE_RATE) : 1.0f;
    float duty = dd->duty > 0.0f ? ae_clampf(dd->duty, 0.05f, 0.95f) : 0.5f;
    uint32_t rng = 0x12345u;
    if (dd != d) return NULL;
    if (frames > AE_RATE * 30) frames = AE_RATE * 30;
    data = (float*)malloc(sizeof(float) * (size_t)frames);
    if (!data) return NULL;
    for (i = 0; i < frames; ++i) {
        float t = (float)i / AE_RATE, env, f, x;
        int wrapped = 0;
        if (t < A) env = A > 0 ? t / A : 1.0f;
        else if (t < A + D) env = 1.0f - (1.0f - S) * (D > 0 ? (t - A) / D : 1.0f);
        else if (t < A + D + dur) env = S;
        else env = R > 0 ? S * (1.0f - (t - A - D - dur) / R) : 0.0f;
        if (env < 0.0f) env = 0.0f;
        f = fs * powf(fe / fs, total > 0 ? t / total : 0.0f);
        if (d->vibrato_depth != 0.0f)
            f *= powf(2.0f, d->vibrato_depth * sinf(2.0f * AE_PI * d->vibrato_rate * t) / 12.0f);
        phase += f / AE_RATE;
        if (phase >= 1.0f) { phase -= floorf(phase); wrapped = 1; }
        if (i == 0) wrapped = 1;
        x = osc(d->wave, phase, duty, &rng, &noise_val, wrapped);
        if (d->noise_mix > 0.0f) x = ae_lerpf(x, rand01(&rng) * 2.0f - 1.0f, ae_clampf(d->noise_mix, 0, 1));
        lp += lpa * (x - lp);
        data[i] = lp * env * d->volume;
    }
    return register_sound(ctx, data, frames, 1, AE_RATE);
}

ae_sound* ae_sound_from_samples(ae_context* ctx, const float* samples, int frames, int channels, int rate)
{
    float* data;
    if (!samples || frames <= 0 || channels < 1 || channels > 2 || rate <= 0) return NULL;
    data = (float*)malloc(sizeof(float) * (size_t)frames * channels);
    if (!data) return NULL;
    memcpy(data, samples, sizeof(float) * (size_t)frames * channels);
    return register_sound(ctx, data, frames, channels, rate);
}

static uint32_t le32(const uint8_t* p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }
static uint16_t le16(const uint8_t* p) { return (uint16_t)(p[0] | (p[1] << 8)); }

int ae__wav_decode(const void* data, size_t size, float** out, int* frames, int* channels, int* rate)
{
    const uint8_t* p = (const uint8_t*)data;
    size_t off = 12;
    int fmt = 0, ch = 0, bits = 0, sr = 0, have_fmt = 0;
    if (!data || size < 12 || memcmp(p, "RIFF", 4) != 0 || memcmp(p + 8, "WAVE", 4) != 0) return 0;
    while (off + 8 <= size) {
        uint32_t csize = le32(p + off + 4);
        const uint8_t* c = p + off + 8;
        if (off + 8 + csize > size) csize = (uint32_t)(size - off - 8);
        if (memcmp(p + off, "fmt ", 4) == 0 && csize >= 16) {
            fmt = le16(c); ch = le16(c + 2); sr = (int)le32(c + 4); bits = le16(c + 14);
            if (fmt == 0xFFFE && csize >= 26) fmt = le16(c + 24); /* WAVE_FORMAT_EXTENSIBLE */
            have_fmt = 1;
        } else if (memcmp(p + off, "data", 4) == 0 && have_fmt) {
            int bps = bits / 8, n, i;
            float* d;
            if (ch < 1 || ch > 2 || sr <= 0 || bps <= 0) return 0;
            if (!((fmt == 1 && (bits == 8 || bits == 16 || bits == 24 || bits == 32)) || (fmt == 3 && bits == 32))) return 0;
            n = (int)(csize / (uint32_t)(bps * ch));
            d = (float*)malloc(sizeof(float) * (size_t)(n > 0 ? n : 1) * ch);
            if (!d) return 0;
            for (i = 0; i < n * ch; ++i) {
                const uint8_t* s = c + (size_t)i * bps;
                float v;
                if (fmt == 3) { float f; memcpy(&f, s, 4); v = f; }
                else if (bits == 8) v = (s[0] - 128) / 128.0f;
                else if (bits == 16) v = (int16_t)le16(s) / 32768.0f;
                else if (bits == 24) v = (float)((int32_t)(((uint32_t)s[0] << 8) | ((uint32_t)s[1] << 16) | ((uint32_t)s[2] << 24)) >> 8) / 8388608.0f;
                else v = (float)((int32_t)le32(s) / 2147483648.0);
                d[i] = v;
            }
            *out = d; *frames = n; *channels = ch; *rate = sr;
            return 1;
        }
        off += 8 + csize + (csize & 1);
    }
    return 0;
}

ae_sound* ae_sound_from_wav_memory(ae_context* ctx, const void* data, size_t size)
{
    float* s; int frames, ch, rate;
    if (!ae__wav_decode(data, size, &s, &frames, &ch, &rate)) { ae__set_error("WAV invalido"); return NULL; }
    return register_sound(ctx, s, frames, ch, rate);
}

ae_sound* ae_sound_load_wav(ae_context* ctx, const char* path)
{
    FILE* f = fopen(path, "rb");
    long size;
    void* buf;
    ae_sound* s;
    if (!f) { ae__set_error("no se pudo abrir '%s'", path); return NULL; }
    fseek(f, 0, SEEK_END); size = ftell(f); fseek(f, 0, SEEK_SET);
    if (size <= 0) { fclose(f); return NULL; }
    buf = malloc((size_t)size);
    if (!buf) { fclose(f); return NULL; }
    size = (long)fread(buf, 1, (size_t)size, f);
    fclose(f);
    s = ae_sound_from_wav_memory(ctx, buf, (size_t)size);
    free(buf);
    return s;
}

void ae_sound_destroy(ae_context* ctx, ae_sound* snd)
{
    ae__audio* a;
    ae_sound** pp;
    int i;
    if (!ctx || !ctx->audio || !snd) return;
    a = ctx->audio;
    lock(a);
    for (i = 0; i < MAX_VOICES; ++i) if (a->v[i].snd == snd) { a->v[i].active = 0; a->v[i].snd = NULL; }
    for (pp = &a->sounds; *pp; pp = &(*pp)->next)
        if (*pp == snd) { *pp = snd->next; break; }
    unlock(a);
    free(snd->data);
    free(snd);
}

float ae_sound_duration(const ae_sound* s) { return s ? (float)s->frames / (float)s->rate : 0.0f; }

/* ---------------------------------------------------------------- voces */

static voice* find_voice(ae__audio* a, ae_voice id)
{
    int slot = (int)(id & 0xFF) - 1;
    if (slot < 0 || slot >= MAX_VOICES) return NULL;
    if (!a->v[slot].active || a->v[slot].gen != (id >> 8)) return NULL;
    return &a->v[slot];
}

static ae_voice start_voice(ae_context* ctx, ae_sound* snd, float vol, float pan, float pitch, int loop, int spatial, ae_vec3 p)
{
    ae__audio* a;
    int i, slot = -1;
    uint32_t oldest = 0xFFFFFFFFu;
    ae_voice id;
    if (!ctx || !ctx->audio || !snd || snd->frames <= 0) return 0;
    a = ctx->audio;
    lock(a);
    for (i = 0; i < MAX_VOICES; ++i) if (!a->v[i].active) { slot = i; break; }
    if (slot < 0) /* robar la voz mas antigua que no este en bucle */
        for (i = 0; i < MAX_VOICES; ++i)
            if (!a->v[i].loop && a->v[i].gen < oldest) { oldest = a->v[i].gen; slot = i; }
    if (slot < 0) { unlock(a); return 0; }
    a->gen = (a->gen + 1) & 0xFFFFFF;
    if (a->gen == 0) a->gen = 1;
    a->v[slot].snd = snd;
    a->v[slot].pos = 0.0;
    a->v[slot].vol = ae__finite(vol) && vol > 0.0f ? vol : 0.0f; /* negativo o NaN = silencio */
    a->v[slot].pan = ae__finite(pan) ? ae_clampf(pan, -1, 1) : 0.0f;
    a->v[slot].pitch = ae__finite(pitch) && pitch > 0.01f ? pitch : 0.01f;
    a->v[slot].loop = loop; a->v[slot].spatial = spatial; a->v[slot].p = p;
    a->v[slot].gl = -1.0f; a->v[slot].gr = -1.0f; /* sin rampa en el primer bloque */
    a->v[slot].gen = a->gen;
    a->v[slot].active = 1;
    id = (a->gen << 8) | (uint32_t)(slot + 1);
    unlock(a);
    return id;
}

ae_voice ae_play(ae_context* ctx, ae_sound* snd, float volume, float pan, float pitch, int loop)
{
    return start_voice(ctx, snd, volume, pan, pitch, loop, 0, ae_v3(0, 0, 0));
}

ae_voice ae_play_3d(ae_context* ctx, ae_sound* snd, ae_vec3 position, float volume, int loop)
{
    return start_voice(ctx, snd, volume, 0.0f, 1.0f, loop, 1, position);
}

void ae_voice_stop(ae_context* ctx, ae_voice id)
{
    voice* v;
    if (!ctx || !ctx->audio) return;
    lock(ctx->audio);
    v = find_voice(ctx->audio, id);
    if (v) v->active = 0;
    unlock(ctx->audio);
}

int ae_voice_playing(ae_context* ctx, ae_voice id)
{
    int r;
    if (!ctx || !ctx->audio) return 0;
    lock(ctx->audio);
    r = find_voice(ctx->audio, id) != NULL;
    unlock(ctx->audio);
    return r;
}

void ae_voice_set(ae_context* ctx, ae_voice id, float volume, float pan, float pitch)
{
    voice* v;
    if (!ctx || !ctx->audio) return;
    lock(ctx->audio);
    v = find_voice(ctx->audio, id);
    if (v) {
        v->vol = ae__finite(volume) && volume > 0.0f ? volume : 0.0f;
        v->pan = ae__finite(pan) ? ae_clampf(pan, -1, 1) : 0.0f;
        v->pitch = ae__finite(pitch) && pitch > 0.01f ? pitch : 0.01f;
    }
    unlock(ctx->audio);
}

void ae_voice_set_position(ae_context* ctx, ae_voice id, ae_vec3 p)
{
    voice* v;
    if (!ctx || !ctx->audio) return;
    lock(ctx->audio);
    v = find_voice(ctx->audio, id);
    if (v) v->p = p;
    unlock(ctx->audio);
}

void ae_audio_stop_all(ae_context* ctx)
{
    int i;
    if (!ctx || !ctx->audio) return;
    lock(ctx->audio);
    for (i = 0; i < MAX_VOICES; ++i) ctx->audio->v[i].active = 0;
    unlock(ctx->audio);
}

void ae_audio_set_master_volume(ae_context* ctx, float v)
{
    if (!ctx || !ctx->audio) return;
    lock(ctx->audio);
    ctx->audio->master = ae_clampf(v, 0.0f, 4.0f);
    unlock(ctx->audio);
}

void ae_audio_set_listener(ae_context* ctx, ae_vec3 pos, ae_vec3 fwd, ae_vec3 up)
{
    if (!ctx || !ctx->audio) return;
    ctx->listener_manual = 1;
    ae__audio_update_listener(ctx->audio, pos, fwd, up, 0);
}

void ae_audio_set_3d_range(ae_context* ctx, float mn, float mx)
{
    if (!ctx || !ctx->audio) return;
    lock(ctx->audio);
    ctx->audio->min_d = ae_maxf(mn, 0.01f);
    ctx->audio->max_d = ae_maxf(mx, ctx->audio->min_d + 0.01f);
    unlock(ctx->audio);
}

/* ---------------------------------------------------------------- musica */

static int parse_note(const char* t, int* midi)
{
    static const int base[7] = {9, 11, 0, 2, 4, 5, 7}; /* A B C D E F G */
    int c = toupper((unsigned char)t[0]), semi, k = 1;
    if (c < 'A' || c > 'G') return 0;
    semi = base[c - 'A'];
    if (t[k] == '#') { semi++; k++; }
    else if (t[k] == 'b') { semi--; k++; }
    if (t[k] < '0' || t[k] > '8') return 0;
    *midi = 12 * (t[k] - '0' + 1) + semi;
    return t[k + 1] == 0;
}

static int parse_wave(const char* w, ae_waveform* out)
{
    if (!strcmp(w, "sine")) *out = AE_WAVE_SINE;
    else if (!strcmp(w, "square") || !strcmp(w, "sq")) *out = AE_WAVE_SQUARE;
    else if (!strcmp(w, "saw")) *out = AE_WAVE_SAW;
    else if (!strcmp(w, "triangle") || !strcmp(w, "tri")) *out = AE_WAVE_TRIANGLE;
    else if (!strcmp(w, "noise")) *out = AE_WAVE_NOISE;
    else return 0;
    return 1;
}

int ae_music_play(ae_context* ctx, const char* song, int loop)
{
    music m;
    float bpm = 120.0f;
    int spb = 4;
    const char* s = song;
    if (!ctx || !ctx->audio || !song) return 0;
    memset(&m, 0, sizeof(m));
    while (*s) {
        char line[4096], *colon, *tok, *ctxp = NULL;
        const char* eol = s;
        size_t len;
        while (*eol && *eol != '\n') ++eol;
        len = (size_t)(eol - s);
        if (len >= sizeof(line)) len = sizeof(line) - 1;
        memcpy(line, s, len); line[len] = 0;
        s = *eol ? eol + 1 : eol;
        colon = strchr(line, ':');
        if (!colon) {
            /* cabecera: bpm N steps N */
            char* p = line;
            while (*p) {
                while (*p && isspace((unsigned char)*p)) ++p;
                if (!strncmp(p, "bpm", 3)) bpm = (float)atof(p + 3);
                else if (!strncmp(p, "steps", 5)) spb = atoi(p + 5);
                while (*p && !isspace((unsigned char)*p)) ++p;
                while (*p && isspace((unsigned char)*p)) ++p;
                while (*p && !isspace((unsigned char)*p)) ++p; /* saltar el valor */
            }
            continue;
        }
        if (m.ntracks >= MUS_TRACKS) return 0;
        {
            mtrack* t = &m.tr[m.ntracks];
            char head[64];
            char wname[32] = {0};
            float vol = 0.5f;
            size_t hl = (size_t)(colon - line);
            if (hl >= sizeof(head)) return 0;
            memcpy(head, line, hl); head[hl] = 0;
            if (sscanf(head, "%31s %f", wname, &vol) < 1 || !parse_wave(wname, &t->wave)) return 0;
            t->vol = vol;
            t->rng = 0x9E3779B9u + (uint32_t)m.ntracks;
            for (tok = colon + 1; ; tok = NULL) {
                char* w = tok ? tok : ctxp;
                int midi;
                char* end;
                if (!w) break;
                while (*w && isspace((unsigned char)*w)) ++w;
                if (!*w) break;
                end = w;
                while (*end && !isspace((unsigned char)*end)) ++end;
                ctxp = *end ? end + 1 : NULL;
                *end = 0;
                if (t->nsteps >= MUS_STEPS) break;
                if (!strcmp(w, "|")) continue;
                if (!strcmp(w, ".")) t->steps[t->nsteps++] = STEP_REST;
                else if (!strcmp(w, "-")) t->steps[t->nsteps++] = STEP_HOLD;
                else if (!strcmp(w, "x") || !strcmp(w, "X")) t->steps[t->nsteps++] = STEP_HIT;
                else if (parse_note(w, &midi)) t->steps[t->nsteps++] = (int16_t)midi;
                else return 0;
            }
            if (t->nsteps > 0) {
                if (t->nsteps > m.total_steps) m.total_steps = t->nsteps;
                m.ntracks++;
            }
        }
    }
    if (m.ntracks == 0 || bpm <= 0.0f || spb <= 0) return 0;
    m.samples_per_step = AE_RATE * 60.0 / (bpm * spb);
    m.loop = loop;
    m.playing = 1;
    m.step = -1;
    m.acc = m.samples_per_step; /* dispara el paso 0 inmediatamente */
    lock(ctx->audio);
    m.vol = ctx->audio->mus.vol;
    ctx->audio->mus = m;
    unlock(ctx->audio);
    return 1;
}

void ae_music_stop(ae_context* ctx)
{
    if (!ctx || !ctx->audio) return;
    lock(ctx->audio);
    ctx->audio->mus.playing = 0;
    unlock(ctx->audio);
}

void ae_music_set_volume(ae_context* ctx, float v)
{
    if (!ctx || !ctx->audio) return;
    lock(ctx->audio);
    ctx->audio->mus.vol = ae_clampf(v, 0.0f, 2.0f);
    unlock(ctx->audio);
}

int ae_music_playing(ae_context* ctx)
{
    int r;
    if (!ctx || !ctx->audio) return 0;
    lock(ctx->audio);
    r = ctx->audio->mus.playing;
    unlock(ctx->audio);
    return r;
}

static void music_step(music* m)
{
    int i;
    m->step++;
    if (m->step >= m->total_steps) {
        if (!m->loop) { m->playing = 0; return; }
        m->step = 0;
    }
    for (i = 0; i < m->ntracks; ++i) {
        mtrack* t = &m->tr[i];
        int s = t->steps[m->step % t->nsteps];
        if (s >= 0) {
            t->freq = 440.0f * powf(2.0f, (s - 69) / 12.0f);
            if (t->wave == AE_WAVE_NOISE) t->freq *= 16.0f;
            t->stage = 1;
        } else if (s == STEP_HIT) {
            t->freq = t->wave == AE_WAVE_NOISE ? 9000.0f : (t->freq > 0 ? t->freq : 220.0f);
            t->stage = 1;
        } else if (s == STEP_REST) {
            if (t->stage) t->stage = 3;
        }
    }
}

static void music_mix(music* m, float* out, int frames)
{
    int f, i;
    if (!m->playing) return;
    for (f = 0; f < frames; ++f) {
        float sum = 0.0f;
        m->acc += 1.0;
        if (m->acc >= m->samples_per_step) {
            m->acc -= m->samples_per_step;
            music_step(m);
            if (!m->playing) return;
        }
        for (i = 0; i < m->ntracks; ++i) {
            mtrack* t = &m->tr[i];
            int perc = t->wave == AE_WAVE_NOISE, wrapped = 0;
            float x;
            if (!t->stage) continue;
            /* envolvente */
            if (t->stage == 1) { t->env += 1.0f / (0.004f * AE_RATE); if (t->env >= 1.0f) { t->env = 1.0f; t->stage = 2; } }
            else if (t->stage == 2) {
                float target = perc ? 0.0f : 0.55f;
                t->env += (target - t->env) * (perc ? 1.0f / (0.06f * AE_RATE) : 1.0f / (0.12f * AE_RATE));
                if (perc && t->env < 0.001f) { t->env = 0.0f; t->stage = 0; }
            } else if (t->stage == 3) {
                t->env -= 1.0f / (0.08f * AE_RATE);
                if (t->env <= 0.0f) { t->env = 0.0f; t->stage = 0; }
            }
            t->phase += t->freq / AE_RATE;
            if (t->phase >= 1.0f) { t->phase -= floorf(t->phase); wrapped = 1; }
            x = osc(t->wave, t->phase, 0.5f, &t->rng, &t->noise_val, wrapped);
            sum += x * t->env * t->vol;
        }
        out[f * 2] += sum * m->vol;
        out[f * 2 + 1] += sum * m->vol;
    }
}

/* ---------------------------------------------------------------- mezcla */

static float limiter(float x)
{
    float ax = fabsf(x);
    if (ax <= 0.9f) return x;
    ax = 0.9f + 0.1f * tanhf((ax - 0.9f) / 0.1f);
    return x < 0.0f ? -ax : ax;
}

void ae__audio_mix(ae__audio* a, float* out, int frames)
{
    int i, f;
    memset(out, 0, sizeof(float) * 2 * (size_t)frames);
    if (!a) return;
    lock(a);
    for (i = 0; i < MAX_VOICES; ++i) {
        voice* v = &a->v[i];
        const ae_sound* s = v->snd;
        float tl, tr, gl, gr, dgl, dgr, pan = v->pan;
        double step;
        float vol = v->vol;
        if (!v->active || !s) continue;
        if (v->spatial) {
            ae_vec3 rel = ae_v3_sub(v->p, a->lpos);
            float d = ae_v3_length(rel);
            float att = d <= a->min_d ? 1.0f : ae_clampf(1.0f - (d - a->min_d) / (a->max_d - a->min_d), 0.0f, 1.0f);
            vol *= att * att;
            pan = d > 1e-4f ? ae_clampf(ae_v3_dot(ae_v3_scale(rel, 1.0f / d), a->lright), -1.0f, 1.0f) * 0.8f : 0.0f;
        }
        tl = vol * ae_minf(1.0f, 1.0f - pan);
        tr = vol * ae_minf(1.0f, 1.0f + pan);
        gl = v->gl < 0.0f ? tl : v->gl;
        gr = v->gr < 0.0f ? tr : v->gr;
        dgl = (tl - gl) / frames; dgr = (tr - gr) / frames;
        step = (double)v->pitch * s->rate / AE_RATE;
        for (f = 0; f < frames; ++f) {
            int i0 = (int)v->pos, i1 = i0 + 1;
            float fr = (float)(v->pos - i0), l, r;
            if (i1 >= s->frames) i1 = v->loop ? 0 : i0;
            if (s->channels == 1) {
                l = r = s->data[i0] + (s->data[i1] - s->data[i0]) * fr;
            } else {
                l = s->data[i0 * 2] + (s->data[i1 * 2] - s->data[i0 * 2]) * fr;
                r = s->data[i0 * 2 + 1] + (s->data[i1 * 2 + 1] - s->data[i0 * 2 + 1]) * fr;
            }
            gl += dgl; gr += dgr;
            out[f * 2] += l * gl;
            out[f * 2 + 1] += r * gr;
            v->pos += step;
            if (v->pos >= s->frames) {
                if (v->loop) v->pos -= s->frames * floor(v->pos / s->frames);
                else { v->active = 0; break; }
            }
        }
        v->gl = tl; v->gr = tr;
    }
    music_mix(&a->mus, out, frames);
    for (f = 0; f < frames * 2; ++f) out[f] = limiter(out[f] * a->master);
    unlock(a);
}

void ae_audio_render(ae_context* ctx, float* out, int frames)
{
    if (!out || frames <= 0) return;
    if (!ctx || !ctx->audio || ctx->audio->dev) { memset(out, 0, sizeof(float) * 2 * (size_t)frames); return; }
    ae__audio_mix(ctx->audio, out, frames);
}
