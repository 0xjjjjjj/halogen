// Native VU1 world programs 0x230 and 0x220: same memory writes and XGKICK bytes as the microcode.
#include "vu_world.h"
#include "engine_draw.h"
#include "engine_tex.h"
#include "cave_prof.h"
#include "runtime/ps2_vu1.h"
#include "runtime/ps2_vu1_thread.h"

#include <cfenv>
#include "runtime/ps2_round.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <chrono>
#include <cstring>
#include <map>
#include <limits>
// SSE4.1 intrinsics; on ARM64 builds the same names come from sse2neon via
// USE_SSE2NEON (item 39c, docs/port-arm64.md blocker 2).
#if defined(USE_SSE2NEON)
#include "sse2neon.h"
#else
#include <smmintrin.h>
#endif

#if defined(_WIN32) && defined(__x86_64__)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h> // TLS slot of the flag accumulators
#include <intrin.h>
#endif

extern const uint8_t *g_halogenVu1Code; // set by the vendor VU1 before each native call

namespace vuworld
{
uint64_t g_paths[8]; // path counters: 0x220 one-bone, two-bone, three-bone, four-bone switches
uint64_t g_varBail = 0; // [tmp] r6.39j: 0x220 kicks taking the variant at 0x21d8 (flag word != 0)
uint64_t g_varBailMulti = 0; // [tmp] r6.39j: variant kicks needing the multi-bone handler at 0x2510 (not ported)
uint64_t g_varBailCull = 0; // [tmp] r6.39j: variant kicks entering a cull pass at 0x2670/0x2788 (not ported)
namespace
{
    constexpr uint32_t kQwords = 0x400u; // VU1 data memory is 1024 qwords

    __attribute__((always_inline)) inline float norm(float v) // operand clamp: denormal -> signed 0, inf/nan -> signed max
    {
        uint32_t b;
        std::memcpy(&b, &v, 4);
        const uint32_t e = (b >> 23) & 0xFFu;
        if (e == 0u) b &= 0x80000000u;
        else if (e == 0xFFu) b = (b & 0x80000000u) | 0x7F7FFFFFu;
        std::memcpy(&v, &b, 4);
        return v;
    }
    __attribute__((always_inline)) inline bool normal(float v) // normal and below FLT_MAX: a result at max may be a clamped overflow
    {
        uint32_t b;
        std::memcpy(&b, &v, 4);
        const uint32_t e = (b >> 23) & 0xFFu;
        return e != 0u && e != 0xFFu && (b & 0x7FFFFFFFu) != 0x7F7FFFFFu;
    }
    // Flag accumulators of the running program: VU0 runs on the EE thread, VU1 on the VU1 thread
#if defined(_WIN32) && defined(__x86_64__)
    // mingw thread_local is emulated (a pthread call per access, ~12x the 0xc0 loop): one TEB slot read
    struct VuFlags { uint32_t sticky = 0, di = 0, diSticky = 0; };
    const DWORD g_flagSlot = TlsAlloc();
    __attribute__((noinline)) VuFlags &vuFlagsNew()
    {
        VuFlags *f = new VuFlags; // one per thread that runs VU programs, kept for the process
        TlsSetValue(g_flagSlot, f);
        return *f;
    }
    __attribute__((always_inline)) inline VuFlags &vuFlags()
    {
        void *p = g_flagSlot < 64u ? reinterpret_cast<void *>(__readgsqword(0x1480u + g_flagSlot * 8u))
                                   : TlsGetValue(g_flagSlot);
        return __builtin_expect(p != nullptr, 1) ? *static_cast<VuFlags *>(p) : vuFlagsNew();
    }
#define g_sticky (vuFlags().sticky)
#define g_di (vuFlags().di)
#define g_diSticky (vuFlags().diSticky)
#else
    thread_local uint32_t g_sticky = 0, g_di = 0, g_diSticky = 0;
#endif
    __attribute__((noinline)) float fin(float host, long double exact) // FMAC result rule of the interpreter
    {
        const long double m = std::fabs(exact);
        const bool neg = std::signbit(exact);
        if (neg) g_sticky |= 2u;
        if (m == 0.0L || m < static_cast<long double>(std::numeric_limits<float>::min()))
        {
            g_sticky |= m == 0.0L ? 1u : 5u;
            return neg ? -0.0f : 0.0f;
        }
        if (m > static_cast<long double>(std::numeric_limits<float>::max()))
        {
            g_sticky |= 8u;
            return neg ? -std::numeric_limits<float>::max() : std::numeric_limits<float>::max();
        }
        return host;
    }
    __attribute__((always_inline)) inline float mark(float r) // normal result: only the sign flag can be set
    {
        if (std::signbit(r)) g_sticky |= 2u;
        return r;
    }
    __attribute__((always_inline)) inline float add(float a, float b)
    {
        a = norm(a); b = norm(b);
        const float r = a + b; // a normal host result needs no exact check
        if (normal(r)) return mark(r);
        if (a == -b) // exact zero; x87 and MXCSR share the rounding mode, so r's sign is fin's
        {
            g_sticky |= std::signbit(r) ? 3u : 1u;
            return r;
        }
        return fin(r, static_cast<long double>(a) + b);
    }
    __attribute__((always_inline)) inline float mul(float a, float b)
    {
        a = norm(a); b = norm(b);
        const float r = a * b;
        if (normal(r)) return mark(r);
        if (a == 0.0f || b == 0.0f) // exact zero (operands finite after norm): fin's result inline
        {
            const bool neg = std::signbit(a) != std::signbit(b);
            g_sticky |= neg ? 3u : 1u;
            return neg ? -0.0f : 0.0f;
        }
        return fin(r, static_cast<long double>(a) * b);
    }
    __attribute__((noinline)) void prodStickySlow(float a, float b) // product Z/S/U/O go to sticky
    {
        const long double e = static_cast<long double>(a) * b, m = std::fabs(e);
        if (std::signbit(e)) g_sticky |= 2u;
        if (m == 0.0L) g_sticky |= 1u;
        else if (m < static_cast<long double>(std::numeric_limits<float>::min())) g_sticky |= 5u;
        else if (m > static_cast<long double>(std::numeric_limits<float>::max())) g_sticky |= 8u;
    }
    __attribute__((always_inline)) inline void prodSticky(float p, float a, float b)
    {
        if (normal(p) && std::fabs(p) != std::numeric_limits<float>::max())
        {
            if (std::signbit(p)) g_sticky |= 2u;
        }
        else
            prodStickySlow(a, b);
    }
    __attribute__((always_inline)) inline float madd(float acc, float a, float b)
    {
        acc = norm(acc); a = norm(a); b = norm(b);
        if ((a == 0.0f || b == 0.0f) && acc != 0.0f) // exact zero product: sticky Z (+S), sum = acc
        {
            g_sticky |= std::signbit(a) != std::signbit(b) ? 3u : 1u;
            return mark(acc);
        }
        const float p = a * b, r = acc + p;
        prodSticky(p, a, b);
        // a product at FLT_MAX may be a clamped overflow: then the exact sum decides (clamp to max)
        if (normal(r) && normal(p) && std::fabs(p) != std::numeric_limits<float>::max()) return mark(r);
        return fin(r, static_cast<long double>(acc) + static_cast<long double>(a) * b);
    }
    // MAC/status as the interpreter leaves them: last FMAC op's lanes (dest mask xyzw = 8,4,2,1)
    void setFlags(VU1State &st, const float *last, uint32_t dest)
    {
        uint32_t mac = 0, cur = 0;
        for (int c = 0; c < 4; ++c)
        {
            const uint32_t lane = 8u >> c;
            if (!(dest & lane)) continue;
            uint32_t f = std::signbit(last[c]) ? 2u : 0u;
            if (last[c] == 0.0f) f |= 1u;
            if (std::fabs(last[c]) == std::numeric_limits<float>::max()) f |= 8u;
            if (f & 1u) mac |= lane;
            if (f & 2u) mac |= lane << 4;
            if (f & 8u) mac |= lane << 12;
            cur |= f;
        }
        st.mac = mac;
        st.status = (st.status & 0xFC0u) | (g_sticky << 6) | cur | g_di | (g_diSticky << 6);
    }
    float divq(float num, float den) // DIV: normalized operands, max on divide by zero
    {
        num = norm(num); den = norm(den);
        g_di = 0u;
        if (den == 0.0f)
        {
            g_di = num == 0.0f ? 0x10u : 0x20u;
            g_diSticky |= g_di;
            return std::signbit(num) != std::signbit(den) ? -std::numeric_limits<float>::max()
                                                          : std::numeric_limits<float>::max();
        }
        float r = num / den;
        uint32_t b;
        std::memcpy(&b, &r, 4);
        const uint32_t e = (b >> 23) & 0xFFu;
        if (e == 0u) b &= 0x80000000u;
        else if (e == 0xFFu) b = (b & 0x80000000u) | 0x7F7FFFFFu;
        std::memcpy(&r, &b, 4);
        return r;
    }
    struct Mem
    {
        uint8_t *d;
        uint32_t *q(uint32_t a) { return reinterpret_cast<uint32_t *>(d + (a & (kQwords - 1u)) * 16u); }
        int32_t iw(uint32_t a, int lane) // ILW: low 16 bits of the lane
        {
            return static_cast<int16_t>(q(a)[lane] & 0xFFFFu);
        }
        void ld(uint32_t a, float *v, int lanes) { std::memcpy(v, q(a), static_cast<size_t>(lanes) * 4u); }
        void st(uint32_t a, const float *v) { std::memcpy(q(a), v, 16u); }
    };
    float fromInt(int32_t i)
    {
        float f;
        std::memcpy(&f, &i, 4);
        return f;
    }
    uint32_t gifBytes(Mem &m, uint32_t start, std::vector<uint8_t> &gif) // walk tags like PATH1
    {
        uint32_t a = start, total = 0;
        for (int guard = 0; guard < 64; ++guard)
        {
            uint64_t lo;
            std::memcpy(&lo, m.q(a), 8);
            const uint32_t nloop = lo & 0x7FFFu, flg = (lo >> 58) & 3u;
            uint32_t nreg = (lo >> 60) & 0xFu;
            if (nreg == 0u) nreg = 16u;
            uint32_t n = flg == 0u ? nloop * nreg : flg == 1u ? (nloop * nreg + 1u) / 2u : nloop;
            if ((a & (kQwords - 1u)) + n + 1u <= kQwords) // no wrap: one insert per tag
            {
                const uint8_t *p = reinterpret_cast<const uint8_t *>(m.q(a));
                gif.insert(gif.end(), p, p + (n + 1u) * 16u);
            }
            else
                for (uint32_t k = 0; k <= n; ++k)
                {
                    const uint8_t *p = reinterpret_cast<const uint8_t *>(m.q(a + k));
                    gif.insert(gif.end(), p, p + 16);
                }
            a += n + 1u;
            total += n + 1u;
            if ((lo >> 15) & 1u) break;
        }
        return total;
    }


    struct V // one VF register
    {
        float l[4];
    };
    V ldv(Mem &m, uint32_t a, int lanes, V keep)
    {
        m.ld(a, keep.l, lanes);
        return keep;
    }
    float maxf(float a, float b) { a = norm(a); b = norm(b); return a > b ? a : b; }
    float minf(float a, float b) { a = norm(a); b = norm(b); return a < b ? a : b; }
    float rsqrtq(float num, float rad) // RSQRT Q, num / sqrt(|rad|)
    {
        num = norm(num); rad = norm(rad);
        const float den = std::sqrt(std::fabs(rad));
        uint32_t di = rad < 0.0f ? 0x10u : 0u;
        float r;
        if (den == 0.0f)
        {
            di = num == 0.0f ? 0x10u : 0x20u;
            r = std::signbit(num) ? -std::numeric_limits<float>::max() : std::numeric_limits<float>::max();
        }
        else
            r = divq(num, den);
        g_di = di;
        g_diSticky |= di;
        return r;
    }
    __attribute__((always_inline)) inline float sub(float a, float b)
    {
        a = norm(a); b = norm(b);
        const float r = a - b;
        if (normal(r)) return mark(r);
        if (a == b) // exact zero (SUB vf, vf0, vf0 and friends): fin's result inline, as in add
        {
            g_sticky |= std::signbit(r) ? 3u : 1u;
            return r;
        }
        return fin(r, static_cast<long double>(a) - b);
    }
    float itof(float raw, float scale)
    {
        int32_t iv;
        std::memcpy(&iv, &raw, 4);
        return static_cast<float>(iv) / scale;
    }
    uint32_t slot(Mem &m, uint32_t a, int lane, uint32_t out)
    {
        return static_cast<uint32_t>(m.iw(a, lane) + static_cast<int32_t>(out));
    }


    // Cull (vi11 != 0): ADC when this or the 2 prior vertices exceed +-1000 in x/y or -z (CLIP)
    struct CullOut
    {
        float consts[4], last[4];
        uint32_t ptr, clip;
        int32_t w16, isw;
    };
    bool cullCore(Mem &m, uint32_t first, uint32_t stride, int32_t cnt, CullOut &o)
    {
        if (cnt < 2) return false;
        const float c13[4] = {526336.0f, 526336.0f, std::ldexp(1.0f, 65), 1000.0f};
        uint32_t limitBits;
        std::memcpy(&limitBits, &c13[3], 4);
        const int32_t limit = static_cast<int32_t>(limitBits & 0x7FFFFFFFu);
        auto exceeds = [limit](float v, uint32_t sign) {
            uint32_t b;
            std::memcpy(&b, &v, 4);
            b ^= sign;
            int32_t o2;
            std::memcpy(&o2, &b, 4);
            return o2 > limit;
        };
        uint32_t clip = 0; // FCSET 0
        auto doClip = [&](const float *v) {
            uint32_t f = 0;
            for (int c = 0; c < 3; ++c)
            {
                if (exceeds(v[c], 0u)) f |= 1u << (2 * c);
                if (exceeds(v[c], 0x80000000u)) f |= 2u << (2 * c);
            }
            clip = ((clip << 6) | f) & 0xFFFFFFu;
        };
        auto centred = [&](uint32_t a, float *v, int32_t &w16) {
            m.ld(a, v, 4);
            uint32_t wb;
            std::memcpy(&wb, &v[3], 4);
            w16 = static_cast<int16_t>(wb & 0xFFFFu);
            for (int c = 0; c < 3; ++c) v[c] = sub(v[c], c13[c]);
        };
        auto isw = [&](uint32_t a, int32_t vi) {
            const uint32_t val = static_cast<uint16_t>(vi & 0xFFFF);
            std::memcpy(m.q(a) + 3, &val, 4);
        };
        float v[4];
        int32_t w16;
        uint32_t a = first;
        centred(a, v, w16);
        doClip(v);
        int32_t prevW = w16;
        for (int32_t i = 1; i < cnt; ++i)
        {
            a += stride;
            const int32_t hit = (clip & 0x02FBEFu) != 0u ? 1 : 0;
            centred(a, v, w16);
            const int32_t vi1 = (hit + 0x7FFF) | prevW;
            prevW = w16;
            doClip(v);
            isw(a - stride, vi1);
        }
        const int32_t hit = (clip & 0x02FBEFu) != 0u ? 1 : 0;
        isw(a, (hit + 0x7FFF) | prevW);
        std::memcpy(o.consts, c13, 16);
        std::memcpy(o.last, v, 16);
        o.ptr = a + stride;
        o.clip = clip;
        o.w16 = prevW;
        o.isw = static_cast<int16_t>(((hit + 0x7FFF) | prevW) & 0xFFFF);
        return true;
    }
    // 0x230 cull pass (code 0x2d38/0x2fe8): XYZ at out+2, 3-qword records, registers vf13/vf14
    bool cullPass(Mem &m, uint32_t out, uint32_t tagAddr, VU1State &st)
    {
        CullOut o{};
        if (!cullCore(m, out + 2u, 3u, m.iw(tagAddr, 0) & 0x1FF, o)) return false;
        std::memcpy(st.vf[13], o.consts, 16);
        std::memcpy(st.vf[14], o.last, 16);
        st.vi[4] = 0;
        st.vi[5] = static_cast<int16_t>(o.ptr);
        st.vi[6] = static_cast<int16_t>(o.w16);
        st.vi[1] = o.isw;
        st.clip = o.clip;
        st.i = 1000.0f;
        return true;
    }

    // 0x230 lit: 4 point lights (SoA vf6-8, colours vf9-12), optional N.L; mirrors loop 0x2978
    void run230Lit(VU1State &st, Mem &m, uint32_t top, uint32_t n, uint32_t out)
    {
        V vf[32];
        std::memcpy(vf, st.vf, sizeof(vf));
        vf[0] = V{{0, 0, 0, 1}};
        V &vf16 = vf[16];
        vf16 = ldv(m, 1020u, 4, vf16);
        float accw = add(vf[9].l[3], vf[10].l[3]); // ACC.w chain at 0x28d0-0x28f0
        accw = madd(accw, vf[11].l[3], 1.0f);
        accw = madd(accw, vf[12].l[3], 1.0f);
        accw = madd(accw, vf16.l[3], 1.0f);
        V &vf13 = vf[13];
        vf13.l[3] = 8388608.0f; // 2^23: biased colour floor
        const bool sNeg = std::signbit(static_cast<long double>(norm(accw)) -
                                       static_cast<long double>(vf13.l[3]) * 1.0L);
        const int32_t vi7 = sNeg ? 4 : 0; // FSAND vi7, 2 doubled
        const int32_t vi13 = st.vi[13];
        vf13.l[1] = 8388863.0f; // 2^23 + 255: biased colour ceiling
        vf13.l[0] = 255.0f;     // RSQRT numerator
        V &vf14 = vf[14];
        vf14.l[0] = vf14.l[1] = 526336.0f;
        vf14.l[2] = std::ldexp(1.0f, 65);
        const V zero{{0, 0, 0, 0}};
        V &vf17 = vf[17], &vf19 = vf[19], &vf20 = vf[20], &vf21 = vf[21], &vf22 = vf[22], &vf23 = vf[23];
        V &vf24 = vf[24], &vf25 = vf[25], &vf26 = vf[26], &vf27 = vf[27], &vf28 = vf[28], &vf29 = vf[29];
        vf17 = vf20 = vf22 = vf23 = vf24 = zero;
        int32_t oVi2 = 0, oVi8 = 0, oVi9 = 0, oVi10 = 0, oVi12 = st.vi[12];
        for (int c = 0; c < 3; ++c) vf19.l[c] = vf21.l[c] = 0.0f;
        vf25.l[2] = 0.0f;
        float acc[4] = {0, 0, 0, 0};
        float q = 1.0f;
        const V &m1 = vf[1], &m2 = vf[2], &m3 = vf[3], &m4 = vf[4], &vf5 = vf[5], &vf15 = vf[15];
        const V &vf18 = vf[18];
        uint32_t vi1 = top, vi5 = top + n, vi6 = top + 2u * n;
        const uint32_t vi4 = top + n + 2u;
        do
        {
            int32_t mac = 0;
            for (int c = 0; c < 4; ++c)
            {
                const float a = norm(vf17.l[c]), b = norm(vf5.l[c]);
                if (std::signbit(static_cast<long double>(a) - b)) mac |= 0x80 >> c;
                vf29.l[c] = sub(a, b);
            }
            const uint32_t vi10 = slot(m, vi6, 0, out);
            for (int c = 0; c < 4; ++c) vf25.l[c] = madd(acc[c], m4.l[c], 1.0f);
            const uint32_t vi8 = slot(m, vi6, 1, out);
            vf26 = ldv(m, vi1, 3, vf26);
            ++vi1;
            const uint32_t vi9 = slot(m, vi6, 2, out);
            for (int c = 0; c < 4; ++c) acc[c] = mul(vf[9].l[c], vf20.l[0]);
            for (int c = 0; c < 4; ++c) vf29.l[c] = mul(vf29.l[c], vf15.l[c]);
            int32_t vi2 = mac & vi13;
            for (int c = 0; c < 4; ++c) acc[c] = madd(acc[c], vf[10].l[c], vf20.l[1]);
            for (int c = 0; c < 3; ++c) vf26.l[c] = itof(vf26.l[c], 16.0f);
            for (int c = 0; c < 4; ++c) acc[c] = madd(acc[c], vf[11].l[c], vf20.l[2]);
            ++vi6;
            for (int c = 0; c < 4; ++c) vf29.l[c] = maxf(vf29.l[c], 0.0f);
            for (int c = 0; c < 4; ++c) vf28.l[c] = madd(acc[c], vf[12].l[c], vf20.l[3]);
            for (int c = 0; c < 3; ++c) vf27.l[c] = add(vf19.l[c], vf14.l[c]);
            if (vi2 != vi7)
            { // 0x2c90: normalise light vectors lane by lane, then clamp(N.L) into the attenuation
                int lane = 0;
                while (true)
                {
                    const float qOld = q;
                    vf23.l[lane] = mul(vf23.l[lane], qOld);
                    vf22.l[lane] = mul(vf22.l[lane], qOld);
                    if (lane < 3) q = rsqrtq(vf13.l[0], vf17.l[lane + 1]);
                    if (lane == 0)
                        for (int c = 0; c < 3; ++c) vf19.l[c] = itof(vf21.l[c], 32768.0f);
                    vf24.l[lane] = mul(vf24.l[lane], qOld);
                    const bool more = lane == 0 ? vi2 != 0x80 : lane == 1 ? (vi2 & 0x30) != 0
                                    : lane == 2 ? (vi2 & 0x10) != 0 : false;
                    oVi12 = lane == 0 ? 0x80 : lane == 1 ? (vi2 & 0x30) : (vi2 & 0x10);
                    if (!more) break;
                    if (lane == 1) vi2 = 0x10;
                    ++lane;
                }
                for (int c = 0; c < 4; ++c) vf28.l[c] = add(vf28.l[c], vf16.l[c]);
                for (int c = 0; c < 4; ++c) acc[c] = mul(vf22.l[c], vf19.l[0]);
                for (int c = 0; c < 4; ++c) acc[c] = madd(acc[c], vf23.l[c], vf19.l[1]);
                for (int c = 0; c < 4; ++c) vf24.l[c] = madd(acc[c], vf24.l[c], vf19.l[2]);
                for (int c = 0; c < 4; ++c) vf28.l[c] = maxf(vf28.l[c], vf13.l[3]);
                for (int c = 0; c < 4; ++c) vf24.l[c] = maxf(vf24.l[c], vf18.l[c]);
                for (int c = 0; c < 4; ++c) vf28.l[c] = sub(vf28.l[c], vf16.l[c]);
                for (int c = 0; c < 4; ++c) vf24.l[c] = minf(vf24.l[c], 1.0f);
                for (int c = 0; c < 4; ++c) vf29.l[c] = mul(vf29.l[c], vf24.l[c]);
            }
            for (int c = 0; c < 4; ++c) vf22.l[c] = sub(vf[6].l[c], vf26.l[0]);
            vf19.l[3] = fromInt(static_cast<int16_t>(vi9 & 0xFFFFu));
            for (int c = 0; c < 4; ++c) vf23.l[c] = sub(vf[7].l[c], vf26.l[1]);
            vf17 = ldv(m, vi8 + 1u, 4, vf17);
            for (int c = 0; c < 4; ++c) vf24.l[c] = sub(vf[8].l[c], vf26.l[2]);
            q = divq(1.0f, vf25.l[3]);
            for (int c = 0; c < 4; ++c) vf28.l[c] = add(vf28.l[c], vf16.l[c]);
            vf19 = ldv(m, vi8 + 2u, 3, vf19);
            vf27.l[3] = fromInt(static_cast<int16_t>(vi10 & 0xFFFFu));
            for (int c = 0; c < 4; ++c) acc[c] = mul(vf22.l[c], vf22.l[c]);
            for (int c = 0; c < 4; ++c) acc[c] = madd(acc[c], vf23.l[c], vf23.l[c]);
            m.st(vi9 + 1u, vf17.l);
            for (int c = 0; c < 4; ++c) vf17.l[c] = madd(acc[c], vf24.l[c], vf24.l[c]);
            vf21 = ldv(m, vi5, 3, vf21);
            ++vi5;
            for (int c = 0; c < 4; ++c) vf28.l[c] = minf(vf28.l[c], vf13.l[1]);
            m.st(vi9 + 2u, vf19.l);
            for (int c = 0; c < 4; ++c) acc[c] = mul(m1.l[c], vf26.l[0]);
            m.st(vi10 + 2u, vf27.l);
            for (int c = 0; c < 4; ++c) acc[c] = madd(acc[c], m2.l[c], vf26.l[1]);
            for (int c = 0; c < 3; ++c) vf19.l[c] = mul(vf25.l[c], q);
            q = rsqrtq(vf13.l[0], vf17.l[0]);
            for (int c = 0; c < 4; ++c) vf20.l[c] = minf(vf29.l[c], 1.0f);
            for (int c = 0; c < 4; ++c) acc[c] = madd(acc[c], m3.l[c], vf26.l[2]);
            m.st(vi10 + 1u, vf28.l);
            oVi2 = vi2; oVi8 = static_cast<int32_t>(vi8); oVi9 = static_cast<int32_t>(vi9);
            oVi10 = static_cast<int32_t>(vi10);
        } while ((vi1 & 0xFFFFu) != (vi4 & 0xFFFFu));
        std::memcpy(st.vf[1], vf[1].l, sizeof(float) * 4 * 31);
        std::memcpy(st.acc, acc, sizeof(acc));
        st.q = q;
        st.i = 526336.0f;
        const int32_t vis[16] = {0, static_cast<int32_t>(vi1), oVi2, static_cast<int32_t>(out),
                                 static_cast<int32_t>(vi4), static_cast<int32_t>(vi5), static_cast<int32_t>(vi6), vi7,
                                 oVi8, oVi9, oVi10, st.vi[11], oVi12, st.vi[13], st.vi[14], st.vi[15]};
        for (int k = 1; k < 16; ++k) st.vi[k] = static_cast<int32_t>(static_cast<int16_t>(vis[k] & 0xFFFF));
    }

    Fallback run230(VU1State &st, uint8_t *data, std::vector<uint8_t> &gif)
    {
        Mem m{data};
        const uint32_t top = st.top & 0x3FFu, n = st.itop & 0x3FFu;
        const uint32_t out = top == 0x27Bu ? 0x181u : 0x2FCu; // vi3: output record base
        float vf5[4];
        for (int c = 0; c < 4; ++c) vf5[c] = add(st.vf[5][c], st.vf[5][c]);
        const bool lit = vf5[0] != 0.0f || vf5[1] != 0.0f || vf5[2] != 0.0f || vf5[3] != 0.0f;
        const bool cull = st.vi[11] != 0;
        { // prologue ACC.w chain and MSUB.w only for their sign flags (the lit path recomputes them)
            float w = add(st.vf[9][3], st.vf[10][3]);
            w = madd(w, st.vf[11][3], 1.0f);
            w = madd(w, st.vf[12][3], 1.0f);
            float c16[4];
            std::memcpy(c16, m.q(1020u), 16);
            w = madd(w, c16[3], 1.0f);
            (void)sub(w, 8388608.0f); // MSUB.w: ACC.w - vf13.w * 1; the product is positive
            g_sticky |= 0u;
        }
        if (lit && std::getenv("HALOGEN_NATIVE_VU_NOLIT"))
            return kLit;
        if (lit)
        {
            run230Lit(st, m, top, n, out);
            uint32_t idx = static_cast<uint32_t>(st.vi[6]);
            const uint32_t cnt = static_cast<uint32_t>(m.iw(idx, 0));
            uint32_t e = idx + 1u;
            st.vi[1] = static_cast<int16_t>(cnt);
            if (cnt != 0u)
            { // lit stitch loop (0x2a70): copies colour and position of processed vertices
                const uint32_t eend = e + cnt;
                float *v13 = st.vf[13], *v14 = st.vf[14], *v16 = st.vf[16], *v17 = st.vf[17];
                do
                {
                    const uint32_t s7 = slot(m, e, 2, out), s5 = slot(m, e, 1, out);
                    const uint32_t s6 = slot(m, e, 0, out), s1 = slot(m, e, 3, out);
                    v14[3] = fromInt(static_cast<int16_t>(s5 & 0xFFFFu));
                    m.ld(s7 + 2u, v13, 3);
                    m.ld(s7 + 1u, v17, 4);
                    m.ld(s6 + 2u, v14, 3);
                    m.ld(s6 + 1u, v16, 4);
                    v13[3] = fromInt(static_cast<int16_t>(s1 & 0xFFFFu));
                    ++e;
                    m.st(s1 + 1u, v17);
                    m.st(s5 + 2u, v14);
                    m.st(s5 + 1u, v16);
                    m.st(s1 + 2u, v13);
                    st.vi[7] = static_cast<int16_t>(s7); st.vi[5] = static_cast<int16_t>(s5);
                    st.vi[6] = static_cast<int16_t>(s6); st.vi[1] = static_cast<int16_t>(s1);
                } while ((e & 0xFFFFu) != (eend & 0xFFFFu));
                st.vi[4] = static_cast<int16_t>(eend);
            }
            st.vi[2] = static_cast<int16_t>(e);
            if (cull && !cullPass(m, out, e, st))
                return kCull; // only reachable on a malformed tag; memory is already modified
            m.ld(e, st.vf[13], 4);
            m.st(out - 1u, st.vf[13]);
            st.vi[1] = static_cast<int16_t>(out - 1u);
            if (cull) setFlags(st, st.vf[14], 0xEu);
            else setFlags(st, st.acc, 0xFu);
            st.pc = 0x2B58u; // after the E-bit XGKICK pair at 0x2b48 and its delay slot
            gifBytes(m, out - 1u, gif);
            return kHandled;
        }
        float colour[4]; // vf16: biased constant colour (2^23 + c), stored to every vertex
        m.ld(1020u, colour, 4);
        float bias[3];   // vf14.xyz: float-add bias that leaves 12.4 X/Y and Z bits in the mantissa
        bias[0] = bias[1] = 526336.0f;
        bias[2] = std::ldexp(1.0f, 65);
        const float *m1 = st.vf[1], *m2 = st.vf[2], *m3 = st.vf[3], *m4 = st.vf[4];
        // Software pipeline state, as the microcode's prologue leaves it.
        float acc[4] = {0, 0, 0, 0};        // ADDA ACC, vf0, vf0
        float pos[3] = {st.vf[25][0], st.vf[25][1], 0.0f};
        float scr[4] = {0, 0, 0, 0};        // vf19.xyz = 0
        uint32_t idx = top + 2u * n;        // vi6: index table (x own slot, y copy source, z copy dest)
        uint32_t vin = top;                 // vi1: positions
        const uint32_t vend = top + n + 2u; // vi4
        float q = st.q;
        float lClip[4] = {}, lV17[4] = {}, lV19w = 0.0f;
        uint32_t lOwn = 0, lDup = 0, lSrc = 0;
        do
        {
            float clip[4];
            for (int c = 0; c < 4; ++c)
            {
                acc[c] = madd(acc[c], m3[c], pos[2]);
                clip[c] = madd(acc[c], m4[c], 1.0f);
            }
            int32_t raw[3];
            std::memcpy(raw, m.q(vin), 12);
            ++vin;
            const uint32_t src = static_cast<uint32_t>(m.iw(idx, 1) + static_cast<int32_t>(out));
            const uint32_t own = static_cast<uint32_t>(m.iw(idx, 0) + static_cast<int32_t>(out));
            const uint32_t dup = static_cast<uint32_t>(m.iw(idx, 2) + static_cast<int32_t>(out));
            ++idx;
            float v19[4];
            for (int c = 0; c < 3; ++c) v19[c] = add(scr[c], bias[c]);
            for (int c = 0; c < 3; ++c) pos[c] = static_cast<float>(raw[c]) / 16.0f;
            for (int c = 0; c < 4; ++c) acc[c] = mul(m1[c], pos[0]);
            for (int c = 0; c < 4; ++c) acc[c] = madd(acc[c], m2[c], pos[1]);
            const float qn = divq(1.0f, clip[3]);
            float v17[4];
            m.ld(src + 2u, v17, 3);
            v19[3] = fromInt(static_cast<int16_t>(own & 0xFFFFu));
            v17[3] = fromInt(static_cast<int16_t>(dup & 0xFFFFu));
            m.st(dup + 1u, colour);
            m.st(own + 1u, colour);
            m.st(own + 2u, v19);
            q = qn;
            for (int c = 0; c < 3; ++c) scr[c] = mul(clip[c], q);
            m.st(dup + 2u, v17);
            std::memcpy(lClip, clip, 16); std::memcpy(lV17, v17, 16);
            lV19w = v19[3]; lOwn = own; lDup = dup; lSrc = src;
        } while ((vin & 0xFFFFu) != (vend & 0xFFFFu));
        // Registers as the microcode leaves them after the main loop.
        std::memcpy(st.vf[13], lClip, 16);
        st.vf[14][0] = st.vf[14][1] = bias[0]; st.vf[14][2] = bias[2];
        std::memcpy(st.vf[16], colour, 16);
        std::memcpy(st.vf[17], lV17, 16);
        for (int c = 0; c < 3; ++c) { st.vf[19][c] = scr[c]; st.vf[25][c] = pos[c]; st.vf[21][c] = 0.0f; }
        st.vf[19][3] = lV19w;
        for (int c = 0; c < 4; ++c) st.vf[20][c] = st.vf[22][c] = st.vf[23][c] = st.vf[24][c] = 0.0f;
        std::memcpy(st.acc, acc, 16);
        st.i = 526336.0f;
        st.vi[1] = static_cast<int16_t>(vin); st.vi[2] = static_cast<int16_t>(lDup);
        st.vi[3] = static_cast<int16_t>(out); st.vi[4] = static_cast<int16_t>(vend);
        st.vi[5] = static_cast<int16_t>(lOwn); st.vi[6] = static_cast<int16_t>(idx);
        st.vi[7] = static_cast<int16_t>(lSrc); st.vi[8] = 0xF;
        // Stitch table: extra strip vertices copied from processed ones.
        const uint32_t cnt = static_cast<uint32_t>(m.iw(idx, 0));
        uint32_t e = idx + 1u;
        st.vi[1] = static_cast<int16_t>(cnt);
        if (cnt != 0u)
        {
            const uint32_t eend = e + cnt;
            st.vi[4] = static_cast<int16_t>(eend);
            float *v14 = st.vf[14], *v13 = st.vf[13];
            while (true)
            {
                const uint32_t a = static_cast<uint32_t>(m.iw(e, 0)) + out;
                const uint32_t b = static_cast<uint32_t>(m.iw(e, 1)) + out;
                const uint32_t s = static_cast<uint32_t>(m.iw(e, 2)) + out;
                const uint32_t d = static_cast<uint32_t>(m.iw(e, 3)) + out;
                st.vi[6] = static_cast<int16_t>(a); st.vi[5] = static_cast<int16_t>(b);
                st.vi[7] = static_cast<int16_t>(s); st.vi[1] = static_cast<int16_t>(d);
                m.ld(a + 2u, v14, 3);
                m.ld(s + 2u, v13, 3);
                v14[3] = fromInt(static_cast<int16_t>(b & 0xFFFFu));
                v13[3] = fromInt(static_cast<int16_t>(d & 0xFFFFu));
                ++e;
                m.st(b + 1u, colour);
                m.st(b + 2u, v14);
                m.st(d + 2u, v13);
                m.st(d + 1u, colour);
                if ((e & 0xFFFFu) == (eend & 0xFFFFu)) break;
            }
        }
        st.vi[2] = static_cast<int16_t>(e);
        if (cull && !cullPass(m, out, e, st))
            return kCull;
        m.ld(e, st.vf[13], 4);
        m.st(out - 1u, st.vf[13]);
        st.vi[1] = static_cast<int16_t>(out - 1u);
        st.q = q;
        setFlags(st, cull ? st.vf[14] : st.vf[19], 0xEu);
        st.pc = 0x2FE8u; // after the E-bit XGKICK pair at 0x2fd8 and its delay slot
        gifBytes(m, out - 1u, gif);
        return kHandled;
    }

