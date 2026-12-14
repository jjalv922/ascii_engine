/* SPDX-License-Identifier: Apache-2.0
 * Copyright 2026 jjalv922 - ASCII Engine (https://github.com/jjalv922/ascii_engine) */
/*
 * Void Runner - juego de prueba del ASCII Engine (escrito en C++ para validar la compatibilidad).
 *
 * Esquiva bloques, recoge anillos (+puntos) y esferas azules (escudo). La velocidad crece.
 * Controles: WASD/flechas o stick izquierdo = mover, ESPACIO/A = turbo, P/Start = pausa,
 *            TAB = panel de ajustes del motor (F1..F9, T, +/-, PgUp/PgDn), F11 = pantalla completa,
 *            F12 = captura (BMP + TXT).
 */
#include <ae/ae.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <string>
#include <vector>

namespace {

enum class State { Menu, Playing, Paused, GameOver };

struct Obstacle { ae_vec3 pos, size; ae_color color; };
struct Pickup { ae_vec3 pos; bool shield; bool taken; };
struct Particle { ae_vec3 pos, vel; float life, max_life; ae_color color; };
struct Star { ae_vec3 pos; char ch; };

const float kLaneX = 7.0f, kMinY = 0.6f, kMaxY = 5.5f, kSpawnZ = -140.0f, kShipRadius = 0.55f;

const char* kSong =
    "bpm 132 steps 4\n"
    "square 0.16: E4 . G4 . B4 . G4 . | E4 . G4 . C5 . B4 . | D4 . F#4 . A4 . F#4 . | D4 . F#4 . B4 . A4 .\n"
    "triangle 0.45: E2 - E2 - E3 . E2 - | C2 - C2 - C3 . C2 - | D2 - D2 - D3 . D2 - | B1 - B1 - B2 . B1 -\n"
    "noise 0.22: x . . . x . . . x . . . x . x .\n";

const char* kMenuSong =
    "bpm 90 steps 2\n"
    "triangle 0.35: A3 - C4 - E4 - C4 - | F3 - A3 - C4 - A3 - | G3 - B3 - D4 - B3 - | E3 - G#3 - B3 - E4 -\n"
    "sine 0.25: A1 - - - - - - - | F1 - - - - - - - | G1 - - - - - - - | E1 - - - - - - -\n";

class Game {
public:
    explicit Game(ae_context* ctx) : ctx_(ctx), rng_(1234u) {}

    bool init() {
        for (const char* path : {"assets/ship.obj", "game/assets/ship.obj", "../game/assets/ship.obj"})
            if (!ship_) ship_ = ae_mesh_load_obj(path);
        if (!ship_) ship_ = ae_mesh_cone(0.8f, 2.0f, 6);  // respaldo si no esta el asset
        box_ = ae_mesh_cube(1.0f);
        ring_ = ae_mesh_torus(0.6f, 0.18f, 20, 8);
        orb_ = ae_mesh_sphere(0.6f, 16, 10);
        flame_ = ae_mesh_cone(0.25f, 1.0f, 8);
        floor_ = ae_mesh_plane(18.0f, 30.0f, 1);
        checker_ = ae_texture_checker(64, 64, 8, ae_rgb(0.22f, 0.10f, 0.35f), ae_rgb(0.05f, 0.03f, 0.10f));

        ae_synth_desc d = ae_synth_default();
        d.wave = AE_WAVE_SQUARE; d.freq_start = 660; d.freq_end = 1320; d.duration = 0.05f;
        d.decay = 0.04f; d.sustain = 0.5f; d.release = 0.08f; d.volume = 0.35f;
        snd_pickup_ = ae_sound_synth(ctx_, &d);
        d = ae_synth_default();
        d.wave = AE_WAVE_NOISE; d.freq_start = 4000; d.freq_end = 200; d.duration = 0.25f;
        d.release = 0.35f; d.volume = 0.8f; d.lowpass = 2500;
        snd_hit_ = ae_sound_synth(ctx_, &d);
        d = ae_synth_default();
        d.wave = AE_WAVE_TRIANGLE; d.freq_start = 330; d.freq_end = 990; d.duration = 0.2f;
        d.vibrato_rate = 12; d.vibrato_depth = 0.5f; d.volume = 0.4f;
        snd_shield_ = ae_sound_synth(ctx_, &d);
        d = ae_synth_default();
        d.wave = AE_WAVE_SAW; d.freq_start = 80; d.freq_end = 80; d.duration = 1.0f;
        d.attack = 0.05f; d.release = 0.05f; d.volume = 0.18f; d.lowpass = 600; d.noise_mix = 0.3f;
        snd_engine_ = ae_sound_synth(ctx_, &d);
        d = ae_synth_default();
        d.wave = AE_WAVE_SINE; d.freq_start = 880; d.freq_end = 1760; d.duration = 0.03f; d.volume = 0.3f;
        snd_select_ = ae_sound_synth(ctx_, &d);

        for (int i = 0; i < 160; ++i) {
            Star s;
            s.pos = ae_v3(frand(-120, 120), frand(-10, 70), frand(-180, -60));
            s.ch = "..'*+"[i % 5];
            stars_.push_back(s);
        }
        load_best();
        ae_music_play(ctx_, kMenuSong, 1);
        return ship_ && box_ && ring_ && orb_;
    }

