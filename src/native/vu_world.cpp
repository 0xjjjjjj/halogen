// Native VU1 world program 0x230 (unlit path): same memory writes and XGKICK bytes as the microcode.
#include "vu_world.h"
#include "runtime/ps2_vu1.h"

#include <cfenv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>

namespace vuworld
{
namespace
{
    constexpr uint32_t kQwords = 0x400u; // VU1 data memory is 1024 qwords

    float norm(float v) // operand clamp: denormal -> signed 0, inf/nan -> signed max
    {
        uint32_t b;
        std::memcpy(&b, &v, 4);
        const uint32_t e = (b >> 23) & 0xFFu;
        if (e == 0u) b &= 0x80000000u;
        else if (e == 0xFFu) b = (b & 0x80000000u) | 0x7F7FFFFFu;
        std::memcpy(&v, &b, 4);
        return v;
    }
    bool normal(float v)
    {
        uint32_t b;
        std::memcpy(&b, &v, 4);
        const uint32_t e = (b >> 23) & 0xFFu;
        return e != 0u && e != 0xFFu;
    }
    float fin(float host, long double exact) // FMAC result rule of the interpreter
    {
        const long double m = std::fabs(exact);
        const bool neg = std::signbit(exact);
        if (m == 0.0L || m < static_cast<long double>(std::numeric_limits<float>::min()))
            return neg ? -0.0f : 0.0f;
        if (m > static_cast<long double>(std::numeric_limits<float>::max()))
            return neg ? -std::numeric_limits<float>::max() : std::numeric_limits<float>::max();
        return host;
    }
    float add(float a, float b)
    {
        a = norm(a); b = norm(b);
        const float r = a + b; // a normal host result needs no exact check
        return normal(r) ? r : fin(r, static_cast<long double>(a) + b);
    }
    float mul(float a, float b)
    {
        a = norm(a); b = norm(b);
        const float r = a * b;
        return normal(r) ? r : fin(r, static_cast<long double>(a) * b);
    }
    float madd(float acc, float a, float b)
    {
        acc = norm(acc); a = norm(a); b = norm(b);
        const float p = a * b, r = acc + p;
        if (normal(r) && normal(p)) return r;
        return fin(r, static_cast<long double>(acc) + static_cast<long double>(a) * b);
    }
    float divq(float num, float den) // DIV: normalized operands, max on divide by zero
    {
        num = norm(num); den = norm(den);
        if (den == 0.0f)
            return std::signbit(num) != std::signbit(den) ? -std::numeric_limits<float>::max()
                                                          : std::numeric_limits<float>::max();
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
        if (den == 0.0f)
            return std::signbit(num) ? -std::numeric_limits<float>::max() : std::numeric_limits<float>::max();
        return divq(num, den);
    }
    float sub(float a, float b)
    {
        a = norm(a); b = norm(b);
        const float r = a - b;
        return normal(r) ? r : fin(r, static_cast<long double>(a) - b);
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


    // Cull pass (vi11 != 0, code at 0x2d38/0x2fe8): set ADC on a vertex when it or either of the two
    // before it lies outside +-1000 of the screen centre in x/y or behind -z (CLIP + FCAND 0x02fbef).
    bool cullPass(Mem &m, uint32_t out, uint32_t tagAddr)
    {
        const int32_t cnt = m.iw(tagAddr, 0) & 0x1FF;
        if (cnt < 2) return false;
        const float c13[4] = {526336.0f, 526336.0f, std::ldexp(1.0f, 65), 1000.0f};
        uint32_t limitBits;
        std::memcpy(&limitBits, &c13[3], 4);
        const int32_t limit = static_cast<int32_t>(limitBits & 0x7FFFFFFFu);
        auto exceeds = [limit](float v, uint32_t sign) {
            uint32_t b;
            std::memcpy(&b, &v, 4);
            b ^= sign;
            int32_t o;
            std::memcpy(&o, &b, 4);
            return o > limit;
        };
        uint32_t clip = 0;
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
        uint32_t a = out + 2u;
        centred(a, v, w16);
        doClip(v);
        int32_t prevW = w16;
        for (int32_t i = 1; i < cnt; ++i)
        {
            a += 3u;
            const int32_t hit = (clip & 0x02FBEFu) != 0u ? 1 : 0;
            centred(a, v, w16);
            const int32_t vi1 = (hit + 0x7FFF) | prevW;
            prevW = w16;
            doClip(v);
            isw(a - 3u, vi1);
        }
        const int32_t hit = (clip & 0x02FBEFu) != 0u ? 1 : 0;
        isw(a, (hit + 0x7FFF) | prevW);
        return true;
    }

    // 0x230 lit variant: four point lights (SoA in vf6-vf8, colours vf9-vf12, range vf5/vf15), with
    // an optional per-light N.L chain; mirrors the software-pipelined loop at 0x2978.
    void run230Lit(VU1State &st, Mem &m, uint32_t top, uint32_t n, uint32_t out)
    {
        V vf[32];
        std::memcpy(vf, st.vf, sizeof(vf));
        vf[0] = V{{0, 0, 0, 1}};
        const V vf16 = ldv(m, 1020u, 4, vf[16]);
        float accw = add(vf[9].l[3], vf[10].l[3]); // ACC.w chain at 0x28d0-0x28f0
        accw = madd(accw, vf[11].l[3], 1.0f);
        accw = madd(accw, vf[12].l[3], 1.0f);
        accw = madd(accw, vf16.l[3], 1.0f);
        V vf13 = vf[13];
        vf13.l[3] = 8388608.0f; // 2^23: biased colour floor
        const bool sNeg = std::signbit(static_cast<long double>(norm(accw)) -
                                       static_cast<long double>(vf13.l[3]) * 1.0L);
        const int32_t vi7 = sNeg ? 4 : 0; // FSAND vi7, 2 doubled
        const int32_t vi13 = st.vi[13];
        vf13.l[1] = 8388863.0f; // 2^23 + 255: biased colour ceiling
        vf13.l[0] = 255.0f;     // RSQRT numerator
        V vf14 = vf[14];
        vf14.l[0] = vf14.l[1] = 526336.0f;
        vf14.l[2] = std::ldexp(1.0f, 65);
        const V zero{{0, 0, 0, 0}};
        V vf17 = zero, vf19 = vf[19], vf20 = zero, vf21 = vf[21], vf22 = zero, vf23 = zero, vf24 = zero;
        V vf25 = vf[25], vf26 = vf[26], vf27 = vf[27], vf28 = vf[28], vf29 = vf[29];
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
            const int32_t vi2 = mac & vi13;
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
                    if (!more) break;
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
        } while ((vi1 & 0xFFFFu) != (vi4 & 0xFFFFu));
        st.q = q;
        st.vi[6] = static_cast<int32_t>(vi6);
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
        if (lit && std::getenv("HALOGEN_NATIVE_VU_NOLIT"))
            return kLit;
        if (lit)
        {
            run230Lit(st, m, top, n, out);
            uint32_t idx = static_cast<uint32_t>(st.vi[6]);
            const uint32_t cnt = static_cast<uint32_t>(m.iw(idx, 0));
            uint32_t e = idx + 1u;
            if (cnt != 0u)
            { // lit stitch loop (0x2a70): copies colour and position of processed vertices
                const uint32_t eend = e + cnt;
                do
                {
                    const uint32_t s7 = slot(m, e, 2, out), s5 = slot(m, e, 1, out);
                    const uint32_t s6 = slot(m, e, 0, out), s1 = slot(m, e, 3, out);
                    V v14{}, v13{}, v17{}, v16{};
                    m.ld(s7 + 2u, v13.l, 3);
                    m.ld(s7 + 1u, v17.l, 4);
                    m.ld(s6 + 2u, v14.l, 3);
                    m.ld(s6 + 1u, v16.l, 4);
                    v14.l[3] = fromInt(static_cast<int16_t>(s5 & 0xFFFFu));
                    v13.l[3] = fromInt(static_cast<int16_t>(s1 & 0xFFFFu));
                    ++e;
                    m.st(s1 + 1u, v17.l);
                    m.st(s5 + 2u, v14.l);
                    m.st(s5 + 1u, v16.l);
                    m.st(s1 + 2u, v13.l);
                } while ((e & 0xFFFFu) != (eend & 0xFFFFu));
            }
            if (cull && !cullPass(m, out, e))
                return kCull; // only reachable on a malformed tag; memory is already modified
            float tag[4];
            m.ld(e, tag, 4);
            m.st(out - 1u, tag);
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
        } while ((vin & 0xFFFFu) != (vend & 0xFFFFu));
        // Stitch table: extra strip vertices copied from processed ones.
        const uint32_t cnt = static_cast<uint32_t>(m.iw(idx, 0));
        uint32_t e = idx + 1u;
        if (cnt != 0u)
        {
            const uint32_t eend = e + cnt;
            while (true)
            {
                const uint32_t a = static_cast<uint32_t>(m.iw(e, 0)) + out;
                const uint32_t b = static_cast<uint32_t>(m.iw(e, 1)) + out;
                const uint32_t s = static_cast<uint32_t>(m.iw(e, 2)) + out;
                const uint32_t d = static_cast<uint32_t>(m.iw(e, 3)) + out;
                float v14[4], v13[4];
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
        if (cull && !cullPass(m, out, e))
            return kCull;
        float tag[4];
        m.ld(e, tag, 4);
        m.st(out - 1u, tag);
        st.q = q;
        gifBytes(m, out - 1u, gif);
        return kHandled;
    }
}

Fallback run(uint32_t startPC, VU1State &st, uint8_t *data, uint32_t dataSize, std::vector<uint8_t> &gif)
{
    if (dataSize < kQwords * 16u)
        return kOtherPc;
    const int mode = std::fegetround();
    std::fesetround(FE_TOWARDZERO);
    Fallback r = kOtherPc;
    if (startPC == 0x230u)
        r = run230(st, data, gif);
    std::fesetround(mode);
    return r;
}

bool decode(const uint8_t *gif, size_t bytes, DrawList &out)
{
    if (bytes < 16u) return false;
    uint64_t lo, hi;
    std::memcpy(&lo, gif, 8);
    std::memcpy(&hi, gif + 8, 8);
    const uint32_t nloop = lo & 0x7FFFu, nreg = (lo >> 60) & 0xFu;
    if (((lo >> 58) & 3u) != 0u || nreg != 3u || (hi & 0xFFFu) != 0x413u) return false;
    if (bytes < 16u + nloop * 48u) return false;
    out.prim = static_cast<uint32_t>((lo >> 47) & 0x7FFu);
    out.verts.resize(nloop);
    for (uint32_t i = 0; i < nloop; ++i)
    {
        uint32_t w[12];
        std::memcpy(w, gif + 16 + i * 48, 48);
        Vertex &v = out.verts[i];
        v.u = static_cast<uint16_t>(w[0] & 0x3FFFu);
        v.v = static_cast<uint16_t>(w[1] & 0x3FFFu);
        v.r = static_cast<uint8_t>(w[4]); v.g = static_cast<uint8_t>(w[5]);
        v.b = static_cast<uint8_t>(w[6]); v.a = static_cast<uint8_t>(w[7]);
        v.x = static_cast<uint16_t>(w[8]); v.y = static_cast<uint16_t>(w[9]);
        v.z = (w[10] >> 4) & 0xFFFFFFu;
        v.adc = ((w[11] >> 15) & 1u) != 0u;
    }
    return true;
}
}

// Weak hook the vendor VU1 interpreter calls for programs named in HALOGEN_NATIVE_VU.
bool HalogenNativeVu1(uint32_t startPC, VU1State &st, uint8_t *data, uint32_t dataSize, std::vector<uint8_t> &gif)
{
    static uint64_t counts[vuworld::kFallbackCount]{};
    static const bool verbose = std::getenv("HALOGEN_NATIVE_VU_STAT") != nullptr;
    const vuworld::Fallback r = vuworld::run(startPC, st, data, dataSize, gif);
    ++counts[r];
    if (verbose && ((counts[0] + counts[1] + counts[2]) & 0x3FFu) == 0u)
        std::fprintf(stderr, "[native-vu] handled=%llu lit=%llu cull=%llu\n",
                     static_cast<unsigned long long>(counts[0]), static_cast<unsigned long long>(counts[1]),
                     static_cast<unsigned long long>(counts[2]));
    return r == vuworld::kHandled;
}