    // [tmp] r6.39j item 39j: native port of the 0x220 variant that enters at 0x21d8
    // (q[1019].w != 0). One-bone path only: the multi-bone handler at 0x2510 and the
    // cull select at 0x2430 (targets 0x2670/0x2788) bail to the interpreter. Every
    // field decoded from the recorded kicks and checked against ps2_vu1_lower/upper.cpp.
    Fallback run220Var(VU1State &st, uint8_t *data, std::vector<uint8_t> &gif)
    {
        Mem m{data};
        auto s16 = [](int32_t v) { return static_cast<int32_t>(static_cast<int16_t>(v & 0xFFFF)); };
        const uint32_t top = st.top & 0x3FFu, n = st.itop & 0x3FFu;
        int32_t vi1 = static_cast<int32_t>(top), vi2 = static_cast<int32_t>(n);
        V vf[32];
        std::memcpy(vf, st.vf, sizeof(vf));
        vf[0] = V{{0, 0, 0, 1}};
        const V zero{{0, 0, 0, 0}};
        m.q(1016u)[1] = 1u; // 0x21e8 (B delay slot): ISW vi3(=1) -> q[1016].y marks the variant
        const uint32_t vi3 = top == 0x27Bu ? 0x181u : 0x2FCu; // 0x2208 IBEQ vi4(0x27b),vi1
        // 0x2220-0x2248 upper SUBs zero vf13(xyz)-vf18; run() set the sticky Z for them.
        vf[17] = vf[16] = vf[15] = vf[14] = zero;
        for (int c = 0; c < 3; ++c) vf[13].l[c] = 0.0f; // SUB lanes=xyz: w survives
        vf[18] = zero;
        int32_t vi5 = s16(vi1 + vi2); // 0x2220 IADD vi5 = vi1+vi2 (vi2 = n)
        vi5 = s16(vi5 + vi2);         // 0x2228
        int32_t vi6 = s16(vi5 + vi2); // 0x2230
        vi6 = s16(vi6 + 2);           // 0x2238 IADDIU vi6 += 2
        { float h[4]; m.ld(static_cast<uint32_t>(vi6), h, 4); vf[4].l[1] = h[1]; vf[4].l[3] = h[3]; } // 0x2240 LQI vf4.yw <- q[u16(vi6)]
        vi6 = s16(vi6 + 1);           // 0x2240 post-inc
        vf[4].l[0] = fromInt(static_cast<int32_t>(m.q(1019u)[0])); // 0x2248 LQ vf4.x <- q[1019] (bitcast)
        int32_t vi11 = m.iw(static_cast<uint32_t>(vi6 - 1), 2); // 0x2250 ILW vi11 <- q[vi6-1].z
        int32_t vi10 = m.iw(static_cast<uint32_t>(vi6 - 1), 0); // 0x2258 ILW vi10 <- q[vi6-1].x
        // 0x2260 iBit: i = bitcast(0x437f0000) = 255.0f; upper ITOF0 vf4.yw (scale 1)
        vf[4].l[1] = itof(vf[4].l[1], 1.0f);
        vf[4].l[3] = itof(vf[4].l[3], 1.0f);
        vi2 = s16(vi2 + vi1); // 0x2268 IADD vi2 = n+top
        vf[4].l[2] = add(vf[0].l[2], vf[4].l[0]); // 0x2268 ADDbc(0) vf4.z = vf0.z+vf4.x
        int32_t vi7 = m.iw(static_cast<uint32_t>(vi5), 1); // 0x2270 ILW vi7 <- q[vi5].y
        vf[4].l[0] = add(0.0f, 255.0f); // 0x2270 ADDi vf4.x = vf0.x + i(255)
        // 0x2278 iBit: i = bitcast(0x60000000) = 2^65
        int32_t vi9 = s16(vi1 + 1); // 0x2280 IADDIU vi9 = vi1+1 (handler sentinel)
        vf[3].l[2] = add(0.0f, std::ldexp(1.0f, 65)); // 0x2280 ADDi vf3.z = vf0.z + i(2^65)
        // 0x2288 iBit: i = bitcast(0x49008000) = 526336.0f (the value st.i keeps)
        vi7 = s16(vi1 + vi7); // 0x2290 IADD vi7 = vi1+vi7
        vf[3].l[0] = vf[3].l[1] = add(0.0f, 526336.0f); // 0x2290 ADDi vf3.xy = vf0.xy + i
        int32_t vi8 = s16(vi2 + 2); // 0x2298 IADDIU vi8 = vi2+2 (loop end)
        int32_t vi4 = 255;          // 0x22a8 IADDIU vi4 = vi0+255
        vf[2].l[1] = fromInt(static_cast<int32_t>(m.q(1023u)[1])); // 0x22a0 LQ vf2.y <- q[1023] (bitcast)
        m.ld(1015u, vf[1].l, 4);    // 0x22b0 LQ vf1 <- q[1015] (colour)
        float acc[4] = {st.acc[0], st.acc[1], st.acc[2], st.acc[3]};
        float q = st.q;
        int32_t vi12 = 0;
        do
        { // 0x22b8 head ... 0x2358 IBNE vi8,vi1 -> 0x22b8
            vi12 = m.iw(static_cast<uint32_t>(vi5), 1); // 0x22b8 ILW vi12 <- q[vi5].y
            for (int c = 0; c < 3; ++c) vf[19].l[c] = add(vf[13].l[c], vf[3].l[c]); // 0x22b8 ADD vf19.xyz = vf13+vf3
            { float h[4]; m.ld(static_cast<uint32_t>(vi1), h, 3); vf[21].l[0] = h[0]; vf[21].l[1] = h[1]; vf[21].l[2] = h[2]; } // 0x22c0 LQI vf21.xyz <- q[u16(vi1)]
            vi1 = s16(vi1 + 1); // 0x22c0 post-inc
            { float h[4]; m.ld(static_cast<uint32_t>(vi7), h, 3); vf[20].l[0] = h[0]; vf[20].l[1] = h[1]; vf[20].l[2] = h[2]; } // 0x22c8 LQI vf20.xyz <- q[u16(vi7)]
            vi7 = s16(vi7 + 1); // 0x22c8 post-inc
            q = divq(vf[0].l[3], vf[14].l[3]); // 0x22d0 DIV q = vf0.w / vf14.w
            vi2 = s16(vi12 + static_cast<int32_t>(vi3)); // 0x22d8 IADD vi2 = vi12+vi3
            vi12 = m.iw(static_cast<uint32_t>(vi5), 2); // 0x22e0 ILW vi12 <- q[vi5].z
            for (int c = 0; c < 3; ++c) vf[21].l[c] = itof(vf[21].l[c], 16.0f); // 0x22e0 ITOF4 vf21.xyz
            { float h[4]; m.ld(static_cast<uint32_t>(vi2 + 2), h, 3); vf[22].l[0] = h[0]; vf[22].l[1] = h[1]; vf[22].l[2] = h[2]; } // 0x22e8 LQ vf22.xyz <- q[vi2+2]
            for (int c = 0; c < 3; ++c) vf[20].l[c] = itof(vf[20].l[c], 32768.0f); // 0x22e8 ITOF15 vf20.xyz
            vi2 = m.iw(static_cast<uint32_t>(vi5), 0); // 0x22f0 ILW vi2 <- q[vi5].x
            // 0x2300 IBEQ vi9,vi1 -> 0x2500; the delay pair 0x2308 runs on both paths:
            vi12 = s16(vi12 + static_cast<int32_t>(vi3)); // 0x2308 IADD vi12 += vi3
            for (int c = 0; c < 3; ++c) vf[13].l[c] = mul(vf[14].l[c], q); // 0x2308 MULq vf13.xyz = vf14.xyz*q
            if ((vi1 & 0xFFFFu) == (static_cast<uint32_t>(vi9) & 0xFFFFu))
            { // handler 0x2500: one bone when vi4 == vi11, else the multi-bone path at 0x2510
                vf[3].l[3] = add(vf[4].l[3], vf[4].l[1]); // 0x2500 ADDbc(1) vf3.w = vf4.w+vf4.y
                m.ld(static_cast<uint32_t>(vi10), vf[15].l, 4); // 0x2508 LQ vf15 <- q[vi10]
                vf[14].l[1] = mul(vf[4].l[1], vf[2].l[1]); // 0x2508 MULbc(1) vf14.y = vf4.y*vf2.y
                vf[14].l[3] = mul(vf[4].l[3], vf[2].l[1]); // 0x2508 MULbc(1): bc lane 1, so vf14.w also uses vf2.y
                if ((vi4 & 0xFFFFu) != (static_cast<uint32_t>(vi11) & 0xFFFFu))
                { // 0x2510 multi-bone handler: not ported
                    if (++g_varBailMulti % 4096u == 0u)
                        std::fprintf(stderr, "[tmp] r6.39j variant multi-bone bails %llu\n", (unsigned long long)g_varBailMulti);
                    return kOtherPc;
                }
                // one-bone tail 0x24b8; the B at 0x24f0 rejoins section B at 0x2310
                vi9 = m.iw(static_cast<uint32_t>(vi6 - 1), 3); // 0x24b8 ILW vi9 <- q[vi6-1].w
                { float h[4]; m.ld(static_cast<uint32_t>(vi6), h, 4); vf[4].l[1] = h[1]; vf[4].l[3] = h[3]; } // 0x24c0 LQI vf4.yw <- q[u16(vi6)]
                vi6 = s16(vi6 + 1); // 0x24c0 post-inc
                m.ld(static_cast<uint32_t>(vi10 + 3), vf[18].l, 4); // 0x24c8 LQ vf18 <- q[vi10+3]
                m.ld(static_cast<uint32_t>(vi10 + 2), vf[17].l, 4); // 0x24d0 LQ vf17 <- q[vi10+2]
                vi9 = s16(vi9 + vi1); // 0x24d8 IADD vi9 += vi1 (re-arm the sentinel)
                m.ld(static_cast<uint32_t>(vi10 + 1), vf[16].l, 4); // 0x24e0 LQ vf16 <- q[vi10+1]
                vf[4].l[1] = itof(vf[4].l[1], 1.0f); // 0x24e0 ITOF0 vf4.yw
                vf[4].l[3] = itof(vf[4].l[3], 1.0f);
                vi10 = m.iw(static_cast<uint32_t>(vi6 - 1), 0); // 0x24e8 ILW vi10 <- q[vi6-1].x
                vi11 = m.iw(static_cast<uint32_t>(vi6 - 1), 2); // 0x24f8 (B delay slot) ILW vi11 <- q[vi6-1].z
            }
            // section B 0x2310: every pass, also right after the one-bone tail
            vi2 = s16(vi2 + static_cast<int32_t>(vi3)); // 0x2310 IADD vi2 += vi3
            vf[19].l[3] = fromInt(s16(vi2)); // 0x2318 MFIR vf19.w <- s16(vi2)
            for (int c = 0; c < 4; ++c) acc[c] = mul(vf[15].l[c], vf[20].l[0]); // 0x2318 MULAbc(0): ACC = vf15*vf20.x
            vf[22].l[3] = fromInt(s16(vi12)); // 0x2320 MFIR vf22.w <- s16(vi12)
            for (int c = 0; c < 4; ++c) acc[c] = madd(acc[c], vf[16].l[c], vf[20].l[1]); // 0x2320 MADDAbc(1) += vf16*vf20.y
            m.st(static_cast<uint32_t>(vi12 + 1), vf[1].l); // 0x2328 SQ vf1 -> q[vi12+1]
            const float z20 = vf[20].l[2]; // 0x2328 MADDbc(2): fd aliases ft, so take the old vf20.z first
            for (int c = 0; c < 4; ++c) vf[20].l[c] = madd(acc[c], vf[17].l[c], z20);
            vi5 = s16(vi5 + 1); // 0x2330 IADDIU vi5 += 1
            m.st(static_cast<uint32_t>(vi2 + 2), vf[19].l); // 0x2338 SQ vf19 -> q[vi2+2]
            m.st(static_cast<uint32_t>(vi12 + 2), vf[22].l); // 0x2340 SQ vf22 -> q[vi12+2]
            for (int c = 0; c < 4; ++c) acc[c] = mul(vf[15].l[c], vf[21].l[0]); // 0x2340 MULAbc(0): ACC = vf15*vf21.x
            m.st(static_cast<uint32_t>(vi2 + 1), vf[1].l); // 0x2348 SQ vf1 -> q[vi2+1]
            for (int c = 0; c < 4; ++c) acc[c] = madd(acc[c], vf[20].l[c], vf[4].l[2]); // 0x2348 MADDAbc(2) += vf20*vf4.z
            for (int c = 0; c < 4; ++c) acc[c] = madd(acc[c], vf[16].l[c], vf[21].l[1]); // 0x2350 MADDAbc(1) += vf16*vf21.y
            for (int c = 0; c < 4; ++c) acc[c] = madd(acc[c], vf[17].l[c], vf[21].l[2]); // 0x2358 MADDAbc(2) += vf17*vf21.z
            for (int c = 0; c < 4; ++c) vf[14].l[c] = madd(acc[c], vf[18].l[c], vf[0].l[3]); // 0x2360 MADDbc(3): vf14 = ACC + vf18*vf0.w (delay pair / fall-through, every pass)
        } while ((vi1 & 0xFFFFu) != (static_cast<uint32_t>(vi8) & 0xFFFFu));
        vi2 = m.iw(static_cast<uint32_t>(vi6 - 1), 0); // 0x2368 ILW vi2 <- q[vi6-1].x (stitch count; the register, not just a local)
        const int32_t cnt = vi2;
        if (m.iw(1022u, 3) != 0)
        { // 0x2370 ILW vi1 <- q[1022].w; the 0x2430 cull select (0x2670/0x2788) is not ported
            if (++g_varBailCull % 4096u == 0u)
                std::fprintf(stderr, "[tmp] r6.39j variant cull bails %llu\n", (unsigned long long)g_varBailCull);
            return kOtherPc; // the undo in run() restores memory and state
        }
        if (cnt != 0)
        { // stitch copy loop 0x2398-0x2428: whole records to the output slots
            vi4 = s16(vi6 + cnt); // 0x2398 IADD vi4 = vi6+vi2 (end)
            do
            {
                vi7 = m.iw(static_cast<uint32_t>(vi6), 0); // 0x23a0 ILW vi7 <- q[vi6].x
                vi8 = m.iw(static_cast<uint32_t>(vi6), 2); // 0x23a8 ILW vi8 <- q[vi6].z
                vi2 = m.iw(static_cast<uint32_t>(vi6), 3); // 0x23b0 ILW vi2 <- q[vi6].w
                vi5 = m.iw(static_cast<uint32_t>(vi6), 1); // 0x23b8 ILW vi5 <- q[vi6].y
                vi7 = s16(vi7 + static_cast<int32_t>(vi3)); // 0x23c0
                vi8 = s16(vi8 + static_cast<int32_t>(vi3)); // 0x23c8
                vi2 = s16(vi2 + static_cast<int32_t>(vi3)); // 0x23d0
                vi5 = s16(vi5 + static_cast<int32_t>(vi3)); // 0x23d8
                vf[3].l[3] = fromInt(s16(vi5)); // 0x23e0 MFIR vf3.w <- s16(vi5)
                { float h[4]; m.ld(static_cast<uint32_t>(vi8 + 2), h, 3); vf[2].l[0] = h[0]; vf[2].l[1] = h[1]; vf[2].l[2] = h[2]; } // 0x23e8 LQ vf2.xyz <- q[vi8+2]
                { float h[4]; m.ld(static_cast<uint32_t>(vi7 + 2), h, 3); vf[3].l[0] = h[0]; vf[3].l[1] = h[1]; vf[3].l[2] = h[2]; } // 0x23f0 LQ vf3.xyz <- q[vi7+2]
                vf[2].l[3] = fromInt(s16(vi2)); // 0x23f8 MFIR vf2.w <- s16(vi2)
                vi6 = s16(vi6 + 1); // 0x2400 IADDIU vi6 += 1
                m.st(static_cast<uint32_t>(vi5 + 1), vf[1].l); // 0x2408 SQ vf1 -> q[vi5+1]
                m.st(static_cast<uint32_t>(vi5 + 2), vf[3].l); // 0x2410 SQ vf3 -> q[vi5+2]
                m.st(static_cast<uint32_t>(vi2 + 2), vf[2].l); // 0x2418 SQ vf2 -> q[vi2+2]
                m.st(static_cast<uint32_t>(vi2 + 1), vf[1].l); // 0x2428 (IBNE delay slot) SQ vf1 -> q[vi2+1], every pass
            } while ((vi4 & 0xFFFFu) != (static_cast<uint32_t>(vi6) & 0xFFFFu)); // 0x2420 IBNE vi4,vi6 -> 0x23a0
        }
        m.ld(static_cast<uint32_t>(vi6), vf[1].l, 4); // 0x2480 LQ vf1 <- q[vi6]
        vi1 = s16(static_cast<int32_t>(vi3) - 1);     // 0x2498 IADDI vi1 = vi3-1
        m.st(static_cast<uint32_t>(vi1), vf[1].l);    // 0x24a0 SQ vf1 -> q[vi1]
        gifBytes(m, static_cast<uint32_t>(static_cast<uint16_t>(vi1)), gif); // 0x24a8 XGKICK src=u16(vi1), E-bit halts after the delay slot
        // Leave the registers as the microcode does (later programs may read them).
        std::memcpy(st.vf[1], vf[1].l, sizeof(float) * 4 * 31);
        std::memcpy(st.acc, acc, sizeof(acc));
        st.i = 526336.0f; // the last iBit (0x2288); nothing on this path writes i after it
        st.q = q;
        const int32_t vis[13] = {0, vi1, vi2, static_cast<int32_t>(vi3), vi4, vi5, vi6, vi7, vi8,
                                 vi9, vi10, vi11, vi12};
        for (int k = 1; k < 13; ++k) st.vi[k] = vis[k]; // vi13-15: only the multi-bone path writes them
        setFlags(st, vf[14].l, 0xFu); // last FMAC op: the 0x2360 MADD -> vf14 (dest xyzw)
        st.pc = 0x24B8u; // after the E-bit XGKICK pair at 0x24a8 and its delay slot
        return kHandled;
    }

    // 0x220: bone palette, 3 directional lights, env UVs, kicks twice; mirrors loop 0x1cc8
    Fallback run220(VU1State &st, uint8_t *data, std::vector<uint8_t> &gif)
    {
        Mem m{data};
        if (m.iw(1019u, 3) != 0)
        { // [tmp] r6.39j: count 0x220 kicks taking the variant at 0x21d8, print every 4096
            if (++g_varBail % 4096u == 0u)
                std::fprintf(stderr, "[tmp] r6.39j 0x220 variant bails %llu\n", (unsigned long long)g_varBail);
            return run220Var(st, data, gif); // the variant entry at 0x21d8
        }
        const bool cull = m.iw(1022u, 3) != 0;     // cull pass at 0x20c0 after the stitch
        const uint32_t top = st.top & 0x3FFu, n = st.itop & 0x3FFu;
        const uint32_t vi3 = top == 0x27Bu ? 0x181u : 0x2FCu;
        V vf[32];
        std::memcpy(vf, st.vf, sizeof(vf));
        vf[0] = V{{0, 0, 0, 1}};
        const V zero{{0, 0, 0, 0}};
        V &vf1 = vf[1], &vf2 = vf[2], &vf3 = vf[3], &vf4 = vf[4];
        uint32_t vi1 = top, vi5 = top + n, vi6 = top + 2u * n, vi7 = top + 3u * n + 2u;
        vf[20] = vf[19] = vf[18] = vf[17] = zero;
        for (int c = 0; c < 3; ++c) vf[16].l[c] = 0.0f;
        vf[15] = vf[14] = zero;
        m.ld(vi7, vf1.l + 1, 1);
        m.ld(vi7, vf1.l, 0);
        { float h[4]; m.ld(vi7, h, 4); vf1.l[1] = h[1]; vf1.l[3] = h[3]; }
        ++vi7;
        { float h[4]; m.ld(1022u, h, 4); vf4.l[0] = h[0]; vf4.l[1] = h[1]; }
        for (int c = 0; c < 3; ++c) vf[13].l[c] = 0.0f;
        int32_t vi11 = m.iw(vi7 - 1u, 2), vi10 = m.iw(vi7 - 1u, 0);
        vf3.l[1] = itof(vf1.l[1], 1.0f); vf3.l[3] = itof(vf1.l[3], 1.0f);
        vf1.l[2] = add(0.0f, 524480.0f);
        vf[21].l[0] = vf[21].l[1] = 0.0f;
        vf1.l[0] = 255.0f;
        vf2.l[2] = std::ldexp(1.0f, 65);
        uint32_t vi9 = vi1 + 1u;
        vf2.l[0] = vf2.l[1] = 526336.0f;
        vf4.l[0] = mul(vf4.l[0], 64.0f); vf4.l[1] = mul(vf4.l[1], 64.0f);
        const uint32_t vi8 = top + n + 2u;
        { float h[4]; m.ld(1023u, h, 4); vf1.l[1] = h[1]; vf1.l[3] = h[3]; }
        const int32_t vi4 = 0xFF;
        float acc[4] = {st.acc[0], st.acc[1], st.acc[2], st.acc[3]};
        float q = st.q;
        auto rowLoad = [&](V &v, int32_t base, int off) { m.ld(static_cast<uint32_t>(base + off), v.l, 4); };
        auto mulaBc = [&](const V &a, float b) { for (int c = 0; c < 4; ++c) acc[c] = mul(a.l[c], b); };
        auto maddBc = [&](V &d, const V &a, float b) { for (int c = 0; c < 4; ++c) d.l[c] = madd(acc[c], a.l[c], b); };
        V &vf13 = vf[13], &vf14 = vf[14], &vf15 = vf[15], &vf16 = vf[16], &vf17 = vf[17], &vf18 = vf[18];
        V &vf19 = vf[19], &vf20 = vf[20], &vf21 = vf[21], &vf22 = vf[22], &vf23 = vf[23], &vf24 = vf[24];
        V &vf25 = vf[25], &vf26 = vf[26], &vf27 = vf[27], &vf28 = vf[28], &vf29 = vf[29], &vf30 = vf[30];
        V &vf31 = vf[31];
        int32_t lastVi12 = st.vi[12], lastVi13 = st.vi[13], lastVi14 = st.vi[14];
        do
        {
            mulaBc(vf[9], vf14.l[0]);
            m.ld(vi5++, vf28.l, 3);
            for (int c = 0; c < 4; ++c) acc[c] = madd(acc[c], vf[10].l[c], vf14.l[1]);
            m.ld(vi1++, vf26.l, 3);
            for (int c = 0; c < 4; ++c) acc[c] = madd(acc[c], vf[11].l[c], vf14.l[2]);
            int32_t vi13 = m.iw(vi6, 1);
            maddBc(vf22, vf[12], vf14.l[3]);
            q = divq(1.0f, vf15.l[3]);
            mulaBc(vf[6], vf16.l[0]);
            int32_t vi12 = m.iw(vi6, 2);
            for (int c = 0; c < 4; ++c) acc[c] = madd(acc[c], vf[7].l[c], vf16.l[1]);
            int32_t vi2 = m.iw(vi6, 0);
            maddBc(vf14, vf[8], vf16.l[2]);
            vi13 += static_cast<int32_t>(vi3);
            for (int c = 0; c < 2; ++c) vf23.l[c] = add(vf21.l[c], vf1.l[2]);
            rowLoad(vf27, vi13, 0);
            for (int c = 0; c < 3; ++c) vf24.l[c] = add(vf13.l[c], vf2.l[c]);
            vi12 += static_cast<int32_t>(vi3);
            for (int c = 0; c < 3; ++c) vf25.l[c] = itof(vf28.l[c], 32768.0f);
            rowLoad(vf28, vi13, 1);
            for (int c = 0; c < 4; ++c) vf14.l[c] = maxf(vf14.l[c], 0.0f);
            m.ld(static_cast<uint32_t>(vi13 + 2), vf29.l, 3);
            for (int c = 0; c < 3; ++c) vf13.l[c] = mul(vf15.l[c], q);
            const bool sw = (vi1 & 0xFFFFu) == (vi9 & 0xFFFFu);
            for (int c = 0; c < 3; ++c) vf26.l[c] = itof(vf26.l[c], 16.0f);
            if (sw)
            { // 0x1f50: load the next matrix (one bone) or blend 2-4 bones from the header list
                vf2.l[3] = add(vf3.l[3], vf3.l[1]);
                vf15.l[1] = mul(vf3.l[1], vf1.l[1]); vf15.l[3] = mul(vf3.l[3], vf1.l[1]);
                rowLoad(vf17, vi10, 0);
                if (vi11 == vi4)
                {
                    ++g_paths[0];
                    vi9 = static_cast<uint32_t>(m.iw(vi7 - 1u, 3));
                    { float h[4]; m.ld(vi7, h, 4); vf18.l[1] = h[1]; vf18.l[3] = h[3]; }
                    ++vi7;
                    rowLoad(vf20, vi10, 3);
                    rowLoad(vf19, vi10, 2);
                    vi9 += vi1;
                    vf3.l[1] = itof(vf18.l[1], 1.0f); vf3.l[3] = itof(vf18.l[3], 1.0f);
                    rowLoad(vf18, vi10, 1);
                    vi10 = m.iw(vi7 - 1u, 0);
                    vi11 = m.iw(vi7 - 1u, 2);
                }
                else
                {
                    { float h[4]; m.ld(vi7, h, 4); vf21.l[1] = h[1]; vf21.l[3] = h[3]; }
                    ++vi7;
                    rowLoad(vf20, vi11, 0);
                    rowLoad(vf18, vi11, 1);
                    const float sumw = vf2.l[3];
                    const bool zSum = sub(sumw, vf1.l[0]) == 0.0f;
                    rowLoad(vf19, vi11, 2);
                    vf3.l[1] = itof(vf21.l[1], 1.0f); vf3.l[3] = itof(vf21.l[3], 1.0f);
                    rowLoad(vf30, vi11, 3);
                    mulaBc(vf20, vf15.l[3]);
                    rowLoad(vf20, vi10, 3);
                    maddBc(vf17, vf17, vf15.l[1]);
                    rowLoad(vf21, vi10, 1);
                    rowLoad(vf31, vi10, 2);
                    const bool vi13z = zSum; // FSAND vi13, 1: Z of SUBx.w (weights sum to 255)
                    vi10 = m.iw(vi7 - 1u, 0);
                    mulaBc(vf19, vf15.l[3]);
                    vi11 = m.iw(vi7 - 1u, 2);
                    maddBc(vf19, vf31, vf15.l[1]);
                    vi9 = vi1 + 1u;
                    mulaBc(vf30, vf15.l[3]);
                    maddBc(vf20, vf20, vf15.l[1]);
                    mulaBc(vf18, vf15.l[3]);
                    maddBc(vf18, vf21, vf15.l[1]);
                    ++g_paths[vi13z ? 1 : 2];
                    if (!vi13z)
                    { // third and fourth bones
                        const int32_t vi14 = m.iw(vi7 - 1u, 0);
                        lastVi14 = vi14;
                        const int32_t vi13b = m.iw(vi7 - 1u, 2);
                        { float h[4]; m.ld(vi7, h, 4); vf30.l[1] = h[1]; vf30.l[3] = h[3]; }
                        ++vi7;
                        vi10 = m.iw(vi7 - 1u, 0);
                        vf15.l[1] = mul(vf3.l[1], vf1.l[1]); vf15.l[3] = mul(vf3.l[3], vf1.l[1]);
                        rowLoad(vf31, vi14, 2);
                        vf3.l[1] = itof(vf30.l[1], 1.0f); vf3.l[3] = itof(vf30.l[3], 1.0f);
                        rowLoad(vf30, vi14, 1);
                        rowLoad(vf21, vi14, 0);
                        mulaBc(vf31, vf15.l[1]);
                        vi11 = m.iw(vi7 - 1u, 2);
                        maddBc(vf19, vf19, 1.0f);
                        mulaBc(vf30, vf15.l[1]);
                        rowLoad(vf30, vi14, 3);
                        maddBc(vf18, vf18, 1.0f);
                        mulaBc(vf21, vf15.l[1]);
                        maddBc(vf17, vf17, 1.0f);
                        mulaBc(vf30, vf15.l[1]);
                        maddBc(vf20, vf20, 1.0f);
                        if (vi13b != vi4)
                        {
                            ++g_paths[3];
                            rowLoad(vf21, vi13b, 2);
                            rowLoad(vf30, vi13b, 1);
                            mulaBc(vf21, vf15.l[3]);
                            rowLoad(vf21, vi13b, 0);
                            maddBc(vf19, vf19, 1.0f);
                            mulaBc(vf30, vf15.l[3]);
                            rowLoad(vf30, vi13b, 3);
                            maddBc(vf18, vf18, 1.0f);
                            mulaBc(vf21, vf15.l[3]);
                            maddBc(vf17, vf17, 1.0f);
                            mulaBc(vf30, vf15.l[3]);
                            maddBc(vf20, vf20, 1.0f);
                        }
                    }
                }
            }
            for (int c = 0; c < 4; ++c) vf15.l[c] = add(vf[5].l[c], vf22.l[c]);
            vi2 += static_cast<int32_t>(vi3);
            for (int c = 0; c < 2; ++c) vf21.l[c] = mul(vf16.l[c], vf4.l[c]);
            vf24.l[3] = fromInt(static_cast<int16_t>(vi2 & 0xFFFF));
            vf29.l[3] = fromInt(static_cast<int16_t>(vi12 & 0xFFFF));
            mulaBc(vf17, vf26.l[0]);
            ++vi6;
            for (int c = 0; c < 4; ++c) vf16.l[c] = minf(vf15.l[c], vf1.l[3]);
            for (int c = 0; c < 4; ++c) acc[c] = madd(acc[c], vf18.l[c], vf26.l[1]);
            m.st(static_cast<uint32_t>(vi2 + 2), vf24.l);
            for (int c = 0; c < 4; ++c) acc[c] = madd(acc[c], vf19.l[c], vf26.l[2]);
            m.st(static_cast<uint32_t>(vi12 + 2), vf29.l);
            maddBc(vf15, vf20, 1.0f);
            m.st(static_cast<uint32_t>(vi12), vf27.l);
            for (int c = 0; c < 3; ++c) acc[c] = mul(vf17.l[c], vf25.l[0]);
            m.st(static_cast<uint32_t>(vi2 + 1), vf16.l);
            for (int c = 0; c < 3; ++c) acc[c] = madd(acc[c], vf18.l[c], vf25.l[1]);
            m.st(static_cast<uint32_t>(vi12 + 1), vf28.l);
            for (int c = 0; c < 3; ++c) vf16.l[c] = madd(acc[c], vf19.l[c], vf25.l[2]);
            std::memcpy(m.q(static_cast<uint32_t>(vi2)), vf23.l, 8);
            lastVi12 = vi12;
            lastVi13 = m.iw(1022u, 3);
        } while ((vi1 & 0xFFFFu) != (vi8 & 0xFFFFu));
        const int32_t cnt = m.iw(vi7 - 1u, 0);
        int32_t vi4f = vi4, vi1f = cnt;
        if (cnt != 0)
        { // stitch loop 0x1dc8: copy whole records (UV, colour, XYZ) for strip joins
            const uint32_t end = vi7 + static_cast<uint32_t>(cnt);
            do
            {
                const uint32_t a5 = slot(m, vi7, 0, vi3), a6 = slot(m, vi7, 2, vi3);
                const uint32_t a4 = slot(m, vi7, 1, vi3), a1 = slot(m, vi7, 3, vi3);
                vf2.l[3] = fromInt(static_cast<int16_t>(a4 & 0xFFFFu));
                m.ld(a6 + 2u, vf1.l, 3); m.ld(a6 + 1u, vf14.l, 4); m.ld(a6, vf13.l, 4);
                m.ld(a5 + 2u, vf2.l, 3); m.ld(a5 + 1u, vf4.l, 4); m.ld(a5, vf3.l, 4);
                vf1.l[3] = fromInt(static_cast<int16_t>(a1 & 0xFFFFu));
                ++vi7;
                m.st(a1 + 1u, vf14.l); m.st(a1, vf13.l);
                m.st(a4 + 2u, vf2.l); m.st(a4 + 1u, vf4.l); m.st(a4, vf3.l);
                m.st(a1 + 2u, vf1.l);
                vi5 = a5; vi6 = a6; vi4f = static_cast<int32_t>(a4); vi1f = static_cast<int32_t>(a1);
            } while ((vi7 & 0xFFFFu) != (end & 0xFFFFu));
        }
        (void)vi1f;
        CullOut co{};
        if (cull)
        {
            if (!cullCore(m, vi3 + 3u, 4u, m.iw(vi7, 0) & 0x1FF, co)) return kCull; // scratch copy: safe
            std::memcpy(vf2.l, co.last, 16);
            vi4f = static_cast<int32_t>(co.ptr);
            vi5 = static_cast<uint32_t>(co.w16);
        }
        m.ld(vi7 + 1u, vf1.l, 4);
        m.st(vi3 - 1u, vf1.l);
        gifBytes(m, vi3 - 1u, gif);
        gifBytes(m, 0x3F6u, gif);
        m.ld(vi7, vf1.l, 4);
        m.st(vi3 - 1u, vf1.l);
        gifBytes(m, vi3 - 1u, gif);
        // Leave the registers as the microcode does (later programs may read them).
        std::memcpy(st.vf[1], vf[1].l, sizeof(float) * 4 * 31);
        std::memcpy(st.acc, acc, sizeof(acc));
        st.i = cull ? 1000.0f : 64.0f;
        if (cull) st.clip = co.clip;
        const int32_t vis[16] = {0, static_cast<int32_t>(vi3) - 1, 0x3F6, static_cast<int32_t>(vi3), vi4f,
                                 static_cast<int32_t>(vi5), static_cast<int32_t>(vi6), static_cast<int32_t>(vi7),
                                 static_cast<int32_t>(vi8), static_cast<int32_t>(vi9), vi10, vi11, lastVi12,
                                 lastVi13, lastVi14, st.vi[15]};
        for (int k = 1; k < 16; ++k) st.vi[k] = static_cast<int32_t>(static_cast<int16_t>(vis[k] & 0xFFFF));
        setFlags(st, cull ? vf[2].l : vf[16].l, 0xEu);
        st.pc = 0x1F08u; // after the E-bit XGKICK pair at 0x1ef8 and its delay slot
        st.q = q;
        return kHandled;
    }