    void shutdown() {
        save_best();
        ae_audio_stop_all(ctx_);
        ae_mesh_destroy(ship_); ae_mesh_destroy(box_); ae_mesh_destroy(ring_);
        ae_mesh_destroy(orb_); ae_mesh_destroy(flame_); ae_mesh_destroy(floor_);
        ae_texture_destroy(checker_);
    }

    void frame() {
        const float dt = ae_delta_time(ctx_);
        time_ += dt;
        handle_engine_keys();

        switch (state_) {
        case State::Menu:
            update_ambient(dt, 18.0f);
            if (start_pressed()) start_game();
            break;
        case State::Playing:
            if (ae_key_pressed(ctx_, 'P') || ae_gamepad_pressed(ctx_, 0, AE_PAD_START)) set_paused(true);
            else update_play(dt);
            break;
        case State::Paused:
            if (ae_key_pressed(ctx_, 'P') || ae_gamepad_pressed(ctx_, 0, AE_PAD_START)) set_paused(false);
            break;
        case State::GameOver:
            update_ambient(dt, 8.0f);
            update_particles(dt);
            if (time_ - over_time_ > 1.0f && start_pressed()) start_game();
            break;
        }
        if (ae_key_pressed(ctx_, AE_KEY_ESCAPE)) {
            if (state_ == State::Menu) ae_quit(ctx_);
            else to_menu();
        }
        // la vibracion se apaga en cualquier estado (antes solo mientras se jugaba: tras perder
        // la ultima vida o pausar, el mando seguia vibrando sin fin)
        if (rumble_t_ > 0 && (rumble_t_ -= dt) <= 0) stop_rumble();
        render();
    }

private:
    // ------------------------------------------------------------ utilidades
    float frand(float a, float b) { return std::uniform_real_distribution<float>(a, b)(rng_); }

    bool start_pressed() {
        return ae_key_pressed(ctx_, AE_KEY_ENTER) || ae_key_pressed(ctx_, AE_KEY_SPACE) ||
               ae_gamepad_pressed(ctx_, 0, AE_PAD_A) || ae_gamepad_pressed(ctx_, 0, AE_PAD_START);
    }

    void load_best() {
        if (FILE* f = std::fopen("void_runner_best.txt", "r")) {
            if (std::fscanf(f, "%d", &best_) != 1) best_ = 0;
            std::fclose(f);
        }
    }
    void save_best() {
        if (FILE* f = std::fopen("void_runner_best.txt", "w")) { std::fprintf(f, "%d\n", best_); std::fclose(f); }
    }

