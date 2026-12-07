// Platform implementation — EGL surfaceless + OpenGL FBO.
// No window system needed. Renders to an offscreen FBO, reads pixels back.
// Uses EGL configless context (EGL_NO_CONFIG_KHR) via Mesa's surfaceless platform.
// Works on WSL/CI without any display server.

#include "platform.h"

#ifdef __cplusplus
extern "C" {
#endif
#include <EGL/egl.h>
#include <EGL/eglext.h>
#ifdef __cplusplus
}
#endif

#include <dlfcn.h>
#include <cstdio>
extern "C" void glFlush(void);
extern "C" void glFinish(void);
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <thread>
#include <chrono>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <vector>

// ---------------------------------------------------------------------------
// Minimal GL type definitions (no GL headers needed — we load everything dynamically)
// ---------------------------------------------------------------------------
typedef unsigned int GLenum;
typedef unsigned int GLuint;
typedef int GLint;
typedef int GLsizei;
typedef float GLfloat;
typedef double GLdouble;
typedef unsigned int GLbitfield;

// GL constants
static const GLenum GL_TEXTURE_2D              = 0x0DE1;
static const GLenum GL_RGBA                    = 0x1908;
static const GLenum GL_UNSIGNED_BYTE           = 0x1401;
static const GLenum GL_RGBA8                   = 0x8058;
static const GLenum GL_TEXTURE_MIN_FILTER      = 0x2801;
static const GLenum GL_TEXTURE_MAG_FILTER      = 0x2800;
static const GLenum GL_LINEAR                  = 0x2601;
static const GLenum GL_FRAMEBUFFER             = 0x8D40;
static const GLenum GL_COLOR_ATTACHMENT0       = 0x8CE0;
static const GLenum GL_FRAMEBUFFER_COMPLETE    = 0x8CD5;
static const GLenum GL_COLOR_BUFFER_BIT        = 0x4000;
static const GLenum GL_PROJECTION              = 0x1701;
static const GLenum GL_MODELVIEW               = 0x1700;
static const GLenum GL_QUADS                   = 0x0007;
static const GLenum GL_VERSION                 = 0x1F02;

// ---------------------------------------------------------------------------
// OpenGL function pointer table — loaded via eglGetProcAddress after context
// ---------------------------------------------------------------------------
struct Gl {
    typedef const char* (*PFNGLGETSTRINGPROC)(GLenum);
    typedef void (*PFNGLVIEWPORTPROC)(GLint, GLint, GLsizei, GLsizei);
    typedef void (*PFNGLCLEARCOLORPROC)(GLfloat, GLfloat, GLfloat, GLfloat);
    typedef void (*PFNGLCLEARPROC)(GLbitfield);
    typedef void (*PFNGLENABLEPROC)(GLenum);
    typedef void (*PFNGLDISABLEPROC)(GLenum);
    typedef void (*PFNGLTEXIMAGE2DPROC)(GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void*);
    typedef void (*PFNGLTEXSUBIMAGE2DPROC)(GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, const void*);
    typedef void (*PFNGLTEXPARAMETERIPROC)(GLenum, GLenum, GLint);
    typedef void (*PFNGLBINDTEXTUREPROC)(GLenum, GLuint);
    typedef void (*PFNGLGENTEXTURESPROC)(GLsizei, GLuint*);
    typedef void (*PFNGLDELETETEXTURESPROC)(GLsizei, const GLuint*);
    typedef void (*PFNGLGENFRAMEBUFFERSPROC)(GLsizei, GLuint*);
    typedef void (*PFNGLDELETEFRAMEBUFFERSPROC)(GLsizei, const GLuint*);
    typedef void (*PFNGLBINDFRAMEBUFFERPROC)(GLenum, GLuint);
    typedef void (*PFNGLFRAMEBUFFERTEXTURE2DPROC)(GLenum, GLenum, GLenum, GLuint, GLint);
    typedef GLenum (*PFNGLCHECKFRAMEBUFFERSTATUSPROC)(GLenum);
    typedef void (*PFNGLACTIVETEXTUREPROC)(GLenum);
    typedef void (*PFNGLMATRIXMODEPROC)(GLenum);
    typedef void (*PFNGLLOADIDENTITYPROC)(void);
    typedef void (*PFNGLORTHOPROC)(GLdouble, GLdouble, GLdouble, GLdouble, GLdouble, GLdouble);
    typedef void (*PFNGLBEGINPROC)(GLenum);
    typedef void (*PFNGLVERTEX2FPROC)(GLfloat, GLfloat);
    typedef void (*PFNGLTEXCOORD2FPROC)(GLfloat, GLfloat);
    typedef void (*PFNGLENDPROC)(void);
    typedef void (*PFNGLREADPIXELSPROC)(GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void*);

