# Mapa de integración completa: Yakumo GLES2 / Android 5.1

Baseline revisada: submódulo Yakumo `b63d652d1fa79dcc8a3e392f2cbb27e3d985f7f4`.
Objetivo: Philips QM152E, MT5861, Android 5.1/API 22, armeabi-v7a, Mali-450, GLES 2.0, RAM aproximada 1 GiB.

Este documento separa los cambios que se necesitan de los que ya existen. No declara que el port esté terminado.

## 1. Límite de plataforma y empaquetado

| Componente upstream | Cambio requerido | Criterio de aceptación |
|---|---|---|
| `profiles/mhp3rd/packaging/android/build_apk.sh` | Añadir perfil legacy independiente; ABI armeabi-v7a, API 22, NDK compatible y toolchain C++ compatible. No bajar el minSdk aisladamente. | APK nativo contiene únicamente ELF ARMv7 y no importa símbolos ausentes en Android 5.1. |
| AndroidManifest / Gradle | Quitar la exigencia Vulkan 1.1 solo para el perfil GLES2; declarar GLES2 y actividad nativa adecuada. | Package manager instala en API 22 sin feature Vulkan requerida. |
| SDL Android / Java / JNI | Verificar que la versión SDL usada compila con API 22; implementar actividad, ciclo de vida, surface loss/recreate, teclado, mando y touch. | Arranque, pausa, reanudación y rotación sin EGL surface inválida. |
| FFmpeg / audio / dependencias | Elegir versiones con soporte real armeabi-v7a/API 22 y controlar tamaño/heap. | Enlace completo ARMv7 y reproducción/decodificación sin símbolos API nuevos. |

El upstream documenta el APK Android normal como arm64, Android 10+ y Vulkan 1.1. Eso no puede reutilizarse como APK del televisor.

## 2. Separación del renderer

| Archivo / zona | Cambio requerido |
|---|---|
| `profiles/mhp3rd/host/gpu/ge_state.hpp` | Mantener `DrawCall` y `GeState` independientes de Vulkan; no introducir tipos GL/Vulkan en el GE. |
| `profiles/mhp3rd/host/gpu/vulkan_renderer.hpp/.cpp` | Extraer las operaciones comunes de ciclo de frame, tamaño, entrada y presentación a interfaces independientes. No sustituir el tipo con un alias: la clase también contiene SDL, input, screenshots, menú, UI, frame pacing e interpolación. |
| `gles2-backend/gles2_renderer.*` | Completar las operaciones GE faltantes: iluminación, fog, DXT, raw GPU vertex decode, blending exacto, formatos/stride y framebuffer CPU. |
| UI / ImGui | Crear backend GLES2 de UI o desactivar explícitamente UI avanzada en el perfil mínimo; el backend Vulkan de ImGui no puede seguir enlazado. |
| Recursos | Presupuesto explícito para VBO/EBO, texturas, FBO, readback y cachés; evitar las reservas de memoria dimensionadas para desktop. |

## 3. HLE y ciclo de presentación

Archivo principal: `profiles/mhp3rd/host/hle/hle_media.cpp`.

1. `MediaState`: poseer el bridge GLES2 y su estado de superficie; destruirlo antes de perder el EGL context.
2. `run_ge_list`: conservar signal sink y view hook; instalar el draw/transfer sink GLES2 solo durante `GeState::execute`; comprobar el resultado del renderer y del block transfer antes de marcar la lista completada.
3. `sceDisplaySetFrameBuf`: pasar address, stride y pixel format a `set_psp_display_framebuffer`; normalizar offsets PSP una sola vez.
4. `present_frame`: presentar el framebuffer seleccionado, hacer swap de EGL en el hilo correcto y conservar la temporización de vblank. La ruta CPU/main-RAM (por ejemplo, frames de vídeo) requiere upload y no puede omitirse silenciosamente.
5. `replay_frame` / foto: deshabilitar al principio o implementar una ruta GLES2 completa. No dejar callbacks a Vulkan.
6. `block_transfer`: readback de FBO antes de transferir VRAM y manejo visible de errores; nunca continuar con RAM desactualizada.
7. Shutdown/recreate: soltar sinks, FBO y GL objects mientras el contexto aún está current; al recrear EGL reconstruir todos los recursos.

El bridge standalone ya ofrece `execute_display_list`, attachment RAII, selección del framebuffer y estados de error. Todavía no está llamado desde el HLE upstream.

## 4. Arranque Android

