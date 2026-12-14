---
tags: [input]
---
# Input

Volver a [[00 Inicio]]

- **Teclado**: `ae_key_down / pressed / released(ctx, tecla)`. Teclas = códigos virtuales; letras y dígitos valen su ASCII (`'W'`, `'1'`), el resto en `AE_KEY_*`.
- Los flancos (`pressed`/`released`) se registran **por evento**: una pulsación más corta que un frame se detecta igualmente (testeado).
- **Texto**: `ae_text_input(ctx)` devuelve lo tecleado este frame (máx. 63 caracteres; desborde controlado).
- **Ratón**: posición en px y en celda (`ae_mouse_cell`), delta crudo (raw input, válido para cámara FPS), rueda, 3 botones. `ae_set_mouse_locked(ctx, 1)` oculta y confina el cursor.
- **Mandos**: XInput cargado dinámicamente (sin dependencia en tiempo de enlace): 4 mandos, 14 botones, 6 ejes con zona muerta, vibración `ae_gamepad_rumble`. Los desconectados se reintentan cada 1 s (XInput es lento con huecos).
- **Pérdida de foco**: se sueltan todas las teclas/botones (evita teclas "pegadas").
- **Inyección**: `ae_inject_key/char/mouse_move/mouse_button` — repeticiones, bots, tests y el modo `--smoke` del [[Juego - Void Runner]].

Mejoras: rebind de controles, grabación de input determinista → [[Roadmap - Mejoras#Plataforma e input]].
