// HALOGEN_GPU_DRAW textures on the GPU: upload once per id, sample with the draw's GS state.
#include "gpu_draw.h"

#include "command_buffer.hpp"
#include "gpu_draw_spv.h"
#include "gpu_draw_tex_spv.h"
#include "image.hpp"
#include "shader.hpp"

#include <algorithm>
#include <cstdlib>
#include <vector>

using namespace Vulkan;

namespace gpudraw
{
namespace
{
    bool texOn()
    {
        static const int on = [] {
            const char *s = std::getenv("HALOGEN_GPU_DRAW_TEX");
            return s && std::atoi(s) == 0 ? 0 : 1;
        }();
        return on != 0;
    }
    bool lightOn() // HALOGEN_GPU_DRAW_LIGHT=0: the texel as is (the renderer before vertex colours)
    {
        static const bool on = [] {
            const char *s = std::getenv("HALOGEN_GPU_DRAW_LIGHT");
            return !(s && std::atoi(s) == 0);
        }();
        return on;
    }
    uint64_t bits(uint64_t v, int lo, int n) { return (v >> lo) & ((1ull << n) - 1ull); }

    // Scale2x (EPX): each texel becomes 2x2, corners follow matching neighbours (diagonal edges)
    std::vector<uint32_t> scale2x(const std::vector<uint32_t> &src, uint32_t w, uint32_t h)
    {
        std::vector<uint32_t> out(size_t(w) * h * 4u);
        auto at = [&](int x, int y) {
            x = std::min(std::max(x, 0), int(w) - 1);
            y = std::min(std::max(y, 0), int(h) - 1);
            return src[size_t(y) * w + x];
        };
        for (int y = 0; y < int(h); ++y)
            for (int x = 0; x < int(w); ++x)
            {
                const uint32_t p = at(x, y), a = at(x, y - 1), b = at(x + 1, y), c = at(x - 1, y), d = at(x, y + 1);
                uint32_t e0 = p, e1 = p, e2 = p, e3 = p;
                if (c == a && c != d && a != b) e0 = a;
                if (a == b && a != c && b != d) e1 = b;
                if (d == c && d != b && c != a) e2 = c;
                if (b == d && b != a && d != c) e3 = d;
                const size_t o = size_t(y) * 2u * (w * 2u) + size_t(x) * 2u;
                out[o] = e0;
                out[o + 1] = e1;
                out[o + w * 2u] = e2;
                out[o + w * 2u + 1] = e3;
            }
        return out;
    }

