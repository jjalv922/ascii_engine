---
tags: [audio]
---
# Audio

Volver a [[00 Inicio]]

Mezclador software 44.1 kHz estéreo en float, 32 voces, limitador suave (nunca satura fuera de [−1, 1], testeado con 40 voces fuertes). Dispositivo: hilo `waveOut` con 4 buffers de 512 frames (~46 ms).

## Sonidos
| Origen | Función |
|---|---|
| Sintetizado (sfxr‑lite) | `ae_sound_synth(ctx, &desc)` — onda (seno, cuadrada, sierra, triángulo, ruido), barrido de frecuencia exponencial, ADSR, duty, vibrato, mezcla de ruido, paso‑bajo |
| WAV | `ae_sound_load_wav` / `ae_sound_from_wav_memory` — PCM 8/16/24/32 y float32, mono/estéreo, cualquier frecuencia (se remuestrea) |
| Muestras crudas | `ae_sound_from_samples` |

## Reproducción
`ae_play(ctx, snd, vol, pan, pitch, loop)` → `ae_voice` (id con generación: un id viejo nunca afecta a otra voz). Control: `ae_voice_set`, `ae_voice_stop`, `ae_voice_playing`. Si no hay voces libres se roba la más antigua que no esté en bucle. Cambios de ganancia con rampa (sin clics).

## Audio 3D
`ae_play_3d(ctx, snd, pos, vol, loop)`: atenuación lineal² entre `min/max` (`ae_audio_set_3d_range`) y panorama según el vector derecho del oyente. El oyente **sigue a la cámara** automáticamente; `ae_audio_set_listener` lo fija a mano.

## Tracker de texto
```
bpm 132 steps 4
square 0.16: E4 . G4 . B4 . G4 . | E4 . G4 . C5 . B4 .
triangle 0.45: E2 - E2 - E3 . E2 -
noise 0.22: x . . . x . . . x . x .
```
- Una pista por línea: `onda [volumen]: pasos`. Ondas: `sine square|sq saw triangle|tri noise`.
- Pasos: nota (`C4`, `F#3`, `Db5`), `.` silencio, `-` mantener, `x` golpe, `|` decorativo.
- Pistas cortas se repiten; `ae_music_play(ctx, texto, loop)` devuelve 0 si el texto es inválido.

## Offline / tests
`ae_audio_render(ctx, buf, frames)` mezcla sin dispositivo (contexto headless): tests deterministas o exportar a WAV.

Mejoras: WASAPI, streaming OGG, reverb/HRTF → [[Roadmap - Mejoras#Audio]].
