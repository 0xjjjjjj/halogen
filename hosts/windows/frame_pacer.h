// Frame pacing (item 30): hold each new engine frame for the same number of display refreshes.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <vector>

namespace halogen::host
{

// Present intervals, in refreshes, between flips to a new engine frame
struct PaceStats
{
    std::vector<uint32_t> holds;

    void add(uint32_t h) { holds.push_back(h); }
    void clear() { holds.clear(); }
    uint32_t pct(double p) const // p in [0,1]; 0 when empty
    {
        if (holds.empty()) return 0;
        std::vector<uint32_t> s = holds;
        std::sort(s.begin(), s.end());
        return s[std::min(s.size() - 1, size_t(p * double(s.size() - 1) + 0.5))];
    }
    // Share of intervals unlike the one before: the 3/4/3/4 or 2/1/3 repeat patterns
    double irregular() const
    {
        if (holds.size() < 2) return 0.0;
        size_t n = 0;
        for (size_t i = 1; i < holds.size(); ++i) n += holds[i] != holds[i - 1];
        return double(n) / double(holds.size() - 1);
    }
    // Holds per refresh count, "3:2 4:290 5:3" (9 = 9 or more)
    void hist(char *out, size_t n) const
    {
        uint32_t c[10] = {};
        for (uint32_t h : holds) ++c[std::min<uint32_t>(h, 9)];
        size_t at = 0;
        out[0] = 0;
        for (int i = 0; i < 10 && at < n; ++i)
            if (c[i]) at += size_t(std::snprintf(out + at, n - at, "%s%d:%u", at ? " " : "", i, c[i]));
    }
    void format(char *out, size_t n, double periodMs) const
    {
        std::snprintf(out, n, "n=%zu p50/p99=%.1f/%.1fms irr=%.1f%%", holds.size(), pct(0.5) * periodMs,
                      pct(0.99) * periodMs, 100.0 * irregular());
    }
};

// tick() once per display refresh (offscreen: per 60 Hz loop pass, a simulated vsync)
class FramePacer
{
public:
    // arrived: new picture; frames: engine frames since the last tick. true = put it up now
    bool tick(bool arrived, uint32_t frames)
    {
        ++m_tick;
        ++m_shown;
        if (frames && m_lastArrival)
        {
            const double gap = double(m_tick - m_lastArrival) / double(frames);
            m_ema = m_ema <= 0.0 ? gap : m_ema * 0.95 + gap * 0.05;
            m_maxGap = std::max(m_maxGap, uint32_t(std::ceil(gap - 0.01)));
        }
        if (frames) m_lastArrival = m_tick;
        if (arrived)
        {
            if (m_pending) ++m_dropped; // the older pending one is never shown
            m_pending = true;
            naive.add(uint32_t(m_tick - m_naiveLast));
            m_naiveLast = m_tick;
        }
        updateHold();
        if (!m_pending || m_shown < m_hold) return false;
        paced.add(m_shown);
        m_shown = 0;
        m_pending = false;
        return true;
    }

    // Flip at guest vblank deadlines, as the PS2 does; grace: refreshes a late frame may still flip in
    bool tickVblank(bool arrived, uint32_t frames, bool vblank, uint32_t refreshes = 1, uint32_t grace = 0)
    {
        m_tick += refreshes;
        m_shown += refreshes;
        if (frames && m_lastArrival)
        {
            const double gap = double(m_tick - m_lastArrival) / double(frames);
            m_ema = m_ema <= 0.0 ? gap : m_ema * 0.95 + gap * 0.05;
            m_maxGap = std::max(m_maxGap, uint32_t(std::ceil(gap - 0.01)));
        }
        if (frames) m_lastArrival = m_tick;
        if (arrived)
        {
            if (m_pending) ++m_dropped;
            m_pending = true;
            naive.add(uint32_t(m_tick - m_naiveLast));
            m_naiveLast = m_tick;
        }
        if (m_ema > 0.0) m_hold = std::clamp<uint32_t>(uint32_t(std::lround(m_ema)), 1, 30); // log only
        if (vblank && !m_pending) m_missedAt = m_tick;
        const bool late = !vblank && m_missedAt && m_tick - m_missedAt <= grace;
        if (!m_pending || !(vblank || late)) return false;
        m_missedAt = 0;
        paced.add(m_shown);
        m_shown = 0;
        m_pending = false;
        return true;
    }

    uint32_t hold() const { return m_hold; }
    double interval() const { return m_ema; } // engine frame interval in refreshes (EMA)
    uint64_t dropped() const { return m_dropped; }
    uint32_t takeMaxGap() { const uint32_t g = m_maxGap; m_maxGap = 0; return g; } // since last take

    PaceStats naive; // unpaced host: flip at the first refresh after each arrival
    PaceStats paced; // what tick() put up

private:
    void updateHold()
    {
        if (m_ema <= 0.0) return;
        // nearest refresh count, 0.6 hysteresis: 2.2 holds 2 (no drops), 3.75 holds 4 (1 in 16 dropped)
        if (m_ema > double(m_hold) + 0.6 || m_ema < double(m_hold) - 0.6)
            m_hold = std::clamp<uint32_t>(uint32_t(std::lround(m_ema)), 1, 30);
    }

    uint64_t m_tick = 0, m_lastArrival = 0, m_naiveLast = 0, m_dropped = 0, m_missedAt = 0;
    uint32_t m_shown = 0, m_hold = 1, m_maxGap = 0;
    double m_ema = 0.0;
    bool m_pending = false;
};

} // namespace halogen::host
