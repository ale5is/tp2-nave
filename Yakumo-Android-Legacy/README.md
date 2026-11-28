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

Este directorio es el espacio de trabajo inicial. Todavía no contiene un APK funcional ni una implementación GLES2.

## Plan técnico

1. Auditar el árbol y las dependencias de Yakumo upstream.
2. Determinar el mínimo real de Android, NDK, SDL y C++ requerido.
3. Añadir una configuración Android ARMv7/API 22 reproducible.
4. Separar el backend Vulkan del código común.
5. Implementar un backend OpenGL ES 2.0 compatible con las operaciones gráficas requeridas.
6. Reducir memoria y recursos para dispositivos con 1 GB de RAM.
7. Compilar y probar incrementalmente en el Philips QM152E.

## Proyecto upstream

https://github.com/TeamGDB/Yakumo

Yakumo está bajo licencia MIT. Este port debe conservar los avisos de copyright y la licencia originales. Los archivos del juego no se distribuyen; cada usuario debe proporcionar su propia copia legal.
