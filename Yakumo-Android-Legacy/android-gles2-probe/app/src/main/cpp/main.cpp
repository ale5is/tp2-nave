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

static bool compileShader(GLenum type, const char* source, GLuint& shader) {
    shader = glCreateShader(type);
    if (!shader) return false;
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);
    GLint compiled = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
    if (compiled != GL_TRUE) {
        GLint length = 0;
        glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &length);
        char log[1024] = {};
        if (length > 1) glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
        LOGE("Shader compile failed (type=0x%x): %s", type, log);
        glDeleteShader(shader);
        shader = 0;
        return false;
    }
    return true;
}

static void runGlesCapabilityTests() {
    const char* extensions = reinterpret_cast<const char*>(glGetString(GL_EXTENSIONS));
    LOGI("GL_EXTENSIONS=%s", extensions ? extensions : "(null)");

    const char* vertexSource =
        "attribute vec2 aPosition; void main(){ gl_Position=vec4(aPosition,0.0,1.0); }";
    const char* fragmentSource =
        "precision mediump float; void main(){ gl_FragColor=vec4(1.0,0.5,0.25,1.0); }";
    GLuint vertex = 0;
    GLuint fragment = 0;
    bool shadersOk = compileShader(GL_VERTEX_SHADER, vertexSource, vertex) &&
                     compileShader(GL_FRAGMENT_SHADER, fragmentSource, fragment);
    GLuint program = 0;
    if (shadersOk) {
        program = glCreateProgram();
        glAttachShader(program, vertex);
        glAttachShader(program, fragment);
        glBindAttribLocation(program, 0, "aPosition");
        glLinkProgram(program);
        GLint linked = GL_FALSE;
        glGetProgramiv(program, GL_LINK_STATUS, &linked);
        shadersOk = linked == GL_TRUE;
        if (!shadersOk) {
            char log[1024] = {};
            glGetProgramInfoLog(program, sizeof(log), nullptr, log);
            LOGE("Program link failed: %s", log);
        }
    }
    LOGI("TEST shader_compile_link=%s", shadersOk ? "PASS" : "FAIL");
    if (program) glDeleteProgram(program);
    if (vertex) glDeleteShader(vertex);
    if (fragment) glDeleteShader(fragment);

    GLuint texture = 0;
    GLuint framebuffer = 0;
    GLuint depth = 0;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 64, 64, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);

    glGenFramebuffers(1, &framebuffer);
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
    glGenRenderbuffers(1, &depth);
    glBindRenderbuffer(GL_RENDERBUFFER, depth);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT16, 64, 64);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depth);
    const GLenum fboStatus = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    bool fboOk = fboStatus == GL_FRAMEBUFFER_COMPLETE;
    if (fboOk) {
        glViewport(0, 0, 64, 64);
        glClearColor(0.25f, 0.5f, 0.75f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        GLubyte pixel[4] = {};
        glReadPixels(32, 32, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
        const GLenum readbackError = glGetError();
        fboOk = readbackError == GL_NO_ERROR && pixel[0] >= 62 && pixel[0] <= 66 && pixel[1] >= 126 && pixel[1] <= 130 && pixel[2] >= 190 && pixel[2] <= 194 && pixel[3] >= 253;
        LOGI("TEST fbo_readback=%s rgba=%u,%u,%u,%u error=0x%x", fboOk ? "PASS" : "FAIL", pixel[0], pixel[1], pixel[2], pixel[3], readbackError);
    }
    LOGI("TEST rgba8_fbo_depth16=%s status=0x%x", fboOk ? "PASS" : "FAIL", fboStatus);

    GLubyte npotPixels[3 * 5 * 4] = {};
    for (int i = 0; i < 3 * 5; ++i) {
        npotPixels[i * 4] = 255;
        npotPixels[i * 4 + 1] = 128;
        npotPixels[i * 4 + 2] = 64;
        npotPixels[i * 4 + 3] = 255;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 3, 5, 0, GL_RGBA, GL_UNSIGNED_BYTE, npotPixels);
    const GLenum npotUploadError = glGetError();
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    const GLenum npotStatus = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    const GLenum npotCheckError = glGetError();
    const bool npotOk = npotUploadError == GL_NO_ERROR &&
        npotCheckError == GL_NO_ERROR && npotStatus == GL_FRAMEBUFFER_COMPLETE;
    LOGI("TEST npot_clamp_texture=%s fbo_status=0x%x upload_error=0x%x check_error=0x%x",
         npotOk ? "PASS" : "FAIL", npotStatus, npotUploadError, npotCheckError);

    glDeleteRenderbuffers(1, &depth);
    glDeleteFramebuffers(1, &framebuffer);
    glDeleteTextures(1, &texture);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glBindRenderbuffer(GL_RENDERBUFFER, 0);
    glBindTexture(GL_TEXTURE_2D, 0);
    while (glGetError() != GL_NO_ERROR) {}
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
    runGlesCapabilityTests();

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
        const int timeout = engine.ready ? 16 : -1;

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
            if (!eglSwapBuffers(engine.display, engine.surface)) {
                const EGLint error = eglGetError();
                LOGE("eglSwapBuffers failed: 0x%x; releasing the lost EGL surface", error);
                shutdownEgl(engine);
            }
        }
    }

    shutdownEgl(engine);
    app->userData = nullptr;
    LOGI("Probe stopped.");
}