    // ------------------------------------------------------------ ajustes del motor en caliente
    void handle_engine_keys() {
        const ae_config* c = ae_get_config(ctx_);
        if (ae_key_pressed(ctx_, AE_KEY_TAB)) show_panel_ = !show_panel_;
        if (ae_key_pressed(ctx_, AE_KEY_F1))
            ae_set_glyph_mode(ctx_, c->glyph_mode == AE_GLYPH_SHAPE ? AE_GLYPH_DENSITY : AE_GLYPH_SHAPE);
        if (ae_key_pressed(ctx_, AE_KEY_F2)) ae_set_edges(ctx_, !c->edges, 0);
        if (ae_key_pressed(ctx_, AE_KEY_F3))
            ae_set_color_mode(ctx_, static_cast<ae_color_mode>((c->color_mode + 1) % 3), ae_rgb(0.3f, 1.0f, 0.45f));
        if (ae_key_pressed(ctx_, AE_KEY_F4)) show_stats_ = !show_stats_;
        if (ae_key_pressed(ctx_, AE_KEY_F5) || ae_key_pressed(ctx_, AE_KEY_MINUS)) ae_set_font(ctx_, nullptr, c->font_size - 2, 0);
        if (ae_key_pressed(ctx_, AE_KEY_F6) || ae_key_pressed(ctx_, AE_KEY_PLUS)) ae_set_font(ctx_, nullptr, c->font_size + 2, 0);
        if (ae_key_pressed(ctx_, AE_KEY_F7))
            ae_set_grid(ctx_, static_cast<ae_grid_mode>((c->grid_mode + 1) % 3), ae_cols(ctx_), ae_rows(ctx_));
        if (ae_key_pressed(ctx_, AE_KEY_F8)) {
            static const int presets[][2] = {{2, 4}, {3, 6}, {4, 8}, {6, 12}};
            sub_preset_ = (sub_preset_ + 1) % 4;
            ae_set_subsamples(ctx_, presets[sub_preset_][0], presets[sub_preset_][1]);
        }
        if (ae_key_pressed(ctx_, AE_KEY_F9)) ae_set_background_strength(ctx_, c->background_strength > 0 ? 0.0f : 0.3f);
        if (show_panel_ && ae_key_pressed(ctx_, 'T')) {  // estabilidad temporal: off -> media -> alta
            const float s = c->temporal_stability;
            ae_set_temporal_stability(ctx_, s <= 0.0f ? 0.6f : (s < 1.5f ? 1.5f : 0.0f));
        }
        if (ae_key_pressed(ctx_, AE_KEY_PAGE_UP)) ae_set_grid(ctx_, c->grid_mode == AE_GRID_FIT_FONT ? AE_GRID_FIXED_COLS : c->grid_mode, ae_cols(ctx_) + 16, ae_rows(ctx_) + 5);
        if (ae_key_pressed(ctx_, AE_KEY_PAGE_DOWN) && ae_cols(ctx_) > 40)
            ae_set_grid(ctx_, c->grid_mode == AE_GRID_FIT_FONT ? AE_GRID_FIXED_COLS : c->grid_mode, ae_cols(ctx_) - 16, ae_rows(ctx_) - 5);
        if (ae_key_pressed(ctx_, AE_KEY_F11)) ae_set_fullscreen(ctx_, !ae_is_fullscreen(ctx_));
        if (ae_key_pressed(ctx_, AE_KEY_F12)) want_capture_ = true;  // se guarda al final del render
    }

    // ------------------------------------------------------------ estados
    void stop_rumble() {
        rumble_t_ = 0;
        ae_gamepad_rumble(ctx_, 0, 0, 0);
    }

    void set_paused(bool paused) {
        state_ = paused ? State::Paused : State::Playing;
        if (paused) {
            stop_rumble();
            if (engine_voice_) ae_voice_set(ctx_, engine_voice_, 0.0f, 0.0f, 1.0f);  // motor en silencio
            ae_music_set_volume(ctx_, 0.35f);
        } else {
            ae_music_set_volume(ctx_, 1.0f);  // update_play restaura el motor en el siguiente frame
        }
    }

    void to_menu() {
        state_ = State::Menu;
        stop_rumble();
        ae_music_set_volume(ctx_, 1.0f);
        if (engine_voice_) { ae_voice_stop(ctx_, engine_voice_); engine_voice_ = 0; }
        ae_music_play(ctx_, kMenuSong, 1);
        ae_play(ctx_, snd_select_, 1.0f, 0.0f, 0.5f, 0);
    }

    void start_game() {
        state_ = State::Playing;
        obstacles_.clear(); pickups_.clear(); particles_.clear();
        px_ = 0; py_ = 2.0f; vx_ = vy_ = 0;
        speed_ = 26.0f; traveled_ = 0; next_spawn_ = 0; score_ = 0; lives_ = 3;
        invuln_ = 1.5f; shield_ = 0; shake_ = 0;
        ae_play(ctx_, snd_select_, 1.0f, 0.0f, 1.0f, 0);
        ae_music_play(ctx_, kSong, 1);
        engine_voice_ = ae_play(ctx_, snd_engine_, 0.6f, 0.0f, 1.0f, 1);
    }

    void game_over() {
        state_ = State::GameOver;
        over_time_ = time_;
        best_ = std::max(best_, score_);
        save_best();
        if (engine_voice_) { ae_voice_stop(ctx_, engine_voice_); engine_voice_ = 0; }
        ae_music_stop(ctx_);
    }

    // ------------------------------------------------------------ simulacion
    void update_ambient(float dt, float speed) {
        traveled_ += speed * dt;
        for (Star& s : stars_) {
            s.pos.z += speed * 0.05f * dt;
            if (s.pos.z > -50) s.pos.z -= 130;
        }
    }