    // 0x210: skinned mesh, same scheme as 0x220 without env UVs (3-qword records); loop 0x1740
    Fallback run210(VU1State &st, uint8_t *data, std::vector<uint8_t> &gif)
    {
        Mem m{data};
        if (m.iw(1019u, 3) != 0) return kOtherPc;  // variant at 0x21f0
        const bool cull = m.iw(1022u, 3) != 0;     // cull pass at 0x1ac8 after the stitch
        const uint32_t top = st.top & 0x3FFu, n = st.itop & 0x3FFu;
        const uint32_t vi3 = top == 0x27Bu ? 0x181u : 0x2FCu;
        V vf[32];
        std::memcpy(vf, st.vf, sizeof(vf));
        vf[0] = V{{0, 0, 0, 1}};
        const V zero{{0, 0, 0, 0}};
        V &vf1 = vf[1], &vf2 = vf[2], &vf3 = vf[3], &vf4 = vf[4];
        V &vf13 = vf[13], &vf14 = vf[14], &vf15 = vf[15], &vf16 = vf[16], &vf17 = vf[17], &vf18 = vf[18];
        V &vf19 = vf[19], &vf20 = vf[20], &vf21 = vf[21], &vf22 = vf[22], &vf23 = vf[23], &vf24 = vf[24];
        V &vf25 = vf[25], &vf26 = vf[26], &vf27 = vf[27], &vf28 = vf[28];
        uint32_t vi1 = top, vi5 = top + n, vi6 = top + 2u * n, vi7 = top + 3u * n + 2u;
        vf18 = vf17 = vf16 = zero;
        for (int c = 0; c < 3; ++c) vf15.l[c] = 0.0f;
        { float h[4]; m.ld(vi7, h, 4); vf3.l[1] = h[1]; vf3.l[3] = h[3]; }
        ++vi7;
        vf14 = zero;
        int32_t vi11 = m.iw(vi7 - 1u, 2), vi10 = m.iw(vi7 - 1u, 0);
        vf13 = zero;
        for (int c = 0; c < 3; ++c) vf4.l[c] = 0.0f;
        vf19 = zero;
        vf3.l[1] = itof(vf3.l[1], 1.0f); vf3.l[3] = itof(vf3.l[3], 1.0f);
        vf1.l[0] = 255.0f;
        vf2.l[2] = std::ldexp(1.0f, 65);
        uint32_t vi9 = vi1 + 1u;
        vf2.l[0] = vf2.l[1] = 526336.0f;
        const uint32_t vi8 = top + n + 2u;
        { float h[4]; m.ld(1023u, h, 4); vf1.l[1] = h[1]; vf1.l[3] = h[3]; }
        const int32_t vi4 = 0xFF;
        float acc[4] = {st.acc[0], st.acc[1], st.acc[2], st.acc[3]};
        float q = st.q;
        auto rowLoad = [&](V &v, int32_t base, int off) { m.ld(static_cast<uint32_t>(base + off), v.l, 4); };
        auto mulaBc = [&](const V &a, float b) { for (int c = 0; c < 4; ++c) acc[c] = mul(a.l[c], b); };
        auto maddBc = [&](V &d, const V &a, float b) { for (int c = 0; c < 4; ++c) d.l[c] = madd(acc[c], a.l[c], b); };
        int32_t lastVi2 = st.vi[2], lastVi12 = st.vi[12], lastVi13 = st.vi[13], lastVi14 = st.vi[14];
        do
        {
            mulaBc(vf[9], vf13.l[0]);
            m.ld(vi5++, vf22.l, 3);
            for (int c = 0; c < 4; ++c) acc[c] = madd(acc[c], vf[10].l[c], vf13.l[1]);
            m.ld(vi1++, vf23.l, 3);
            for (int c = 0; c < 4; ++c) acc[c] = madd(acc[c], vf[11].l[c], vf13.l[2]);
            int32_t vi13 = m.iw(vi6, 1);
            maddBc(vf20, vf[12], vf13.l[3]);
            q = divq(1.0f, vf14.l[3]);
            mulaBc(vf[6], vf15.l[0]);
            int32_t vi12 = m.iw(vi6, 2);
            for (int c = 0; c < 4; ++c) acc[c] = madd(acc[c], vf[7].l[c], vf15.l[1]);
            int32_t vi2 = m.iw(vi6, 0);
            maddBc(vf15, vf[8], vf15.l[2]);
            vi13 += static_cast<int32_t>(vi3);
            for (int c = 0; c < 3; ++c) vf21.l[c] = add(vf4.l[c], vf2.l[c]);
            rowLoad(vf24, vi13, 1);
            for (int c = 0; c < 3; ++c) vf22.l[c] = itof(vf22.l[c], 32768.0f);
            vi12 += static_cast<int32_t>(vi3);
            for (int c = 0; c < 3; ++c) vf23.l[c] = itof(vf23.l[c], 16.0f);
            m.ld(static_cast<uint32_t>(vi13 + 2), vf25.l, 3);
            for (int c = 0; c < 4; ++c) vf13.l[c] = maxf(vf15.l[c], 0.0f);
            const bool sw = (vi1 & 0xFFFFu) == (vi9 & 0xFFFFu);
            for (int c = 0; c < 3; ++c) vf4.l[c] = mul(vf14.l[c], q);
            if (sw)
            { // 0x1958: next matrix (one bone) or a 2-4 bone blend from the header list
                vf2.l[3] = add(vf3.l[3], vf3.l[1]);
                vf14.l[1] = mul(vf3.l[1], vf1.l[1]); vf14.l[3] = mul(vf3.l[3], vf1.l[1]);
                rowLoad(vf16, vi10, 0);
                if (vi11 == vi4)
                {
                    ++g_paths[4];
                    vi9 = static_cast<uint32_t>(m.iw(vi7 - 1u, 3));
                    { float h[4]; m.ld(vi7, h, 4); vf17.l[1] = h[1]; vf17.l[3] = h[3]; }
                    ++vi7;
                    rowLoad(vf19, vi10, 3);
                    rowLoad(vf18, vi10, 2);
                    vi9 += vi1;
                    vf3.l[1] = itof(vf17.l[1], 1.0f); vf3.l[3] = itof(vf17.l[3], 1.0f);
                    rowLoad(vf17, vi10, 1);
                    vi10 = m.iw(vi7 - 1u, 0);
                    vi11 = m.iw(vi7 - 1u, 2);
                }
                else
                {
                    rowLoad(vf19, vi11, 3);
                    rowLoad(vf18, vi11, 2);
                    const bool zSum = sub(vf2.l[3], vf1.l[0]) == 0.0f; // FSAND vi13, 1 (weights sum 255)
                    rowLoad(vf17, vi11, 1);
                    rowLoad(vf15, vi11, 0);
                    { float h[4]; m.ld(vi7, h, 4); vf26.l[1] = h[1]; vf26.l[3] = h[3]; }
                    ++vi7;
                    rowLoad(vf28, vi10, 3);
                    mulaBc(vf19, vf14.l[3]);
                    rowLoad(vf27, vi10, 1);
                    vf3.l[1] = itof(vf26.l[1], 1.0f); vf3.l[3] = itof(vf26.l[3], 1.0f);
                    rowLoad(vf26, vi10, 2);
                    maddBc(vf19, vf28, vf14.l[1]);
                    vi11 = m.iw(vi7 - 1u, 2);
                    mulaBc(vf17, vf14.l[3]);
                    vi10 = m.iw(vi7 - 1u, 0);
                    maddBc(vf17, vf27, vf14.l[1]);
                    vi9 = vi1 + 1u;
                    mulaBc(vf15, vf14.l[3]);
                    maddBc(vf16, vf16, vf14.l[1]);
                    mulaBc(vf18, vf14.l[3]);
                    maddBc(vf18, vf26, vf14.l[1]);
                    ++g_paths[zSum ? 5 : 6];
                    lastVi13 = zSum ? 1 : 0;
                    if (!zSum)
                    { // third and fourth bones
                        const int32_t vi14 = m.iw(vi7 - 1u, 0);
                        const int32_t vi13b = m.iw(vi7 - 1u, 2);
                        lastVi14 = vi14;
                        { float h[4]; m.ld(vi7, h, 4); vf26.l[1] = h[1]; vf26.l[3] = h[3]; }
                        ++vi7;
                        vi10 = m.iw(vi7 - 1u, 0);
                        vf14.l[1] = mul(vf3.l[1], vf1.l[1]); vf14.l[3] = mul(vf3.l[3], vf1.l[1]);
                        rowLoad(vf27, vi14, 2);
                        vf3.l[1] = itof(vf26.l[1], 1.0f); vf3.l[3] = itof(vf26.l[3], 1.0f);
                        rowLoad(vf26, vi14, 1);
                        rowLoad(vf15, vi14, 0);
                        mulaBc(vf27, vf14.l[1]);
                        vi11 = m.iw(vi7 - 1u, 2);
                        maddBc(vf18, vf18, 1.0f);
                        mulaBc(vf26, vf14.l[1]);
                        rowLoad(vf26, vi14, 3);
                        maddBc(vf17, vf17, 1.0f);
                        mulaBc(vf15, vf14.l[1]);
                        maddBc(vf16, vf16, 1.0f);
                        mulaBc(vf26, vf14.l[1]);
                        maddBc(vf19, vf19, 1.0f);
                        lastVi13 = vi13b;
                        if (vi13b != vi4)
                        {
                            ++g_paths[7];
                            rowLoad(vf15, vi13b, 2);
                            rowLoad(vf26, vi13b, 1);
                            mulaBc(vf15, vf14.l[3]);
                            rowLoad(vf15, vi13b, 0);
                            maddBc(vf18, vf18, 1.0f);
                            mulaBc(vf26, vf14.l[3]);
                            rowLoad(vf26, vi13b, 3);
                            maddBc(vf17, vf17, 1.0f);
                            mulaBc(vf15, vf14.l[3]);
                            maddBc(vf16, vf16, 1.0f);
                            mulaBc(vf26, vf14.l[3]);
                            maddBc(vf19, vf19, 1.0f);
                        }
                    }
                }
            }
            for (int c = 0; c < 4; ++c) vf14.l[c] = add(vf[5].l[c], vf20.l[c]);
            vi2 += static_cast<int32_t>(vi3);
            mulaBc(vf16, vf23.l[0]);
            vf25.l[3] = fromInt(static_cast<int16_t>(vi12 & 0xFFFF));
            for (int c = 0; c < 4; ++c) acc[c] = madd(acc[c], vf17.l[c], vf23.l[1]);
            vf21.l[3] = fromInt(static_cast<int16_t>(vi2 & 0xFFFF));
            for (int c = 0; c < 4; ++c) acc[c] = madd(acc[c], vf18.l[c], vf23.l[2]);
            m.st(static_cast<uint32_t>(vi12 + 1), vf24.l);
            for (int c = 0; c < 4; ++c) vf24.l[c] = minf(vf14.l[c], vf1.l[3]);
            ++vi6;
            maddBc(vf14, vf19, 1.0f);
            m.st(static_cast<uint32_t>(vi12 + 2), vf25.l);
            for (int c = 0; c < 3; ++c) acc[c] = mul(vf16.l[c], vf22.l[0]);
            m.st(static_cast<uint32_t>(vi2 + 2), vf21.l);
            for (int c = 0; c < 3; ++c) acc[c] = madd(acc[c], vf17.l[c], vf22.l[1]);
            for (int c = 0; c < 3; ++c) vf15.l[c] = madd(acc[c], vf18.l[c], vf22.l[2]);
            m.st(static_cast<uint32_t>(vi2 + 1), vf24.l);
            lastVi2 = vi2; lastVi12 = vi12;
            lastVi13 = m.iw(1022u, 3);
        } while ((vi1 & 0xFFFFu) != (vi8 & 0xFFFFu));
        const int32_t cnt = m.iw(vi7 - 1u, 0);
        int32_t vi1f = cnt, vi2f = lastVi2, vi4f = vi4;
        if (cnt != 0)
        { // stitch loop 0x1828: copy colour and position records for strip joins
            const uint32_t end = vi7 + static_cast<uint32_t>(cnt);
            vi2f = static_cast<int32_t>(end);
            do
            {
                const uint32_t a6 = slot(m, vi7, 2, vi3), a4 = slot(m, vi7, 1, vi3);
                const uint32_t a5 = slot(m, vi7, 0, vi3), a1 = slot(m, vi7, 3, vi3);
                vf2.l[3] = fromInt(static_cast<int16_t>(a4 & 0xFFFFu));
                m.ld(a6 + 2u, vf1.l, 3); m.ld(a6 + 1u, vf4.l, 4);
                m.ld(a5 + 2u, vf2.l, 3); m.ld(a5 + 1u, vf3.l, 4);
                vf1.l[3] = fromInt(static_cast<int16_t>(a1 & 0xFFFFu));
                ++vi7;
                m.st(a1 + 1u, vf4.l); m.st(a4 + 2u, vf2.l); m.st(a4 + 1u, vf3.l); m.st(a1 + 2u, vf1.l);
                vi5 = a5; vi6 = a6; vi4f = static_cast<int32_t>(a4); vi1f = static_cast<int32_t>(a1);
            } while ((vi7 & 0xFFFFu) != (end & 0xFFFFu));
        }
        CullOut co{};
        if (cull)
        {
            if (!cullCore(m, vi3 + 2u, 3u, m.iw(vi7, 0) & 0x1FF, co)) return kCull; // scratch copy: safe
            std::memcpy(vf2.l, co.last, 16);
            std::memcpy(vf1.l, co.consts, 16);
            vi2f = 0;
            vi4f = static_cast<int32_t>(co.ptr);
            vi5 = static_cast<uint32_t>(co.w16);
        }
        (void)vi1f;
        m.ld(vi7, vf1.l, 4);
        m.st(vi3 - 1u, vf1.l);
        gifBytes(m, vi3 - 1u, gif);
        std::memcpy(st.vf[1], vf[1].l, sizeof(float) * 4 * 31);
        std::memcpy(st.acc, acc, sizeof(acc));
        st.q = q;
        st.i = cull ? 1000.0f : 526336.0f;
        if (cull) st.clip = co.clip;
        const int32_t vis[16] = {0, static_cast<int32_t>(vi3) - 1, vi2f, static_cast<int32_t>(vi3), vi4f,
                                 static_cast<int32_t>(vi5), static_cast<int32_t>(vi6), static_cast<int32_t>(vi7),
                                 static_cast<int32_t>(vi8), static_cast<int32_t>(vi9), vi10, vi11, lastVi12,
                                 lastVi13, lastVi14, st.vi[15]};
        for (int k = 1; k < 16; ++k) st.vi[k] = static_cast<int32_t>(static_cast<int16_t>(vis[k] & 0xFFFF));
        setFlags(st, cull ? vf[2].l : vf[15].l, 0xEu);
        st.pc = 0x1910u; // after the E-bit XGKICK pair at 0x1900 and its delay slot
        return kHandled;
    }

    // Small setter programs and the Kelethin sprite overlay (gameplay, item 24 round 3).
    Fallback run0f0(VU1State &st, uint8_t *data)
    { // 0x12d8: fill qwords 0..251 with the matrix vf1-vf4 repeated
        Mem m{data};
        for (uint32_t a = 0; a < 252u; a += 4u)
            for (uint32_t k = 0; k < 4u; ++k) m.st(a + k, st.vf[1 + k]);
        st.vi[1] = 0x40; st.vi[2] = 0xFC; st.vi[3] = 0xFB;
        st.pc = 0x1328u;
        return kHandled;
    }
    Fallback run020(VU1State &st, uint8_t *data)
    { // 0x11e0: load vf18, vf6-8, vf5, vf15 from TOP; vi13 = sign flags of vf18 - 1; copy vf18
        Mem m{data};
        const uint32_t top = st.top & 0x3FFu;
        const int regs[6] = {18, 6, 7, 8, 5, 15};
        for (int k = 0; k < 6; ++k) m.ld(top + k, st.vf[regs[k]], 4);
        float r[4];
        for (int c = 0; c < 4; ++c) r[c] = sub(st.vf[18][c], 1.0f);
        m.st(1015u, st.vf[18]);
        setFlags(st, r, 0xFu);
        st.vi[1] = 0xF0;
        st.vi[13] = static_cast<int32_t>(st.mac & 0xF0u);
        st.pc = 0x1238u;
        return kHandled;
    }
    Fallback run010(VU1State &st, uint8_t *data)
    { // 0xfc0: vf1-4 from TOP; 256/|row| for the first three columns (scale) into qword 1022
        Mem m{data};
        const uint32_t top = st.top & 0x3FFu;
        for (int k = 0; k < 4; ++k) m.ld(top + k, st.vf[1 + k], 4);
        float acc[4], *v31 = st.vf[31];
        for (int c = 0; c < 4; ++c) acc[c] = mul(st.vf[1][c], st.vf[1][c]);
        for (int c = 0; c < 4; ++c) acc[c] = madd(acc[c], st.vf[2][c], st.vf[2][c]);
        v31[3] = fromInt(static_cast<int16_t>(st.itop & 0xFFFFu));
        for (int c = 0; c < 3; ++c) v31[c] = madd(acc[c], st.vf[3][c], st.vf[3][c]);
        float q = rsqrtq(1.0f, v31[0]);
        v31[0] = add(0.0f, q);
        q = rsqrtq(1.0f, v31[1]);
        v31[1] = add(0.0f, q);
        q = rsqrtq(1.0f, v31[2]);
        v31[2] = add(0.0f, q);
        for (int c = 0; c < 3; ++c) v31[c] = mul(v31[c], 256.0f);
        m.st(1022u, v31);
        std::memcpy(st.acc, acc, 16);
        st.q = q;
        st.i = 256.0f;
        setFlags(st, v31, 0xEu);
        st.vi[1] = static_cast<int16_t>(top + 4u);
        st.vi[2] = static_cast<int16_t>(st.itop & 0xFFFFu);
        st.pc = 0x1058u;
        return kHandled;
    }
    Fallback run3ce0Kel(VU1State &st, uint8_t *data, std::vector<uint8_t> &gif)
    { // Kelethin overlay at 0x3ce0: camera-facing sprites, 4 corners from centre +- size, UV table
        Mem m{data};
        float (*vf)[4] = st.vf;
        float acc[4];
        for (int c = 0; c < 4; ++c) acc[c] = st.acc[c];
        auto xf = [&](float *d, const float *p) { // MULAx/MADDAy/MADDAz/MADDw with vf1-vf4
            for (int c = 0; c < 4; ++c) acc[c] = mul(vf[1][c], p[0]);
            for (int c = 0; c < 4; ++c) acc[c] = madd(acc[c], vf[2][c], p[1]);
            for (int c = 0; c < 4; ++c) acc[c] = madd(acc[c], vf[3][c], p[2]);
            for (int c = 0; c < 4; ++c) d[c] = madd(acc[c], vf[4][c], 1.0f);
        };
        uint32_t clip = st.clip;
        const float lim = norm(vf[27][3]);
        uint32_t limBits;
        std::memcpy(&limBits, &lim, 4);
        const int32_t limit = (limBits & 0x7F800000u) ? static_cast<int32_t>(limBits & 0x7FFFFFFFu) : 0x7FFFFF;
        auto doClip = [&](const float *v) {
            uint32_t f = 0;
            for (int c = 0; c < 3; ++c)
                for (int sgn = 0; sgn < 2; ++sgn)
                {
                    uint32_t b;
                    std::memcpy(&b, &v[c], 4);
                    b ^= sgn ? 0x80000000u : 0u;
                    int32_t o;
                    std::memcpy(&o, &b, 4);
                    if (o > limit) f |= 1u << (2 * c + sgn);
                }
            clip = ((clip << 6) | f) & 0xFFFFFFu;
        };
        vf[7][2] = add(0.0f, 0.0f);
        const int32_t vi6a = static_cast<int16_t>(st.itop & 0xFFFF);
        vf[6][2] = add(0.0f, 0.0f);
        const int32_t vi2 = st.vi[2], vi3 = st.vi[3];
        int32_t vi4 = static_cast<int16_t>(vi2 & 0xFFFF);
        int32_t vi1 = static_cast<int16_t>((vi4 + vi6a) & 0xFFFF);
        int32_t vi5 = static_cast<int16_t>((vi4 + 0x80) & 0xFFFF);
        vf[5][2] = std::ldexp(1.0f, 65);
        const int32_t vi7 = static_cast<int16_t>((vi1 + vi6a) & 0xFFFF);
        vi1 = vi6a | vi3;
        vf[5][0] = vf[5][1] = 526336.0f;
        clip = 0;
        const int32_t vi6 = static_cast<int16_t>((vi7 + vi6a) & 0xFFFF);
        auto iswW = [&](int32_t a, int32_t v) {
            const uint32_t val = static_cast<uint16_t>(v & 0xFFFF);
            std::memcpy(m.q(static_cast<uint32_t>(a)) + 3, &val, 4);
        };
        auto iswX = [&](int32_t a, int32_t v) {
            const uint32_t val = static_cast<uint16_t>(v & 0xFFFF);
            std::memcpy(m.q(static_cast<uint32_t>(a)), &val, 4);
        };
        auto sqMask = [&](int32_t a, const float *v, uint32_t lanes) { // lanes bit0 = x
            uint32_t *q = m.q(static_cast<uint32_t>(a));
            for (int c = 0; c < 4; ++c) if (lanes & (1u << c)) std::memcpy(q + c, &v[c], 4);
        };
        iswX(vi5, vi1);
        sqMask(vi5, vf[28], 0xEu);
        ++vi5;
        float q = st.q;
        do
        {
            m.ld(static_cast<uint32_t>(vi4++), vf[8], 4);
            m.ld(static_cast<uint32_t>(vi4++), vf[10], 3);
            m.ld(static_cast<uint32_t>(vi4++), vf[9], 2);
            vi1 = m.iw(static_cast<uint32_t>(vi4 - 1), 2);
            m.st(static_cast<uint32_t>(vi5++), vf[8]);
            for (int c = 0; c < 3; ++c) vf[10][c] = itof(vf[10][c], 16.0f);
            for (int c = 0; c < 2; ++c) vf[6][c] = itof(vf[9][c], 16.0f);
            m.ld(static_cast<uint32_t>(vi1), vf[8], 2);
            for (int c = 0; c < 3; ++c) vf[11][c] = add(vf[10][c], vf[6][c]);
            vf[7][0] = add(0.0f, vf[6][1]);
            sqMask(vi5++, vf[8], 0x3u);
            vf[7][1] = sub(0.0f, vf[6][0]);
            iswW(vi5, vi3);
            for (int c = 0; c < 3; ++c) vf[9][c] = sub(vf[10][c], vf[6][c]);
            for (int c = 0; c < 4; ++c) acc[c] = mul(vf[1][c], vf[11][0]);
            for (int c = 0; c < 4; ++c) acc[c] = madd(acc[c], vf[2][c], vf[11][1]);
            for (int c = 0; c < 3; ++c) vf[13][c] = sub(vf[10][c], vf[7][c]);
            for (int c = 0; c < 3; ++c) vf[10][c] = add(vf[10][c], vf[7][c]);
            for (int c = 0; c < 4; ++c) acc[c] = madd(acc[c], vf[3][c], vf[11][2]);
            for (int c = 0; c < 4; ++c) vf[12][c] = madd(acc[c], vf[4][c], 1.0f);
            xf(vf[11], vf[13]);
            q = divq(1.0f, vf[12][3]);
            xf(vf[10], vf[10]);
            for (int c = 0; c < 4; ++c) acc[c] = mul(vf[1][c], vf[9][0]);
            for (int c = 0; c < 4; ++c) acc[c] = madd(acc[c], vf[2][c], vf[9][1]);
            for (int c = 0; c < 3; ++c) vf[12][c] = mul(vf[12][c], q);
            q = divq(1.0f, vf[11][3]);
            for (int c = 0; c < 4; ++c) acc[c] = madd(acc[c], vf[3][c], vf[9][2]);
            for (int c = 0; c < 4; ++c) vf[9][c] = madd(acc[c], vf[4][c], 1.0f);
            doClip(vf[12]);
            for (int c = 0; c < 3; ++c) vf[12][c] = add(vf[12][c], vf[5][c]);
            m.ld(static_cast<uint32_t>(vi1 + 1), vf[6], 2);
            for (int c = 0; c < 3; ++c) vf[11][c] = mul(vf[11][c], q);
            q = divq(1.0f, vf[10][3]);
            sqMask(vi5++, vf[12], 0x7u);
            sqMask(vi5, vf[6], 0x1u);
            doClip(vf[11]);
            sqMask(vi5++, vf[8], 0x2u);
            for (int c = 0; c < 3; ++c) vf[11][c] = add(vf[11][c], vf[5][c]);
            iswW(vi5, vi3);
            for (int c = 0; c < 3; ++c) vf[10][c] = mul(vf[10][c], q);
            q = divq(1.0f, vf[9][3]);
            sqMask(vi5++, vf[11], 0x7u);
            sqMask(vi5, vf[8], 0x1u);
            doClip(vf[10]);
            sqMask(vi5++, vf[6], 0x2u);
            for (int c = 0; c < 3; ++c) vf[8][c] = add(vf[10][c], vf[5][c]);
            for (int c = 0; c < 3; ++c) vf[9][c] = mul(vf[9][c], q);
            doClip(vf[9]);
            for (int c = 0; c < 3; ++c) vf[9][c] = add(vf[9][c], vf[5][c]);
            vi1 = ((clip & 0xBEFBEFu) != 0u ? 1 : 0) + 0x7FFF;
            iswW(vi5, vi1);
            sqMask(vi5++, vf[8], 0x7u);
            sqMask(vi5++, vf[6], 0x3u);
            iswW(vi5, vi1);
            sqMask(vi5++, vf[9], 0x7u);
            vi4 = static_cast<int16_t>(vi4 & 0xFFFF);
        } while ((vi4 & 0xFFFF) != (vi6 & 0xFFFF));
        const int32_t kick = static_cast<int16_t>((vi2 + 0x80) & 0xFFFF);
        gifBytes(m, static_cast<uint32_t>(kick), gif);
        std::memcpy(st.acc, acc, 16);
        st.q = q;
        st.clip = clip;
        st.i = 526336.0f;
        st.vi[1] = kick; st.vi[2] = static_cast<int16_t>((vi2 + 0x200) & 0xFFFF);
        st.vi[4] = vi4; st.vi[5] = static_cast<int16_t>(vi5 & 0xFFFF); st.vi[6] = vi6; st.vi[7] = vi7;
        setFlags(st, vf[9], 0xEu);
        st.pc = 0u; // E at 0x3ff0: the PC wraps past the end of micro memory
        return kHandled;
    }