    PFNGLGETSTRINGPROC             glGetString = nullptr;
    PFNGLVIEWPORTPROC              glViewport = nullptr;
    PFNGLCLEARCOLORPROC            glClearColor = nullptr;
    PFNGLCLEARPROC                 glClear = nullptr;
    PFNGLENABLEPROC                glEnable = nullptr;
    PFNGLDISABLEPROC               glDisable = nullptr;
    PFNGLTEXIMAGE2DPROC            glTexImage2D = nullptr;
    PFNGLTEXSUBIMAGE2DPROC         glTexSubImage2D = nullptr;
    PFNGLTEXPARAMETERIPROC         glTexParameteri = nullptr;
    PFNGLBINDTEXTUREPROC           glBindTexture = nullptr;
    PFNGLGENTEXTURESPROC           glGenTextures = nullptr;
    PFNGLDELETETEXTURESPROC        glDeleteTextures = nullptr;
    PFNGLGENFRAMEBUFFERSPROC       glGenFramebuffers = nullptr;
    PFNGLDELETEFRAMEBUFFERSPROC    glDeleteFramebuffers = nullptr;
    PFNGLBINDFRAMEBUFFERPROC       glBindFramebuffer = nullptr;
    PFNGLFRAMEBUFFERTEXTURE2DPROC  glFramebufferTexture2D = nullptr;
    PFNGLCHECKFRAMEBUFFERSTATUSPROC glCheckFramebufferStatus = nullptr;
    PFNGLACTIVETEXTUREPROC         glActiveTexture = nullptr;
    PFNGLMATRIXMODEPROC            glMatrixMode = nullptr;
    PFNGLLOADIDENTITYPROC          glLoadIdentity = nullptr;
    PFNGLORTHOPROC                 glOrtho = nullptr;
    PFNGLBEGINPROC                 glBegin = nullptr;
    PFNGLVERTEX2FPROC              glVertex2f = nullptr;
    PFNGLTEXCOORD2FPROC            glTexCoord2f = nullptr;
    PFNGLENDPROC                   glEnd = nullptr;
    PFNGLREADPIXELSPROC            glReadPixels = nullptr;
} gl;

// Load all GL function pointers via eglGetProcAddress
static void loadGlFunctions() {
#define LOAD(name) gl.name = (decltype(gl.name))eglGetProcAddress(#name)
    LOAD(glGetString);
    LOAD(glViewport);
    LOAD(glClearColor);
    LOAD(glClear);
    LOAD(glEnable);
    LOAD(glDisable);
    LOAD(glTexImage2D);
    LOAD(glTexSubImage2D);
    LOAD(glTexParameteri);
    LOAD(glBindTexture);
    LOAD(glGenTextures);
    LOAD(glDeleteTextures);
    LOAD(glGenFramebuffers);
    LOAD(glDeleteFramebuffers);
    LOAD(glBindFramebuffer);
    LOAD(glFramebufferTexture2D);
    LOAD(glCheckFramebufferStatus);
    LOAD(glActiveTexture);
    LOAD(glMatrixMode);
    LOAD(glLoadIdentity);
    LOAD(glOrtho);
    LOAD(glBegin);
    LOAD(glVertex2f);
    LOAD(glTexCoord2f);
    LOAD(glEnd);
    LOAD(glReadPixels);
#undef LOAD
}

// ---------------------------------------------------------------------------
// PPM writer (P6 — simple binary RGB format)
// ---------------------------------------------------------------------------
static bool writePPM(const char* path, const uint8_t* pixels, int w, int h) {
    fprintf(stderr, "[null] writePPM path=%s w=%d h=%d\n", path, w, h);
    std::ofstream out(path, std::ios::binary);
    if (!out) { fprintf(stderr, "[null] writePPM: failed to open %s\n", path); return false; }
    out << "P6\n" << w << " " << h << "\n255\n";
    std::vector<uint8_t> rgb(w * h * 3);
    for (int i = 0; i < w * h; ++i) {
        rgb[i*3+0] = pixels[i*4+0];
        rgb[i*3+1] = pixels[i*4+1];
        rgb[i*3+2] = pixels[i*4+2];
    }
    out.write(reinterpret_cast<const char*>(rgb.data()), rgb.size());
    return true;
}

