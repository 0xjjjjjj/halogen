// Platform API — abstracts window/context/drawing behind a cross-platform interface.
// Implementations:
//   RaylibPlatform  — real window via Raylib/GLFW (halogen, halogen-gui)
//   NullPlatform    — EGL surfaceless offscreen rendering (halogen-render on Linux)

#pragma once

#include <cstdint>
#include <string>
#include <vector>
#include <memory>
#include <functional>

struct PlatformContext {
    int width = 640;
    int height = 448;
    std::string title;
    int target_fps = 30;
};

class PlatformTexture {
public:
    virtual ~PlatformTexture() = default;
};

class Platform {
public:
    virtual ~Platform() = default;

    virtual bool init(const PlatformContext& ctx) = 0;
    virtual void shutdown() = 0;
    virtual std::unique_ptr<PlatformTexture> createTexture(int w, int h) = 0;
    virtual void destroyTexture(PlatformTexture* tex) = 0;
    virtual void uploadTexture(PlatformTexture* tex, const uint8_t* pixels, int w, int h) = 0;
    virtual void beginFrame() = 0;
    virtual void drawTexture(PlatformTexture* tex,
                             int srcW, int srcH,
                             int dstX, int dstY, int dstW, int dstH) = 0;
    virtual void drawText(const char* text, int x, int y, int fontSize,
                          uint8_t r, uint8_t g, uint8_t b, uint8_t a) = 0;
    virtual void clearBackground(uint8_t r, uint8_t g, uint8_t b, uint8_t a) = 0;
    virtual void endFrame() = 0;
    virtual bool shouldClose() const = 0;
    virtual int getFPS() const = 0;
    virtual int getWidth()  const = 0;
    virtual int getHeight() const = 0;
    virtual bool exportPNG(const char* path) = 0;
    virtual void waitForFrame() = 0;

    // Error reporting (for init failures)
    virtual const char* error() const { return "unknown"; }

    // Set the current render texture (null platform specific, but in base for convenience)
    virtual void setTexture(PlatformTexture* p) { (void)p; }
};

// Factory function — creates the appropriate platform for this build.
std::unique_ptr<Platform> createPlatform();