    Fallback run0a0(VU1State &st, uint8_t *data)
    { // 0x2e0 via 0xa0: matrix and constants from TOP, [TOP+4].x blocks of 4 qwords copied to 0..
        Mem m{data};
        float (*vf)[4] = st.vf;
        const int32_t top = static_cast<int32_t>(st.top & 0x3FFu);
        const int32_t n = m.iw(static_cast<uint32_t>(top + 4), 0);
        if (n <= 0) return kOtherPc; // the loop would run 64K times: leave it to the interpreter
        int32_t vi1 = top;
        for (int r : {1, 2, 3, 4, 5, 6, 7, 8, 11}) m.ld(static_cast<uint32_t>(vi1++), vf[r], 4);
        ++vi1;
        int32_t vi3 = 0;
        for (int32_t k = 0; k < n; ++k)
        {
            for (int r : {31, 30, 29, 28}) m.ld(static_cast<uint32_t>(vi1++), vf[r], 4);
            for (int r : {31, 30, 29, 28}) m.st(static_cast<uint32_t>(vi3++), vf[r]);
        }
        vf[5][2] = add(vf[0][2], 8388863.0f); // LOI raw 0x4b0000ff, 0x4b000000, 2, 1
        vf[5][1] = add(vf[0][1], 8388608.0f);
        vf[9][2] = sub(vf[1][2], vf[1][2]);
        vf[9][0] = add(vf[0][0], 2.0f);
        vf[9][1] = add(vf[0][1], 1.0f);
        st.i = 1.0f;
        st.vi[1] = static_cast<int16_t>(vi1 & 0xFFFF); st.vi[2] = 0; st.vi[3] = static_cast<int16_t>(vi3 & 0xFFFF);
        st.vi[5] = 0; st.vi[8] = -1;
        setFlags(st, vf[9], 0x4u);
        st.pc = 0x03E0u;
        return kHandled;
    }
    Fallback run130(VU1State &st, uint8_t *data, std::vector<uint8_t> &gif)
    { // 0xd10 via 0x130: a polyline into a ribbon (normal * width / length), continued across kicks
        Mem m{data};
        float (*vf)[4] = st.vf;
        float acc[4];
        for (int c = 0; c < 4; ++c) acc[c] = st.acc[c];
        auto s16 = [](int32_t v) { return static_cast<int32_t>(static_cast<int16_t>(v & 0xFFFF)); };
        for (int r : {25, 27, 26})
            for (int c = 0; c < 4; ++c) vf[r][c] = sub(vf[0][c], vf[0][c]);
        int32_t vi3 = static_cast<int32_t>(st.itop & 0x3FFu);
        int32_t vi2 = vi3 + 0x8B;
        int32_t vi7 = vi2 - 1;
        const int32_t vi11 = 0x80 - (vi3 & 0x1FF), vi4 = s16(vi3 + vi11);
        const int32_t vi9 = st.vi[9], vi12 = st.vi[12];
        int32_t vi5 = 0, vi10 = st.vi[10], vi1 = 0;
        if (vi12 != 0)
        { // continuation: the last 4 qwords of the previous kick start this ribbon
            vi5 = 1;
            for (int r : {31, 30, 29, 28}) m.st(static_cast<uint32_t>(vi2++), vf[r]);
        }
        uint32_t clip = st.clip;
        float q = st.q;
        do
        {
            m.ld(static_cast<uint32_t>(vi3++), vf[31], 4);
            for (int c = 0; c < 3; ++c) vf[31][c] = itof(vf[31][c], 16.0f);
            vf[31][3] = itof(vf[31][3], 1.0f);
            for (int c = 0; c < 3; ++c) vf[31][c] = mul(vf[31][c], 8.0f);
            for (int c = 0; c < 4; ++c) acc[c] = mul(vf[1][c], vf[31][0]);
            for (int c = 0; c < 4; ++c) acc[c] = madd(acc[c], vf[2][c], vf[31][1]);
            for (int c = 0; c < 4; ++c) acc[c] = madd(acc[c], vf[3][c], vf[31][2]);
            for (int c = 0; c < 4; ++c) vf[30][c] = madd(acc[c], vf[4][c], 1.0f);
            { // CLIPw vf30, vf30w
                const float w = norm(vf[30][3]);
                uint32_t wb;
                std::memcpy(&wb, &w, 4);
                const int32_t limit = (wb & 0x7F800000u) ? static_cast<int32_t>(wb & 0x7FFFFFFFu) : 0x7FFFFF;
                uint32_t f = 0;
                for (int c = 0; c < 3; ++c)
                    for (int sgn = 0; sgn < 2; ++sgn)
                    {
                        const float x = norm(vf[30][c]);
                        uint32_t b;
                        std::memcpy(&b, &x, 4);
                        b ^= sgn ? 0x80000000u : 0u;
                        int32_t o;
                        std::memcpy(&o, &b, 4);
                        if (o > limit) f |= 1u << (2 * c + sgn);
                    }
                clip = ((clip << 6) | f) & 0xFFFFFFu;
            }
            q = divq(1.0f, vf[30][3]);
            vi1 = (clip & 0x3Fu) != 0u ? 1 : 0;
            const float wv = fromInt(s16(vi1 != 0 ? vi9 : vi10)); // MFIR.w: ADC (vi9) or the count
            vf[27][3] = wv;
            vf[25][3] = wv;
            for (int c = 0; c < 4; ++c) vf[30][c] = mul(vf[30][c], q);
            for (int c = 0; c < 4; ++c) vf[29][c] = sub(vf[30][c], vf[20][c]);
            std::memcpy(vf[20], vf[30], 16);
            for (int c = 0; c < 4; ++c) vf[28][c] = mul(vf[29][c], vf[29][c]);
            for (int c = 0; c < 4; ++c) vf[28][c] = add(vf[28][c], vf[28][1]);
            const float rq = rsqrtq(vf[9][3], vf[28][0]); // RSQRT: its Q is read after the WAITQ
            vf[26][0] = add(vf[0][0], vf[29][1]);
            vi10 = s16(vi10 - 1);
            vf[26][1] = sub(vf[0][1], vf[29][0]);
            for (int c = 0; c < 4; ++c) vf[26][c] = mul(vf[26][c], q);
            q = rq;
            for (int c = 0; c < 4; ++c) vf[26][c] = mul(vf[26][c], q);
            vf[26][0] = add(vf[26][0], vf[26][0]);
            for (int c = 0; c < 3; ++c) vf[30][c] = mul(vf[30][c], vf[6][c]);
            for (int c = 0; c < 3; ++c) vf[30][c] = add(vf[30][c], vf[7][c]);
            for (int c = 0; c < 3; ++c) vf[27][c] = add(vf[30][c], vf[26][c]);
            for (int c = 0; c < 3; ++c) vf[25][c] = sub(vf[30][c], vf[26][c]);
            vf[31][3] = sub(vf[5][3], vf[31][3]);
            for (int c = 0; c < 4; ++c) vf[31][c] = mul(vf[31][c], vf[9][2]);
            vf[31][0] = add(vf[9][0], vf[31][3]);
            ++vi5;
            vf[31][1] = add(vf[9][1], 0.0f);
            m.st(static_cast<uint32_t>(vi2++), vf[31]);
            vf[31][1] = add(vf[31][1], vf[11][3]);
            m.st(static_cast<uint32_t>(vi2++), vf[27]);
            m.st(static_cast<uint32_t>(vi2++), vf[31]);
            m.st(static_cast<uint32_t>(vi2++), vf[25]);
        } while ((vi3 & 0xFFFF) != (vi4 & 0xFFFF));
        m.st(static_cast<uint32_t>(vi7), vf[8]);
        vi5 |= vi9;
        { const uint32_t v = static_cast<uint16_t>(vi5 & 0xFFFF); std::memcpy(m.q(static_cast<uint32_t>(vi7)), &v, 4); }
        if (vi12 == 0)
        { // first kick: the state tag and two registers go first
            vi7 -= 3;
            m.st(static_cast<uint32_t>(vi7), vf[11]);
            m.st(static_cast<uint32_t>(vi7 + 1), vf[12]);
            m.st(static_cast<uint32_t>(vi7 + 2), vf[13]);
        }
        gifBytes(m, static_cast<uint32_t>(vi7), gif);
        const int keep[4] = {31, 30, 29, 28}; // LQ -4..-1(vi2): the ribbon's last 4 qwords
        for (int k = 0; k < 4; ++k) m.ld(static_cast<uint32_t>(vi2 - 4 + k), vf[keep[k]], 4);
        std::memcpy(st.acc, acc, 16);
        st.q = q;
        st.clip = clip;
        st.i = 8.0f;
        st.vi[1] = vi1; st.vi[2] = s16(vi2); st.vi[3] = s16(vi3); st.vi[4] = vi4; st.vi[5] = s16(vi5);
        st.vi[7] = s16(vi7); st.vi[10] = vi10; st.vi[11] = s16(vi11); st.vi[12] = 1;
        setFlags(st, vf[31], 0x4u);
        st.pc = 0x0F60u; // E at 0xf50, its delay slot at 0xf58
        return kHandled;
    }
    Fallback run0d0(VU1State &st, uint8_t *data)
    { // 0x15a8 via 0xd0: the 3x4 rows at TOP+1.. times the matrix at [TOP].x into qwords 0-3
        Mem m{data};
        float (*vf)[4] = st.vf;
        float acc[4];
        g_sticky = 0u; // no prologue SUB
        const int32_t vi1 = static_cast<int32_t>(st.top & 0x3FFu), vi2 = m.iw(static_cast<uint32_t>(vi1), 0);
        m.ld(static_cast<uint32_t>(vi1 + 1), vf[31], 4);
        m.ld(static_cast<uint32_t>(vi1 + 2), vf[30], 4);
        m.ld(static_cast<uint32_t>(vi1 + 3), vf[29], 4);
        for (int r = 0; r < 4; ++r) m.ld(static_cast<uint32_t>(vi2 + r), vf[27 - r], 4);
        for (int l = 0; l < 4; ++l)
        { // MULA/MADDA/MADD by lane l of vf31/vf30/vf29 (w: + vf24 * vf0w); results vf23..vf20
            for (int c = 0; c < 4; ++c) acc[c] = mul(vf[27][c], vf[31][l]);
            for (int c = 0; c < 4; ++c) acc[c] = madd(acc[c], vf[26][c], vf[30][l]);
            float *d = vf[23 - l];
            if (l < 3)
                for (int c = 0; c < 4; ++c) d[c] = madd(acc[c], vf[25][c], vf[29][l]);
            else
            {
                for (int c = 0; c < 4; ++c) acc[c] = madd(acc[c], vf[25][c], vf[29][l]);
                for (int c = 0; c < 4; ++c) d[c] = madd(acc[c], vf[24][c], 1.0f);
            }
        }
        for (int r = 0; r < 4; ++r) m.st(static_cast<uint32_t>(r), vf[23 - r]);
        std::memcpy(st.acc, acc, 16);
        st.vi[1] = vi1; st.vi[2] = vi2;
        setFlags(st, vf[20], 0xFu);
        st.pc = 0x1670u;
        return kHandled;
    }
    Fallback run140(VU1State &st, uint8_t *data)
    { // 0xcb8 via 0x140: constants from qwords 0-5, vf20 = 0, vi9 = 0x8000, vi10 += vi9
        Mem m{data};
        float (*vf)[4] = st.vf;
        m.ld(0u, vf[8], 4);
        m.ld(1u, vf[11], 4);
        m.ld(2u, vf[12], 4);
        m.ld(3u, vf[13], 4);
        m.ld(4u, vf[9], 4);
        std::memcpy(&vf[5][3], m.q(5u) + 3, 4);
        for (int c = 0; c < 4; ++c) vf[20][c] = sub(vf[0][c], vf[0][c]);
        st.vi[10] = static_cast<int16_t>((m.iw(5u, 1) + 0x8000) & 0xFFFF);
        st.vi[12] = 0;
        st.vi[9] = static_cast<int16_t>(0x8000);
        setFlags(st, vf[20], 0xFu);
        st.pc = 0x0D10u;
        return kHandled;
    }
    Fallback run3cf0(VU1State &st, uint8_t *data, std::vector<uint8_t> &gif)
    { // 0x3cf0 overlay (weapon swooshes): point pairs into a strip; ADC from the last 4 CLIPs
        Mem m{data};
        float (*vf)[4] = st.vf;
        float acc[4];
        for (int c = 0; c < 4; ++c) acc[c] = st.acc[c];
        g_sticky = 0u; // no prologue SUB here: the sticky bits come from the loop's own ops
        auto doClip = [](uint32_t &clip, const float *v) { // CLIPw v, v.w
            uint32_t wb;
            const float w = norm(v[3]);
            std::memcpy(&wb, &w, 4);
            const int32_t limit = (wb & 0x7F800000u) ? static_cast<int32_t>(wb & 0x7FFFFFFFu) : 0x7FFFFF;
            uint32_t f = 0;
            for (int c = 0; c < 3; ++c)
                for (int sgn = 0; sgn < 2; ++sgn)
                {
                    uint32_t b;
                    const float x = norm(v[c]);
                    std::memcpy(&b, &x, 4);
                    b ^= sgn ? 0x80000000u : 0u;
                    int32_t o;
                    std::memcpy(&o, &b, 4);
                    if (o > limit) f |= 1u << (2 * c + sgn);
                }
            clip = ((clip << 6) | f) & 0xFFFFFFu;
        };
        auto sqXY = [&](int32_t a, const float *v) { std::memcpy(m.q(static_cast<uint32_t>(a)), v, 8); };
        auto s16 = [](int32_t v) { return static_cast<int32_t>(static_cast<int16_t>(v & 0xFFFF)); };
        int32_t vi2 = static_cast<int32_t>(st.itop & 0x3FFu);
        int32_t vi3 = vi2 & 0x200;
        int32_t vi4 = vi3 + 0x8B;
        int32_t vi5 = vi4 - 1;
        vi3 += 0x80;
        uint32_t clip = 0; // FCSET 0
        const int32_t vi9 = st.vi[9], vi12 = st.vi[12];
        int32_t vi6 = 0, vi10 = st.vi[10], vi1 = st.vi[1];
        if (vi12 != 0)
        { // continuation: the last 5 qwords of the previous kick start this strip
            for (int r : {27, 31, 30, 29, 28}) m.st(static_cast<uint32_t>(vi4++), vf[r]);
            vi6 = 1;
        }
        float q = st.q;
        do
        {
            m.ld(static_cast<uint32_t>(vi2++), vf[15], 4);
            m.ld(static_cast<uint32_t>(vi2++), vf[14], 4);
            for (int c = 0; c < 3; ++c) vf[15][c] = itof(vf[15][c], 16.0f);
            vf[12][3] = vf[14][3];
            vf[10][3] = itof(vf[15][3], 1.0f);
            for (int c = 0; c < 3; ++c) vf[14][c] = itof(vf[14][c], 16.0f);
            for (int c = 0; c < 3; ++c) vf[15][c] = mul(vf[15][c], 8.0f);
            for (int c = 0; c < 3; ++c) vf[14][c] = mul(vf[14][c], 8.0f);
            for (int c = 0; c < 4; ++c) acc[c] = mul(vf[1][c], vf[15][0]);
            for (int c = 0; c < 4; ++c) acc[c] = madd(acc[c], vf[2][c], vf[15][1]);
            for (int c = 0; c < 4; ++c) acc[c] = madd(acc[c], vf[3][c], vf[15][2]);
            for (int c = 0; c < 4; ++c) vf[15][c] = madd(acc[c], vf[4][c], 1.0f);
            for (int c = 0; c < 4; ++c) acc[c] = mul(vf[1][c], vf[14][0]);
            for (int c = 0; c < 4; ++c) acc[c] = madd(acc[c], vf[2][c], vf[14][1]);
            for (int c = 0; c < 4; ++c) acc[c] = madd(acc[c], vf[3][c], vf[14][2]);
            doClip(clip, vf[15]);
            q = divq(1.0f, vf[15][3]);
            for (int c = 0; c < 4; ++c) vf[14][c] = madd(acc[c], vf[4][c], 1.0f);
            doClip(clip, vf[14]);
            for (int c = 0; c < 3; ++c) vf[15][c] = mul(vf[15][c], q);
            q = divq(1.0f, vf[14][3]);
            for (int c = 0; c < 3; ++c) vf[10][c] = mul(vf[15][c], vf[6][c]);
            for (int c = 0; c < 3; ++c) vf[15][c] = mul(vf[14][c], q);
            for (int c = 0; c < 3; ++c) vf[14][c] = add(vf[10][c], vf[7][c]);
            for (int c = 0; c < 3; ++c) vf[15][c] = mul(vf[15][c], vf[6][c]);
            vi1 = clip != 0u ? 1 : 0; // FCAND vi1, 0xffffff
            for (int c = 0; c < 3; ++c) vf[15][c] = add(vf[15][c], vf[7][c]);
            const float wv = fromInt(s16(vi1 != 0 ? vi9 : vi10)); // MFIR.w: ADC (vi9) or the count
            vf[14][3] = wv;
            vf[15][3] = wv;
            m.st(static_cast<uint32_t>(vi4++), vf[12]);
            vf[10][3] = sub(vf[5][3], vf[10][3]);
            ++vi6;
            vi10 = s16(vi10 - 1);
            vf[10][3] = mul(vf[10][3], vf[9][2]);
            vf[10][1] = add(vf[9][1], 0.0f);
            vf[10][0] = add(vf[9][0], vf[10][3]);
            sqXY(vi4++, vf[10]);
            vf[10][1] = add(vf[10][1], vf[11][3]);
            m.st(static_cast<uint32_t>(vi4++), vf[14]);
            sqXY(vi4++, vf[10]);
            m.st(static_cast<uint32_t>(vi4++), vf[15]);
        } while ((vi2 & 0xFFFF) != (vi3 & 0xFFFF));
        vi1 = vi6 | vi9;
        m.st(static_cast<uint32_t>(vi5), vf[8]);
        { const uint32_t v = static_cast<uint16_t>(vi1 & 0xFFFF); std::memcpy(m.q(static_cast<uint32_t>(vi5)), &v, 4); }
        if (vi12 == 0)
        { // first kick of a swoosh: its state tag and two registers go first
            vi5 -= 3;
            m.st(static_cast<uint32_t>(vi5 + 1), vf[12]);
            m.st(static_cast<uint32_t>(vi5), vf[11]);
            m.st(static_cast<uint32_t>(vi5 + 2), vf[13]);
        }
        const int keep[5] = {28, 29, 30, 31, 27}; // LQ -1..-5(vi4): the strip's last 5 qwords
        for (int k = 0; k < 5; ++k) m.ld(static_cast<uint32_t>(vi4 - 1 - k), vf[keep[k]], 4);
        gifBytes(m, static_cast<uint32_t>(vi5), gif);
        std::memcpy(st.acc, acc, 16);
        st.q = q;
        st.clip = clip;
        st.i = 8.0f;
        st.vi[1] = vi1; st.vi[2] = s16(vi2); st.vi[3] = s16(vi3); st.vi[4] = s16(vi4); st.vi[5] = s16(vi5);
        st.vi[6] = s16(vi6); st.vi[10] = vi10; st.vi[12] = 1;
        setFlags(st, vf[10], 0x4u);
        st.pc = 0x3FE0u; // E at 0x3fd0, its delay slot at 0x3fd8
        return kHandled;
    }

    Fallback run180(VU1State &st, uint8_t *data, std::vector<uint8_t> &gif)
    { // 0x900: screen sprites, one bone matrix per entry, two corners (centre +- size), UV 4..26
        Mem m{data};
        float (*vf)[4] = st.vf;
        float acc[4];
        for (int c = 0; c < 4; ++c) acc[c] = st.acc[c];
        int32_t vi4 = st.vi[4] & 0x100;
        vi4 = (vi4 + 0x100) & 0x100;
        int32_t vi2 = vi4 + 0x201, vi3 = vi2 + 0x32;
        const int32_t vi7 = vi3 - 1;
        int32_t vi5 = m.iw(static_cast<uint32_t>(vi2 - 1), 0);
        const int32_t vi6 = static_cast<int16_t>((vi5 + vi2) & 0xFFFF);
        for (int c = 0; c < 4; ++c) vf[28][c] = vf[29][c] = 0.0f;
        for (int c = 0; c < 4; ++c) // ADDi vf0 + 4.0 / 26.0 (w lane adds vf0.w = 1), then FTOI4
        {
            const int32_t a4 = c == 3 ? 80 : 64, a26 = c == 3 ? 432 : 416;
            std::memcpy(&vf[27][c], &a4, 4);
            std::memcpy(&vf[26][c], &a26, 4);
        }
        g_sticky |= 1u;
        int32_t vi13 = st.vi[13];
        do
        {
            vi13 = m.iw(static_cast<uint32_t>(vi2), 3);
            m.ld(static_cast<uint32_t>(vi2), vf[31], 4);
            ++vi2;
            for (int c = 0; c < 4; ++c) vf[31][c] = itof(vf[31][c], 16.0f);
            vi13 = (vi13 & 0xFF) + 0x100;
            for (int k = 0; k < 4; ++k) m.ld(static_cast<uint32_t>(vi13 + k), vf[1 + k], 4);
            vf[31][3] = mul(vf[31][3], vf[20][0]);
            for (int c = 0; c < 4; ++c) acc[c] = mul(vf[1][c], vf[31][0]);
            for (int c = 0; c < 4; ++c) acc[c] = madd(acc[c], vf[2][c], vf[31][1]);
            for (int c = 0; c < 4; ++c) acc[c] = madd(acc[c], vf[3][c], vf[31][2]);
            for (int c = 0; c < 4; ++c) vf[30][c] = madd(acc[c], vf[4][c], 1.0f);
            for (int c = 0; c < 2; ++c) vf[29][c] = add(vf[30][c], vf[31][3]);
            for (int c = 0; c < 2; ++c) vf[28][c] = sub(vf[30][c], vf[31][3]);
            m.st(static_cast<uint32_t>(vi3++), vf[27]);
            m.st(static_cast<uint32_t>(vi3++), vf[29]);
            m.st(static_cast<uint32_t>(vi3++), vf[26]);
            m.st(static_cast<uint32_t>(vi3++), vf[28]);
            vi2 = static_cast<int16_t>(vi2 & 0xFFFF);
        } while ((vi2 & 0xFFFF) != (vi6 & 0xFFFF));
        { uint32_t *q = m.q(static_cast<uint32_t>(vi7)); std::memcpy(q + 1, &vf[14][1], 12); }
        vi5 |= st.vi[9];
        { const uint32_t v = static_cast<uint16_t>(vi5 & 0xFFFF); std::memcpy(m.q(static_cast<uint32_t>(vi7)), &v, 4); }
        gifBytes(m, static_cast<uint32_t>(vi7), gif);
        std::memcpy(st.acc, acc, 16);
        st.i = 26.0f;
        st.vi[1] = 0x100; st.vi[2] = static_cast<int16_t>(vi2); st.vi[3] = static_cast<int16_t>(vi3);
        st.vi[4] = vi4; st.vi[5] = static_cast<int16_t>(vi5 & 0xFFFF); st.vi[6] = vi6; st.vi[7] = vi7;
        st.vi[13] = vi13; st.vi[14] = 0x100; st.vi[15] = 0xFF;
        setFlags(st, vf[28], 0xCu);
        st.pc = 0x0A48u;
        return kHandled;
    }

    int32_t ftoiS(float v, double scale) // FTOIn: normalized operand, double product, saturate
    {
        const double x = static_cast<double>(norm(v)) * scale;
        if (x >= 2147483647.0) return 2147483647;
        if (x <= -2147483648.0) return -2147483647 - 1;
        return static_cast<int32_t>(x);
    }
    void ftoiV(float *d, const float *v, double scale, uint32_t lanes = 0xFu)
    {
        float t[4];
        for (int c = 0; c < 4; ++c) { const int32_t i = ftoiS(v[c], scale); std::memcpy(&t[c], &i, 4); }
        for (int c = 0; c < 4; ++c) if (lanes & (1u << c)) d[c] = t[c];
    }
    int32_t mtir(float v) { uint32_t b; std::memcpy(&b, &v, 4); return static_cast<int16_t>(b & 0xFFFFu); }
    Fallback run1d0(VU1State &st, uint8_t *data)
    { // 0x1338 via 0x1d0: copy bone matrices (3 rows each, 1.12 fixed + w/4) into qwords 0.., factor 1
        Mem m{data};
        float (*vf)[4] = st.vf;
        float acc[4];
        for (int c = 0; c < 4; ++c) acc[c] = st.acc[c];
        for (int c = 0; c < 4; ++c) vf[22][c] = add(c == 3 ? 1.0f : 0.0f, 1.0f);
        for (int c = 0; c < 4; ++c) vf[23][c] = add(c == 3 ? 1.0f : 0.0f, 0.0f);
        int32_t vi1 = static_cast<int16_t>(st.top & 0x3FFu);
        const int32_t vi5 = m.iw(static_cast<uint32_t>(vi1), 0);
        vi1 += 1;
        m.ld(static_cast<uint32_t>(vi1++), vf[31], 4);
        m.ld(static_cast<uint32_t>(vi1++), vf[30], 4);
        m.ld(static_cast<uint32_t>(vi1++), vf[29], 4);
        { const uint32_t v = static_cast<uint16_t>(vi5 & 0xFFFF); std::memcpy(m.q(1023u) + 2, &v, 4); }
        int32_t vi2 = 0, vi4 = 0;
        const int32_t vi3 = static_cast<int16_t>((vi5 * 3 + vi1) & 0xFFFF);
        auto itofRow = [&](float *r) {
            for (int c = 0; c < 3; ++c) r[c] = itof(r[c], 4096.0f);
            r[3] = itof(r[3], 16.0f);
        };
        itofRow(vf[31]); itofRow(vf[30]);
        itofRow(vf[29]);
        m.ld(static_cast<uint32_t>(vi4++), vf[27], 4);
        m.ld(static_cast<uint32_t>(vi4++), vf[26], 4);
        m.ld(static_cast<uint32_t>(vi4++), vf[25], 4);
        vi4 += 1;
        do
        {
            vf[31][3] = mul(vf[31][3], 0.25f);
            vf[30][3] = mul(vf[30][3], 0.25f);
            vf[29][3] = mul(vf[29][3], 0.25f);
            const int rows[3] = {31, 30, 29}, olds[3] = {27, 26, 25}, outs[3] = {20, 19, 17};
            for (int k = 0; k < 3; ++k)
            {
                for (int c = 0; c < 4; ++c) acc[c] = mul(vf[rows[k]][c], vf[22][0]);
                m.ld(static_cast<uint32_t>(vi1++), vf[rows[k]], 4);
                for (int c = 0; c < 4; ++c) vf[outs[k]][c] = madd(acc[c], vf[olds[k]][c], vf[23][0]);
                m.ld(static_cast<uint32_t>(vi4++), vf[olds[k]], 4);
            }
            itofRow(vf[31]);
            m.st(static_cast<uint32_t>(vi2++), vf[20]);
            m.st(static_cast<uint32_t>(vi2++), vf[19]);
            itofRow(vf[30]);
            m.st(static_cast<uint32_t>(vi2++), vf[17]);
            vi2 += 1;
            itofRow(vf[29]);
            vi4 += 1;
            vi1 = static_cast<int16_t>(vi1 & 0xFFFF);
        } while ((vi1 & 0xFFFF) != (vi3 & 0xFFFF));
        std::memcpy(st.acc, acc, 16);
        st.i = 0.25f;
        st.vi[1] = vi1; st.vi[2] = static_cast<int16_t>(vi2); st.vi[3] = vi3;
        st.vi[4] = static_cast<int16_t>(vi4); st.vi[5] = vi5;
        setFlags(st, vf[17], 0xFu);
        st.pc = 0x1460u;
        return kHandled;
    }

    Fallback boneXform(VU1State &st, Mem &m, int m0, int32_t outBase)
    { // bone rows at qword 0.. times the matrix vf[m0..m0+3], 4 rows per bone at outBase (count 1023.z)
        float (*vf)[4] = st.vf;
        const int32_t count = m.iw(1023u, 2);
        if (count <= 0) return kOtherPc;
        float acc[4];
        int32_t vi1 = 0, vi2 = outBase, vi3 = count;
        m.ld(static_cast<uint32_t>(vi1++), vf[28], 4);
        m.ld(static_cast<uint32_t>(vi1++), vf[29], 4);
        m.ld(static_cast<uint32_t>(vi1++), vf[30], 4);
        auto col = [&](float *d, int lane) {
            for (int c = 0; c < 4; ++c) acc[c] = mul(vf[m0][c], vf[28][lane]);
            for (int c = 0; c < 4; ++c) acc[c] = madd(acc[c], vf[m0 + 1][c], vf[29][lane]);
            for (int c = 0; c < 4; ++c) d[c] = madd(acc[c], vf[m0 + 2][c], vf[30][lane]);
        };
        auto tail = [&]() { // w column, loads of the next bone interleaved, then vf27
            for (int c = 0; c < 4; ++c) acc[c] = mul(vf[m0][c], vf[28][3]);
            m.ld(static_cast<uint32_t>(vi1++), vf[28], 4);
            for (int c = 0; c < 4; ++c) acc[c] = madd(acc[c], vf[m0 + 1][c], vf[29][3]);
            m.ld(static_cast<uint32_t>(vi1++), vf[29], 4);
            for (int c = 0; c < 4; ++c) acc[c] = madd(acc[c], vf[m0 + 2][c], vf[30][3]);
            m.ld(static_cast<uint32_t>(vi1++), vf[30], 4);
            for (int c = 0; c < 4; ++c) vf[27][c] = madd(acc[c], vf[m0 + 3][c], 1.0f);
            for (int c = 0; c < 4; ++c) acc[c] = mul(vf[m0][c], vf[28][0]);
        };
        col(vf[24], 0); col(vf[25], 1); col(vf[26], 2);
        vi1 += 1;
        tail();
        do
        {
            for (int c = 0; c < 4; ++c) acc[c] = madd(acc[c], vf[m0 + 1][c], vf[29][0]);
            m.st(static_cast<uint32_t>(vi2++), vf[24]);
            for (int c = 0; c < 4; ++c) vf[24][c] = madd(acc[c], vf[m0 + 2][c], vf[30][0]);
            m.st(static_cast<uint32_t>(vi2++), vf[25]);
            m.st(static_cast<uint32_t>(vi2++), vf[26]);
            m.st(static_cast<uint32_t>(vi2++), vf[27]);
            col(vf[25], 1);
            vi3 -= 1;
            col(vf[26], 2);
            vi1 += 1;
            tail();
        } while (vi3 != 0);
        std::memcpy(st.acc, acc, 16);
        st.vi[1] = static_cast<int16_t>(vi1); st.vi[2] = static_cast<int16_t>(vi2); st.vi[3] = 0;
        setFlags(st, acc, 0xFu);
        return kHandled;
    }
    Fallback boneXformFast(VU1State &st, Mem &m, int m0, int32_t outBase); // boneXform with sv:: ops
    Fallback run060(VU1State &st, uint8_t *data)
    { // 0x1460 via 0x60: bone matrices in place times the camera matrix vf1-vf4
        Mem m{data};
        const Fallback r = boneXformFast(st, m, 1, 0);
        if (r == kHandled) st.pc = 0x1570u;
        return r;
    }
    Fallback run160(VU1State &st, uint8_t *data)
    { // 0x720 via 0x160: matrix vf20-23 (+vf14) from ITOP, bones times it into qwords 0x100..
        Mem m{data};
        if (m.iw(1023u, 2) <= 0) return kOtherPc;
        int32_t vi4 = static_cast<int16_t>(st.itop & 0x3FFu);
        const int regs[5] = {20, 21, 22, 23, 14};
        for (int k = 0; k < 5; ++k) m.ld(static_cast<uint32_t>(vi4++), st.vf[regs[k]], 4);
        const Fallback r = boneXformFast(st, m, 20, 0x100);
        if (r != kHandled) return r;
        m.ld(static_cast<uint32_t>(vi4), st.vf[20], 4);
        st.vi[4] = 0x100;
        st.vi[9] = static_cast<int16_t>(0x8000);
        st.pc = 0x0870u;
        return kHandled;
    }