    void spawn_row() {
        const int pattern = static_cast<int>(frand(0, 4.0f));
        const ae_color hot = ae_hsv(frand(0.0f, 0.1f));
        if (pattern == 0) {  // pilares sueltos
            for (int i = 0; i < 3; ++i)
                obstacles_.push_back({ae_v3(frand(-kLaneX, kLaneX), 3.0f, kSpawnZ - frand(0, 20)), ae_v3(1.4f, 6.0f, 1.4f), hot});
        } else if (pattern == 1) {  // muro con hueco
            const float gap = frand(-kLaneX + 2, kLaneX - 2);
            for (float x = -kLaneX - 1; x <= kLaneX + 1; x += 2.0f)
                if (std::fabs(x - gap) > 2.2f) obstacles_.push_back({ae_v3(x, 3.0f, kSpawnZ), ae_v3(2.0f, 6.0f, 1.0f), hot});
            pickups_.push_back({ae_v3(gap, 2.5f, kSpawnZ), false, false});
        } else if (pattern == 2) {  // vigas horizontales (pasar por arriba o por debajo)
            const bool low = frand(0, 1) < 0.5f;
            obstacles_.push_back({ae_v3(0, low ? 1.2f : 4.6f, kSpawnZ), ae_v3(kLaneX * 2 + 2, 1.6f, 1.2f), ae_hsv(0.08f)});
            pickups_.push_back({ae_v3(frand(-4, 4), low ? 4.2f : 1.2f, kSpawnZ), false, false});
        } else {  // bloques flotantes + escudo ocasional
            for (int i = 0; i < 4; ++i)
                obstacles_.push_back({ae_v3(frand(-kLaneX, kLaneX), frand(kMinY, kMaxY), kSpawnZ - frand(0, 25)),
                                      ae_v3(1.6f, 1.6f, 1.6f), hot});
            pickups_.push_back({ae_v3(frand(-kLaneX, kLaneX), frand(1, 4.5f), kSpawnZ - 12), frand(0, 1) < 0.35f, false});
        }
    }

    static ae_color ae_hsv(float h) {
        const float r = std::fabs(h * 6 - 3) - 1, g = 2 - std::fabs(h * 6 - 2), b = 2 - std::fabs(h * 6 - 4);
        return ae_rgb(ae_clampf(r, 0, 1), ae_clampf(g, 0, 1), ae_clampf(b, 0, 1));
    }

    void burst(ae_vec3 p, ae_color c, int n, float power) {
        for (int i = 0; i < n; ++i) {
            Particle q;
            q.pos = p;
            q.vel = ae_v3(frand(-1, 1), frand(-1, 1), frand(-1, 1)) * power;
            q.life = q.max_life = frand(0.4f, 1.1f);
            q.color = c;
            particles_.push_back(q);
        }
    }

    void update_particles(float dt) {
        for (Particle& p : particles_) {
            p.pos += p.vel * dt;
            p.vel.y -= 6.0f * dt;
            p.life -= dt;
        }
        particles_.erase(std::remove_if(particles_.begin(), particles_.end(), [](const Particle& p) { return p.life <= 0; }),
                         particles_.end());
    }