El contexto EGL debe existir antes de `Gles2RenderBridge::initialize`. El orden requerido es:

1. Activity/SDL crea ventana y EGL display/config/surface/context ES2.
2. Hacer current el contexto y consultar versión/extensiones reales.
3. Inicializar renderer GLES2 y recursos mínimos.
4. Inicializar Runtime, GuestMemory y HLE.
5. Ejecutar GE lists y presentar desde el hilo/contexto propietario.
6. Ante pausa o pérdida de superficie: detener presentación, liberar objetos GL con contexto válido cuando sea posible, recrear superficie/contexto y reconstruir recursos.
7. Shutdown: detener runtime y sinks; liberar GLES2; destruir EGL al final.

No se puede crear EGL desde el callback HLE de `sceDisplaySetFrameBuf`.

## 5. Restricciones de memoria y compatibilidad

- No reservar buffers de 32 MiB por frame ni caches grandes por defecto sin medir el heap del proceso en el TV.
- Limitar el número de render targets y liberar targets no usados; cuantificar memoria de color/depth por resolución.
- Preferir 480x272 nativo inicialmente; evitar supersampling e interpolación.
- Reducir o desactivar temporalmente frame interpolation, free-camera replay, HUD editor y capturas.
- Verificar GL extensions antes de usar MIN/MAX blend u otras extensiones; fallback GLES2 para cada operación.
- GLES2 no garantiza soporte para todos los formatos PSP; DXT necesita decoder CPU o extensión probada.
- La detección de alias framebuffer basada en muestras de guest RAM no es una garantía de coherencia.

## 6. Núcleo recompilado y contenido del juego

El código AOT y overlays se generan a partir de la copia del juego del usuario. Deben compilar para ARMv7, respetar alineación/ABI y cargarse como bibliotecas compatibles. No subir ejecutables, overlays generados ni assets del juego al repositorio.

La compatibilidad del runtime base no prueba que los 355 overlays se compilen ni que el juego arranque. Se necesita una generación local con ISO propia y pruebas de carga.

## 7. Secuencia de aceptación integral

- G0: build de una app SDL/EGL vacía para API 22/ARMv7.
- G1: EGL ES2, shader compile, FBO/depth, NPOT, readback y swap en el Philips.
- G2: Yakumo core + HLE sin UI, GE list sintética y framebuffer de prueba.
- G3: ISO propia, bootstrap y title screen.
- G4: village, escena 3D, texturas, transparencias, iluminación y fog.
- G5: controles, audio, guardado/carga, vídeos y sesiones largas.
- G6: perfil de memoria/temperatura/rendimiento en el televisor.

Cada gate necesita logs y evidencia de ejecución. CI ARMv7 solo demuestra compilación cruzada; no sustituye pruebas en el MT5861.


## 8. GE shader parity added after the initial audit

The standalone GLES2 renderer now includes first implementations of two Vulkan
GE shader stages, ported from the pinned source rather than guessed:

- Fog: signed view-space Z from `view * world`, with
  `clamp((viewZ + fog.end) * fog.scale, 0, 1)`, then blend toward the PSP fog
  color after texturing. The presentation pass explicitly disables the GE fog
  uniform.
- Lighting: global ambient; material ambient/diffuse/specular/emissive;
  material-update bits; four directional/point/spot lights; attenuation;
  spot exponent/cutoff; reverse normals; powered diffuse; and the separate
  specular term added after texturing. Vertex normals are passed as a GLES2
  attribute and transformed by the world matrix.

These shader paths are now included in a CI validation script that extracts
the actual GLSL string literals from `gles2_renderer.cpp` and sends them to
`glslangValidator`. This is shader-language validation, not visual parity or
Mali-450 runtime validation.

## 9. Confirmed remaining renderer/platform blockers

- Raw GPU vertex decode and skinning are not implemented in GLES2. The HLE
  integration must leave `GeState::set_raw_vertices(false)` as the default
  and must not enable Vulkan's `gpu_decode()` or `skinning_replay()`.
  Software-decoded vertices are required.
- DXT1/3/5 compressed texture decoding now has a PSP-native CPU implementation
  and synthetic regression tests. DXT uses the PSP-specific 4x4 block-row layout independently of the GE
  swizzle flag, matching the reference software renderer. The decoder still
  needs validation against captured MHP3rd textures.
- Exact PSP blend behavior is incomplete, especially distinct fixed source
  and destination colors; GLES2 exposes one blend constant in the core path.