    Fallback run0c0Scalar(VU1State &st, uint8_t *data, std::vector<uint8_t> &gif)
    { // 0x548 (vi5 != 0): the same particles one at a time, 4-qword records, reject sets ADC (vi10)
        Mem m{data};
        float (*vf)[4] = st.vf;
        float acc[4];
        for (int c = 0; c < 4; ++c) acc[c] = st.acc[c];
        int32_t vi3 = static_cast<int16_t>(st.itop & 0x3FFu);
        int32_t vi2 = vi3 + 0x80;
        const int32_t vi7 = vi2 - 1, vi4 = vi3 + 0x3C;
        int32_t vi1 = st.vi[1], vi10 = st.vi[10], vi12 = st.vi[12];
        uint32_t clip = st.clip;
        float q = st.q;
        auto xf = [&](float *d, const float *p) {
            for (int c = 0; c < 4; ++c) acc[c] = mul(vf[1][c], p[0]);
            for (int c = 0; c < 4; ++c) acc[c] = madd(acc[c], vf[2][c], p[1]);
            for (int c = 0; c < 4; ++c) acc[c] = madd(acc[c], vf[3][c], p[2]);
            for (int c = 0; c < 4; ++c) d[c] = madd(acc[c], vf[4][c], 1.0f);
        };
        do
        {
            vi12 = m.iw(static_cast<uint32_t>(vi3 + 1), 3);
            m.ld(static_cast<uint32_t>(vi3++), vf[31], 4);
            m.ld(static_cast<uint32_t>(vi3++), vf[30], 4);
            m.ld(static_cast<uint32_t>(vi12), vf[29], 4);
            m.ld(static_cast<uint32_t>(vi12 + 2), vf[20], 4);
            m.ld(static_cast<uint32_t>(vi12 + 3), vf[19], 4);
            for (int c = 0; c < 4; ++c) vf[31][c] = itof(vf[31][c], 1.0f);
            for (int c = 0; c < 4; ++c) vf[30][c] = itof(vf[30][c], 4096.0f);
            vf[31][3] = sub(vf[5][3], vf[31][3]);
            vf[30][3] = vf[29][0];
            vf[28][3] = sub(vf[31][3], vf[29][3]);
            for (int c = 0; c < 4; ++c) vf[25][c] = mul(vf[30][c], vf[28][3]);
            vf[25][3] = mul(vf[25][3], vf[28][3]);
            vf[25][2] = add(vf[25][2], vf[25][3]);
            for (int c = 0; c < 4; ++c) vf[25][c] = add(vf[25][c], vf[31][c]);
            for (int c = 0; c < 4; ++c) vf[30][c] = mul(vf[30][c], vf[31][3]);
            vf[30][3] = mul(vf[30][3], vf[31][3]);
            vf[30][2] = add(vf[30][2], vf[30][3]);
            for (int c = 0; c < 4; ++c) vf[30][c] = add(vf[30][c], vf[31][c]);
            xf(vf[27], vf[30]);
            { // CLIPw vf27, vf27w
                uint32_t wb;
                std::memcpy(&wb, &vf[27][3], 4);
                const int32_t limit = (wb & 0x7F800000u) ? static_cast<int32_t>(wb & 0x7FFFFFFFu) : 0x7FFFFF;
                uint32_t f = 0;
                for (int c = 0; c < 3; ++c)
                    for (int sg = 0; sg < 2; ++sg)
                    {
                        uint32_t b;
                        std::memcpy(&b, &vf[27][c], 4);
                        b ^= sg ? 0x80000000u : 0u;
                        int32_t o;
                        std::memcpy(&o, &b, 4);
                        if (o > limit) f |= 1u << (2 * c + sg);
                    }
                clip = ((clip << 6) | f) & 0xFFFFFFu;
            }
            q = divq(1.0f, vf[27][3]);
            for (int c = 0; c < 3; ++c) vf[27][c] = mul(vf[27][c], vf[6][c]);
            vi1 = (clip & 0x3Fu) != 0u ? 1 : 0;
            vi10 = vi1 != 0 ? -1 : 0;
            for (int c = 0; c < 4; ++c) vf[27][c] = mul(vf[27][c], q);
            for (int c = 0; c < 3; ++c) vf[27][c] = add(vf[27][c], vf[7][c]);
            xf(vf[26], vf[25]);
            for (int c = 0; c < 3; ++c) vf[26][c] = mul(vf[26][c], vf[6][c]);
            q = divq(1.0f, vf[26][3]);
            for (int c = 0; c < 4; ++c) vf[26][c] = mul(vf[26][c], q);
            for (int c = 0; c < 3; ++c) vf[26][c] = add(vf[26][c], vf[7][c]);
            for (int c = 0; c < 4; ++c) acc[c] = mul(vf[20][c], 1.0f);
            for (int c = 0; c < 4; ++c) vf[19][c] = madd(acc[c], vf[19][c], vf[31][3]);
            for (int c = 0; c < 4; ++c) vf[19][c] = maxf(vf[19][c], vf[5][1]);
            for (int c = 0; c < 4; ++c) vf[19][c] = minf(vf[19][c], vf[5][2]);
            m.st(static_cast<uint32_t>(vi2++), vf[19]);
            vf[19][3] = sub(vf[19][3], vf[19][3]);
            m.st(static_cast<uint32_t>(vi2++), vf[27]);
            m.st(static_cast<uint32_t>(vi2++), vf[19]);
            m.st(static_cast<uint32_t>(vi2++), vf[26]);
            { const uint32_t v = static_cast<uint16_t>(vi10 & 0xFFFF); std::memcpy(m.q(static_cast<uint32_t>(vi2 - 1)) + 3, &v, 4); }
        } while ((vi3 & 0xFFFF) != (vi4 & 0xFFFF));
        m.st(static_cast<uint32_t>(vi7), vf[11]);
        gifBytes(m, static_cast<uint32_t>(vi7), gif);
        std::memcpy(st.acc, acc, 16);
        st.q = q;
        st.clip = clip;
        st.vi[1] = vi1; st.vi[2] = static_cast<int16_t>(vi2); st.vi[3] = static_cast<int16_t>(vi3);
        st.vi[4] = static_cast<int16_t>(vi4); st.vi[7] = static_cast<int16_t>(vi7);
        st.vi[10] = static_cast<int16_t>(vi10); st.vi[12] = vi12;
        setFlags(st, vf[19], 0x1u);
        st.pc = 0x0710u;
        return kHandled;
    }
    Fallback run0c0Ref(VU1State &st, uint8_t *data, std::vector<uint8_t> &gif)
    { // 0x420 via 0xc0/0xb8: particle quads, a 3-stage software pipeline carried across kicks (loop 0x448)
        Mem m{data};
        if (st.vi[5] != 0) return run0c0Scalar(st, data, gif);
        float (*vf)[4] = st.vf;
        float acc[4];
        for (int c = 0; c < 4; ++c) acc[c] = st.acc[c];
        int32_t vi1 = st.vi[1], vi12 = st.vi[12];
        int32_t vi3 = static_cast<int16_t>(st.itop & 0x3FFu);
        int32_t vi2 = vi3 + 0x80;
        const int32_t vi7 = vi2 + 9, vi4 = vi3 + 0x40;
        uint32_t clip = st.clip;
        float q = st.q;
        auto clipW = [&](const float *v) {
            uint32_t wb;
            std::memcpy(&wb, &v[3], 4);
            const int32_t limit = (wb & 0x7F800000u) ? static_cast<int32_t>(wb & 0x7FFFFFFFu) : 0x7FFFFF;
            uint32_t f = 0;
            for (int c = 0; c < 3; ++c)
                for (int sg = 0; sg < 2; ++sg)
                {
                    uint32_t b;
                    std::memcpy(&b, &v[c], 4);
                    b ^= sg ? 0x80000000u : 0u;
                    int32_t o;
                    std::memcpy(&o, &b, 4);
                    if (o > limit) f |= 1u << (2 * c + sg);
                }
            clip = ((clip << 6) | f) & 0xFFFFFFu;
        };
        auto sqm = [&](int32_t a, const float *v, uint32_t lanes) {
            uint32_t *qq = m.q(static_cast<uint32_t>(a));
            for (int c = 0; c < 4; ++c) if (lanes & (1u << c)) std::memcpy(qq + c, &v[c], 4);
        };
        do
        {
            float v21w = vf[21][3];
            for (int c = 0; c < 4; ++c) vf[24][c] = mul(vf[9][c], v21w);
            m.ld(static_cast<uint32_t>(vi3++), vf[31], 4);
            for (int c = 0; c < 4; ++c) vf[29][c] = add(vf[29][c], vf[28][c]);
            vi12 = m.iw(static_cast<uint32_t>(vi3), 3);
            for (int c = 0; c < 4; ++c) vf[17][c] = minf(vf[17][c], vf[5][2]);
            m.ld(static_cast<uint32_t>(vi3++), vf[30], 4);
            for (int c = 0; c < 4; ++c) acc[c] = madd(acc[c], vf[4][c], 1.0f);
            m.ld(static_cast<uint32_t>(vi12 + 2), vf[20], 4);
            for (int c = 0; c < 4; ++c) vf[31][c] = itof(vf[31][c], 1.0f);
            const bool reject = vi1 != 0;
            for (int c = 0; c < 4; ++c) vf[27][c] = madd(acc[c], vf[3][c], vf[29][2]);
            m.ld(static_cast<uint32_t>(vi12 + 3), vf[19], 4);
            for (int c = 0; c < 4; ++c) vf[30][c] = itof(vf[30][c], 4096.0f);
            vf[26][3] = fromInt(reject ? static_cast<int16_t>(st.vi[8] & 0xFFFF) : 0);
            for (int c = 0; c < 3; ++c) vf[26][c] = add(vf[21][c], vf[24][c]);
            vf[22][3] = vf[29][3];
            vf[31][3] = sub(vf[5][3], vf[31][3]);
            m.ld(static_cast<uint32_t>(vi12), vf[29], 4);
            clipW(vf[27]);
            q = divq(1.0f, vf[27][3]);
            for (int c = 0; c < 3; ++c) vf[22][c] = mul(vf[27][c], vf[6][c]);
            for (int c = 0; c < 2; ++c) vf[18][c] = sub(vf[21][c], vf[24][c]);
            vi2 += 5;
            for (int c = 0; c < 4; ++c) vf[30][c] = mul(vf[30][c], vf[31][3]);
            vf[29][2] = mul(vf[29][2], vf[31][3]);
            vi1 = (clip & 0x3Fu) != 0u ? 1 : 0;
            for (int c = 0; c < 4; ++c) acc[c] = mul(vf[20][c], 1.0f);
            m.ld(static_cast<uint32_t>(vi12 + 1), vf[28], 4);
            m.st(static_cast<uint32_t>(vi2), vf[17]);
            for (int c = 0; c < 4; ++c) vf[17][c] = madd(acc[c], vf[19][c], vf[31][3]);
            for (int c = 0; c < 3; ++c) vf[23][c] = add(vf[31][c], vf[30][c]);
            sqm(vi2 + 6, vf[29], 0x3u);
            for (int c = 2; c < 4; ++c) vf[29][c] = mul(vf[29][c], vf[31][3]);
            m.st(static_cast<uint32_t>(vi2 - 3), vf[18]);
            for (int c = 0; c < 4; ++c) vf[21][c] = mul(vf[22][c], q);
            sqm(vi2 + 8, vf[28], 0x3u);
            for (int c = 0; c < 4; ++c) vf[17][c] = maxf(vf[17][c], vf[5][1]);
            for (int c = 0; c < 4; ++c) acc[c] = mul(vf[1][c], vf[23][0]);
            vf[28][2] = vf[23][2];
            for (int c = 0; c < 4; ++c) acc[c] = madd(acc[c], vf[2][c], vf[23][1]);
            m.st(static_cast<uint32_t>(vi2 - 1), vf[26]);
            for (int c = 0; c < 3; ++c) vf[21][c] = add(vf[21][c], vf[7][c]);
        } while ((vi3 & 0xFFFF) != (vi4 & 0xFFFF));
        m.st(static_cast<uint32_t>(vi7), vf[8]);
        gifBytes(m, static_cast<uint32_t>(vi7), gif);
        std::memcpy(st.acc, acc, 16);
        st.q = q;
        st.clip = clip;
        st.vi[1] = vi1; st.vi[2] = static_cast<int16_t>(vi2); st.vi[3] = static_cast<int16_t>(vi3);
        st.vi[4] = static_cast<int16_t>(vi4); st.vi[7] = static_cast<int16_t>(vi7);
        st.vi[12] = vi12;
        setFlags(st, vf[21], 0xEu);
        st.pc = 0x0538u;
        return kHandled;
    }
    // SIMD FMAC ops: one SSE op for the lanes in LM (bit c = lane c) with the scalar ops' results and
    // sticky bits; a lane the fast rules do not cover (under/overflow, zero sum of a zero product) runs
    // the whole op through the scalar functions instead. Same IEEE op, same MXCSR: same bits per lane.
    namespace sv
    {
        __attribute__((always_inline)) inline __m128 norm4(__m128 v)
        {
            const __m128i b = _mm_castps_si128(v);
            const __m128i e = _mm_and_si128(b, _mm_set1_epi32(0x7F800000));
            const __m128i s = _mm_and_si128(b, _mm_set1_epi32(static_cast<int>(0x80000000u)));
            const __m128i z = _mm_cmpeq_epi32(e, _mm_setzero_si128());
            const __m128i x = _mm_cmpeq_epi32(e, _mm_set1_epi32(0x7F800000));
            __m128i r = _mm_blendv_epi8(b, s, z);
            r = _mm_blendv_epi8(r, _mm_or_si128(s, _mm_set1_epi32(0x7F7FFFFF)), x);
            return _mm_castsi128_ps(r);
        }
        __attribute__((always_inline)) inline int normal4(__m128 v) // bit c: lane c as normal()
        {
            const __m128i a = _mm_and_si128(_mm_castps_si128(v), _mm_set1_epi32(0x7FFFFFFF));
            const __m128i ok = _mm_and_si128(_mm_cmpgt_epi32(a, _mm_set1_epi32(0x007FFFFF)),
                                             _mm_cmplt_epi32(a, _mm_set1_epi32(0x7F7FFFFF)));
            return _mm_movemask_ps(_mm_castsi128_ps(ok));
        }
        template <int LM> __attribute__((always_inline)) inline void put(float *d, __m128 r)
        {
            if constexpr (LM == 0xF) _mm_storeu_ps(d, r);
            else _mm_storeu_ps(d, _mm_blend_ps(_mm_loadu_ps(d), r, LM));
        }
        __attribute__((always_inline)) inline __m128 ld(const float *p) { return _mm_loadu_ps(p); }
        __attribute__((always_inline)) inline __m128 bc(float f) { return _mm_set1_ps(f); }
        template <int Op> __attribute__((noinline)) void slow(float *d, __m128 a, __m128 b, __m128 c, int lm)
        { // Op 0 add, 1 sub, 2 mul, 3 madd (c = acc)
            alignas(16) float as[4], bs[4], cs[4];
            _mm_store_ps(as, a); _mm_store_ps(bs, b); _mm_store_ps(cs, c);
            for (int k = 0; k < 4; ++k)
                if (lm & (1 << k))
                    d[k] = Op == 0 ? add(as[k], bs[k]) : Op == 1 ? sub(as[k], bs[k])
                         : Op == 2 ? mul(as[k], bs[k]) : madd(cs[k], as[k], bs[k]);
        }
        // N false: the inputs are known normal or +-0 (norm4 is then the identity)
        template <bool N> __attribute__((always_inline)) inline __m128 nrm(__m128 v)
        {
            if constexpr (N) return norm4(v);
            else return v;
        }
        // N false (DAZ on): lanes with an exponent-255 input take the slow path (norm4 would clamp them)
        template <bool N> __attribute__((always_inline)) inline int inf4(__m128 a, __m128 b)
        {
            if constexpr (N) return 0;
            else
            {
                const __m128i e = _mm_set1_epi32(0x7F800000);
                const __m128i x = _mm_and_si128(_mm_castps_si128(a), e), y = _mm_and_si128(_mm_castps_si128(b), e);
                return _mm_movemask_ps(_mm_castsi128_ps(_mm_or_si128(_mm_cmpeq_epi32(x, e), _mm_cmpeq_epi32(y, e))));
            }
        }
        template <int LM, bool N = true> __attribute__((always_inline)) inline void addV(uint32_t &sk, float *d, __m128 a, __m128 b)
        {
            const __m128 na = nrm<N>(a), nb = nrm<N>(b);
            const __m128 r = _mm_add_ps(na, nb);
            const int z = _mm_movemask_ps(_mm_cmpeq_ps(na, _mm_xor_ps(nb, _mm_set1_ps(-0.0f))));
            if (((normal4(r) | z) & ~inf4<N>(a, b) & LM) != LM) return slow<0>(d, a, b, b, LM);
            sk |= ((_mm_movemask_ps(r) & LM) ? 2u : 0u) | ((z & LM) ? 1u : 0u);
            put<LM>(d, r);
        }
        template <int LM, bool N = true> __attribute__((always_inline)) inline void subV(uint32_t &sk, float *d, __m128 a, __m128 b)
        {
            const __m128 na = nrm<N>(a), nb = nrm<N>(b);
            const __m128 r = _mm_sub_ps(na, nb);
            const int z = _mm_movemask_ps(_mm_cmpeq_ps(na, nb));
            if (((normal4(r) | z) & ~inf4<N>(a, b) & LM) != LM) return slow<1>(d, a, b, b, LM);
            sk |= ((_mm_movemask_ps(r) & LM) ? 2u : 0u) | ((z & LM) ? 1u : 0u);
            put<LM>(d, r);
        }
        template <int LM, bool N = true> __attribute__((always_inline)) inline void mulV(uint32_t &sk, float *d, __m128 a, __m128 b)
        {
            const __m128 na = nrm<N>(a), nb = nrm<N>(b);
            const __m128 r = _mm_mul_ps(na, nb); // a zero factor gives the signed zero fin would
            const __m128 zero = _mm_setzero_ps();
            const int z = _mm_movemask_ps(_mm_or_ps(_mm_cmpeq_ps(na, zero), _mm_cmpeq_ps(nb, zero)));
            if (((normal4(r) | z) & ~inf4<N>(a, b) & LM) != LM) return slow<2>(d, a, b, b, LM);
            sk |= ((_mm_movemask_ps(r) & LM) ? 2u : 0u) | ((z & LM) ? 1u : 0u);
            put<LM>(d, r);
        }
        template <int LM, bool N = true>
        __attribute__((always_inline)) inline void maddV(uint32_t &sk, float *d, __m128 acc, __m128 a, __m128 b)
        {
            const __m128 nc = norm4(acc), na = nrm<N>(a), nb = nrm<N>(b); // acc: the kept sum (keep)
            const __m128 zero = _mm_setzero_ps();
            const __m128 p = _mm_mul_ps(na, nb), r = _mm_add_ps(nc, p);
            const __m128 zp = _mm_or_ps(_mm_cmpeq_ps(na, zero), _mm_cmpeq_ps(nb, zero));
            const __m128 keep = _mm_andnot_ps(_mm_cmpeq_ps(nc, zero), zp); // zero product, acc != 0
            const int k = _mm_movemask_ps(keep);
            // zero product and zero acc: the exact zero sum, Z and the S of either (madd's fin and prodSticky)
            const int zz = _mm_movemask_ps(_mm_and_ps(zp, _mm_cmpeq_ps(nc, zero)));
            if ((((normal4(p) & normal4(r)) | k | zz) & ~inf4<N>(a, b) & LM) != LM) return slow<3>(d, a, b, acc, LM);
            const __m128 res = _mm_blendv_ps(r, nc, keep);
            sk |= ((_mm_movemask_ps(_mm_or_ps(p, res)) & LM) ? 2u : 0u) | (((k | zz) & LM) ? 1u : 0u);
            put<LM>(d, res);
        }
        template <int LM> __attribute__((always_inline)) inline void ftoi4V(float *d, __m128 v)
        { // FTOI4: v * 16 is exact in float (or inf), so truncation and saturation match ftoiS
            const __m128 x = _mm_mul_ps(norm4(v), _mm_set1_ps(16.0f));
            __m128i i = _mm_cvttps_epi32(x);
            i = _mm_blendv_epi8(i, _mm_set1_epi32(0x7FFFFFFF),
                                _mm_castps_si128(_mm_cmpge_ps(x, _mm_set1_ps(2147483648.0f))));
            put<LM>(d, _mm_castsi128_ps(i));
        }
        // Register forms: sticky to sk; NA/NB/NC false skips norm4 of an FMAC/ITOF result (identity)
        template <int Op> __attribute__((noinline)) __m128 slowR(__m128 old, __m128 a, __m128 b, __m128 c, int lm)
        {
            alignas(16) float d[4];
            _mm_store_ps(d, old);
            slow<Op>(d, a, b, c, lm);
            return _mm_load_ps(d);
        }
        template <int LM> __attribute__((always_inline)) inline __m128 keep(__m128 old, __m128 r)
        {
            if constexpr (LM == 0xF) return r;
            else return _mm_blend_ps(old, r, LM);
        }
        template <bool N> __attribute__((always_inline)) inline __m128 nz(__m128 v)
        {
            if constexpr (N) return norm4(v);
            else return v;
        }
        template <int LM, bool NA = true, bool NB = true>
        __attribute__((always_inline)) inline __m128 addR(uint32_t &sk, __m128 old, __m128 a, __m128 b)
        {
            const __m128 na = nz<NA>(a), nb = nz<NB>(b);
            const __m128 r = _mm_add_ps(na, nb);
            const int z = _mm_movemask_ps(_mm_cmpeq_ps(na, _mm_xor_ps(nb, _mm_set1_ps(-0.0f))));
            if (__builtin_expect(((normal4(r) | z) & LM) != LM, 0)) return slowR<0>(old, a, b, b, LM);
            sk |= ((_mm_movemask_ps(r) & LM) ? 2u : 0u) | ((z & LM) ? 1u : 0u);
            return keep<LM>(old, r);
        }
        template <int LM, bool NA = true, bool NB = true>
        __attribute__((always_inline)) inline __m128 mulR(uint32_t &sk, __m128 old, __m128 a, __m128 b)
        {
            const __m128 na = nz<NA>(a), nb = nz<NB>(b);
            const __m128 r = _mm_mul_ps(na, nb);
            const __m128 zero = _mm_setzero_ps();
            const int z = _mm_movemask_ps(_mm_or_ps(_mm_cmpeq_ps(na, zero), _mm_cmpeq_ps(nb, zero)));
            if (__builtin_expect(((normal4(r) | z) & LM) != LM, 0)) return slowR<2>(old, a, b, b, LM);
            sk |= ((_mm_movemask_ps(r) & LM) ? 2u : 0u) | ((z & LM) ? 1u : 0u);
            return keep<LM>(old, r);
        }
        template <int LM, bool NC = true, bool NA = true, bool NB = true>
        __attribute__((always_inline)) inline __m128 maddR(uint32_t &sk, __m128 old, __m128 acc, __m128 a, __m128 b)
        {
            const __m128 nc = nz<NC>(acc), na = nz<NA>(a), nb = nz<NB>(b);
            const __m128 zero = _mm_setzero_ps();
            const __m128 p = _mm_mul_ps(na, nb), r = _mm_add_ps(nc, p);
            const __m128 zp = _mm_or_ps(_mm_cmpeq_ps(na, zero), _mm_cmpeq_ps(nb, zero));
            const __m128 kp = _mm_andnot_ps(_mm_cmpeq_ps(nc, zero), zp); // zero product, acc != 0
            const int k = _mm_movemask_ps(kp);
            if (__builtin_expect((((normal4(p) & normal4(r)) | k) & LM) != LM, 0)) return slowR<3>(old, a, b, acc, LM);
            const __m128 res = _mm_blendv_ps(r, nc, kp);
            sk |= ((_mm_movemask_ps(_mm_or_ps(p, res)) & LM) ? 2u : 0u) | ((k & LM) ? 1u : 0u);
            return keep<LM>(old, res);
        }
        // Step forms: bad = lanes the fast rules miss (caller reruns the step), sg/zr = sticky S/Z
        struct Acc { __m128 bad, sg, zr; };
        template <int LM> __attribute__((always_inline)) inline __m128 lm()
        {
            return _mm_castsi128_ps(_mm_setr_epi32(LM & 1 ? -1 : 0, LM & 2 ? -1 : 0, LM & 4 ? -1 : 0, LM & 8 ? -1 : 0));
        }
        __attribute__((always_inline)) inline __m128 normalM(__m128 v) // lanes as normal()
        {
            const __m128i a = _mm_and_si128(_mm_castps_si128(v), _mm_set1_epi32(0x7FFFFFFF));
            return _mm_castsi128_ps(_mm_and_si128(_mm_cmpgt_epi32(a, _mm_set1_epi32(0x007FFFFF)),
                                                  _mm_cmplt_epi32(a, _mm_set1_epi32(0x7F7FFFFF))));
        }
        template <int LM> __attribute__((always_inline)) inline void note(Acc &x, __m128 ok, __m128 s, __m128 z)
        {
            if constexpr (LM == 0xF)
            {
                x.bad = _mm_or_ps(x.bad, _mm_xor_ps(ok, lm<0xF>()));
                x.sg = _mm_or_ps(x.sg, s);
                x.zr = _mm_or_ps(x.zr, z);
            }
            else
            {
                x.bad = _mm_or_ps(x.bad, _mm_andnot_ps(ok, lm<LM>()));
                x.sg = _mm_or_ps(x.sg, _mm_and_ps(s, lm<LM>()));
                x.zr = _mm_or_ps(x.zr, _mm_and_ps(z, lm<LM>()));
            }
        }
        template <int LM> __attribute__((always_inline)) inline __m128 addF(Acc &x, __m128 old, __m128 a, __m128 b)
        {
            const __m128 r = _mm_add_ps(a, b);
            const __m128 z = _mm_cmpeq_ps(a, _mm_xor_ps(b, _mm_set1_ps(-0.0f)));
            note<LM>(x, _mm_or_ps(normalM(r), z), r, z);
            return keep<LM>(old, r);
        }
        template <int LM> __attribute__((always_inline)) inline __m128 mulF(Acc &x, __m128 old, __m128 a, __m128 b)
        {
            const __m128 r = _mm_mul_ps(a, b);
            const __m128 zero = _mm_setzero_ps();
            const __m128 z = _mm_or_ps(_mm_cmpeq_ps(a, zero), _mm_cmpeq_ps(b, zero));
            note<LM>(x, _mm_or_ps(normalM(r), z), r, z);
            return keep<LM>(old, r);
        }
        template <int LM>
        __attribute__((always_inline)) inline __m128 maddF(Acc &x, __m128 old, __m128 c, __m128 a, __m128 b)
        {
            const __m128 zero = _mm_setzero_ps();
            const __m128 p = _mm_mul_ps(a, b), r = _mm_add_ps(c, p);
            const __m128 zp = _mm_or_ps(_mm_cmpeq_ps(a, zero), _mm_cmpeq_ps(b, zero));
            const __m128 kp = _mm_andnot_ps(_mm_cmpeq_ps(c, zero), zp);
            const __m128 res = _mm_blendv_ps(r, c, kp);
            note<LM>(x, _mm_or_ps(_mm_and_ps(normalM(p), normalM(r)), kp), _mm_or_ps(p, res), kp);
            return keep<LM>(old, res);
        }
        template <bool N> __attribute__((always_inline)) inline __m128 ftoi4R(__m128 v)
        {
            const __m128 x = _mm_mul_ps(nz<N>(v), _mm_set1_ps(16.0f));
            __m128i i = _mm_cvttps_epi32(x);
            i = _mm_blendv_epi8(i, _mm_set1_epi32(0x7FFFFFFF),
                                _mm_castps_si128(_mm_cmpge_ps(x, _mm_set1_ps(2147483648.0f))));
            return _mm_castsi128_ps(i);
        }
        template <int C> __attribute__((always_inline)) inline float ln(__m128 v)
        {
            return _mm_cvtss_f32(_mm_shuffle_ps(v, v, _MM_SHUFFLE(C, C, C, C)));
        }
        // MINI/MAX as minf/maxf (normalized operands; equal picks b) and ITOF as itof (int / scale)
        template <int LM, bool N = true> __attribute__((always_inline)) inline void minV(float *d, __m128 a, __m128 b)
        {
            put<LM>(d, _mm_min_ps(nrm<N>(a), nrm<N>(b)));
        }
        template <int LM, bool N = true> __attribute__((always_inline)) inline void maxV(float *d, __m128 a, __m128 b)
        {
            put<LM>(d, _mm_max_ps(nrm<N>(a), nrm<N>(b)));
        }
        template <int LM> __attribute__((always_inline)) inline void itofV(float *d, __m128 raw, float scale)
        {
            put<LM>(d, _mm_div_ps(_mm_cvtepi32_ps(_mm_castps_si128(raw)), _mm_set1_ps(scale)));
        }
    }
    float loiF(uint32_t bits) { float f; std::memcpy(&f, &bits, 4); return f; }
    // Scalar FMAC forms with the sticky bits in sk (the rare cases go through add/sub: g_sticky)
    __attribute__((always_inline)) inline float addL(uint32_t &sk, float a, float b)
    {
        const float na = norm(a), nb = norm(b), r = na + nb;
        if (__builtin_expect(normal(r), 1)) { sk |= std::signbit(r) ? 2u : 0u; return r; }
        if (na == -nb) { sk |= std::signbit(r) ? 3u : 1u; return r; }
        return add(a, b);
    }
    __attribute__((always_inline)) inline float subL(uint32_t &sk, float a, float b)
    {
        const float na = norm(a), nb = norm(b), r = na - nb;
        if (__builtin_expect(normal(r), 1)) { sk |= std::signbit(r) ? 2u : 0u; return r; }
        if (na == nb) { sk |= std::signbit(r) ? 3u : 1u; return r; }
        return sub(a, b);
    }
    __attribute__((always_inline)) inline float divq1L(uint32_t &di, uint32_t &dis, float den) // divq(1, den)
    {
        den = norm(den);
        if (__builtin_expect(den == 0.0f, 0))
        {
            di = 0x20u; dis |= 0x20u;
            return std::signbit(den) ? -std::numeric_limits<float>::max() : std::numeric_limits<float>::max();
        }
        di = 0u;
        return norm(1.0f / den);
    }
    __attribute__((always_inline)) inline float itof16(float raw) // ITOF4: exact, so * 1/16 == / 16
    {
        int32_t iv;
        std::memcpy(&iv, &raw, 4);
        return static_cast<float>(iv) * 0.0625f;
    }
    // 0x1c0 row loop in SSE with the VF registers in locals; run1c0T<false> is the reference order
    struct Water1c0
    {
        Mem m;
        __m128 n1, n2, n3, n4, v15, v21, v22, v24, v25, v26, v28, v29, acc;
        float v14w, v14wn, v27x, v30x, v31x, v31y, v31zn, v23x, v23y, q, kTex, kHalf;
        int32_t vi2, vi3, vi5, vi6;
        uint32_t sk = 0, di = 0, dis = 0;
        __m128 ld(int32_t a) { return _mm_loadu_ps(reinterpret_cast<const float *>(m.q(static_cast<uint32_t>(a)))); }
        void st(int32_t a, __m128 v) { _mm_storeu_ps(reinterpret_cast<float *>(m.q(static_cast<uint32_t>(a))), v); }
        template <bool F> __attribute__((always_inline)) inline void step() // F: first step, operands raw
        {
            v24 = sv::addR<7, F, false>(sk, v24, v24, v15);
            std::memcpy(&v30x, m.q(static_cast<uint32_t>(vi2++)), 4);
            const float s26x = subL(sk, sv::ln<0>(v22), v31x);
            const float qn = divq1L(di, dis, sv::ln<3>(v28));
            v31y = addL(sk, v31y, v14w);
            v22 = ld(vi5++);
            const float s26y = addL(sk, 0.0f, v27x);
            v23x = v31x; v23y = v31y;
            v31x = itof16(v30x);
            v21 = ld(vi6);
            v29 = sv::ftoi4R<F>(v29);
            v25 = _mm_blend_ps(v25, ld(vi6 + 1), 7);
            vi6 += 4;
            v22 = _mm_move_ss(v22, _mm_set_ss(itof16(sv::ln<0>(v22))));
            const __m128 in26 = _mm_blend_ps(v26, _mm_unpacklo_ps(_mm_set_ss(s26x), _mm_set_ss(s26y)), 3);
            v26 = sv::mulR<0xF, F, false>(sk, in26, in26, _mm_set1_ps(kTex));
            acc = sv::mulR<0xF, false, false>(sk, acc, n1, _mm_set1_ps(v31x));
            acc = sv::maddR<0xF, false, false, false>(sk, acc, acc, n2, _mm_set1_ps(v31y));
            st(vi3++, v29);
            acc = sv::maddR<0xF, false, false, false>(sk, acc, acc, n3, _mm_set1_ps(v31zn));
            st(vi3++, v24);
            q = qn;
            v24 = sv::mulR<7, F, false>(sk, v24, v28, _mm_set1_ps(q));
            v28 = sv::maddR<0xF, false, false, false>(sk, v28, acc, n4, _mm_set1_ps(1.0f));
            st(vi3++, v21);
            v27x = subL(sk, v23x, v31x);
            v29 = sv::addR<0xF, false, false>(sk, v29, v26, _mm_set1_ps(kHalf));
            st(vi3++, v25);
        }
        sv::Acc ax{_mm_setzero_ps(), _mm_setzero_ps(), _mm_setzero_ps()};
        // step<false> with the FMAC checks merged; any uncovered lane reruns step<false> from n's input
        __attribute__((always_inline)) inline void fastStep()
        {
            Water1c0 n = *this;
            sv::Acc &x = n.ax;
            x.bad = _mm_setzero_ps();
            n.v24 = sv::addF<7>(x, n.v24, n.v24, n.v15);
            std::memcpy(&n.v30x, m.q(static_cast<uint32_t>(n.vi2++)), 4);
            // SUB vf26x, ADD vf31y, ADD vf26y in one: a - b is a + (-b), bits and flags
            const __m128 sa = _mm_setr_ps(sv::ln<0>(n.v22), n.v31y, 0.0f, 0.0f);
            const __m128 sr = sv::addF<7>(x, sa, sa, _mm_setr_ps(-n.v31x, n.v14wn, n.v27x, 0.0f));
            const __m128 qv = _mm_div_ss(_mm_set_ss(1.0f), _mm_set_ss(sv::ln<3>(n.v28))); // DIV: den normal
            x.bad = _mm_or_ps(x.bad, _mm_andnot_ps(sv::normalM(qv), sv::lm<1>()));
            const float qn = _mm_cvtss_f32(qv);
            n.di = 0u;
            n.v31y = sv::ln<1>(sr);
            n.v22 = ld(n.vi5++);
            n.v23x = n.v31x; n.v23y = n.v31y;
            n.v31x = itof16(n.v30x);
            n.v21 = ld(n.vi6);
            const __m128 o29 = sv::ftoi4R<false>(n.v29);
            n.v25 = _mm_blend_ps(n.v25, ld(n.vi6 + 1), 7);
            n.vi6 += 4;
            n.v22 = _mm_move_ss(n.v22, _mm_set_ss(itof16(sv::ln<0>(n.v22))));
            const __m128 in26 = _mm_blend_ps(n.v26, _mm_shuffle_ps(sr, sr, _MM_SHUFFLE(0, 0, 2, 0)), 3);
            n.v26 = sv::mulF<0xF>(x, in26, in26, _mm_set1_ps(n.kTex));
            n.acc = sv::mulF<0xF>(x, n.acc, n.n1, _mm_set1_ps(n.v31x));
            n.acc = sv::maddF<0xF>(x, n.acc, n.acc, n.n2, _mm_set1_ps(n.v31y));
            n.acc = sv::maddF<0xF>(x, n.acc, n.acc, n.n3, _mm_set1_ps(n.v31zn));
            const __m128 o24 = n.v24;
            n.q = qn;
            n.v24 = sv::mulF<7>(x, n.v24, n.v28, _mm_set1_ps(n.q));
            n.v28 = sv::maddF<0xF>(x, n.v28, n.acc, n.n4, _mm_set1_ps(1.0f));
            n.v27x = _mm_cvtss_f32(sv::addF<1>(x, sa, _mm_set_ss(n.v23x), _mm_set_ss(-n.v31x)));
            n.v29 = sv::addF<0xF>(x, n.v29, n.v26, _mm_set1_ps(n.kHalf));
            if (__builtin_expect(!_mm_testz_si128(_mm_castps_si128(x.bad), _mm_castps_si128(x.bad)), 0))
                return step<false>();
            *this = n;
            st(vi3++, o29); st(vi3++, o24); st(vi3++, v21); st(vi3++, v25);
        }
    };
    template <bool Simd> Fallback run1c0T(VU1State &st, uint8_t *data, std::vector<uint8_t> &gif)
    { // 0xa88 via 0x1c0 (drawWater): 33-step pipelined row loop, 2 vertices each; cull pass if vi13
        Mem m{data};
        float (*vf)[4] = st.vf;
        float acc[4];
        for (int c = 0; c < 4; ++c) acc[c] = st.acc[c];
        const float kOff = loiF(0x49008000u), kBig = loiF(0x60000000u), kTex = loiF(0x3d4c78eau);
        const float kHalf = loiF(0x42000000u);
        const int32_t vi2s = static_cast<int16_t>(st.itop & 0x3FFu);
        int32_t vi2 = vi2s, vi3 = vi2s + 0x80, vi5 = static_cast<int16_t>(st.vi[4]), vi6 = vi5 + 0x80;
        const int32_t vi4 = vi2s, vi8 = vi2s + 0x22;
        float q = st.q;
        for (int c = 0; c < 3; ++c) vf[15][c] = add(0.0f, kOff);
        vf[15][3] = add(1.0f, kOff);
        vf[15][2] = add(0.0f, kBig);
        vf[31][1] = sub(vf[31][1], vf[31][1]);
        m.ld(static_cast<uint32_t>(vi2++), vf[31], 1);
        vf[31][0] = itof(vf[31][0], 16.0f);
        ++vi5;
        vf[31][1] = sub(vf[31][1], vf[14][3]);
        if constexpr (Simd)
        {
            Water1c0 w{m};
            auto L = [&](int r) { return _mm_loadu_ps(vf[r]); };
            w.n1 = sv::norm4(L(1)); w.n2 = sv::norm4(L(2)); w.n3 = sv::norm4(L(3)); w.n4 = sv::norm4(L(4));
            w.v15 = L(15); w.v21 = L(21); w.v22 = L(22); w.v24 = L(24); w.v25 = L(25); w.v26 = L(26);
            w.v28 = L(28); w.v29 = L(29); w.acc = _mm_loadu_ps(acc);
            w.v14w = vf[14][3]; w.v14wn = norm(vf[14][3]); w.v27x = vf[27][0]; w.v30x = vf[30][0];
            w.v31x = vf[31][0]; w.v31y = vf[31][1];
            w.v31zn = norm(vf[31][2]); w.v23x = vf[23][0]; w.v23y = vf[23][1]; w.q = q; w.kTex = kTex; w.kHalf = kHalf;
            w.vi2 = vi2; w.vi3 = vi3; w.vi5 = vi5; w.vi6 = vi6;
            w.step<true>();
            while ((w.vi2 & 0xFFFF) != (vi8 & 0xFFFF)) w.fastStep();
            auto S = [&](int r, __m128 v) { _mm_storeu_ps(vf[r], v); };
            S(21, w.v21); S(22, w.v22); S(24, w.v24); S(25, w.v25); S(26, w.v26); S(28, w.v28); S(29, w.v29);
            _mm_storeu_ps(acc, w.acc);
            vf[27][0] = w.v27x; vf[30][0] = w.v30x; vf[31][0] = w.v31x; vf[31][1] = w.v31y;
            vf[23][0] = w.v23x; vf[23][1] = w.v23y; vf[23][2] = vf[31][2]; vf[23][3] = vf[31][3];
            q = w.q;
            vi2 = w.vi2; vi3 = w.vi3; vi5 = w.vi5; vi6 = w.vi6;
            g_sticky |= w.sk | (_mm_movemask_ps(w.ax.sg) ? 2u : 0u) | (_mm_movemask_ps(w.ax.zr) ? 1u : 0u);
            g_di = w.di; g_diSticky |= w.dis;
        }
        else
        do
        {
            for (int c = 0; c < 3; ++c) vf[24][c] = add(vf[24][c], vf[15][c]);
            m.ld(static_cast<uint32_t>(vi2++), vf[30], 1);
            vf[26][0] = sub(vf[22][0], vf[31][0]);
            const float qn = divq(1.0f, vf[28][3]); // ready before the MULq below (13 cycles)
            vf[31][1] = add(vf[31][1], vf[14][3]);
            m.ld(static_cast<uint32_t>(vi5++), vf[22], 4);
            vf[26][1] = add(0.0f, vf[27][0]);
            std::memcpy(vf[23], vf[31], 16);
            vf[31][0] = itof(vf[30][0], 16.0f);
            m.ld(static_cast<uint32_t>(vi6++), vf[21], 4);
            ftoiV(vf[29], vf[29], 16.0);
            m.ld(static_cast<uint32_t>(vi6++), vf[25], 3);
            vf[22][0] = itof(vf[22][0], 16.0f);
            for (int c = 0; c < 4; ++c) vf[26][c] = mul(vf[26][c], kTex);
            for (int c = 0; c < 4; ++c) acc[c] = mul(vf[1][c], vf[31][0]);
            vi6 += 2;
            for (int c = 0; c < 4; ++c) acc[c] = madd(acc[c], vf[2][c], vf[31][1]);
            m.st(static_cast<uint32_t>(vi3++), vf[29]);
            for (int c = 0; c < 4; ++c) acc[c] = madd(acc[c], vf[3][c], vf[31][2]);
            m.st(static_cast<uint32_t>(vi3++), vf[24]);
            q = qn;
            for (int c = 0; c < 3; ++c) vf[24][c] = mul(vf[28][c], q);
            for (int c = 0; c < 4; ++c) vf[28][c] = madd(acc[c], vf[4][c], 1.0f);
            m.st(static_cast<uint32_t>(vi3++), vf[21]);
            vf[27][0] = sub(vf[23][0], vf[31][0]);
            for (int c = 0; c < 4; ++c) vf[29][c] = add(vf[26][c], kHalf);
            m.st(static_cast<uint32_t>(vi3++), vf[25]);
        } while ((vi2 & 0xFFFF) != (vi8 & 0xFFFF));
        int32_t vi9 = static_cast<int16_t>(st.vi[9]);
        const int32_t vi7 = vi4 + 0x87;
        float iReg = kHalf;
        if (vi9 <= 0)
        {
            m.st(static_cast<uint32_t>(vi7), vf[14]);
            if (st.vi[13] != 0)
            { // cull pass 0xbb0: XYZ at vi7+2, 2-qword vertices, 62 of them
                CullOut o{};
                vf[24][0] = sub(0.0f, 0.0f); vf[24][3] = sub(1.0f, 1.0f); // SUB vf24, vf0, vf0
                cullCore(m, static_cast<uint32_t>(vi7 + 2), 2u, 0x3E, o); // 62 >= 2: always runs
                for (int c = 0; c < 4; ++c) vf[24][c] = add(0.0f, o.consts[c]);
                std::memcpy(vf[26], o.last, 16);
                st.clip = o.clip;
                st.vi[1] = o.isw;
                iReg = loiF(0x447a0000u);
                vi2 = 0; vi3 = static_cast<int32_t>(o.ptr); vi5 = o.w16;
            }
            gifBytes(m, static_cast<uint32_t>(vi7), gif);
        }
        --vi9;
        vf[31][2] = add(vf[31][2], vf[14][3]);
        std::memcpy(st.acc, acc, 16);
        st.q = q;
        st.i = iReg;
        st.vi[2] = static_cast<int16_t>(vi2); st.vi[3] = static_cast<int16_t>(vi3);
        st.vi[4] = static_cast<int16_t>(vi4); st.vi[5] = static_cast<int16_t>(vi5);
        st.vi[6] = static_cast<int16_t>(vi6); st.vi[7] = static_cast<int16_t>(vi7);
        st.vi[8] = static_cast<int16_t>(vi8); st.vi[9] = static_cast<int16_t>(vi9);
        setFlags(st, vf[31], 0x2u);
        st.pc = 0x0BB0u;
        return kHandled;
    }
    template <bool Simd> Fallback run3ce0HudT(VU1State &st, uint8_t *data, std::vector<uint8_t> &gif)
    { // overlay 0x3ce0 (hash 0x724f...): a grid of tiles from 16-bit codes, UVs from a table at 1004
        Mem m{data};
        uint32_t sk = 0; // the SSE ops' sticky bits, into g_sticky once at the end
        float (*vf)[4] = st.vf;
        auto fv = [&](int r, int c) -> float & { return vf[r][c]; };
        int32_t vi[16];
        for (int k = 0; k < 16; ++k) vi[k] = st.vi[k];
        auto w16 = [](int32_t v) { return static_cast<int32_t>(static_cast<int16_t>(v & 0xFFFF)); };
        auto addv = [&](int d, int a, int b) { float t[4]; for (int c = 0; c < 4; ++c) t[c] = add(vf[a][c], vf[b][c]); std::memcpy(vf[d], t, 16); };
        auto addL = [&](int d, int a, int b) { // the loop's ADDs: one SSE op per register in the Simd form
            if constexpr (Simd) sv::addV<0xF>(sk, vf[d], sv::ld(vf[a]), sv::ld(vf[b]));
            else addv(d, a, b);
        };
        auto ftoi4 = [&](int d, int r) {
            if constexpr (Simd) sv::ftoi4V<0xF>(vf[d], sv::ld(vf[r]));
            else ftoiV(vf[d], vf[r], 16.0);
        };
        for (int c = 0; c < 4; ++c) vf[2][c] = sub(0.0f, 0.0f);
        vi[1] = w16(vi[12]);
        vf[3][2] = sub(0.0f, 0.0f); vf[3][3] = sub(0.0f, 0.0f);
        vi[7] = 0xFF;
        vi[2] = w16(vi[1] + 0x40);
        vi[6] = 0x1F;
        addv(1, 26, 2);
        std::memcpy(vf[4], vf[2], 16);
        addv(26, 26, 30);
        vi[5] = 0xF;
        vi[4] = vi[13];
        vi[3] = vi[2];
        { const float f = fromInt(vi[7]); vf[5][0] = vf[5][1] = vf[5][2] = f; }
        addv(2, 26, 2);
        float i = st.i;
        do
        {
            ftoi4(7, 1);
            m.ld(static_cast<uint32_t>(vi[1]), vf[8], 2);
            vi[1] = w16(vi[1] + 1);
            addL(1, 1, 31);
            ftoi4(6, 2);
            vi[4] = w16(vi[4] - 1);
            addL(2, 2, 31);
            fv(3, 0) = fv(8, 0);
            vi[7] = mtir(fv(8, 1));
            vi[8] = mtir(fv(8, 0));
            { int32_t iv; std::memcpy(&iv, &fv(3, 0), 4); fv(3, 0) = static_cast<float>(iv); }
            vi[7] &= vi[5];
            vi[8] &= vi[6];
            i = 0.03125f;
            fv(8, 0) = mul(fv(3, 0), i);
            fv(3, 0) = fromInt(w16(vi[8]));
            fv(3, 1) = fromInt(w16(vi[7]));
            i = 0.01f;
            fv(8, 0) = add(fv(8, 0), i);
            if constexpr (Simd)
                _mm_storeu_ps(vf[3], _mm_cvtepi32_ps(_mm_loadu_si128(reinterpret_cast<const __m128i *>(vf[3]))));
            else
                for (int c = 0; c < 4; ++c) { int32_t iv; std::memcpy(&iv, &fv(3, c), 4); fv(3, c) = static_cast<float>(iv); }
            ftoiV(vf[8], vf[8], 1.0, 0x1u);
            i = 10.0f;
            if constexpr (Simd) sv::mulV<0xF>(sk, vf[3], sv::ld(vf[3]), sv::bc(i));
            else for (int c = 0; c < 4; ++c) fv(3, c) = mul(fv(3, c), i);
            vi[8] = mtir(fv(8, 1));
            vi[7] = mtir(fv(8, 0));
            addL(10, 3, 28);
            addL(9, 3, 29);
            fv(5, 3) = fromInt(w16(vi[8]));
            m.ld(static_cast<uint32_t>(vi[2] + 515), vf[11], 4);
            vi[10] = m.iw(static_cast<uint32_t>(vi[7] + 1004), 2);
            addL(8, 10, 29);
            vi[9] = m.iw(static_cast<uint32_t>(vi[7] + 1004), 1);
            vi[8] = m.iw(static_cast<uint32_t>(vi[7] + 1004), 0);
            vi[7] = m.iw(static_cast<uint32_t>(vi[7] + 1004), 3);
            vi[10] = w16(vi[10] + vi[2]); vi[9] = w16(vi[9] + vi[2]);
            vi[8] = w16(vi[8] + vi[2]); vi[7] = w16(vi[7] + vi[2]);
            m.st(static_cast<uint32_t>(vi[2]), vf[11]); vi[2] = w16(vi[2] + 1);
            vi[2] = w16(vi[2] + 1);
            m.st(static_cast<uint32_t>(vi[2]), vf[7]); vi[2] = w16(vi[2] + 1);
            ftoi4(10, 10);
            m.st(static_cast<uint32_t>(vi[2]), vf[4]); vi[2] = w16(vi[2] + 1);
            ftoi4(7, 9);
            vi[2] = w16(vi[2] + 1);
            ftoi4(3, 3);
            m.st(static_cast<uint32_t>(vi[2]), vf[6]); vi[2] = w16(vi[2] + 1);
            m.ld(static_cast<uint32_t>(vi[2] + 515), vf[4], 4);
            m.st(static_cast<uint32_t>(vi[10] + 1), vf[10]);
            ftoi4(6, 1);
            m.st(static_cast<uint32_t>(vi[9] + 1), vf[7]);
            m.st(static_cast<uint32_t>(vi[8] + 1), vf[3]);
            m.st(static_cast<uint32_t>(vi[2]), vf[4]); vi[2] = w16(vi[2] + 1);
            ftoi4(7, 2);
            vi[2] = w16(vi[2] + 1);
            ftoi4(4, 8);
            m.st(static_cast<uint32_t>(vi[2]), vf[6]); vi[2] = w16(vi[2] + 1);
            m.st(static_cast<uint32_t>(vi[2]), vf[5]); vi[2] = w16(vi[2] + 1);
            vi[2] = w16(vi[2] + 1);
            m.st(static_cast<uint32_t>(vi[2]), vf[7]); vi[2] = w16(vi[2] + 1);
            m.st(static_cast<uint32_t>(vi[7] + 1), vf[4]);
            std::memcpy(vf[4], vf[5], 16);
        } while (vi[4] != 0);
        m.st(static_cast<uint32_t>(vi[3] + 11), vf[27]);
        if (vi[11] == 0)
        {
            vi[1] = w16(vi[3] + 11);
            gifBytes(m, static_cast<uint32_t>(vi[1]), gif);
        }
        vi[11] = 0;
        vi[12] = w16(vi[12] + 0x200);
        for (int k = 1; k < 16; ++k) st.vi[k] = vi[k];
        st.i = i;
        g_sticky |= sk;
        setFlags(st, vf[8], 0xFu);
        st.pc = 0x3FF8u; // after the E-bit pair at 0x3fe8 and its delay slot
        return kHandled;
    }

