---
tags: [versiones, proceso]
---
# Versiones

Volver a [[00 Inicio]] · Historial: `CHANGELOG.md` en la raíz.

## Esquema
[Versionado semántico](https://semver.org/lang/es/) `MAJOR.MINOR.PATCH`:
- **PATCH** (0.1.0 → 0.1.1): correcciones sin cambiar el API ni el comportamiento esperado.
- **MINOR** (0.1.x → 0.2.0): funciones nuevas. Mientras la versión sea `0.x`, una MINOR **puede romper el API** (se avisa en el CHANGELOG con **Cambiado / Eliminado**).
- **MAJOR** (→ 1.0.0): cuando el API se considere estable; desde entonces, romperlo exige subir MAJOR.

## Dónde está el número
Única fuente de verdad: las macros `AE_VERSION_MAJOR/MINOR/PATCH` y `AE_VERSION_STRING` en `include/ae/ae.h`.
- CMake la lee de ahí (`project(... VERSION ...)`), no hay que tocar nada más.
- En tiempo de ejecución: `ae_version()` (número `MAJOR*10000 + MINOR*100 + PATCH`) y `ae_version_string()`.
- El test `test_version` comprueba que macros, cadena y librería coinciden.

## Cómo publicar una versión
1. Mover lo de `## [Unreleased]` del `CHANGELOG.md` a una sección `## [x.y.z] - AAAA-MM-DD` y actualizar los enlaces del final.
2. Cambiar las macros de `ae.h` (las 3 + `AE_VERSION_STRING`).
3. Compilar, pasar `ae_tests` y `void_runner --smoke`.
4. Commit `Release x.y.z` en `main` (los mensajes de commit van en inglés) y etiqueta anotada `vx.y.z`.
5. Subir `main` y la etiqueta. `.github/workflows/release.yml` crea la release de GitHub de toda etiqueta que no la tenga, con los paquetes Windows x64 estático y dinámico (`tools/package.ps1 -Tag vx.y.z` los genera en local, en `dist/`) y las notas del `CHANGELOG.md`.

## Historial
| Versión | Fecha | Resumen |
|---|---|---|
| 0.1.0 | 2026‑12‑14 | Primera versión pública (alfa): motor completo, Void Runner, estabilidad temporal |
| 0.1.1 | 2026‑12‑14 | Pulido y [[Auditoria 0.1.1]]: capa de texto independiente, NaN seguros, 13 fallos corregidos |
| 0.1.2 | 2026‑12‑15 | CI, librería dinámica y releases con binarios; arreglo de compilación con GCC 15 |
| 0.1.3 | 2026‑12‑15 | Último parche de la 0.1: DLL con solo API público (`AE_API`), copia de la DLL en la build, CI de la DLL |
