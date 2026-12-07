// Platform implementation backed by Raylib/GLFW.
// Used by halogen and halogen-gui builds.

#include "platform.h"
#include <raylib.h>
#include <cstdlib>
#include <cstdio>

// ---------------------------------------------------------------------------
// RaylibTexture — wraps a Raylib Texture2D + Image
// ---------------------------------------------------------------------------
class RaylibTexture : public PlatformTexture {
public:
    Texture2D texture = {};
    Image     image   = {};
};

// ---------------------------------------------------------------------------
// RaylibPlatform
// ---------------------------------------------------------------------------
class RaylibPlatform : public Platform {
public:
    bool init(const PlatformContext& ctx) override {
        InitWindow(ctx.width, ctx.height, ctx.title.c_str());
        SetTargetFPS(ctx.target_fps);
        m_w = ctx.width;
        m_h = ctx.height;
        return true;
    }

    void shutdown() override {
        CloseWindow();
    }

    std::unique_ptr<PlatformTexture> createTexture(int w, int h) override {
        auto tex = std::make_unique<RaylibTexture>();
        uint8_t* data = (uint8_t*)calloc(w * h * 4, 1);
        if (!data) return nullptr;
        tex->image = { data, (int)w, (int)h, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8 };
        tex->texture = LoadTextureFromImage(tex->image);
        return tex;
    }

    void destroyTexture(PlatformTexture* p) override {
        auto* tex = static_cast<RaylibTexture*>(p);
        UnloadTexture(tex->texture);
        free(tex->image.data);
    }

    void uploadTexture(PlatformTexture* p, const uint8_t* pixels, int w, int h) override {
        auto* tex = static_cast<RaylibTexture*>(p);
        // Update the backing image data
        if (tex->image.data) free(tex->image.data);
        uint8_t* copy = (uint8_t*)malloc(w * h * 4);
        if (!copy) return;
        memcpy(copy, pixels, w * h * 4);
        tex->image.data = copy;
        tex->image.width = w;
        tex->image.height = h;
        // Reload texture with new data
        UnloadTexture(tex->texture);
        tex->texture = LoadTextureFromImage(tex->image);
    }

    void beginFrame() override {
        BeginDrawing();
    }

    void drawTexture(PlatformTexture* p, int srcW, int srcH,
                     int dstX, int dstY, int dstW, int dstH) override {
        auto* tex = static_cast<RaylibTexture*>(p);
        Rectangle srcRect{ 0.0f, 0.0f, (float)srcW, (float)srcH };
        Rectangle dstRect{ (float)dstX, (float)dstY, (float)dstW, (float)dstH };
        DrawTexturePro(tex->texture, srcRect, dstRect, Vector2{0, 0}, 0.0f, WHITE);
    }

    void drawText(const char* text, int x, int y, int fontSize,
                  uint8_t r, uint8_t g, uint8_t b, uint8_t a) override {
        Color c{ (int)r, (int)g, (int)b, (int)a };
        DrawText(text, x, y, fontSize, c);
    }

    void clearBackground(uint8_t r, uint8_t g, uint8_t b, uint8_t a) override {
        Color c{ (int)r, (int)g, (int)b, (int)a };
        ClearBackground(c);
    }

    void endFrame() override {
        EndDrawing();
    }

    bool shouldClose() const override { return WindowShouldClose(); }
    int  getFPS()   const override { return GetFPS(); }
    int  getWidth() const override { return GetScreenWidth(); }
    int  getHeight()const override { return GetScreenHeight(); }

    bool exportPNG(const char* path) override {
        // Capture the screen buffer to an Image and export
        Color* pixels = GetTextureData(GetRenderTextureMonitor());
        // Actually, use GetScreenData for simplicity
        Image screen = GetScreenData();
        bool ok = false;
        if (screen.data) {
            ok = ExportImage(screen, path);
            UnloadImage(screen);
        }
        return ok;
    }

    void waitForFrame() override {
        // Raylib handles FPS limiting internally via SetTargetFPS
        // but we also want a small sleep to avoid busy-waiting the dispatch thread
        std::this_thread::sleep_for(std::chrono::milliseconds(16));
    }

private:
    int m_w = 0, m_h = 0;
};

// ---------------------------------------------------------------------------
// Factory
// ---------------------------------------------------------------------------
std::unique_ptr<Platform> createPlatform() {
    return std::make_unique<RaylibPlatform>();
}