    template <bool N> Fallback run180Simd(VU1State &st, uint8_t *data, std::vector<uint8_t> &gif)
    { // run180 with the FMAC lane loops as sv:: ops (same order, same bits); 0x900: screen sprites, one bone matrix per entry, two corners (centre +- size), UV 4..26
        Mem m{data};
        float (*vf)[4] = st.vf;
        float acc[4];
        uint32_t sk = 0;
        for (int c = 0; c < 4; ++c) acc[c] = st.acc[c];
        int32_t vi4 = st.vi[4] & 0x100;
        vi4 = (vi4 + 0x100) & 0x100;
        int32_t vi2 = vi4 + 0x201, vi3 = vi2 + 0x32;
        const int32_t vi7 = vi3 - 1;
        int32_t vi5 = m.iw(static_cast<uint32_t>(vi2 - 1), 0);
        const int32_t vi6 = static_cast<int16_t>((vi5 + vi2) & 0xFFFF);
        for (int c = 0; c < 4; ++c) vf[28][c] = vf[29][c] = 0.0f;
        for (int c = 0; c < 4; ++c) // ADDi vf0 + 4.0 / 26.0 (w lane adds vf0.w = 1), then FTOI4
        {
            const int32_t a4 = c == 3 ? 80 : 64, a26 = c == 3 ? 432 : 416;
            std::memcpy(&vf[27][c], &a4, 4);
            std::memcpy(&vf[26][c], &a26, 4);
        }
        g_sticky |= 1u;
        int32_t vi13 = st.vi[13];
        do
        {
            vi13 = m.iw(static_cast<uint32_t>(vi2), 3);
            m.ld(static_cast<uint32_t>(vi2), vf[31], 4);
            ++vi2;
            for (int c = 0; c < 4; ++c) vf[31][c] = itof(vf[31][c], 16.0f);
            vi13 = (vi13 & 0xFF) + 0x100;
            for (int k = 0; k < 4; ++k) m.ld(static_cast<uint32_t>(vi13 + k), vf[1 + k], 4);
            vf[31][3] = mul(vf[31][3], vf[20][0]);
            sv::mulV<0xF, N>(sk, acc, sv::ld(vf[1]), sv::bc(vf[31][0]));
            sv::maddV<0xF, N>(sk, acc, sv::ld(acc), sv::ld(vf[2]), sv::bc(vf[31][1]));
            sv::maddV<0xF, N>(sk, acc, sv::ld(acc), sv::ld(vf[3]), sv::bc(vf[31][2]));
            sv::maddV<0xF, N>(sk, vf[30], sv::ld(acc), sv::ld(vf[4]), sv::bc(1.0f));
            sv::addV<0x3, N>(sk, vf[29], sv::ld(vf[30]), sv::bc(vf[31][3]));
            sv::subV<0x3, N>(sk, vf[28], sv::ld(vf[30]), sv::bc(vf[31][3]));
            m.st(static_cast<uint32_t>(vi3++), vf[27]);
            m.st(static_cast<uint32_t>(vi3++), vf[29]);
            m.st(static_cast<uint32_t>(vi3++), vf[26]);
            m.st(static_cast<uint32_t>(vi3++), vf[28]);
            vi2 = static_cast<int16_t>(vi2 & 0xFFFF);
        } while ((vi2 & 0xFFFF) != (vi6 & 0xFFFF));
        { uint32_t *q = m.q(static_cast<uint32_t>(vi7)); std::memcpy(q + 1, &vf[14][1], 12); }
        vi5 |= st.vi[9];
        { const uint32_t v = static_cast<uint16_t>(vi5 & 0xFFFF); std::memcpy(m.q(static_cast<uint32_t>(vi7)), &v, 4); }
        gifBytes(m, static_cast<uint32_t>(vi7), gif);
        std::memcpy(st.acc, acc, 16);
        st.i = 26.0f;
        st.vi[1] = 0x100; st.vi[2] = static_cast<int16_t>(vi2); st.vi[3] = static_cast<int16_t>(vi3);
        st.vi[4] = vi4; st.vi[5] = static_cast<int16_t>(vi5 & 0xFFFF); st.vi[6] = vi6; st.vi[7] = vi7;
        st.vi[13] = vi13; st.vi[14] = 0x100; st.vi[15] = 0xFF;
        g_sticky |= sk;
        setFlags(st, vf[28], 0xCu);
        st.pc = 0x0A48u;
        return kHandled;
    }

