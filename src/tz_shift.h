// tz_shift.h - Tritopz: the moving-tap pitch shifter, copied from GreasyCratez Doublez (dbl_voice.h). SPDX-License-Identifier: MIT
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace tzs {

struct Rng
{
    uint32_t s;
    explicit Rng(uint32_t seed) : s(seed) {}
    inline uint32_t bits() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    inline float next() { return (float)(int32_t)bits() * 4.6566129e-10f; }      // -1..1
    inline float uni() { return 0.5f + 0.5f * next(); }
};

struct Ring
{
    std::vector<float> m;
    int mask = 0, w = 0, filled = 0, flip = 0;    // flip: BENT Address, a lifted address line
    void size(int powerOfTwo) { m.assign((size_t)powerOfTwo, 0.0f); mask = powerOfTwo - 1; }
    void forget() { filled = 0; }
    inline void put(float x) { w = (w + 1) & mask; m[(size_t)w] = x; if (filled <= mask) ++filled; }
    inline void skip() { w = (w + 1) & mask; if (filled <= mask) ++filled; }                  // BENT Stick: the write did not happen
    inline float at(int d) const { return d < filled ? m[(size_t)(((w - d) & mask) ^ flip)] : 0.0f; }
    inline float read(int i, float f) const       // Hermite, i + f samples ago, i >= 1
    {
        const float xm = at(i - 1), x0 = at(i), x1 = at(i + 1), x2 = at(i + 2);
        const float c1 = 0.5f * (x1 - xm), c2 = xm - 2.5f * x0 + 2.0f * x1 - 0.5f * x2, c3 = 0.5f * (x2 - xm) + 1.5f * (x0 - x1);
        return ((c3 * f + c2) * f + c1) * f + x0;
    }
    inline float read(float d) const { const int i = (int)d; return read(i, d - (float)i); }
    inline float read(double d) const { const int i = (int)d; return read(i, (float)(d - (double)i)); }
};

class Shifter
{
public:
    void prepare(float fs)
    {
        fs_ = fs;
        span_ = (int)(0.0135f * fs);              // one period of about 74 Hz: some match is always in reach
        fade_ = 0.010f * fs;
        winMax_ = 0.036f * fs;
        corr_ = (int)(0.004f * fs) & ~3;
        reset();
    }
    void reset() { xf_ = -1; hit_ = kick_ = false; d1_ = 0.5 * span_; started_ = false; }

    // once every control tick. delay = what the panel says, samples; the join window sits round it
    void set(float ratio, float delay)
    {
        adv_ = ratio - 1.0f;
        const float a = std::fabs(adv_);
        need_ = a * fade_ + 2.0f;
        win_ = std::min((float)span_ + 2.0f * need_ + 8.0f, winMax_);
        const float room = 0.5f * (win_ - (float)span_) - 4.0f;
        xfSet_ = a * fade_ + 2.0f > room ? std::max(48, (int)(room / a)) : (int)fade_;
        need_ = a * (float)xfSet_ + 2.0f;
        base_ = std::max(0.0f, delay - 0.5f * win_);
        lo_ = base_ + 4.0f; hi_ = lo_ + win_;
        if (!started_) { started_ = true; d1_ = d2_ = adv_ > 0 ? hi_ - 8.0f : adv_ < 0 ? lo_ + 8.0f : 0.5f * (lo_ + hi_); }
    }
    void chop(float c, Rng* r) { chop_ = c; rng_ = r; }     // BENT Blind
    void kick() { kick_ = true; }

    // age = samples since the last hit entered the memory
    inline float tick(const Ring& m, int age)
    {
        float y;
        if (age == 0) hit_ = true;                          // may have to wait for the end of a fade
        if (xf_ >= 0)
        {
            const float t = (float)xf_ * xfInc_, g = t * t * (3.0f - 2.0f * t);
            y = m.read(d1_) * (1.0f - g) + m.read(d2_) * g;
            d1_ = std::max(d1_ - (double)adv_, 2.0); d2_ = std::max(d2_ - (double)adv_, 2.0);
            if (++xf_ >= xfLen_) { d1_ = d2_; xf_ = -1; }
            return y;
        }
        y = m.read(d1_);
        d1_ -= (double)adv_;
        const float d = (float)d1_;
        if (kick_) { kick_ = false; join(m, lo_ + need_, std::max(lo_ + need_ + 32.0f, hi_ - need_), (int)(0.002f * fs_)); return y; }
        if (hit_)                                            // a hit has just come in: be where it can be read once, whole
        {
            hit_ = false;
            const float late = (float)age + 24.0f;
            if (chop_ > 0.0f || adv_ == 0.0f || late > d) return y;                        // or it has been read by now
            if (adv_ > 0.0f && d < hi_ - 0.35f * (float)span_) 
            {   // the old place must be gone before it reaches the hit
                const int f = std::min(xfSet_, (int)((d - (float)age) / (1.0f + adv_)) - 24);
                if (f >= 48) join(m, hi_ - 0.35f * (float)span_, hi_, f);
                return y;
            }
            if (adv_ < 0.0f && d > lo_ + need_ + 0.35f * (float)span_) { const float at = std::max(lo_ + 0.002f * fs_, late); join(m, at, at + 0.25f * (float)span_, (int)(0.0015f * fs_)); return y; }
        }
        if (adv_ > 0.0f && d < lo_ + need_)
        {
            float a = hi_ - (float)span_, b = hi_;
            if ((float)age > d && (float)age < b + 0.012f * fs_)     // do not go back to a hit that was already heard
            {
                const float top = std::max((float)age - 0.012f * fs_, std::min((float)age - 0.003f * fs_, d + need_ + 0.0045f * fs_));
                if (top > d + need_ + 0.004f * fs_) { b = top; a = std::max(d + need_, b - (float)span_); }
            }
            join(m, a, b, xfSet_);
        }
        else if (adv_ < 0.0f && d > hi_ - need_) join(m, lo_ + need_, lo_ + need_ + (float)span_, xfSet_);
        else if (d < lo_ - 2.0f || d > hi_ + 2.0f) join(m, 0.5f * (lo_ + hi_ - (float)span_), 0.5f * (lo_ + hi_ + (float)span_), (int)fade_);
        if (d1_ < 2.0) d1_ = 2.0;
        return y;
    }
    float now() const { return (float)d1_; }

private:
    void join(const Ring& m, float from, float to, int fade)
    {
        const int c0 = std::max(2, (int)from), c1 = std::max(c0 + 2, (int)to);
        const int ref = (int)d1_;
        const double frac = d1_ - (double)ref;
        xfLen_ = std::max(16, fade); xfInc_ = 1.0f / (float)xfLen_; xf_ = 0;
        if (chop_ > 0.0f && rng_ != nullptr && rng_->uni() < 0.25f + 0.75f * chop_)
        {
            d2_ = (double)c0 + (double)(rng_->uni() * (float)(c1 - c0)) + frac;
            xfLen_ = std::max(16, (int)((float)xfLen_ * (1.0f - 0.9f * chop_))); xfInc_ = 1.0f / (float)xfLen_;
            return;
        }
        float fine = 0.0f; int bestD = (c0 + c1) / 2;
        for (int pass = 0; pass < 2; ++pass)
        {
            const int a = pass == 0 ? c0 : std::max(2, bestD - 3), b = pass == 0 ? c1 : bestD + 3;
            const int move = pass == 0 ? 2 : 1, step = pass == 0 ? 4 : 2;
            float saa = 0.0f;
            for (int j = 0; j < corr_; j += step) { const float v = m.at(ref + j); saa += v * v; }
            float bestHere = -2.0f, before = 0.0f, last = 0.0f, after = 0.0f; int at = bestD; bool next = false;
            for (int d = a; d <= b; d += move)
            {
                float sab = 0.0f, sbb = 0.0f;
                for (int j = 0; j < corr_; j += step) { const float u = m.at(ref + j), v = m.at(d + j); sab += u * v; sbb += v * v; }
                const float c = sab / std::sqrt(saa * sbb + 1e-12f);
                if (next) { after = c; next = false; }
                if (c > bestHere) { bestHere = c; at = d; before = d > a ? last : -2.0f; after = -2.0f; next = true; }
                last = c;
            }
            bestD = at;
            const float bend = before - 2.0f * bestHere + after;
            fine = pass == 1 && before > -1.5f && after > -1.5f && bend < -1e-7f ? 0.5f * (before - after) / bend : 0.0f;
        }
        d2_ = (double)bestD + frac + (double)std::min(std::max(fine, -0.5f), 0.5f);      // between two samples: the taps are in step
    }

    double d1_ = 300, d2_ = 300;
    float fs_ = 48000, adv_ = 0, need_ = 2, win_ = 660, winMax_ = 1728, base_ = 0, lo_ = 4, hi_ = 664, fade_ = 480, xfInc_ = 0.002f, chop_ = 0;
    int span_ = 648, corr_ = 192, xf_ = -1, xfLen_ = 480, xfSet_ = 480;
    bool started_ = false, kick_ = false, hit_ = false;
    Rng* rng_ = nullptr;
};

}  // namespace tzs