- Main-RAM movie framebuffer upload, full UI/ImGui backend, SDL3 Android
  lifecycle/input integration, and HLE frame-flip wiring are still absent.
- The upstream `VulkanRenderer` also owns platform event/input, UI, menu,
  screenshots, frame pacing, and interpolation. Replacing only its GE draw
  calls is insufficient to build the Android app.
- The repository still pins upstream as a submodule. The GLES2 backend has
  not been merged into the submodule's HLE or Android packaging sources.

The next correctness gate is a shader compile on CI, followed by a real
GLES2 run on the MT5861 to compare lit/fogged scenes. The backend build alone
does not certify any of those runtime properties.

## Estado al 2026-11-28

Implementado en este repositorio: backend GLES2 parcial, decoder de texturas lineales y DXT1/3/5, pruebas sintéticas DXT, bridge GE, selección de framebuffer, readback/transferencias, guard RAII y método `execute_display_list` que informa fallos del backend. El APK de diagnóstico comprueba EGL/GLES2.

Pendiente: integración del bridge en el HLE upstream, ciclo de vida EGL dentro de la aplicación Yakumo, reemplazo de la dependencia Vulkan/UI, port completo de dependencias y validación real en el Philips. El APK actual sigue siendo una sonda, no el juego.

## 10. Resultado real de CI y sonda EGL/GLES2 (2026-11-29)

La ejecución de GitHub Actions #117 terminó en **success** sobre el commit
`e7e9991c46ad766fabff0133991e1bb30043d5c3`. Sus pasos confirmados:
validación de shaders GLSL, pruebas host del decoder PSP, instalación del
toolchain Android, compilación cruzada del backend GLES2 para
`armeabi-v7a` / API 22, Gradle y empaquetado del APK de diagnóstico.

La sonda está separada del juego y usa NativeActivity + EGL + GLES2. El APK
contiene `lib/armeabi-v7a/libyakumo_gles2_probe.so`; crea contexto ES2,
compila y enlaza shaders, prueba FBO RGBA8 con depth16 y readback, y sube una
textura NPOT de 3x5. La pantalla azul oscura es el clear color intencional de
la sonda, no una escena del juego. Los resultados funcionales se leen en
logcat con el tag `YakumoGLES2Probe`.

Artefacto CI: `yakumo-gles2-probe-armeabi-v7a-api22`, ejecución
https://github.com/ale5is/tp2-nave/actions/runs/46216965147

**Qué demuestra:** el backend GLES2 standalone y una aplicación Android
nativa mínima compilan y empaquetan para la ABI/API objetivo.

**Qué no demuestra:** que el APK haya sido ejecutado en el Philips; que el
driver Mali-450 pase los tests de FBO/NPOT/shader; ni que Yakumo arranque.
Todavía no hay integración del bridge en `hle_media.cpp`, ni ciclo EGL
dentro del runtime Yakumo, ni sustitución completa de Vulkan/SDL/UI/audio/video.

La siguiente aceptación es ejecutar la sonda en el MT5861 y recoger
`YakumoGLES2Probe` logcat; después, integrar el ciclo EGL y HLE antes de
generar un APK del juego. No se debe presentar la sonda como un port jugable.

## 11. Main-RAM framebuffer presentation backend

The GLES2 backend now has a tested CPU conversion path for PSP display
framebuffers in main RAM. The decoder accepts PSP formats 5650, 5551, 4444
and 8888, uses the guest stride rather than visible width, checks the full
source extent and produces RGBA bytes for GLES2 upload. The renderer reuses
its source/pixel staging vectors and a persistent texture, allocating texture
storage once and updating it with `glTexSubImage2D` on subsequent frames.
`end_frame(const GuestMemory*)` returns presentation success and records
specific failures. A missing EDRAM FBO is never treated as a CPU framebuffer,
so stale guest RAM cannot silently replace a GPU-rendered EDRAM target.

Host tests cover all four formats, alpha semantics, padded stride, invalid
stride and truncated buffers. CI run #46285997699 passed shader validation
and host decoder tests; ARMv7/API22 compilation and APK packaging were still
running at the last check.

This closes the backend-side pixel conversion/upload gap only. Upstream
`hle_media.cpp` still calls Vulkan `upload_frame()` and `present()`; the
GLES2 bridge is not yet owned by `MediaState` or invoked at
`sceDisplaySetFrameBuf`. It is therefore not yet an end-to-end movie/display
path in the game.