    void update_play(float dt) {
        float ix = 0, iy = 0;
        if (ae_key_down(ctx_, 'A') || ae_key_down(ctx_, AE_KEY_LEFT)) ix -= 1;
        if (ae_key_down(ctx_, 'D') || ae_key_down(ctx_, AE_KEY_RIGHT)) ix += 1;
        if (ae_key_down(ctx_, 'W') || ae_key_down(ctx_, AE_KEY_UP)) iy += 1;
        if (ae_key_down(ctx_, 'S') || ae_key_down(ctx_, AE_KEY_DOWN)) iy -= 1;
        ix += ae_gamepad_axis(ctx_, 0, AE_PAD_LX);
        iy += ae_gamepad_axis(ctx_, 0, AE_PAD_LY);
        const bool boost = ae_key_down(ctx_, AE_KEY_SPACE) || ae_gamepad_down(ctx_, 0, AE_PAD_A);

        vx_ = ae_lerpf(vx_, ae_clampf(ix, -1, 1) * 11.0f, std::min(1.0f, dt * 8));
        vy_ = ae_lerpf(vy_, ae_clampf(iy, -1, 1) * 7.0f, std::min(1.0f, dt * 8));
        px_ = ae_clampf(px_ + vx_ * dt, -kLaneX, kLaneX);
        py_ = ae_clampf(py_ + vy_ * dt, kMinY, kMaxY);

        speed_ = std::min(75.0f, speed_ + dt * 0.7f);
        const float v = speed_ * (boost ? 1.6f : 1.0f);
        traveled_ += v * dt;
        score_acc_ += v * dt * (boost ? 2.0f : 1.0f);
        score_ += static_cast<int>(score_acc_);
        score_acc_ -= static_cast<int>(score_acc_);
        invuln_ = std::max(0.0f, invuln_ - dt);
        shield_ = std::max(0.0f, shield_ - dt);
        shake_ = std::max(0.0f, shake_ - dt * 2.5f);
        if (engine_voice_) ae_voice_set(ctx_, engine_voice_, boost ? 0.9f : 0.5f, vx_ / 22.0f, v / 30.0f);

        next_spawn_ -= v * dt;
        if (next_spawn_ <= 0) {
            spawn_row();
            next_spawn_ = std::max(14.0f, 34.0f - speed_ * 0.25f);
        }

        const ae_vec3 ship = ae_v3(px_, py_, 0);
        for (Obstacle& o : obstacles_) {
            o.pos.z += v * dt;
            // esfera de la nave contra AABB del obstaculo
            const ae_vec3 h = o.size * 0.5f;
            const ae_vec3 q = ae_v3(ae_clampf(ship.x, o.pos.x - h.x, o.pos.x + h.x),
                                    ae_clampf(ship.y, o.pos.y - h.y, o.pos.y + h.y),
                                    ae_clampf(ship.z, o.pos.z - h.z, o.pos.z + h.z));
            if (invuln_ <= 0 && ae_v3_dist(q, ship) < kShipRadius) {
                ae_play_3d(ctx_, snd_hit_, o.pos, 1.0f, 0);
                burst(ship, ae_rgb(1, 0.5f, 0.1f), 70, 9.0f);
                shake_ = 1.0f;
                ae_gamepad_rumble(ctx_, 0, 0.8f, 0.6f);
                rumble_t_ = 0.35f;
                if (shield_ > 0) { shield_ = 0; invuln_ = 1.0f; }
                else if (--lives_ <= 0) { game_over(); return; }
                else invuln_ = 2.0f;
            }
        }
        for (Pickup& p : pickups_) {
            p.pos.z += v * dt;
            if (!p.taken && ae_v3_dist(p.pos, ship) < 1.3f) {
                p.taken = true;
                if (p.shield) { shield_ = 6.0f; ae_play(ctx_, snd_shield_, 0.9f, 0, 1, 0); burst(p.pos, ae_rgb(0.3f, 0.6f, 1), 40, 6); }
                else { score_ += 250; ae_play(ctx_, snd_pickup_, 0.9f, px_ / kLaneX, 1.0f + frand(0, 0.2f), 0); burst(p.pos, ae_rgb(1, 0.9f, 0.3f), 30, 5); }
            }
        }
        obstacles_.erase(std::remove_if(obstacles_.begin(), obstacles_.end(), [](const Obstacle& o) { return o.pos.z > 12; }),
                         obstacles_.end());
        pickups_.erase(std::remove_if(pickups_.begin(), pickups_.end(), [](const Pickup& p) { return p.taken || p.pos.z > 12; }),
                       pickups_.end());
        update_particles(dt);
        for (Star& s : stars_) { s.pos.z += v * 0.02f * dt; if (s.pos.z > -50) s.pos.z -= 130; }
    }