    // boneXform with the lane loops as sv:: ops (same order, same bits); N false: no input norm4 (DAZ)
    template <bool N> Fallback boneXformSimd(VU1State &st, Mem &m, int m0, int32_t outBase)
    {
        float (*vf)[4] = st.vf;
        const int32_t count = m.iw(1023u, 2);
        if (count <= 0) return kOtherPc;
        uint32_t sk = 0;
        float acc[4];
        int32_t vi1 = 0, vi2 = outBase, vi3 = count;
        m.ld(static_cast<uint32_t>(vi1++), vf[28], 4);
        m.ld(static_cast<uint32_t>(vi1++), vf[29], 4);
        m.ld(static_cast<uint32_t>(vi1++), vf[30], 4);
        const __m128 c0 = sv::ld(vf[m0]), c1 = sv::ld(vf[m0 + 1]), c2 = sv::ld(vf[m0 + 2]), c3 = sv::ld(vf[m0 + 3]);
        auto col = [&](float *d, int lane) {
            sv::mulV<0xF, N>(sk, acc, c0, sv::bc(vf[28][lane]));
            sv::maddV<0xF, N>(sk, acc, sv::ld(acc), c1, sv::bc(vf[29][lane]));
            sv::maddV<0xF, N>(sk, d, sv::ld(acc), c2, sv::bc(vf[30][lane]));
        };
        auto tail = [&]() {
            sv::mulV<0xF, N>(sk, acc, c0, sv::bc(vf[28][3]));
            m.ld(static_cast<uint32_t>(vi1++), vf[28], 4);
            sv::maddV<0xF, N>(sk, acc, sv::ld(acc), c1, sv::bc(vf[29][3]));
            m.ld(static_cast<uint32_t>(vi1++), vf[29], 4);
            sv::maddV<0xF, N>(sk, acc, sv::ld(acc), c2, sv::bc(vf[30][3]));
            m.ld(static_cast<uint32_t>(vi1++), vf[30], 4);
            sv::maddV<0xF, N>(sk, vf[27], sv::ld(acc), c3, sv::bc(1.0f));
            sv::mulV<0xF, N>(sk, acc, c0, sv::bc(vf[28][0]));
        };
        col(vf[24], 0); col(vf[25], 1); col(vf[26], 2);
        vi1 += 1;
        tail();
        do
        {
            sv::maddV<0xF, N>(sk, acc, sv::ld(acc), c1, sv::bc(vf[29][0]));
            m.st(static_cast<uint32_t>(vi2++), vf[24]);
            sv::maddV<0xF, N>(sk, vf[24], sv::ld(acc), c2, sv::bc(vf[30][0]));
            m.st(static_cast<uint32_t>(vi2++), vf[25]);
            m.st(static_cast<uint32_t>(vi2++), vf[26]);
            m.st(static_cast<uint32_t>(vi2++), vf[27]);
            col(vf[25], 1);
            vi3 -= 1;
            col(vf[26], 2);
            vi1 += 1;
            tail();
        } while (vi3 != 0);
        std::memcpy(st.acc, acc, 16);
        st.vi[1] = static_cast<int16_t>(vi1); st.vi[2] = static_cast<int16_t>(vi2); st.vi[3] = 0;
        g_sticky |= sk;
        setFlags(st, acc, 0xFu);
        return kHandled;
    }
    bool daz0c0();
    // HALOGEN_VU_SIMD: 0 scalar boneXform, 1 sv:: ops, 2 both from the same state and compared
    Fallback boneXformFast(VU1State &st, Mem &m, int m0, int32_t outBase)
    {
        static const int mode = [] { const char *e = std::getenv("HALOGEN_VU_SIMD"); return e ? std::atoi(e) : 1; }();
        if (mode == 0) return boneXform(st, m, m0, outBase);
        if (mode == 1) return daz0c0() ? boneXformSimd<false>(st, m, m0, outBase) : boneXformSimd<true>(st, m, m0, outBase);
        static std::vector<uint8_t> refData;
        static uint64_t kicks = 0, bad = 0;
        refData.assign(m.d, m.d + kQwords * 16u);
        VU1State ref = st;
        Mem rm{refData.data()};
        const uint32_t s0 = g_sticky;
        const Fallback rr = boneXform(ref, rm, m0, outBase);
        const uint32_t s1 = g_sticky;
        g_sticky = s0;
        const Fallback r = daz0c0() ? boneXformSimd<false>(st, m, m0, outBase) : boneXformSimd<true>(st, m, m0, outBase);
        ++kicks;
        const bool same = r == rr && s1 == g_sticky && std::memcmp(refData.data(), m.d, kQwords * 16u) == 0 &&
                          std::memcmp(&ref, &st, offsetof(VU1State, cycles)) == 0;
        if (!same && ++bad <= 8) std::fprintf(stderr, "[vusimd] bones kick %llu differs\n", (unsigned long long)kicks);
        if ((kicks & 0x3FFFu) == 0u) std::fprintf(stderr, "[vusimd] bones kicks %llu differ %llu\n",
                                                 (unsigned long long)kicks, (unsigned long long)bad);
        return r;
    }
    // HALOGEN_VU_SIMD: 0 scalar run180, 1 sv:: ops, 2 both from the same state and compared
    Fallback run180Fast(VU1State &st, uint8_t *data, std::vector<uint8_t> &gif)
    {
        static const int mode = [] { const char *e = std::getenv("HALOGEN_VU_SIMD"); return e ? std::atoi(e) : 1; }();
        if (mode == 0) return run180(st, data, gif);
        if (mode == 1) return daz0c0() ? run180Simd<false>(st, data, gif) : run180Simd<true>(st, data, gif);
        static std::vector<uint8_t> refData, refGif;
        static uint64_t kicks = 0, bad = 0;
        refData.assign(data, data + kQwords * 16u);
        refGif.assign(gif.begin(), gif.end());
        VU1State ref = st;
        const uint32_t s0 = g_sticky;
        const Fallback rr = run180(ref, refData.data(), refGif);
        const uint32_t s1 = g_sticky;
        g_sticky = s0;
        const Fallback r = daz0c0() ? run180Simd<false>(st, data, gif) : run180Simd<true>(st, data, gif);
        ++kicks;
        const bool same = r == rr && s1 == g_sticky && refGif == gif && std::memcmp(refData.data(), data, kQwords * 16u) == 0 &&
                          std::memcmp(&ref, &st, offsetof(VU1State, cycles)) == 0;
        if (!same && ++bad <= 8) std::fprintf(stderr, "[vusimd] 0x180 kick %llu differs\n", (unsigned long long)kicks);
        if ((kicks & 0x3FFFu) == 0u) std::fprintf(stderr, "[vusimd] 0x180 kicks %llu differ %llu\n",
                                                 (unsigned long long)kicks, (unsigned long long)bad);
        return r;
    }
    // 0xc0 particle loop with the FMAC ops in SSE (sv::); run0c0Ref is the reference order
    // N false: the FMAC ops skip norm4 of their inputs (daz0c0: same bits)
    template <bool N> Fallback run0c0Simd(VU1State &st, uint8_t *data, std::vector<uint8_t> &gif)
    { // run0c0Ref with the FMAC lane loops as sv:: ops (same order, same bits)
        Mem m{data};
        uint32_t sk = 0; // the SSE ops' sticky bits, into g_sticky once at the end
        
        float (*vf)[4] = st.vf;
        float acc[4];
        for (int c = 0; c < 4; ++c) acc[c] = st.acc[c];
        int32_t vi1 = st.vi[1], vi12 = st.vi[12];
        int32_t vi3 = static_cast<int16_t>(st.itop & 0x3FFu);
        int32_t vi2 = vi3 + 0x80;
        const int32_t vi7 = vi2 + 9, vi4 = vi3 + 0x40;
        uint32_t clip = st.clip;
        float q = st.q;
        auto clipW = [&](const float *v) { // CLIP: lane c > +w sets bit 2c, < -w bit 2c+1 (bits as ints)
            uint32_t wb;
            std::memcpy(&wb, &v[3], 4);
            const int32_t limit = (wb & 0x7F800000u) ? static_cast<int32_t>(wb & 0x7FFFFFFFu) : 0x7FFFFF;
            static constexpr uint8_t kSpread[8] = {0x00, 0x01, 0x04, 0x05, 0x10, 0x11, 0x14, 0x15};
            const __m128i x = _mm_loadu_si128(reinterpret_cast<const __m128i *>(v)), l = _mm_set1_epi32(limit);
            const int pos = _mm_movemask_ps(_mm_castsi128_ps(_mm_cmpgt_epi32(x, l))) & 7;
            const __m128i nx = _mm_xor_si128(x, _mm_set1_epi32(static_cast<int>(0x80000000u)));
            const int neg = _mm_movemask_ps(_mm_castsi128_ps(_mm_cmpgt_epi32(nx, l))) & 7;
            const uint32_t f = kSpread[pos] | static_cast<uint32_t>(kSpread[neg]) << 1;
            clip = ((clip << 6) | f) & 0xFFFFFFu;
        };
        auto sqm = [&](int32_t a, const float *v, uint32_t lanes) {
            uint32_t *qq = m.q(static_cast<uint32_t>(a));
            for (int c = 0; c < 4; ++c) if (lanes & (1u << c)) std::memcpy(qq + c, &v[c], 4);
        };
        do
        {
            float v21w = vf[21][3];
            sv::mulV<0xF, N>(sk, vf[24], sv::ld(vf[9]), sv::bc(v21w));
            m.ld(static_cast<uint32_t>(vi3++), vf[31], 4);
            sv::addV<0xF, N>(sk, vf[29], sv::ld(vf[29]), sv::ld(vf[28]));
            vi12 = m.iw(static_cast<uint32_t>(vi3), 3);
            sv::minV<0xF>(vf[17], sv::ld(vf[17]), sv::bc(vf[5][2]));
            m.ld(static_cast<uint32_t>(vi3++), vf[30], 4);
            sv::maddV<0xF, N>(sk, acc, sv::ld(acc), sv::ld(vf[4]), sv::bc(1.0f));
            m.ld(static_cast<uint32_t>(vi12 + 2), vf[20], 4);
            sv::itofV<0xF>(vf[31], sv::ld(vf[31]), 1.0f);
            const bool reject = vi1 != 0;
            sv::maddV<0xF, N>(sk, vf[27], sv::ld(acc), sv::ld(vf[3]), sv::bc(vf[29][2]));
            m.ld(static_cast<uint32_t>(vi12 + 3), vf[19], 4);
            sv::itofV<0xF>(vf[30], sv::ld(vf[30]), 4096.0f);
            vf[26][3] = fromInt(reject ? static_cast<int16_t>(st.vi[8] & 0xFFFF) : 0);
            sv::addV<0x7, N>(sk, vf[26], sv::ld(vf[21]), sv::ld(vf[24]));
            vf[22][3] = vf[29][3];
            vf[31][3] = sub(vf[5][3], vf[31][3]);
            m.ld(static_cast<uint32_t>(vi12), vf[29], 4);
            clipW(vf[27]);
            q = divq(1.0f, vf[27][3]);
            sv::mulV<0x7, N>(sk, vf[22], sv::ld(vf[27]), sv::ld(vf[6]));
            sv::subV<0x3, N>(sk, vf[18], sv::ld(vf[21]), sv::ld(vf[24]));
            vi2 += 5;
            sv::mulV<0xF, N>(sk, vf[30], sv::ld(vf[30]), sv::bc(vf[31][3]));
            vf[29][2] = mul(vf[29][2], vf[31][3]);
            vi1 = (clip & 0x3Fu) != 0u ? 1 : 0;
            sv::mulV<0xF, N>(sk, acc, sv::ld(vf[20]), sv::bc(1.0f));
            m.ld(static_cast<uint32_t>(vi12 + 1), vf[28], 4);
            m.st(static_cast<uint32_t>(vi2), vf[17]);
            sv::maddV<0xF, N>(sk, vf[17], sv::ld(acc), sv::ld(vf[19]), sv::bc(vf[31][3]));
            sv::addV<0x7, N>(sk, vf[23], sv::ld(vf[31]), sv::ld(vf[30]));
            sqm(vi2 + 6, vf[29], 0x3u);
            sv::mulV<0xC, N>(sk, vf[29], sv::ld(vf[29]), sv::bc(vf[31][3]));
            m.st(static_cast<uint32_t>(vi2 - 3), vf[18]);
            sv::mulV<0xF, N>(sk, vf[21], sv::ld(vf[22]), sv::bc(q));
            sqm(vi2 + 8, vf[28], 0x3u);
            sv::maxV<0xF>(vf[17], sv::ld(vf[17]), sv::bc(vf[5][1]));
            sv::mulV<0xF, N>(sk, acc, sv::ld(vf[1]), sv::bc(vf[23][0]));
            vf[28][2] = vf[23][2];
            sv::maddV<0xF, N>(sk, acc, sv::ld(acc), sv::ld(vf[2]), sv::bc(vf[23][1]));
            m.st(static_cast<uint32_t>(vi2 - 1), vf[26]);
            sv::addV<0x7, N>(sk, vf[21], sv::ld(vf[21]), sv::ld(vf[7]));
        } while ((vi3 & 0xFFFF) != (vi4 & 0xFFFF));
        m.st(static_cast<uint32_t>(vi7), vf[8]);
        gifBytes(m, static_cast<uint32_t>(vi7), gif);
        std::memcpy(st.acc, acc, 16);
        st.q = q;
        st.clip = clip;
        st.vi[1] = vi1; st.vi[2] = static_cast<int16_t>(vi2); st.vi[3] = static_cast<int16_t>(vi3);
        st.vi[4] = static_cast<int16_t>(vi4); st.vi[7] = static_cast<int16_t>(vi7);
        st.vi[12] = vi12;
        g_sticky |= sk;
        setFlags(st, vf[21], 0xEu);
        st.pc = 0x0538u;
        return kHandled;
    }
    // DAZ on (FTZ+DAZ, the default): SSE reads a denormal input as the signed zero norm4 makes of it, and an
    // exponent-255 input makes a non-normal result that takes the exact slow path, so norm4 can be skipped
    bool daz0c0()
    {
        static const bool on = [] { const char *e = std::getenv("HALOGEN_VU_DAZ"); return !e || std::atoi(e); }();
#if defined(__x86_64__) || defined(_M_X64)
        return on && (_mm_getcsr() & 0x40u) != 0u;
#else
        return false;
#endif
    }
    uint64_t g_raw0c0[2]; // kicks run without / with the input norms (vutime line)
    Fallback run0c0Fast(VU1State &st, uint8_t *data, std::vector<uint8_t> &gif)
    {
        const bool c = daz0c0();
        ++g_raw0c0[c ? 0 : 1];
        return c ? run0c0Simd<false>(st, data, gif) : run0c0Simd<true>(st, data, gif);
    }
    // HALOGEN_VU_SIMD as for 0x1c0: 0 scalar, 1 SSE, 2 both from the same state and compared
    Fallback run0c0(VU1State &st, uint8_t *data, std::vector<uint8_t> &gif)
    {
        static const int mode = [] { const char *e = std::getenv("HALOGEN_VU_SIMD"); return e ? std::atoi(e) : 1; }();
        if (st.vi[5] != 0) return run0c0Scalar(st, data, gif);
        if (mode == 0) return run0c0Ref(st, data, gif);
        if (mode == 1) return run0c0Fast(st, data, gif);
        static std::vector<uint8_t> refData;
        static std::vector<uint8_t> refGif;
        static uint64_t kicks = 0, bad = 0;
        refData.assign(data, data + kQwords * 16u);
        refGif.assign(gif.begin(), gif.end());
        VU1State ref = st;
        const uint32_t s0 = g_sticky, d0 = g_di, ds0 = g_diSticky;
        const Fallback rr = run0c0Ref(ref, refData.data(), refGif);
        const uint32_t s1 = g_sticky, d1 = g_di, ds1 = g_diSticky;
        g_sticky = s0; g_di = d0; g_diSticky = ds0;
        const Fallback r = run0c0Fast(st, data, gif);
        ++kicks;
        const bool same = r == rr && s1 == g_sticky && d1 == g_di && ds1 == g_diSticky && refGif == gif &&
                          std::memcmp(refData.data(), data, kQwords * 16u) == 0 &&
                          std::memcmp(&ref, &st, offsetof(VU1State, cycles)) == 0;
        if (!same && ++bad <= 8) std::fprintf(stderr, "[vusimd] 0xc0 kick %llu differs\n", (unsigned long long)kicks);
        if ((kicks & 0xFFFFu) == 0u) std::fprintf(stderr, "[vusimd] 0xc0 kicks %llu differ %llu (raw %llu)\n",
                                                 (unsigned long long)kicks, (unsigned long long)bad,
                                                 (unsigned long long)g_raw0c0[0]);
        return r;
    }
    // HALOGEN_VU_SIMD as for 0x1c0: 0 scalar, 1 SSE, 2 both from the same state and compared
    Fallback run3ce0Hud(VU1State &st, uint8_t *data, std::vector<uint8_t> &gif)
    {
        static const int mode = [] { const char *e = std::getenv("HALOGEN_VU_SIMD"); return e ? std::atoi(e) : 1; }();
        if (mode == 0) return run3ce0HudT<false>(st, data, gif);
        if (mode == 1) return run3ce0HudT<true>(st, data, gif);
        static std::vector<uint8_t> refData;
        static std::vector<uint8_t> refGif;
        static uint64_t kicks = 0, bad = 0;
        refData.assign(data, data + kQwords * 16u);
        refGif.assign(gif.begin(), gif.end());
        VU1State ref = st;
        const uint32_t s0 = g_sticky, d0 = g_di, ds0 = g_diSticky;
        const Fallback rr = run3ce0HudT<false>(ref, refData.data(), refGif);
        const uint32_t s1 = g_sticky, d1 = g_di, ds1 = g_diSticky;
        g_sticky = s0; g_di = d0; g_diSticky = ds0;
        const Fallback r = run3ce0HudT<true>(st, data, gif);
        ++kicks;
        const bool same = r == rr && s1 == g_sticky && d1 == g_di && ds1 == g_diSticky && refGif == gif &&
                          std::memcmp(refData.data(), data, kQwords * 16u) == 0 &&
                          std::memcmp(&ref, &st, offsetof(VU1State, cycles)) == 0;
        if (!same && ++bad <= 8) std::fprintf(stderr, "[vusimd] 0x3ce0 kick %llu differs\n", (unsigned long long)kicks);
        if ((kicks & 0x3FFu) == 0u) std::fprintf(stderr, "[vusimd] 0x3ce0 kicks %llu differ %llu\n",
                                                (unsigned long long)kicks, (unsigned long long)bad);
        return r;
    }