    bool hudUpscale()
    {
        static const bool on = [] { const char *s = std::getenv("HALOGEN_HUD_UPSCALE"); return s && std::atoi(s) != 0; }();
        return on;
    }
}

namespace
{
    uint64_t imageBytes(const ImageHandle &h) { return h ? uint64_t(h->get_width()) * h->get_height() * 4u : 0u; }
    void eraseTexture(MeshCache &cache, uint64_t id)
    {
        if (auto it = cache.textures.find(id); it != cache.textures.end())
        { // Granite keeps the image alive until the frames that sample it are done
            cache.texBytes -= imageBytes(it->second);
            cache.textures.erase(it);
        }
        if (auto it = cache.hudUp.find(id); it != cache.hudUp.end())
        {
            cache.upBytes -= imageBytes(it->second);
            cache.hudUp.erase(it);
        }
    }
}

void uploadTextures(Device &device, MeshCache &cache, const enginedraw::GpuFrame &frame)
{
    if (!cache.textures.count(0))
    { // texture 0 = white; the HUD pass binds it for untextured primitives even with HALOGEN_GPU_DRAW_TEX=0
        const uint32_t white = 0x80FFFFFFu;
        ImageInitialData init{&white, 1, 1};
        auto img = device.create_image(ImageCreateInfo::immutable_2d_image(1, 1, VK_FORMAT_R8G8B8A8_UNORM), &init);
        if (img) cache.textures[0] = img; // never a null handle: every lookup dereferences it
    }
    for (uint64_t id : frame.texDropped) // the tap dropped them; a re-send comes in `textures` below
        if (id) eraseTexture(cache, id), ++cache.texDropped;
    if (!texOn()) return;
    for (const auto &t : frame.textures)
    {
        if (!t.id || !t.w || !t.h || t.rgba.size() != size_t(t.w) * t.h || cache.textures.count(t.id)) continue;
        ImageInitialData init{t.rgba.data(), t.w, t.h};
        auto img = device.create_image(ImageCreateInfo::immutable_2d_image(t.w, t.h, VK_FORMAT_R8G8B8A8_UNORM), &init);
        if (!img)
        { // out of device memory: draws use white until the tap hands it over again
            ++cache.texFailed;
            cache.failedTex.push_back(t.id);
            continue;
        }
        cache.texBytes += imageBytes(img);
        cache.textures[t.id] = img;
        if (!hudUpscale() || t.w > 512 || t.h > 512) continue;
        bool hud = false;
        for (const auto &p : frame.hud.prims) hud = hud || p.texId == t.id;
        if (!hud) continue;
        const std::vector<uint32_t> x4 = scale2x(scale2x(t.rgba, t.w, t.h), t.w * 2u, t.h * 2u);
        ImageInitialData up{x4.data(), t.w * 4u, t.h * 4u};
        auto upImg = device.create_image(
            ImageCreateInfo::immutable_2d_image(t.w * 4u, t.h * 4u, VK_FORMAT_R8G8B8A8_UNORM), &up);
        if (!upImg) continue; // the 1x texture is drawn instead
        cache.upBytes += imageBytes(upImg);
        cache.hudUp[t.id] = upImg;
    }
}

Program *texturedProgram(Device &device, bool skinned)
{
    if (!texOn()) return nullptr;
    ResourceLayout vl{}, fl{};
    vl.input_mask = skinned ? 0x3Fu : 0x27u;
    vl.output_mask = 0x7u;
    vl.push_constant_size = skinned ? 48 : 96;
    vl.sets[0].storage_buffer_mask = 1u; // palette and light rows (world draws: lights only)
    vl.sets[0].meta[0].array_size = 1;
    fl.input_mask = 0x7u;
    fl.output_mask = 0x1u;
    fl.push_constant_size = 128;
    fl.sets[1].sampled_image_mask = 1u;
    fl.sets[1].fp_mask = 1u;
    fl.sets[1].meta[0].array_size = 1;
    const uint32_t *vs = skinned ? kGpuDrawSkinVert : kGpuDrawVert;
    const size_t vsz = skinned ? sizeof(kGpuDrawSkinVert) : sizeof(kGpuDrawVert);
    return device.request_program(vs, vsz, kGpuDrawTexFrag, sizeof(kGpuDrawTexFrag), &vl, &fl);
}

bool envEnabled()
{
    static const bool on = [] { const char *v = std::getenv("HALOGEN_GPU_DRAW_ENV"); return !v || std::atoi(v) != 0; }();
    return on;
}

bool bindDrawState(CommandBuffer &cmd, const MeshCache &cache, const enginedraw::GpuFrame::Draw &d)
{
    const struct { const enginetex::DrawState &st; } s{d.tex};
    auto t = cache.textures.find(s.st.texId);
    const bool textured = s.st.texId && t != cache.textures.end();
    if (!s.st.texId) ++stats().untex;
    else if (!textured) ++stats().white; // texture not on the host yet: drawn white this frame
    if (!textured) t = cache.textures.find(0);
    if (t == cache.textures.end() || !t->second) return false;
    const bool linear = bits(s.st.tex1, 5, 1) != 0;
    cmd.set_texture(1, 0, t->second->get_view(), linear ? StockSampler::LinearWrap : StockSampler::NearestWrap);
    struct { int32_t mode[4]; float blend[4]; } fp{}; // 32 bytes at 96: Granite pushes 128 at most
    const uint64_t tex0 = s.st.tex0, test = s.st.test, alpha = s.st.alpha;
    fp.mode[0] = (textured ? 1 : 0) | int(bits(tex0, 34, 1)) << 1 | int(bits(tex0, 35, 2)) << 2 |
                 int(bits(test, 0, 1)) << 4 | int(bits(s.st.clamp, 0, 2) == 1 || bits(s.st.clamp, 0, 2) == 2) << 5 |
                 int(bits(s.st.clamp, 2, 2) == 1 || bits(s.st.clamp, 2, 2) == 2) << 6 | (lightOn() ? 0 : 128);
    fp.mode[1] = int(bits(test, 1, 3));
    fp.mode[2] = int(bits(test, 4, 8));
    fp.mode[3] = int(bits(test, 12, 2));
    // GS blend ((A - B) * C >> 7) + D, A/B/D: 0 Cs, 1 Cd, 2 zero; C: 0 As, 1 Ad, 2 FIX
    const uint32_t A = uint32_t(bits(alpha, 0, 2)), B = uint32_t(bits(alpha, 2, 2)), C = uint32_t(bits(alpha, 4, 2));
    const uint32_t D = uint32_t(bits(alpha, 6, 2));
    fp.blend[0] = float(bits(alpha, 32, 8)) / 128.0f;
    fp.blend[1] = C == 2 ? 1.0f : 0.0f;
    if (textured) fp.blend[2] = float(s.st.ox), fp.blend[3] = float(s.st.oy); // the decode's crop origin
    const bool abe = (s.st.prim & 0x40u) != 0;
    bool on = abe;
    VkBlendFactor src = VK_BLEND_FACTOR_ONE, dst = VK_BLEND_FACTOR_ZERO;
    VkBlendOp op = VK_BLEND_OP_ADD;
    if (abe)
    {
        if (A == 0 && B == 1 && D == 1) { src = VK_BLEND_FACTOR_SRC_ALPHA; dst = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA; }
        else if (A == 0 && B == 2 && D == 1) { src = VK_BLEND_FACTOR_SRC_ALPHA; dst = VK_BLEND_FACTOR_ONE; }
        else if (A == 1 && B == 0 && D == 0) { src = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA; dst = VK_BLEND_FACTOR_SRC_ALPHA; }
        else if (A == 0 && B == 2 && D == 2) { src = VK_BLEND_FACTOR_SRC_ALPHA; dst = VK_BLEND_FACTOR_ZERO; }
        else if (A == 1 && B == 2 && D == 0 && C == 0 && envEnabled())
        { // Cd * As + Cs: the 0x220 base pass over its env map (texel alpha = shine)
            src = VK_BLEND_FACTOR_ONE;
            dst = VK_BLEND_FACTOR_SRC_ALPHA;
        }
        else if (A == 2 && B == 0 && D == 1)
        {
            src = VK_BLEND_FACTOR_SRC_ALPHA;
            dst = VK_BLEND_FACTOR_ONE;
            op = VK_BLEND_OP_REVERSE_SUBTRACT;
        }
        else if (A == B || (A == 2 && B == 2)) on = false; // (X - X) * C + D: D only, D = Cs here
        else on = false;
    }
    cmd.set_blend_enable(on);
    if (on)
    {
        cmd.set_blend_factors(src, VK_BLEND_FACTOR_ZERO, dst, VK_BLEND_FACTOR_ONE);
        cmd.set_blend_op(op, VK_BLEND_OP_ADD);
    }
    // GS Z writes follow ZBUF.ZMSK, not ABE: blended skin ((Cd-Cs)As+Cs, texel alpha 0) writes Z on the GS
    const uint32_t zk = enginetex::DrawState::kZKnown, zm = enginetex::DrawState::kZMask;
    const bool zwrite = (s.st.prim & zk) ? !(s.st.prim & zm) : (!on || (A == 1 && B == 2 && D == 0 && C == 0));
    cmd.set_depth_test(true, zwrite);
    cmd.push_constants(&fp, 96, sizeof(fp));
    return true;
}
}