    // ------------------------------------------------------------ render
    void render() {
        const bool playing = state_ == State::Playing || state_ == State::Paused || state_ == State::GameOver;
        const float sx = shake_ * frand(-0.3f, 0.3f), sy = shake_ * frand(-0.3f, 0.3f);
        ae_camera cam = ae_default_camera();
        cam.fov_y = 70.0f;
        cam.far_plane = 200.0f;
        if (playing) {
            cam.position = ae_v3(px_ * 0.6f + sx, py_ + 2.3f + sy, 6.5f);
            cam.target = ae_v3(px_ * 0.8f, py_ * 0.8f + 0.4f, -12.0f);
        } else {
            const float a = time_ * 0.25f;
            cam.position = ae_v3(std::sin(a) * 4.0f, 3.5f, 7.0f);
            cam.target = ae_v3(0, 2.0f, -10.0f);
        }
        ae_set_camera(ctx_, &cam);

        ae_clear_lights(ctx_);
        ae_light sun = ae_light();
        sun.type = AE_LIGHT_DIRECTIONAL; sun.direction = ae_v3(-0.3f, -1.0f, -0.4f);
        sun.color = ae_rgb(0.9f, 0.85f, 1.0f); sun.intensity = 0.9f;
        ae_add_light(ctx_, &sun);
        ae_light glow = ae_light();
        glow.type = AE_LIGHT_POINT; glow.position = ae_v3(px_, py_ + 0.5f, -1.0f);
        glow.color = shield_ > 0 ? ae_rgb(0.3f, 0.6f, 1.0f) : ae_rgb(0.2f, 1.0f, 0.9f);
        glow.intensity = 1.5f; glow.range = 14.0f;
        ae_add_light(ctx_, &glow);
        ae_set_ambient(ctx_, ae_rgb(0.12f, 0.1f, 0.16f));
        ae_set_fog(ctx_, ae_rgb(0, 0, 0), 45.0f, 125.0f);

        // suelo texturizado (losetas que avanzan) y postes laterales (lineas 3D)
        ae_material floor_mat = ae_default_material();
        floor_mat.texture = checker_;
        floor_mat.specular = 0.0f;
        const float off = std::fmod(traveled_, 30.0f);
        for (int k = 0; k < 6; ++k) ae_draw_mesh(ctx_, floor_, ae_mat4_translate(ae_v3(0, 0, 15.0f + off - 30.0f * k)), &floor_mat);
        const float poff = std::fmod(traveled_, 10.0f);
        for (int k = 0; k < 14; ++k) {
            const float z = poff - 10.0f * k;
            ae_draw_line3d(ctx_, ae_v3(-9, 0, z), ae_v3(-9, 6, z), ae_rgb(0.7f, 0.3f, 1.0f));
            ae_draw_line3d(ctx_, ae_v3(9, 0, z), ae_v3(9, 6, z), ae_rgb(0.7f, 0.3f, 1.0f));
        }
        ae_draw_line3d(ctx_, ae_v3(-9, 6, 10), ae_v3(-9, 6, -140), ae_rgb(0.5f, 0.2f, 0.9f));
        ae_draw_line3d(ctx_, ae_v3(9, 6, 10), ae_v3(9, 6, -140), ae_rgb(0.5f, 0.2f, 0.9f));
        for (const Star& s : stars_) ae_draw_glyph3d(ctx_, s.pos, s.ch, ae_rgb(0.8f, 0.8f, 1.0f));

        ae_material m = ae_default_material();
        for (const Obstacle& o : obstacles_) {
            m.color = o.color;
            m.emissive = ae_color_scale(o.color, 0.08f);
            ae_draw_mesh(ctx_, box_, ae_mat4_mul(ae_mat4_translate(o.pos), ae_mat4_scale(o.size)), &m);
        }
        for (const Pickup& p : pickups_) {
            ae_material pm = ae_default_material();
            if (p.shield) {
                pm.color = ae_rgb(0.3f, 0.6f, 1.0f); pm.emissive = ae_rgb(0.1f, 0.2f, 0.5f); pm.specular = 1.0f;
                ae_draw_mesh(ctx_, orb_, ae_mat4_translate(p.pos), &pm);
            } else {
                pm.color = ae_rgb(1.0f, 0.85f, 0.2f); pm.emissive = ae_rgb(0.3f, 0.2f, 0.0f); pm.specular = 0.8f;
                ae_draw_mesh(ctx_, ring_, ae_mat4_mul(ae_mat4_translate(p.pos),
                                                      ae_mat4_mul(ae_mat4_rotate_y(time_ * 3), ae_mat4_rotate_x(AE_PI * 0.5f))), &pm);
            }
        }

        if (playing && state_ != State::GameOver) {
            const bool blink = invuln_ > 0 && std::fmod(time_, 0.2f) < 0.1f;
            if (!blink) {
                ae_material sm = ae_default_material();
                sm.color = ae_rgb(0.6f, 0.95f, 1.0f);
                sm.specular = 0.9f; sm.shininess = 40.0f; sm.double_sided = 1;
                const ae_mat4 model = ae_mat4_mul(ae_mat4_translate(ae_v3(px_, py_, 0)),
                                                  ae_mat4_mul(ae_mat4_rotate_z(-vx_ * 0.05f), ae_mat4_rotate_x(vy_ * 0.03f)));
                ae_draw_mesh(ctx_, ship_, model, &sm);
                ae_material fm = ae_default_material();
                fm.unlit = 1;
                fm.color = ae_rgb(1.0f, 0.55f + 0.3f * std::sin(time_ * 40), 0.1f);
                fm.glyph = '~';
                const float len = 0.7f + 0.3f * std::sin(time_ * 31.0f);
                ae_draw_mesh(ctx_, flame_, ae_mat4_mul(ae_mat4_translate(ae_v3(px_, py_ + 0.05f, 1.2f + len * 0.5f)),
                                                       ae_mat4_mul(ae_mat4_rotate_x(AE_PI * 0.5f), ae_mat4_scale(ae_v3(1, len, 1)))), &fm);
                if (shield_ > 0) {
                    ae_material shm = ae_default_material();
                    shm.unlit = 1; shm.color = ae_rgb(0.2f, 0.5f, 1.0f); shm.glyph = 'o';
                    for (int i = 0; i < 12; ++i) {
                        const float a = time_ * 2 + i * AE_PI / 6;
                        ae_draw_glyph3d(ctx_, ae_v3(px_ + std::cos(a) * 1.6f, py_ + std::sin(a) * 1.0f, 0), 'o', shm.color);
                    }
                }
            }
        }
        for (const Particle& p : particles_) {
            const float k = p.life / p.max_life;
            ae_draw_glyph3d(ctx_, p.pos, k > 0.66f ? '*' : (k > 0.33f ? '+' : '.'), ae_color_scale(p.color, 0.4f + k));
        }

        draw_hud();
    }