    // HALOGEN_VU_SIMD=0: scalar 0x1c0; =2: both from the same state, compared (memory, GIF, registers)
    Fallback run1c0(VU1State &st, uint8_t *data, std::vector<uint8_t> &gif)
    {
        static const int mode = [] { const char *e = std::getenv("HALOGEN_VU_SIMD"); return e ? std::atoi(e) : 1; }();
        if (mode == 0) return run1c0T<false>(st, data, gif);
        if (mode == 1) return run1c0T<true>(st, data, gif);
        static std::vector<uint8_t> refData;
        static std::vector<uint8_t> refGif;
        static uint64_t kicks = 0, bad = 0;
        refData.assign(data, data + kQwords * 16u);
        refGif.assign(gif.begin(), gif.end());
        VU1State ref = st;
        const uint32_t s0 = g_sticky, d0 = g_di, ds0 = g_diSticky;
        const Fallback rr = run1c0T<false>(ref, refData.data(), refGif);
        const uint32_t s1 = g_sticky, d1 = g_di, ds1 = g_diSticky;
        g_sticky = s0; g_di = d0; g_diSticky = ds0;
        const Fallback r = run1c0T<true>(st, data, gif);
        ++kicks;
        const bool same = r == rr && s1 == g_sticky && d1 == g_di && ds1 == g_diSticky && refGif == gif &&
                          std::memcmp(refData.data(), data, kQwords * 16u) == 0 &&
                          std::memcmp(&ref, &st, offsetof(VU1State, cycles)) == 0;
        if (!same && ++bad <= 8) std::fprintf(stderr, "[vusimd] 0x1c0 kick %llu differs\n", (unsigned long long)kicks);
        if ((kicks & 0xFFFFu) == 0u) std::fprintf(stderr, "[vusimd] 0x1c0 kicks %llu differ %llu\n",
                                                 (unsigned long long)kicks, (unsigned long long)bad);
        return r;
    }
    uint32_t macOf(const float *r, uint32_t dest) // MAC bits as setFlags builds them (Z, S, O per lane)
    {
        uint32_t mac = 0;
        for (int c = 0; c < 4; ++c)
        {
            const uint32_t lane = 8u >> c;
            if (!(dest & lane)) continue;
            if (r[c] == 0.0f) mac |= lane;
            if (std::signbit(r[c])) mac |= lane << 4;
            if (std::fabs(r[c]) == std::numeric_limits<float>::max()) mac |= lane << 12;
        }
        return mac;
    }
    Fallback run170(VU1State &st, uint8_t *data)
    { // 0x870 via 0x170: matrix vf20-23 (+vf14) from ITOP, the matrix repeated into qwords 0x100..0x1fb
        Mem m{data};
        int32_t vi4 = static_cast<int16_t>(st.itop & 0x3FFu);
        const int regs[5] = {20, 21, 22, 23, 14};
        for (int k = 0; k < 5; ++k) m.ld(static_cast<uint32_t>(vi4++), st.vf[regs[k]], 4);
        for (uint32_t a = 0x100u; a < 0x1FCu; a += 4u)
            for (uint32_t k = 0; k < 4; ++k) m.st(a + k, st.vf[20 + k]);
        m.ld(static_cast<uint32_t>(vi4), st.vf[20], 4);
        st.vi[1] = 0x40; st.vi[2] = 0x1FC; st.vi[3] = 0x1FB; st.vi[4] = 0x100;
        st.vi[9] = static_cast<int16_t>(0x8000);
        st.pc = 0x0900u;
        return kHandled;
    }
    // 0x3100 via 0x240: the 0x230 loop (lit or not) plus UVs from rows vf14/vf17 and 0.07 * screen
    // xy, 3 kicks (records, stored packet 0x3f6, records with the second tag). Literal transcription:
    // in a pair both halves read the old registers, so the half that reads goes first.
    Fallback run240(VU1State &st, uint8_t *data, std::vector<uint8_t> &gif)
    {
        Mem m{data};
        float (*vf)[4] = st.vf;
        float *acc = st.acc;
        int32_t vi[16];
        for (int k = 0; k < 16; ++k) vi[k] = st.vi[k];
        auto w = [](int32_t v) { return static_cast<int32_t>(static_cast<int16_t>(v & 0xFFFF)); };
        auto a = [](int32_t v) { return static_cast<uint32_t>(v); };
        auto ld = [&](int32_t addr, float *d, uint32_t mask) {
            const uint32_t *s = m.q(a(addr));
            for (int c = 0; c < 4; ++c) if (mask & (8u >> c)) std::memcpy(&d[c], &s[c], 4);
        };
        auto sq = [&](const float *v, int32_t addr, uint32_t mask) {
            uint32_t *d = m.q(a(addr));
            for (int c = 0; c < 4; ++c) if (mask & (8u >> c)) std::memcpy(&d[c], &v[c], 4);
        };
        auto mfirw = [&](float *d, int32_t v) { d[3] = fromInt(w(v)); };
        auto ftoi4 = [&](float *d, const float *s, int lanes) {
            for (int c = 0; c < lanes; ++c) { const int32_t i = ftoiS(s[c], 16.0); std::memcpy(&d[c], &i, 4); }
        };
        const float kI65 = loiF(0x60000000u), kCeil = loiF(0x4b0000ffu), k255 = loiF(0x437f0000u);
        const float kBias = loiF(0x49008000u), kUv = loiF(0x3d8f5c29u);
        float iReg = st.i, q = st.q;
        const int32_t top = static_cast<int32_t>(st.top & 0x3FFu), n = static_cast<int32_t>(st.itop & 0x3FFu);
        // prologue 0x3100-0x3198
        vi[1] = top; vi[3] = top == 0x27B ? 0x181 : 0x2FC; vi[2] = n;
        float t5[4];
        for (int c = 0; c < 4; ++c) t5[c] = add(vf[5][c], vf[5][c]);
        vi[4] = 0xF;
        vf[26][2] = sub(0.0f, 0.0f); vi[5] = w(vi[1] + vi[2]);
        for (int c = 0; c < 4; ++c) vf[25][c] = sub(vf[0][c], vf[0][c]);
        iReg = kI65;
        for (int c = 0; c < 4; ++c) vf[24][c] = sub(vf[0][c], vf[0][c]);
        vi[7] = w(vi[1] + vi[2]);
        for (int c = 0; c < 4; ++c) vf[23][c] = sub(vf[0][c], vf[0][c]);
        vi[8] = static_cast<int32_t>(macOf(t5, 0xFu) & 0xFu); // FMAND: ADD's MAC, 4 cycles on
        for (int c = 0; c < 3; ++c) vf[22][c] = sub(0.0f, 0.0f);
        q = divq(1.0f, 1.0f);
        for (int c = 0; c < 4; ++c) vf[21][c] = sub(vf[0][c], vf[0][c]);
        ld(1020, vf[18], 0xF);
        for (int c = 0; c < 3; ++c) vf[20][c] = sub(0.0f, 0.0f);
        vi[6] = w(vi[5] - 1);
        for (int c = 0; c < 4; ++c) vf[19][c] = sub(vf[0][c], vf[0][c]);
        vi[5] = w(vi[5] + vi[2]);
        vf[16][2] = add(0.0f, iReg); iReg = kCeil;
        vf[13][1] = add(0.0f, iReg); iReg = k255;
        vf[13][0] = add(0.0f, iReg); iReg = kBias;
        for (int c = 0; c < 2; ++c) vf[16][c] = add(0.0f, iReg);
        const bool lit = vi[8] != vi[4];
        for (int c = 0; c < 4; ++c) acc[c] = add(vf[0][c], vf[0][c]); // ADDA ACC, vf0, vf0 (delay slot)
        vi[4] = w(vi[7] + 2);
        float *v13 = vf[13], *v14 = vf[14], *v16 = vf[16], *v17 = vf[17], *v18 = vf[18], *v19 = vf[19];
        float *v20 = vf[20], *v21 = vf[21], *v22 = vf[22], *v23 = vf[23], *v24 = vf[24], *v25 = vf[25];
        float *v26 = vf[26], *v27 = vf[27], *v28 = vf[28], *v29 = vf[29], *v30 = vf[30], *v31 = vf[31];
        const float *v1 = vf[1], *v2 = vf[2], *v3 = vf[3], *v4 = vf[4], *v5 = vf[5];
        const float *v6 = vf[6], *v7 = vf[7], *v8 = vf[8], *v9 = vf[9], *v10 = vf[10], *v11 = vf[11];
        const float *v12 = vf[12], *v15 = vf[15];
        float flagRes[4] = {0, 0, 0, 0}; // the last flag-setting result: MULq.xyz vf20 (before the stitch)
        const float *lastFlags = flagRes;
        if (lit)
        {
            do
            {
                for (int c = 0; c < 3; ++c) v22[c] = itof(v22[c], 16.0f);       // 31a0
                v29[1] = v14[2]; v29[2] = v14[3];
                for (int c = 0; c < 4; ++c) v27[c] = sub(v19[c], v5[c]);        // 31a8
                const uint32_t mac27 = macOf(v27, 0xFu);
                iReg = kUv;
                for (int c = 0; c < 4; ++c) acc[c] = madd(acc[c], v3[c], v26[2]); // 31b0
                vi[8] = m.iw(a(vi[5]), 2);
                for (int c = 0; c < 2; ++c) v30[c] = mul(v20[c], iReg);         // 31b8
                vi[9] = m.iw(a(vi[5]), 0);
                for (int c = 0; c < 3; ++c) v28[c] = add(v20[c], v16[c]);       // 31c0
                v26[0] = v29[1]; v26[1] = v29[2];
                vi[2] = static_cast<int32_t>(mac27) & vi[13];                   // 31c8
                for (int c = 0; c < 4; ++c) v29[c] = mul(v27[c], v15[c]);
                for (int c = 0; c < 4; ++c) v27[c] = madd(acc[c], v4[c], 1.0f); // 31d0
                vi[7] = m.iw(a(vi[5]), 1);
                acc[0] = add(0.0f, v17[2]);                                     // 31d8
                ld(vi[1], v20, 0xE); vi[1] = w(vi[1] + 1);
                acc[1] = add(0.0f, v17[3]); vi[5] = w(vi[5] + 1);               // 31e0
                for (int c = 0; c < 2; ++c) acc[c] = madd(acc[c], v14[c], v22[0]); // 31e8
                vi[9] = w(vi[9] + vi[3]);
                for (int c = 0; c < 2; ++c) acc[c] = madd(acc[c], v17[c], v22[2]); // 31f0
                vi[8] = w(vi[8] + vi[3]);
                for (int c = 0; c < 2; ++c) v26[c] = madd(acc[c], v26[c], v22[1]); // 31f8
                vi[7] = w(vi[7] + vi[3]);
                for (int c = 0; c < 4; ++c) acc[c] = mul(v9[c], v21[0]);        // 3200
                ld(vi[6], v22, 0xE); vi[6] = w(vi[6] + 1);
                for (int c = 0; c < 4; ++c) acc[c] = madd(acc[c], v10[c], v21[1]); // 3208
                for (int c = 0; c < 4; ++c) acc[c] = madd(acc[c], v11[c], v21[2]); // 3210
                for (int c = 0; c < 2; ++c) v21[c] = add(v26[c], v30[c]);       // 3218
                for (int c = 0; c < 4; ++c) v30[c] = maxf(v29[c], 0.0f);        // 3220
                for (int c = 0; c < 4; ++c) v29[c] = madd(acc[c], v12[c], v21[3]); // 3228
                for (int c = 0; c < 3; ++c) v26[c] = itof(v20[c], 16.0f);       // 3230
                ftoi4(v31, v21, 2);                                             // 3238 (delay slot)
                if (vi[2] != 0)
                { // 0x3560: lights in range: scale the light vectors by 255/|d| lane by lane, then N.L
                    vi[10] = 0x80;
                    int lane = 0;
                    while (true)
                    {
                        const float qOld = q;
                        v24[lane] = mul(v24[lane], qOld);
                        v23[lane] = mul(v23[lane], qOld);
                        if (lane < 3) q = rsqrtq(v13[0], v19[lane + 1]);
                        if (lane == 0)
                            for (int c = 0; c < 3; ++c) v20[c] = itof(v22[c], 32768.0f);
                        v25[lane] = mul(v25[lane], qOld);
                        bool more;
                        if (lane == 0) more = vi[2] != vi[10];
                        else if (lane == 1) more = vi[10] != 0;
                        else if (lane == 2) more = vi[10] != 0;
                        else more = false;
                        if (!more) break;
                        ++lane;
                        if (lane == 1) { vi[10] = 0x30; vi[10] &= vi[2]; }
                        else if (lane == 2) { vi[2] = 0x10; vi[10] &= vi[2]; }
                    }
                    for (int c = 0; c < 4; ++c) acc[c] = mul(v23[c], v20[0]);   // 3590
                    for (int c = 0; c < 4; ++c) acc[c] = madd(acc[c], v24[c], v20[1]);
                    for (int c = 0; c < 4; ++c) v25[c] = madd(acc[c], v25[c], v20[2]);
                    ld(1015, v24, 0xF);
                    for (int c = 0; c < 4; ++c) v25[c] = maxf(v25[c], v24[c]); // 35c0
                    for (int c = 0; c < 4; ++c) v25[c] = minf(v25[c], 1.0f);   // 35e0
                    for (int c = 0; c < 4; ++c) v30[c] = mul(v30[c], v25[c]);  // 3600 (delay slot)
                }
                mfirw(v28, vi[9]);                                              // 3240
                ld(vi[7] + 2, v20, 0xE);                                        // 3248 (lower first)
                for (int c = 0; c < 4; ++c) v21[c] = add(v29[c], v18[c]);
                for (int c = 0; c < 4; ++c) v23[c] = sub(v6[c], v26[0]);        // 3250
                ld(vi[7] + 1, v29, 0xF);
                for (int c = 0; c < 4; ++c) v24[c] = sub(v7[c], v26[1]);        // 3258
                ld(vi[7], v19, 0xF);
                for (int c = 0; c < 4; ++c) v25[c] = sub(v8[c], v26[2]);        // 3260
                q = divq(1.0f, v27[3]);
                for (int c = 0; c < 4; ++c) v21[c] = minf(v21[c], v13[1]);      // 3268
                mfirw(v20, vi[8]);
                for (int c = 0; c < 4; ++c) acc[c] = mul(v23[c], v23[c]);       // 3270
                sq(v29, vi[8] + 1, 0xF);
                for (int c = 0; c < 4; ++c) acc[c] = madd(acc[c], v24[c], v24[c]); // 3278
                sq(v19, vi[8], 0xF);
                for (int c = 0; c < 4; ++c) v19[c] = madd(acc[c], v25[c], v25[c]); // 3280
                sq(v28, vi[9] + 2, 0xF);
                for (int c = 0; c < 4; ++c) acc[c] = mul(v1[c], v26[0]);        // 3288
                sq(v21, vi[9] + 1, 0xF);
                for (int c = 0; c < 4; ++c) acc[c] = madd(acc[c], v2[c], v26[1]); // 3290
                sq(v20, vi[8] + 2, 0xF);
                sq(v31, vi[9], 0xC);                                            // 3298 (lower first)
                for (int c = 0; c < 3; ++c) v20[c] = mul(v27[c], q);
                std::memcpy(flagRes, v20, 16);
                for (int c = 0; c < 4; ++c) v21[c] = minf(v30[c], 1.0f);        // 32a0
                q = rsqrtq(v13[0], v19[0]);                                     // 32a8 (delay slot)
            } while (vi[1] != vi[4]);
            vi[1] = m.iw(a(vi[5]), 0);                                          // 32b0
            vi[2] = w(vi[5] + 1);
            if (vi[1] != 0)
            {
                vi[4] = w(vi[2] + vi[1]);
                do
                { // 0x32e8: stitch, copy processed vertices (UV, colour, XYZ) to extra slots
                    vi[6] = w(m.iw(a(vi[2]), 0) + vi[3]);
                    vi[7] = w(m.iw(a(vi[2]), 2) + vi[3]);
                    vi[5] = w(m.iw(a(vi[2]), 1) + vi[3]);
                    vi[1] = w(m.iw(a(vi[2]), 3) + vi[3]);
                    mfirw(v16, vi[5]);
                    ld(vi[7] + 2, v13, 0xE); ld(vi[7] + 1, v21, 0xF); ld(vi[7], v20, 0xF);
                    ld(vi[6] + 2, v16, 0xE); ld(vi[6] + 1, v19, 0xF); ld(vi[6], v18, 0xF);
                    mfirw(v13, vi[1]);
                    vi[2] = w(vi[2] + 1);
                    sq(v21, vi[1] + 1, 0xF); sq(v20, vi[1], 0xF); sq(v16, vi[5] + 2, 0xF);
                    sq(v19, vi[5] + 1, 0xF); sq(v18, vi[5], 0xF); sq(v13, vi[1] + 2, 0xF);
                } while (vi[2] != vi[4]);
            }
        }
        else
        {
            do
            {
                for (int c = 0; c < 4; ++c) acc[c] = madd(acc[c], v3[c], v26[2]); // 3720 (upper first)
                ld(vi[1], v26, 0xE); vi[1] = w(vi[1] + 1);
                for (int c = 0; c < 4; ++c) v13[c] = madd(acc[c], v4[c], 1.0f); // 3728
                vi[8] = m.iw(a(vi[5]), 1);
                acc[0] = add(0.0f, v17[2]);                                     // 3730
                v19[1] = v14[2]; v19[2] = v14[3];
                for (int c = 0; c < 3; ++c) v22[c] = itof(v22[c], 16.0f);       // 3738
                vi[2] = m.iw(a(vi[5]), 0);
                for (int c = 0; c < 3; ++c) v26[c] = itof(v26[c], 16.0f);       // 3740
                vi[7] = m.iw(a(vi[5]), 2);
                acc[1] = add(0.0f, v17[3]); vi[8] = w(vi[8] + vi[3]);           // 3748
                v23[0] = v19[1]; v23[1] = v19[2];                               // 3750 (lower first)
                for (int c = 0; c < 3; ++c) v19[c] = add(v20[c], v16[c]);
                for (int c = 0; c < 2; ++c) acc[c] = madd(acc[c], v14[c], v22[0]); // 3758
                vi[2] = w(vi[2] + vi[3]);
                for (int c = 0; c < 2; ++c) acc[c] = madd(acc[c], v17[c], v22[2]); // 3760
                vi[7] = w(vi[7] + vi[3]);
                iReg = kUv;                                                     // 3768
                for (int c = 0; c < 2; ++c) v21[c] = madd(acc[c], v23[c], v22[1]); // 3770
                vi[5] = w(vi[5] + 1);
                for (int c = 0; c < 2; ++c) v24[c] = mul(v20[c], iReg);         // 3778
                ld(vi[6], v22, 0xE); vi[6] = w(vi[6] + 1);
                for (int c = 0; c < 4; ++c) acc[c] = mul(v1[c], v26[0]);        // 3780
                q = divq(1.0f, v13[3]);
                for (int c = 0; c < 4; ++c) acc[c] = madd(acc[c], v2[c], v26[1]); // 3788
                ld(vi[8], v23, 0xF);
                ld(vi[8] + 2, v20, 0xE);                                        // 3790
                for (int c = 0; c < 2; ++c) v26[c] = add(v21[c], v24[c]);       // 3798
                mfirw(v19, vi[2]);
                mfirw(v20, vi[7]);                                              // 37a0
                sq(v23, vi[7], 0xF);                                            // 37a8
                sq(v18, vi[7] + 1, 0xF);                                        // 37b0
                sq(v19, vi[2] + 2, 0xF);                                        // 37b8 (lower first)
                ftoi4(v19, v26, 2);
                sq(v20, vi[7] + 2, 0xF);                                        // 37c0 (lower first)
                for (int c = 0; c < 3; ++c) v20[c] = mul(v13[c], q);
                std::memcpy(flagRes, v20, 16);
                sq(v18, vi[2] + 1, 0xF);                                        // 37c8
                sq(v19, vi[2], 0xC);                                            // 37d8 (delay slot)
            } while (vi[1] != vi[4]);
            vi[1] = m.iw(a(vi[5]), 0);                                          // 37e0
            vi[2] = w(vi[5] + 1);
            if (vi[1] != 0)
            {
                vi[4] = w(vi[2] + vi[1]);
                do
                { // 0x3818: stitch, constant colour vf18
                    vi[6] = w(m.iw(a(vi[2]), 0) + vi[3]);
                    vi[7] = w(m.iw(a(vi[2]), 2) + vi[3]);
                    vi[1] = w(m.iw(a(vi[2]), 3) + vi[3]);
                    vi[5] = w(m.iw(a(vi[2]), 1) + vi[3]);
                    mfirw(v16, vi[5]);
                    ld(vi[7] + 2, v13, 0xE); ld(vi[7], v20, 0xF); ld(vi[6] + 2, v16, 0xE); ld(vi[6], v19, 0xF);
                    mfirw(v13, vi[1]);
                    sq(v20, vi[1], 0xF); sq(v16, vi[5] + 2, 0xF); sq(v19, vi[5], 0xF); sq(v13, vi[1] + 2, 0xF);
                    vi[2] = w(vi[2] + 1);
                    sq(v18, vi[5] + 1, 0xF); sq(v18, vi[1] + 1, 0xF);
                } while (vi[2] != vi[4]);
            }
        }
        if (vi[11] != 0)
        { // 0x3608 / 0x3948: CLIP pass over the 4-qword records, XYZ at out+3
            CullOut o{};
            if (!cullCore(m, a(vi[3] + 3), 4u, m.iw(a(vi[2]), 0) & 0x1FF, o)) return kCull;
            for (int c = 0; c < 4; ++c) v13[c] = o.consts[c];
            std::memcpy(v16, o.last, 16);
            vi[4] = 0; vi[5] = w(static_cast<int32_t>(o.ptr)); vi[6] = w(o.w16); vi[1] = o.isw;
            st.clip = o.clip;
            iReg = loiF(0x447a0000u);
            lastFlags = v16;
        }
        // 0x33b8 / 0x38d8: records with the first tag, the stored packet at 0x3f6, records with the second
        ld(vi[2] + 1, v13, 0xF);
        ld(1015, v18, 0xF);
        vi[1] = w(vi[3] - 1);
        sq(v13, vi[1], 0xF);
        gifBytes(m, a(vi[1]), gif);
        vi[3] = 0x3F6;
        ld(vi[2], v13, 0xF);
        gifBytes(m, 0x3F6u, gif);
        sq(v13, vi[1], 0xF);
        gifBytes(m, a(vi[1]), gif);
        st.q = q;
        st.i = iReg;
        for (int k = 1; k < 16; ++k) st.vi[k] = static_cast<int16_t>(vi[k] & 0xFFFF);
        setFlags(st, lastFlags, 0xEu);
        st.pc = lit ? 0x3428u : 0x3948u;
        return kHandled;
    }
    int32_t mtir32(float v) { int32_t i; std::memcpy(&i, &v, 4); return i; }
    Fallback run080(VU1State &st, uint8_t *data)
    { // 0x1198 via 0x80: three light rows from TOP scaled by qword 1022 x/y/z
        Mem m{data};
        g_sticky = 0u; // no SUB in this prologue
        const int32_t top = static_cast<int16_t>(st.top & 0x3FFu);
        float s[4];
        m.ld(1022u, s, 4);
        std::memcpy(st.vf[31], s, 16);
        for (int r = 0; r < 3; ++r) m.ld(static_cast<uint32_t>(top + r), st.vf[6 + r], 4);
        for (int r = 0; r < 3; ++r)
            for (int c = 0; c < 4; ++c) st.vf[6 + r][c] = mul(st.vf[6 + r][c], s[r]);
        st.vi[1] = static_cast<int16_t>(top + 3);
        setFlags(st, st.vf[8], 0xFu);
        st.pc = 0x11E0u;
        return kHandled;
    }
    Fallback run120(VU1State &st, uint8_t *data)
    { // 0x10f8 via 0x120: four int rows to vf9-12, qword 1021 plus the int qword TOP+4 into vf5
        Mem m{data};
        g_sticky = 0u;
        const int32_t top = static_cast<int16_t>(st.top & 0x3FFu);
        float t31[4];
        m.ld(static_cast<uint32_t>(top + 4), t31, 4);
        for (int r = 0; r < 4; ++r) m.ld(static_cast<uint32_t>(top + r), st.vf[9 + r], 4);
        m.ld(1021u, st.vf[5], 4);
        for (int c = 0; c < 4; ++c) st.vf[31][c] = static_cast<float>(static_cast<int32_t>(mtir32(t31[c])));
        for (int r = 0; r < 4; ++r)
            for (int c = 0; c < 4; ++c) st.vf[9 + r][c] = static_cast<float>(mtir32(st.vf[9 + r][c]));
        for (int c = 0; c < 4; ++c) st.vf[5][c] = add(st.vf[5][c], st.vf[31][c]);
        st.vi[1] = static_cast<int16_t>(top + 4);
        setFlags(st, st.vf[5], 0xFu);
        st.pc = 0x1150u;
        return kHandled;
    }
    Fallback run070(VU1State &st, uint8_t *data)
    { // 0x10b8 via 0x70: four int rows from TOP to floats in vf9-12
        Mem m{data};
        const int32_t top = static_cast<int16_t>(st.top & 0x3FFu);
        for (int r = 0; r < 4; ++r)
        {
            m.ld(static_cast<uint32_t>(top + r), st.vf[9 + r], 4);
            for (int c = 0; c < 4; ++c) st.vf[9 + r][c] = static_cast<float>(mtir32(st.vf[9 + r][c]));
        }
        st.vi[1] = static_cast<int16_t>(top + 4);
        st.pc = 0x10F8u;
        return kHandled;
    }
    Fallback run0b0(VU1State &st, uint8_t *data)
    { // 0x1058 via 0xb0: matrix vf1-4 and rows vf14/vf17 from TOP, vf27 = XYZ bias, CLIP cleared
        Mem m{data};
        const int32_t top = static_cast<int16_t>(st.top & 0x3FFu);
        st.vi[1] = static_cast<int16_t>(top);
        st.vi[11] = static_cast<int16_t>(st.itop & 0x3FFu);
        const int regs[6] = {1, 2, 3, 4, 14, 17};
        for (int k = 0; k < 6; ++k) m.ld(static_cast<uint32_t>(top + k), st.vf[regs[k]], 4);
        float *v = st.vf[27];
        for (int c = 0; c < 4; ++c) v[c] = sub(st.vf[0][c], st.vf[0][c]);
        const float kBias = loiF(0x49008000u), kBig = loiF(0x60000000u);
        for (int c = 0; c < 2; ++c) v[c] = add(v[c], kBias);
        v[2] = add(v[2], kBig);
        st.i = kBig;
        st.clip = 0u;
        setFlags(st, v, 0x2u);
        st.pc = 0x10B8u;
        return kHandled;
    }
    Fallback run1a0(VU1State &st, uint8_t *data)
    { // 0x12a0 via 0x1a0: qword 1016.x = ITOP, or the saved count at 1018.z when ITOP is 0
        Mem m{data};
        const int32_t itop = static_cast<int16_t>(st.itop & 0x3FFu);
        const int32_t vi2 = m.iw(1018u, 2);
        st.vi[1] = static_cast<int16_t>(itop);
        st.vi[2] = static_cast<int16_t>(vi2);
        const uint32_t val = static_cast<uint16_t>((itop != 0 ? itop : vi2) & 0xFFFF);
        std::memcpy(m.q(1016u), &val, 4);
        st.pc = itop != 0 ? 0x12C8u : 0x12D8u;
        return kHandled;
    }
    // prog in place, data and st restored on a fallback (one 16 KB copy, not scratch and back)
    Fallback inPlaceOrUndo(VU1State &st, uint8_t *data, std::vector<uint8_t> &gif,
                           Fallback (*prog)(VU1State &, uint8_t *, std::vector<uint8_t> &))
    {
        static uint8_t undo[kQwords * 16u]; // EE thread only (mingw thread_local is emulated TLS)
        std::memcpy(undo, data, sizeof(undo));
        const VU1State keep = st;
        const Fallback r = prog(st, data, gif);
        if (r != kHandled)
        {
            std::memcpy(data, undo, sizeof(undo));
            st = keep;
            gif.clear();
        }
        return r;
    }
    uint64_t fnv(const uint8_t *p, size_t n, uint64_t h = 0xcbf29ce484222325ull)
    {
        for (size_t i = 0; i < n; ++i) h = (h ^ p[i]) * 0x100000001b3ull;
        return h;
    }
    // Code fingerprints: a program runs natively only on the microcode it was written from
    struct Known { uint32_t pc, a, b; uint64_t hash; };
    const Known kKnown[] = {
        {0x230u, 0x28A0u, 0x3100u, 0x2bd64f21c793dd9dull}, {0x220u, 0x1BE0u, 0x28A0u, 0x02f00318b6cd9743ull},
        {0x210u, 0x1670u, 0x1BE0u, 0x58f1a39980c086e6ull}, {0x3CE0u, 0x3CE0u, 0x3FF8u, 0xba975b74acebfbc6ull},
        {0x3CE0u, 0x3CE0u, 0x3FF8u, 0x724f98dcc7e3c989ull},
        {0xF0u, 0x12D8u, 0x1328u, 0x174965c6c10eec75ull}, {0x20u, 0x11E0u, 0x1238u, 0x6ad344d04390c8d5ull},
        {0x10u, 0x0FC0u, 0x1050u, 0x0bf4403d33e5fe3bull}, {0x180u, 0x0900u, 0x0A48u, 0x943463ed4dcceb9bull},
        {0x1D0u, 0x1338u, 0x1460u, 0x06d7b5a75181a67full}, {0x60u, 0x1460u, 0x1570u, 0x5d06d1e603241663ull},
        {0x160u, 0x0720u, 0x0870u, 0x6d1b1175e78ccf96ull},
        {0xC0u, 0x0420u, 0x0720u, 0xa69854a7baa72e3full}, {0xB8u, 0x0420u, 0x0720u, 0x1e27538eee8e0e65ull},
        {0x1C0u, 0x0A88u, 0x0CB8u, 0x5861ad358c08dfdeull},
        {0x240u, 0x3100u, 0x3A60u, 0x371ed6ba09c8d79bull}, {0x170u, 0x0870u, 0x0900u, 0x64a4e032f8fef765ull},
        {0x80u, 0x1198u, 0x11E0u, 0x38b6c01f00072b02ull}, {0x120u, 0x10F8u, 0x1150u, 0x077237169515b275ull},
        {0x70u, 0x10B8u, 0x10F8u, 0x5a82247fa03862b0ull},
        {0xB0u, 0x1058u, 0x10B8u, 0xc413521e6108bf75ull}, {0x1A0u, 0x12A0u, 0x12D8u, 0x77698e07aca319baull},
        {0x3CF0u, 0x3CF0u, 0x3FF8u, 0xb6a83820d8023b42ull}, {0xD0u, 0x15A8u, 0x1670u, 0x76df74201ea31005ull},
        {0x140u, 0x0CB8u, 0x0D10u, 0xab13404b10e320c5ull}, {0x130u, 0x0D10u, 0x0F78u, 0xc06dc8dadb328dc6ull},
        {0xA0u, 0x02E0u, 0x03E0u, 0x34152d086552f434ull},
    };
    uint64_t g_lastHash = 0; // hash of the program that codeKnown accepted
    constexpr size_t kKnownN = sizeof(kKnown) / sizeof(kKnown[0]);
    struct KnownMemo { std::vector<uint8_t> bytes; bool match = false; }; // last bytes, result
    KnownMemo g_knownMemo[kKnownN];
    bool knownMatch(size_t idx, uint32_t pc) // program fnv, memoized on the bytes
    {
        const Known &k = kKnown[idx];
        KnownMemo &mm = g_knownMemo[idx];
        const size_t n = k.b - k.a;
        const uint8_t *code = g_halogenVu1Code;
        if (mm.bytes.size() == n + 8u && std::memcmp(mm.bytes.data(), code + pc, 8) == 0 &&
            std::memcmp(mm.bytes.data() + 8, code + k.a, n) == 0)
            return mm.match;
        mm.bytes.assign(code + pc, code + pc + 8);
        mm.bytes.insert(mm.bytes.end(), code + k.a, code + k.b);
        mm.match = fnv(code + k.a, n, fnv(code + pc, 8)) == k.hash;
        return mm.match;
    }
    bool codeKnown(uint32_t pc)
    {
        if (!g_halogenVu1Code) return false;
        for (size_t idx = 0; idx < kKnownN; ++idx)
            if (kKnown[idx].pc == pc && knownMatch(idx, pc))
            {
                g_lastHash = kKnown[idx].hash;
                return true;
            }
        return false;
    }
}

Fallback run(uint32_t startPC, VU1State &st, uint8_t *data, uint32_t dataSize, std::vector<uint8_t> &gif)
{
    if (dataSize < kQwords * 16u)
        return kOtherPc;
    const int mode = ps2round::get();
    ps2round::set(FE_TOWARDZERO);
    g_sticky = 1u; // the prologues always clear a register with SUB (zero flag)
    g_di = st.status & 0x30u; // programs without DIV keep the previous D/I bits
    g_diSticky = 0u;
    Fallback r = kOtherPc;
    if (!codeKnown(startPC))
        r = kOtherPc;
    else if (startPC == 0xF0u)
        r = run0f0(st, data);
    else if (startPC == 0x20u)
        r = run020(st, data);
    else if (startPC == 0x10u)
        r = run010(st, data);
    else if (startPC == 0x180u)
        r = run180Fast(st, data, gif);
    else if (startPC == 0x1D0u)
        r = run1d0(st, data);
    else if (startPC == 0x60u)
        r = run060(st, data);
    else if (startPC == 0x160u)
        r = run160(st, data);
    else if (startPC == 0xC0u || startPC == 0xB8u)
        r = run0c0(st, data, gif);
    else if (startPC == 0x1C0u)
        r = run1c0(st, data, gif);
    else if (startPC == 0x170u)
        r = run170(st, data);
    else if (startPC == 0x80u)
        r = run080(st, data);
    else if (startPC == 0x120u)
        r = run120(st, data);
    else if (startPC == 0x70u)
        r = run070(st, data);
    else if (startPC == 0xB0u)
        r = run0b0(st, data);
    else if (startPC == 0x1A0u)
        r = run1a0(st, data);
    else if (startPC == 0x240u)
        r = inPlaceOrUndo(st, data, gif, run240); // a malformed cull tag falls back after memory writes
    else if (startPC == 0x3CE0u && g_lastHash == 0x724f98dcc7e3c989ull)
        r = run3ce0Hud(st, data, gif); // never falls back: no scratch copy (32 KB moved per kick)
    else if (startPC == 0x3CE0u)
        r = inPlaceOrUndo(st, data, gif, run3ce0Kel);
    else if (startPC == 0x3CF0u)
        r = run3cf0(st, data, gif);
    else if (startPC == 0xD0u)
        r = run0d0(st, data);
    else if (startPC == 0x130u)
        r = run130(st, data, gif);
    else if (startPC == 0xA0u)
        r = run0a0(st, data);
    else if (startPC == 0x140u)
        r = run140(st, data);
    else if (startPC == 0x230u)
        r = run230(st, data, gif);
    else if (startPC == 0x220u || startPC == 0x210u) // an unverified path can still fall back
        r = inPlaceOrUndo(st, data, gif, startPC == 0x220u ? run220 : run210);
    ps2round::set(mode);
    return r;
}

bool decodeAll(const uint8_t *gif, size_t bytes, std::vector<DrawList> &out)
{
    out.clear();
    std::vector<std::pair<uint8_t, uint64_t>> pending;
    size_t pos = 0;
    while (pos + 16u <= bytes)
    {
        uint64_t lo, hi;
        std::memcpy(&lo, gif + pos, 8);
        std::memcpy(&hi, gif + pos + 8, 8);
        const uint32_t nloop = lo & 0x7FFFu, flg = (lo >> 58) & 3u;
        uint32_t nreg = (lo >> 60) & 0xFu;
        if (nreg == 0u) nreg = 16u;
        const size_t q = flg == 0u ? size_t(nloop) * nreg : flg == 1u ? (size_t(nloop) * nreg + 1u) / 2u : nloop;
        if (pos + 16u * (q + 1u) > bytes) return false;
        if (flg == 0u && nreg == 1u && (hi & 0xFu) == 0xEu)
        { // A+D state packet
            for (uint32_t i = 0; i < nloop; ++i)
            {
                uint64_t v, r;
                std::memcpy(&v, gif + pos + 16u * (i + 1u), 8);
                std::memcpy(&r, gif + pos + 16u * (i + 1u) + 8, 8);
                pending.emplace_back(static_cast<uint8_t>(r & 0xFFu), v);
            }
        }
        else if (flg == 0u)
        {
            DrawList d;
            if (!decode(gif + pos, bytes - pos, d)) return false;
            d.state.swap(pending);
            out.push_back(std::move(d));
        }
        pos += 16u * (q + 1u);
    }
    return true;
}

bool decode(const uint8_t *gif, size_t bytes, DrawList &out)
{ // first GIF tag only; packed UV (3), RGBAQ (1), XYZF2 (4), other registers skipped
    if (bytes < 16u) return false;
    uint64_t lo, hi;
    std::memcpy(&lo, gif, 8);
    std::memcpy(&hi, gif + 8, 8);
    const uint32_t nloop = lo & 0x7FFFu;
    uint32_t nreg = (lo >> 60) & 0xFu;
    if (nreg == 0u) nreg = 16u;
    if (((lo >> 58) & 3u) != 0u || bytes < 16u + static_cast<size_t>(nloop) * nreg * 16u) return false;
    out.prim = static_cast<uint32_t>((lo >> 47) & 0x7FFu);
    out.verts.assign(nloop, Vertex{});
    for (uint32_t i = 0; i < nloop; ++i)
    {
        Vertex &v = out.verts[i];
        for (uint32_t r = 0; r < nreg; ++r)
        {
            uint32_t w[4];
            std::memcpy(w, gif + 16 + (static_cast<size_t>(i) * nreg + r) * 16, 16);
            const uint32_t reg = (hi >> (4 * r)) & 0xFu;
            if (reg == 3u) { v.u = static_cast<uint16_t>(w[0] & 0x3FFFu); v.v = static_cast<uint16_t>(w[1] & 0x3FFFu); }
            else if (reg == 1u)
            {
                v.r = static_cast<uint8_t>(w[0]); v.g = static_cast<uint8_t>(w[1]);
                v.b = static_cast<uint8_t>(w[2]); v.a = static_cast<uint8_t>(w[3]);
            }
            else if (reg == 4u)
            {
                v.x = static_cast<uint16_t>(w[0]); v.y = static_cast<uint16_t>(w[1]);
                v.z = (w[2] >> 4) & 0xFFFFFFu;
                v.adc = ((w[3] >> 15) & 1u) != 0u;
            }
        }
    }
    return true;
}
}

// Weak hook the vendor VU1 interpreter calls for programs named in HALOGEN_NATIVE_VU.
std::atomic<void (*)()> vuworld::g_workerKickHook{nullptr};

bool HalogenNativeVu1(uint32_t startPC, VU1State &st, uint8_t *data, uint32_t dataSize, std::vector<uint8_t> &gif)
{
    if (vuworld::g_workerKickHook.load(std::memory_order_relaxed) && vu1thread::onWorker())
        if (void (*h)() = vuworld::g_workerKickHook.exchange(nullptr)) h();
    static uint64_t counts[vuworld::kFallbackCount]{};
    if (startPC == enginedraw::kNativePc) return enginedraw::emit(st, data, gif);
    static const bool verbose = std::getenv("HALOGEN_NATIVE_VU_STAT") != nullptr;
    static const bool vutime = [] { const char *e = std::getenv("HALOGEN_FPLOG"); return e && std::strstr(e, "vutime"); }();
    const auto t0 = vutime ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{};
    const uint32_t key = startPC | ((startPC == 0xC0u || startPC == 0xB8u) && st.vi[5] ? 0x10000u : 0u); // 1xxxx: 0x548 path
    const vuworld::Fallback r = vuworld::run(startPC, st, data, dataSize, gif);
    if (vutime)
    { // FPLOG token vutime: wall time and kicks per program (EE thread), every 5 s
        static std::map<uint32_t, std::pair<uint64_t, uint64_t>> per; // pc -> ns, kicks (fallbacks: pc | 0x20000)
        static auto last = t0;
        const auto t1 = std::chrono::steady_clock::now();
        auto &e = per[r == vuworld::kHandled ? key : key | 0x20000u];
        e.first += uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(t1 - t0).count());
        ++e.second;
        if (t1 - last >= std::chrono::seconds(5))
        {
            std::fprintf(stderr, "[native-vu] vutime 5s (pc ms kicks):");
            for (const auto &kv : per)
                std::fprintf(stderr, " %x %.0f %llu", kv.first, double(kv.second.first) / 1e6,
                             static_cast<unsigned long long>(kv.second.second));
            std::fprintf(stderr, " c0raw %llu/%llu\n", static_cast<unsigned long long>(vuworld::g_raw0c0[0]),
                         static_cast<unsigned long long>(vuworld::g_raw0c0[0] + vuworld::g_raw0c0[1]));
            per.clear();
            last = t1;
        }
    }
    if (r == vuworld::kHandled && (startPC == 0xC0u || startPC == 0xB8u) && enginedraw::gpuEnabled())
    {
        enginedraw::gpuFx(1u, gif.data(), gif.size()); // particles for the GPU frame
        static const int trim = [] { const char *e = std::getenv("HALOGEN_FX_TRIM"); return e ? std::atoi(e) : 1; }();
        if (trim == 2 || (trim == 1 && enginetex::forwardIdle()))
            enginedraw::gpuFxTrim(gif); // HALOGEN_FX_TRIM=0: off, 2: also with paraLLEl drawing (tests)
    }
    if (r == vuworld::kHandled && startPC == 0x1C0u && enginedraw::gpuEnabled() && !gif.empty())
        enginedraw::gpuFx(2u, gif.data(), gif.size()); // water patches (drawWater)
    if (r == vuworld::kHandled && startPC == 0x240u && enginedraw::gpuEnabled() && enginedraw::fxLive())
        enginedraw::gpuKick240(gif.data(), gif.size());
    ++counts[r];
    caveprof::noteVu1(startPC, r);
    uint64_t all = 0;
    for (uint64_t c : counts) all += c;
    if (verbose && (all & 0x3FFFu) == 0u)
        std::fprintf(stderr, "[native-vu] kicks=%llu handled=%llu fallback=%llu\n", static_cast<unsigned long long>(all),
                     static_cast<unsigned long long>(counts[0]), static_cast<unsigned long long>(all - counts[0]));
    return r == vuworld::kHandled;
}

// Native VU0 micro programs, called with VCALLMS from evaluateAnimation (0x161df0): 0x10 writes the
// identity root rows, 0x20 turns a bone quaternion into rows times the parent rows.
namespace vuworld
{
namespace
{
    constexpr uint32_t kVu0Qwords = 0x100u; // VU0 data memory is 256 qwords, addresses wrap
    constexpr uint32_t kVu0CodeEnd = 0x268u; // the two programs end with the 0x20 delay slot
    int32_t ftoi(float v, double scale) // FTOIn as the interpreter does it: truncate, saturate
    {
        const double s = static_cast<double>(norm(v)) * scale;
        if (s >= static_cast<double>(std::numeric_limits<int32_t>::max())) return std::numeric_limits<int32_t>::max();
        if (s <= static_cast<double>(std::numeric_limits<int32_t>::min())) return std::numeric_limits<int32_t>::min();
        return static_cast<int32_t>(s);
    }
    void ftoiTo(float &dst, float v, double scale)
    {
        const int32_t i = ftoi(v, scale);
        std::memcpy(&dst, &i, 4);
    }
    void mr32(float *d, const float *s) // MR32: rotate lanes left
    {
        const float t[4] = {s[1], s[2], s[3], s[0]};
        std::memcpy(d, t, 16);
    }
    bool vu0CodeKnown(const uint8_t *code)
    { // fingerprint once, then a byte compare with the verified copy
        static uint8_t snap[kVu0CodeEnd];
        static bool valid = false;
        if (valid && std::memcmp(code, snap, kVu0CodeEnd) == 0) return true;
        valid = fnv(code + 0x50u, 0x60u, fnv(code + 0x10u, 8)) == 0x4e4de60bdd09be1dull &&
                fnv(code + 0xB0u, 0x1B8u, fnv(code + 0x20u, 8)) == 0xc671214510ca1578ull;
        if (valid) std::memcpy(snap, code, kVu0CodeEnd);
        return valid;
    }
    void vu0Identity(VU1State &st, uint8_t *data) // 0x10 -> 0x50: identity rows at qwords 0..2
    {
        float (*vf)[4] = st.vf;
        float z[4];
        for (int c = 0; c < 4; ++c) z[c] = sub(vf[0][c], vf[0][c]); // SUB vf1..vf4: equal results
        for (int r = 1; r <= 4; ++r) std::memcpy(vf[r], z, 16);
        vf[2][0] = add(vf[1][0], vf[0][3]);
        vf[3][1] = add(vf[1][1], vf[0][3]);
        vf[4][2] = add(vf[1][2], vf[0][3]);
        for (int r = 0; r < 3; ++r) std::memcpy(data + r * 16u, vf[2 + r], 16);
        setFlags(st, vf[4], 2u);
        st.pc = 0xB0u;
    }
    void vu0Bone(VU1State &st, uint8_t *data) // 0x20 -> 0xb0: parent rows at vi1, result at vi1+3
    {
        float (*vf)[4] = st.vf;
        float *acc = st.acc;
        const int32_t base = st.vi[1];
        auto q = [&](int32_t k) { return data + ((static_cast<uint32_t>(base + k) & (kVu0Qwords - 1u)) * 16u); };
        for (int c = 0; c < 3; ++c) vf[6][c] = add(vf[5][c], vf[5][c]); // ADD.xyz vf6, vf5, vf5
        mr32(vf[28], vf[12]);
        for (int c = 0; c < 4; ++c) vf[11][c] = add(vf[0][c], vf[0][3]);
        for (int c = 0; c < 4; ++c) vf[10][c] = itof(vf[10][c], 4096.0f);
        std::memcpy(vf[1], q(0), 16);
        std::memcpy(vf[2], q(1), 16);
        float v7[4], v8[4], v9[4];
        for (int c = 0; c < 4; ++c) v7[c] = mul(vf[5][c], vf[6][0]);
        std::memcpy(vf[3], q(2), 16);
        for (int c = 0; c < 4; ++c) v8[c] = mul(vf[5][c], vf[6][1]);
        for (int c = 0; c < 4; ++c) v9[c] = mul(vf[5][c], vf[6][2]);
        std::memcpy(vf[7], v7, 16);
        std::memcpy(vf[8], v8, 16);
        std::memcpy(vf[9], v9, 16);
        mr32(vf[29], vf[28]);
        float *r0 = vf[28], *r1 = vf[29], *r2 = vf[30];
        r0[0] = sub(vf[11][0], v8[1]);
        r0[1] = add(vf[0][1], v8[0]);
        r0[2] = add(vf[0][2], v9[0]);
        mr32(r2, r1); // lower MR32 reads vf29 before the upper ADDw.x of the same pair writes it
        r1[0] = add(v8[0], v9[3]);
        r0[0] = sub(r0[0], v9[2]);
        r0[1] = sub(r0[1], v9[3]);
        r0[2] = add(r0[2], v8[3]);
        r1[1] = sub(vf[11][1], v7[0]);
        r1[2] = add(vf[0][2], v9[1]);
        r2[0] = sub(v9[0], v8[3]);
        r2[2] = sub(vf[11][2], v7[0]);
        r2[1] = add(v9[1], v7[3]);
        r1[1] = sub(r1[1], v9[2]);
        r1[2] = sub(r1[2], v7[3]);
        r2[2] = sub(r2[2], v8[1]);
        for (int row = 0; row < 3; ++row) // vf25..27 = rotation rows x parent row, parent w added
        {
            const float *p = vf[1 + row];
            float *o = vf[25 + row];
            for (int c = 0; c < 4; ++c) acc[c] = mul(r0[c], p[0]);
            if (row == 0) mr32(vf[4], vf[10]);
            else mr32(vf[4 + row], vf[3 + row]);
            for (int c = 0; c < 4; ++c) acc[c] = madd(acc[c], r1[c], p[1]);
            for (int c = 0; c < 4; ++c) acc[c] = madd(acc[c], r2[c], p[2]);
            for (int c = 0; c < 4; ++c) o[c] = madd(acc[c], vf[0][c], p[3]);
        }
        float *o25 = vf[25], *o26 = vf[26], *o27 = vf[27];
        auto wdot = [&](float *o) { // MULAx/MADDAy/MADDAz .w with vf4..vf6 w (vf10 xyz)
            acc[3] = mul(vf[4][3], o[0]);
            acc[3] = madd(acc[3], vf[5][3], o[1]);
            acc[3] = madd(acc[3], vf[6][3], o[2]);
        };
        wdot(o25);
        std::memcpy(q(3), o25, 16);
        std::memcpy(q(4), o26, 16);
        o25[3] = madd(acc[3], vf[0][3], o25[3]);
        std::memcpy(q(5), o27, 16);
        wdot(o26);
        o26[3] = madd(acc[3], vf[0][3], o26[3]);
        const uint32_t iBits = 0x40800000u; // LOI 4.0
        std::memcpy(&st.i, &iBits, 4);
        o25[3] = mul(o25[3], st.i);
        wdot(o27);
        o27[3] = madd(acc[3], vf[0][3], o27[3]);
        o26[3] = mul(o26[3], st.i);
        for (int c = 0; c < 3; ++c) ftoiTo(o25[c], o25[c], 4096.0);
        ftoiTo(o25[3], o25[3], 16.0);
        o27[3] = mul(o27[3], st.i);
        setFlags(st, o27, 1u); // MULi.w vf27 is the last op that sets flags
        for (int c = 0; c < 3; ++c) ftoiTo(o26[c], o26[c], 4096.0);
        ftoiTo(o26[3], o26[3], 16.0);
        for (int c = 0; c < 3; ++c) ftoiTo(o27[c], o27[c], 4096.0);
        ftoiTo(o27[3], o27[3], 16.0);
        st.pc = 0x268u;
    }
}
}

// Weak hook the vendor VU0 (VCALLMS) calls: true when startPC ran natively on st and data.
bool HalogenNativeVu0(uint32_t startPC, VU1State &st, uint8_t *data, uint32_t dataSize, const uint8_t *code)
{
    using namespace vuworld;
    if ((startPC != 0x10u && startPC != 0x20u) || dataSize < kVu0Qwords * 16u || !vu0CodeKnown(code))
        return false;
    const int mode = ps2round::get();
    ps2round::set(FE_TOWARDZERO);
    g_sticky = 0u;
    g_di = st.status & 0x30u; // no DIV here: keep the D/I bits
    g_diSticky = 0u;
    if (startPC == 0x10u) vu0Identity(st, data);
    else vu0Bone(st, data);
    ps2round::set(mode);
    return true;
}
