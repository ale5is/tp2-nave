#include <android/log.h>
#include <android_native_app_glue.h>
#include <EGL/egl.h>
#include <GLES2/gl2.h>

#include <cstdio>
#include <cstring>

#define LOG_TAG "YakumoGLES2Probe"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

struct Engine {
    android_app* app = nullptr;
    EGLDisplay display = EGL_NO_DISPLAY;
    EGLSurface surface = EGL_NO_SURFACE;
    EGLContext context = EGL_NO_CONTEXT;
    int width = 0;
    int height = 0;
    bool ready = false;
};

static void shutdownEgl(Engine& engine) {
    engine.ready = false;
    if (engine.display != EGL_NO_DISPLAY) {
        eglMakeCurrent(engine.display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        if (engine.context != EGL_NO_CONTEXT) eglDestroyContext(engine.display, engine.context);
        if (engine.surface != EGL_NO_SURFACE) eglDestroySurface(engine.display, engine.surface);
        eglTerminate(engine.display);
    }
    engine.display = EGL_NO_DISPLAY;
    engine.surface = EGL_NO_SURFACE;
    engine.context = EGL_NO_CONTEXT;
}

static bool initializeEgl(Engine& engine) {
    const EGLint configAttributes[] = {
        EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT,
        EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
        EGL_RED_SIZE, 8,
        EGL_GREEN_SIZE, 8,
        EGL_BLUE_SIZE, 8,
        EGL_ALPHA_SIZE, 8,
        EGL_DEPTH_SIZE, 16,
        EGL_NONE
    };
    const EGLint contextAttributes[] = {
        EGL_CONTEXT_CLIENT_VERSION, 2,
        EGL_NONE
    };

    engine.display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (engine.display == EGL_NO_DISPLAY) {
        LOGE("eglGetDisplay failed: 0x%x", eglGetError());
        return false;
    }

    EGLint major = 0;
    EGLint minor = 0;
    if (!eglInitialize(engine.display, &major, &minor)) {
        LOGE("eglInitialize failed: 0x%x", eglGetError());
        shutdownEgl(engine);
        return false;
    }

    EGLint count = 0;
    EGLConfig config = nullptr;
    if (!eglChooseConfig(engine.display, configAttributes, &config, 1, &count) || count < 1) {
        LOGE("No EGL config for GLES2: 0x%x", eglGetError());
        shutdownEgl(engine);
        return false;
    }

    engine.surface = eglCreateWindowSurface(
        engine.display, config, engine.app->window, nullptr);
    if (engine.surface == EGL_NO_SURFACE) {
        LOGE("eglCreateWindowSurface failed: 0x%x", eglGetError());
        shutdownEgl(engine);
        return false;
    }

    engine.context = eglCreateContext(
        engine.display, config, EGL_NO_CONTEXT, contextAttributes);
    if (engine.context == EGL_NO_CONTEXT) {
        LOGE("eglCreateContext GLES2 failed: 0x%x", eglGetError());
        shutdownEgl(engine);
        return false;
    }

    if (!eglMakeCurrent(engine.display, engine.surface, engine.surface, engine.context)) {
        LOGE("eglMakeCurrent failed: 0x%x", eglGetError());
        shutdownEgl(engine);
        return false;
    }

    eglQuerySurface(engine.display, engine.surface, EGL_WIDTH, &engine.width);
    eglQuerySurface(engine.display, engine.surface, EGL_HEIGHT, &engine.height);

    const char* version = reinterpret_cast<const char*>(glGetString(GL_VERSION));
    const char* renderer = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
    const char* vendor = reinterpret_cast<const char*>(glGetString(GL_VENDOR));
    const char* shading = reinterpret_cast<const char*>(glGetString(GL_SHADING_LANGUAGE_VERSION));
    LOGI("EGL %d.%d; GL_VERSION=%s; GL_RENDERER=%s; GL_VENDOR=%s; GLSL=%s; size=%dx%d",
         major, minor,
         version ? version : "(null)",
         renderer ? renderer : "(null)",
         vendor ? vendor : "(null)",
         shading ? shading : "(null)",
         engine.width, engine.height);

    GLint maxTextureSize = 0;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maxTextureSize);
    LOGI("GL_MAX_TEXTURE_SIZE=%d", maxTextureSize);

    engine.ready = true;
    return true;
}

static void handleCommand(android_app* app, int32_t command) {
    auto* engine = static_cast<Engine*>(app->userData);
    if (!engine) return;

    switch (command) {
        case APP_CMD_INIT_WINDOW:
            if (app->window && !engine->ready) initializeEgl(*engine);
            break;
        case APP_CMD_TERM_WINDOW:
            shutdownEgl(*engine);
            break;
        case APP_CMD_GAINED_FOCUS:
            LOGI("Focus gained");
            break;
        case APP_CMD_LOST_FOCUS:
            LOGI("Focus lost");
            break;
        default:
            break;
    }
}

void android_main(android_app* app) {
    app_dummy();

    Engine engine;
    engine.app = app;
    app->userData = &engine;
    app->onAppCmd = handleCommand;

    LOGI("Probe started. Waiting for Android native window.");

    while (!app->destroyRequested) {
        int events = 0;
        android_poll_source* source = nullptr;
        const int timeout = engine.ready ? 0 : -1;

        while (ALooper_pollAll(timeout, nullptr, &events,
                               reinterpret_cast<void**>(&source)) >= 0) {
            if (source) source->process(app, source);
            if (app->destroyRequested) break;
        }

        if (app->destroyRequested) break;

        if (engine.ready) {
            glViewport(0, 0, engine.width, engine.height);
            glClearColor(0.035f, 0.10f, 0.18f, 1.0f);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
            eglSwapBuffers(engine.display, engine.surface);
        }
    }

    shutdownEgl(engine);
    app->userData = nullptr;
    LOGI("Probe stopped.");
}