// ---------------------------------------------------------------------------
// NullTexture — holds an OpenGL texture + FBO
// ---------------------------------------------------------------------------
class NullTexture : public PlatformTexture {
public:
    GLuint tex = 0;
    GLuint fbo = 0;
    int w = 0, h = 0;
};

// ---------------------------------------------------------------------------
// NullPlatform — EGL surfaceless rendering (configless context)
// ---------------------------------------------------------------------------
class NullPlatform : public Platform {
public:
    bool init(const PlatformContext& ctx) override {
        m_w = ctx.width;
        m_h = ctx.height;

        // Get EGL display using surfaceless platform
        PFNEGLGETPLATFORMDISPLAYEXTPROC getPlatformDisplay =
            (PFNEGLGETPLATFORMDISPLAYEXTPROC)eglGetProcAddress("eglGetPlatformDisplayEXT");
        if (!getPlatformDisplay) {
            m_display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
        } else {
            m_display = getPlatformDisplay(EGL_PLATFORM_SURFACELESS_MESA, EGL_NO_DISPLAY, nullptr);
        }

        if (m_display == EGL_NO_DISPLAY) {
            m_error = "Failed to get EGL display";
            return false;
        }

        EGLint major = 0, minor = 0;
        if (!eglInitialize(m_display, &major, &minor)) {
            m_error = "Failed to initialize EGL";
            return false;
        }

        // Use configless context (EGL_NO_CONFIG_KHR) — works with Mesa's
        // EGL_MESA_configless_context + EGL_KHR_surfaceless_context extensions.
        // This avoids the need for EGL configs which aren't available without
        // a real display server on NVIDIA/Wayland setups.
        EGLint ctxAttribs[] = {
            EGL_CONTEXT_MAJOR_VERSION_KHR, 2,
            EGL_CONTEXT_MINOR_VERSION_KHR, 0,
            EGL_NONE
        };
        m_context = eglCreateContext(m_display, EGL_NO_CONFIG_KHR, EGL_NO_CONTEXT, ctxAttribs);
        if (m_context == EGL_NO_CONTEXT) {
            m_error = "Failed to create EGL context";
            return false;
        }

        // Make current with no surface — EGL_KHR_surfaceless_context handles this.
        if (!eglMakeCurrent(m_display, EGL_NO_SURFACE, EGL_NO_SURFACE, m_context)) {
            m_error = "Failed to make surfaceless context current";
            eglDestroyContext(m_display, m_context);
            return false;
        }

        // Load OpenGL function pointers
        loadGlFunctions();

        const char* version = "unknown";
        if (gl.glGetString) {
            const char* v = gl.glGetString(GL_VERSION);
            if (v) version = v;
        }
        fprintf(stdout, "[null] EGL surfaceless initialized (GL %s)\n", version);
        return true;
    }

    void shutdown() override {
        if (m_display != EGL_NO_DISPLAY) {
            eglMakeCurrent(m_display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
            if (m_context != EGL_NO_CONTEXT) eglDestroyContext(m_display, m_context);
            eglTerminate(m_display);
            m_display = EGL_NO_DISPLAY;
        }
    }

    std::unique_ptr<PlatformTexture> createTexture(int w, int h) override {
        auto tex = std::make_unique<NullTexture>();
        tex->w = w;
        tex->h = h;

        gl.glGenTextures(1, &tex->tex);
        gl.glBindTexture(GL_TEXTURE_2D, tex->tex);
        gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

        // Create FBO
        if (gl.glGenFramebuffers) gl.glGenFramebuffers(1, &tex->fbo);
        if (gl.glBindFramebuffer) gl.glBindFramebuffer(GL_FRAMEBUFFER, tex->fbo);
        if (gl.glFramebufferTexture2D)
            gl.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex->tex, 0);

        GLenum status = GL_FRAMEBUFFER_COMPLETE;
        if (gl.glCheckFramebufferStatus)
            status = gl.glCheckFramebufferStatus(GL_FRAMEBUFFER);

        if (status != GL_FRAMEBUFFER_COMPLETE) {
            fprintf(stderr, "[null] FBO incomplete: 0x%x\n", (unsigned)status);
            return nullptr;
        }

        if (gl.glBindFramebuffer) gl.glBindFramebuffer(GL_FRAMEBUFFER, 0);
        return tex;
    }

    void destroyTexture(PlatformTexture* p) override {
        auto* tex = static_cast<NullTexture*>(p);
        if (tex->tex && gl.glDeleteTextures) gl.glDeleteTextures(1, &tex->tex);
        if (tex->fbo && gl.glDeleteFramebuffers) gl.glDeleteFramebuffers(1, &tex->fbo);
    }

