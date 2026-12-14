---
tags: [juego, demo]
---
# Juego de prueba: Void Runner

Volver a [[00 Inicio]] · Código: `game/void_runner.cpp` (C++17, valida la compatibilidad C++)

Pilotas una nave por un pasillo infinito: esquiva bloques, pasa por huecos y bajo vigas, recoge anillos dorados (+250) y esferas azules (escudo 6 s). La velocidad sube sin parar. 3 vidas; el récord se guarda en `void_runner_best.txt`.

## Controles
| Acción | Teclado | Mando |
|---|---|---|
| Mover | WASD / flechas | stick izquierdo |
| Turbo (x1.6 velocidad, x2 puntos) | Espacio | A |
| Empezar | Enter / Espacio | A / Start |
| Pausa (para la vibración, silencia el motor y baja la música) | P | Start |
| Menú / salir | Esc | — |
| Panel del motor | Tab | — |
| Captura BMP + TXT | F12 | — |

**Panel del motor (Tab)**: `F1` forma/densidad · `F2` aristas · `F3` modo de color · `F4` estadísticas · `F5/F6` (o `-`/`+`) tamaño de fuente · `F7` modo de rejilla · `PgUp/PgDn` densidad · `F8` sub‑muestras (2×4, 3×6, 4×8, 6×12) · `F9` fondo tintado · `T` estabilidad temporal (NO / MEDIA 0.6 / ALTA 1.5; el panel muestra los cambios de glifo por frame) · `F11` pantalla completa. Todo en caliente mientras juegas.

## Qué del motor ejercita
| Característica | Dónde |
|---|---|
| OBJ | nave `assets/ship.obj` (con respaldo procedural) |
| Primitivas | cubos (obstáculos), toros (anillos), esferas (escudo), conos (llama) |
| Texturas + perspectiva | suelo en damero que avanza |
| Luces | sol direccional + luz puntual que sigue a la nave (cambia de color con escudo) |
| Niebla | los obstáculos aparecen desde la oscuridad |
| Glifo de material | llama del motor con `~` |
| Líneas 3D | postes y raíles laterales |
| Glifos 3D | estrellas, partículas (`* + .` según vida), anillo de escudo `o` |
| Texto gigante | título, PAUSA, GAME OVER |
| Audio | 5 sonidos sintetizados, motor en bucle con pitch según velocidad, golpe posicional 3D, música de menú y de juego (tracker) |
| Input | teclado, mando (incl. vibración), flancos |
| Ajustes en caliente | panel Tab |

## Prueba de humo automática
`void_runner.exe --smoke`: arranca con ventana y audio reales, inyecta Enter, mueve la nave, abre el panel, guarda `smoke_void_runner.bmp/.txt` en el frame 200 y sale con código 0. Útil en CI. Resultado verificado el 2026‑12‑14 (ver [[Tests de calidad]]).

## Ideas para ampliarlo
Jefes, disparos, power‑ups de ralentizar tiempo, tabla de récords online, modo "fósforo" desbloqueable. Ver también [[Roadmap - Mejoras]].