    void draw_hud() {
        const int W = ae_cols(ctx_), H = ae_rows(ctx_);
        const ae_color white = ae_rgb(1, 1, 1), gold = ae_rgb(1, 0.85f, 0.3f), cyan = ae_rgb(0.4f, 1, 1);
        if (state_ == State::Menu) {
            const int scale = std::max(2, std::min(W / 26, H / 6));
            const int w1 = ae_big_text_width(ctx_, scale, "VOID");
            const int w2 = ae_big_text_width(ctx_, scale, "RUNNER");
            ae_print_big(ctx_, (W - w1) / 2, H / 2 - scale * 2 - 2, scale, cyan, "VOID");
            ae_print_big(ctx_, (W - w2) / 2, H / 2 - scale, scale, ae_rgb(1, 0.4f, 0.8f), "RUNNER");
            if (std::fmod(time_, 1.0f) < 0.7f) ae_print_centered(ctx_, H / 2 + scale + 2, white, "ENTER / A  para empezar");
            ae_print_centered(ctx_, H / 2 + scale + 4, ae_rgb(0.7f, 0.7f, 0.7f), "WASD mover  ESPACIO turbo  P pausa  TAB ajustes  ESC salir");
            ae_printf(ctx_, 2, H - 2, gold, "Record: %d", best_);
        } else {
            ae_printf(ctx_, 2, 1, white, "PUNTOS %07d", score_);
            ae_printf(ctx_, 2, 2, gold, "RECORD %07d", std::max(best_, score_));
            std::string lives;
            for (int i = 0; i < lives_; ++i) lives += "<A> ";
            ae_print(ctx_, W - static_cast<int>(lives.size()) - 2, 1, ae_rgb(1, 0.4f, 0.4f), lives.c_str());
            const int bar = static_cast<int>((speed_ - 20.0f) / 55.0f * 20.0f);
            std::string sb = "VEL [" + std::string(std::max(0, bar), '=') + std::string(std::max(0, 20 - bar), ' ') + "]";
            ae_print(ctx_, W - static_cast<int>(sb.size()) - 2, 2, cyan, sb.c_str());
            if (shield_ > 0) ae_printf(ctx_, W / 2 - 6, 1, ae_rgb(0.4f, 0.7f, 1), "ESCUDO %.1f", shield_);
            if (state_ == State::Paused) {
                const int s = std::max(2, W / 30);
                ae_print_big(ctx_, (W - ae_big_text_width(ctx_, s, "PAUSA")) / 2, H / 2 - s, s, white, "PAUSA");
            }
            if (state_ == State::GameOver) {
                const int s = std::max(2, std::min(W / 34, H / 5));
                ae_print_big(ctx_, (W - ae_big_text_width(ctx_, s, "GAME OVER")) / 2, H / 2 - s - 2, s, ae_rgb(1, 0.3f, 0.3f), "GAME OVER");
                ae_printf(ctx_, W / 2 - 10, H / 2 + 2, white, "Puntos: %d", score_);
                if (time_ - over_time_ > 1.0f) ae_print_centered(ctx_, H / 2 + 4, gold, "ENTER para reintentar  -  ESC menu");
            }
        }
        if (show_panel_) draw_panel();
        if (show_stats_) ae_draw_stats(ctx_, 2, H - 4);
        if (want_capture_) {
            want_capture_ = false;
            ae_save_screenshot_bmp(ctx_, "void_runner_captura.bmp");
            ae_save_frame_text(ctx_, "void_runner_captura.txt", 0);
        }
    }