    void uploadTexture(PlatformTexture* p, const uint8_t* pixels, int w, int h) override {
        auto* tex = static_cast<NullTexture*>(p);
        gl.glBindTexture(GL_TEXTURE_2D, tex->tex);
        gl.glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    }

    void beginFrame() override {
        auto* tex = m_currentTex;
        if (!tex) return;
        if (gl.glBindFramebuffer) gl.glBindFramebuffer(GL_FRAMEBUFFER, tex->fbo);
        gl.glViewport(0, 0, tex->w, tex->h);
    }

    void drawTexture(PlatformTexture* p, int srcW, int srcH,
                     int dstX, int dstY, int dstW, int dstH) override {
        auto* tex = static_cast<NullTexture*>(p);

        gl.glMatrixMode(GL_PROJECTION);
        gl.glLoadIdentity();
        gl.glOrtho(0.0, (double)m_w, (double)m_h, 0.0, -1.0, 1.0);
        gl.glMatrixMode(GL_MODELVIEW);
        gl.glLoadIdentity();

        gl.glEnable(GL_TEXTURE_2D);
        gl.glBindTexture(GL_TEXTURE_2D, tex->tex);

        gl.glBegin(GL_QUADS);
            gl.glTexCoord2f(0.0f, 0.0f);
            gl.glVertex2f((float)dstX, (float)dstY);
            gl.glTexCoord2f(1.0f, 0.0f);
            gl.glVertex2f((float)(dstX + dstW), (float)dstY);
            gl.glTexCoord2f(1.0f, 1.0f);
            gl.glVertex2f((float)(dstX + dstW), (float)(dstY + dstH));
            gl.glTexCoord2f(0.0f, 1.0f);
            gl.glVertex2f((float)dstX, (float)(dstY + dstH));
        gl.glEnd();

        gl.glDisable(GL_TEXTURE_2D);
    }

    void drawText(const char* text, int x, int y, int fontSize,
                  uint8_t r, uint8_t g, uint8_t b, uint8_t a) override {
        (void)text; (void)x; (void)y; (void)fontSize;
        (void)r; (void)g; (void)b; (void)a;
    }

    void clearBackground(uint8_t r, uint8_t g, uint8_t b, uint8_t a) override {
        gl.glClearColor((float)r/255.0f, (float)g/255.0f, (float)b/255.0f, (float)a/255.0f);
        gl.glClear(GL_COLOR_BUFFER_BIT);
    }

    void endFrame() override {
        // No swapBuffers needed for surfaceless — FBO is already written
        if (gl.glBindFramebuffer) gl.glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }

    bool shouldClose() const override { return m_shouldClose; }
    int  getFPS()   const override { return m_fps; }
    int  getWidth() const override { return m_w; }
    int  getHeight()const override { return m_h; }

    bool exportPNG(const char* path) override {
        fprintf(stderr, "[null] exportPNG path=%s w=%d h=%d\n", path, m_w, m_h, (void*)m_currentTex);
        std::vector<uint8_t> pixels(m_w * m_h * 4);
        if (m_currentTex && gl.glBindFramebuffer)
            gl.glBindFramebuffer(GL_FRAMEBUFFER, m_currentTex->fbo);
        glFlush();
        gl.glReadPixels(0, 0, m_w, m_h, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        if (gl.glBindFramebuffer) gl.glBindFramebuffer(GL_FRAMEBUFFER, 0);

        std::string ppmPath = path;
        size_t dot = ppmPath.rfind('.');
        if (dot != std::string::npos) ppmPath.replace(dot, 4, ".ppm");
        return writePPM(ppmPath.c_str(), pixels.data(), m_w, m_h);
    }

    void waitForFrame() override {
        std::this_thread::sleep_for(std::chrono::milliseconds(33));
    }

    const char* error() const override { return m_error; }
    void setTexture(PlatformTexture* p) override { m_currentTex = static_cast<NullTexture*>(p); }

private:
    EGLDisplay  m_display     = EGL_NO_DISPLAY;
    EGLContext  m_context     = EGL_NO_CONTEXT;
    int         m_w           = 640;
    int         m_h           = 448;
    bool        m_shouldClose = false;
    int         m_fps         = 0;
    NullTexture* m_currentTex = nullptr;
    const char* m_error       = nullptr;
};

// ---------------------------------------------------------------------------
// Factory
// ---------------------------------------------------------------------------
std::unique_ptr<Platform> createPlatform() {
    return std::make_unique<NullPlatform>();
}
