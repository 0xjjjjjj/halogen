// macOS halogen-render platform: no EGL here, and --dump-frames writes the CPU frame itself.

#include "platform.h"

#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

namespace
{
class CpuTexture : public PlatformTexture
{
public:
    std::vector<uint8_t> rgba;
    int w = 0, h = 0;
};

class CpuPlatform : public Platform
{
public:
    bool init(const PlatformContext &ctx) override
    {
        m_w = ctx.width;
        m_h = ctx.height;
        std::fprintf(stdout, "[null] CPU platform initialized (no GPU API)\n");
        return true;
    }
    void shutdown() override {}

    std::unique_ptr<PlatformTexture> createTexture(int w, int h) override
    {
        auto tex = std::make_unique<CpuTexture>();
        tex->w = w;
        tex->h = h;
        tex->rgba.assign(size_t(w) * size_t(h) * 4, 0);
        return tex;
    }
    void destroyTexture(PlatformTexture *) override {}
    void uploadTexture(PlatformTexture *p, const uint8_t *pixels, int w, int h) override
    {
        auto *tex = static_cast<CpuTexture *>(p);
        tex->w = w;
        tex->h = h;
        tex->rgba.assign(pixels, pixels + size_t(w) * size_t(h) * 4);
    }
    void beginFrame() override {}
    void drawTexture(PlatformTexture *, int, int, int, int, int, int) override {}
    void drawText(const char *, int, int, int, uint8_t, uint8_t, uint8_t, uint8_t) override {}
    void clearBackground(uint8_t, uint8_t, uint8_t, uint8_t) override {}
    void endFrame() override {}
    bool shouldClose() const override { return false; }
    int getFPS() const override { return 0; }
    int getWidth() const override { return m_w; }
    int getHeight() const override { return m_h; }

    bool exportPNG(const char *path) override
    {
        if (!m_currentTex || m_currentTex->rgba.empty())
            return false;
        std::string ppmPath = path;
        size_t dot = ppmPath.rfind('.');
        if (dot != std::string::npos)
            ppmPath.replace(dot, 4, ".ppm");
        std::ofstream out(ppmPath, std::ios::binary);
        if (!out)
            return false;
        const int w = m_currentTex->w, h = m_currentTex->h;
        out << "P6\n" << w << " " << h << "\n255\n";
        for (size_t i = 0; i + 3 < m_currentTex->rgba.size(); i += 4)
            out.write(reinterpret_cast<const char *>(&m_currentTex->rgba[i]), 3);
        return true;
    }

    void waitForFrame() override { std::this_thread::sleep_for(std::chrono::milliseconds(33)); }
    const char *error() const override { return "none"; }
    void setTexture(PlatformTexture *p) override { m_currentTex = static_cast<CpuTexture *>(p); }

private:
    int m_w = 640;
    int m_h = 448;
    CpuTexture *m_currentTex = nullptr;
};
} // namespace

std::unique_ptr<Platform> createPlatform()
{
    return std::make_unique<CpuPlatform>();
}