    void draw_panel() {
        const ae_config* c = ae_get_config(ctx_);
        const int x = ae_cols(ctx_) - 44, y = 4;
        static const char* grid_names[] = {"FIT_FONT", "FIXED_COLS", "FIXED"};
        static const char* color_names[] = {"HUE", "FULL", "MONO"};
        const ae_color k = ae_rgb(0.7f, 1, 0.7f), black = ae_rgba(0, 0, 0, 1);
        ae_fill_rect(ctx_, x, y, 42, 14, ' ', k, black);
        ae_draw_box(ctx_, x, y, 42, 14, k, 0);
        ae_print(ctx_, x + 2, y, k, " MOTOR ASCII ");
        ae_printf(ctx_, x + 2, y + 1, k, "F1 glifos    : %s", c->glyph_mode == AE_GLYPH_SHAPE ? "FORMA" : "DENSIDAD");
        ae_printf(ctx_, x + 2, y + 2, k, "F2 aristas   : %s", c->edges ? "SI" : "NO");
        ae_printf(ctx_, x + 2, y + 3, k, "F3 color     : %s", color_names[c->color_mode]);
        ae_printf(ctx_, x + 2, y + 4, k, "F5/F6 fuente : %d px (%s)", c->font_size, c->font_face);
        ae_printf(ctx_, x + 2, y + 5, k, "F7 rejilla   : %s", grid_names[c->grid_mode]);
        ae_printf(ctx_, x + 2, y + 6, k, "PgUp/PgDn    : %d x %d celdas", ae_cols(ctx_), ae_rows(ctx_));
        ae_printf(ctx_, x + 2, y + 7, k, "F8 muestras  : %d x %d por celda", c->subsamples_x, c->subsamples_y);
        ae_printf(ctx_, x + 2, y + 8, k, "F9 fondo     : %s", c->background_strength > 0 ? "TINTADO" : "NEGRO");
        ae_printf(ctx_, x + 2, y + 9, k, "T  estabilidad: %s (%.1f)",
                  c->temporal_stability <= 0.0f ? "NO" : (c->temporal_stability < 1.5f ? "MEDIA" : "ALTA"),
                  static_cast<double>(c->temporal_stability));
        ae_printf(ctx_, x + 2, y + 10, k, "F4 stats   F11 pantalla completa");
        int ww, wh;
        ae_window_size(ctx_, &ww, &wh);
        ae_printf(ctx_, x + 2, y + 12, ae_rgb(0.5f, 0.8f, 0.5f), "ventana %dx%d px  cambios/frame %d",
                  ww, wh, ae_get_stats(ctx_)->glyph_changes);
    }

    ae_context* ctx_;
    std::mt19937 rng_;
    ae_mesh *ship_ = nullptr, *box_ = nullptr, *ring_ = nullptr, *orb_ = nullptr, *flame_ = nullptr, *floor_ = nullptr;
    ae_texture* checker_ = nullptr;
    ae_sound *snd_pickup_ = nullptr, *snd_hit_ = nullptr, *snd_shield_ = nullptr, *snd_engine_ = nullptr, *snd_select_ = nullptr;
    ae_voice engine_voice_ = 0;

    State state_ = State::Menu;
    std::vector<Obstacle> obstacles_;
    std::vector<Pickup> pickups_;
    std::vector<Particle> particles_;
    std::vector<Star> stars_;
    float time_ = 0, over_time_ = 0;
    float px_ = 0, py_ = 2, vx_ = 0, vy_ = 0, speed_ = 26, traveled_ = 0, next_spawn_ = 0;
    float invuln_ = 0, shield_ = 0, shake_ = 0, rumble_t_ = 0, score_acc_ = 0;
    int score_ = 0, best_ = 0, lives_ = 3, sub_preset_ = 2;
    bool show_panel_ = false, show_stats_ = false, want_capture_ = false;
};

}  // namespace

int main(int argc, char** argv) {
    // --smoke: prueba de humo automatica (inyecta input, juega ~4 s, guarda captura y sale)
    bool smoke = false;
    for (int i = 1; i < argc; ++i) smoke = smoke || std::string(argv[i]) == "--smoke";
    ae_config cfg = ae_default_config();
    cfg.title = "VOID RUNNER - ASCII Engine";
    cfg.width = 1280;
    cfg.height = 760;
    ae_context* ctx = ae_create(&cfg);
    if (!ctx) {
        std::fprintf(stderr, "No se pudo iniciar el motor: %s\n", ae_last_error());
        return 1;
    }
    {
        Game game(ctx);
        if (!game.init()) {
            std::fprintf(stderr, "Fallo al cargar recursos: %s\n", ae_last_error());
            game.shutdown();
            ae_destroy(ctx);
            return 1;
        }
        int frame = 0;
        while (ae_running(ctx)) {
            ae_begin_frame(ctx);
            if (smoke) {
                if (frame == 30) ae_inject_key(ctx, AE_KEY_ENTER, 1);
                if (frame == 31) ae_inject_key(ctx, AE_KEY_ENTER, 0);
                if (frame == 60) ae_inject_key(ctx, 'D', 1);
                if (frame == 110) { ae_inject_key(ctx, 'D', 0); ae_inject_key(ctx, 'W', 1); }
                if (frame == 150) ae_inject_key(ctx, 'W', 0);
                if (frame == 170) ae_inject_key(ctx, AE_KEY_TAB, 1);
                if (frame == 171) ae_inject_key(ctx, AE_KEY_TAB, 0);
            }
            game.frame();
            if (smoke && frame == 200) {
                ae_save_screenshot_bmp(ctx, "smoke_void_runner.bmp");
                ae_save_frame_text(ctx, "smoke_void_runner.txt", 0);
            }
            if (smoke && frame == 205) ae_quit(ctx);
            ae_end_frame(ctx);
            ++frame;
        }
        game.shutdown();
    }
    ae_destroy(ctx);
    return 0;
}
