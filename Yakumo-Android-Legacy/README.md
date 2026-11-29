# Yakumo Android Legacy

Port experimental de TeamGDB/Yakumo orientado a dispositivos Android antiguos.

## Dispositivo objetivo

- Philips QM152E
- MediaTek MT5861
- Android 5.1 / API 22
- ARMv7 (32 bits)
- Mali-450
- OpenGL ES 2.0
- 1 GB de RAM

## Objetivo

Investigar y desarrollar una variante compatible con Android 5.1 y ARMv7, manteniendo el núcleo de recompilación de Yakumo y sustituyendo/adaptando las dependencias que impidan ejecutarlo en este hardware.

## Estado

Este directorio contiene un backend GLES2 experimental independiente, una app APK de diagnóstico y documentación de integración. No contiene todavía un APK funcional del juego Yakumo: el backend no está conectado al ciclo principal/HLE del upstream.

## Plan técnico

1. Auditar el árbol y las dependencias de Yakumo upstream.
2. Determinar el mínimo real de Android, NDK, SDL y C++ requerido.
3. Añadir una configuración Android ARMv7/API 22 reproducible.
4. Separar el backend Vulkan del código común.
5. Implementar y compilar un backend OpenGL ES 2.0 para las operaciones gráficas iniciales.
6. Reducir memoria y recursos para dispositivos con 1 GB de RAM.
7. Integrar el backend con el HLE y el ciclo SDL/EGL; compilar y probar incrementalmente en el Philips QM152E.

## Proyecto upstream

https://github.com/TeamGDB/Yakumo

Yakumo está bajo licencia MIT. Este port debe conservar los avisos de copyright y la licencia originales. Los archivos del juego no se distribuyen; cada usuario debe proporcionar su propia copia legal.

## Estado técnico actual

- Backend GLES2 standalone en `gles2-backend/`, con decodificación de texturas PSP, estado GE parcial, FBOs, readback y transferencias GE; ahora incluye primeras implementaciones de iluminación GE de cuatro luces y niebla, con validación de los shaders embebidos añadida a CI.
- CI cross-compila el backend para `armeabi-v7a` / Android API 22.
- El APK de diagnóstico comprueba la creación del contexto GLES; no es el juego.
- La API `Gles2RenderBridge::set_psp_display_framebuffer()` acepta los tres argumentos de `sceDisplaySetFrameBuf` y normaliza offsets VRAM PSP (`0x04xxxxxx`).
- Sigue pendiente alojar el bridge en `MediaState`, conectar el callback HLE, sustituir el renderer Vulkan en `run_ge_list`/replay/present y crear el contexto SDL/EGL dentro de la app.

No se afirma compatibilidad de ejecución con el Philips MT5861 hasta disponer de una prueba en el televisor.
