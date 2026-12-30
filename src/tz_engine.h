// tz_engine.h - Tritopz: three bucket-style chorus voices 120 degrees apart, a detuner pair and a swirl.
// No allocation outside prepare(). SPDX-License-Identifier: MIT
//
//   in -> Low Keep split -> voicing filters -> three delay lines (L, C, R; one Rate, phases -120 / 0 / +120)
//      -> stereo voice sum -> detune pair (L down, R up) -> Mix with the dry sound -> Swirl* -> Tone, Width -> Level
//      (* Swirl and Tone work on the effect part only; the dry sound is never filtered)
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>
#include "tz_shift.h"

namespace tz {

constexpr int kChunk = 16;
constexpr float kPi = 3.14159265358979f;
enum Voicing { General, Synth, Guitar, Bass };

inline float clampf(float x, float lo, float hi) { return x < hi ? (x > lo ? x : lo) : hi; }
inline float soft(float x) { x = clampf(x, -1.5f, 1.5f); return x - (4.f / 27.f) * x * x * x; }
// straight up to `from`, then bends towards from + room
inline float ceiling(float x, float from, float room) {
    const float a = std::fabs(x);
    if (!(a > from)) return x == x ? x : 0.f;
    const float o = a - from, y = from + room * o / (o + room);
    return x > 0 ? y : -y;
}
inline float wrap(float p) { return p - std::floor(p); }

struct Settings {
    float level = 1;                       // gain
    float mix = 50;                        // 0..99 chorus, 100 pure vibrato, 101..200 chorale 99..0
    float rate = .6f;                      // Hz
    float detune = 0, offset = 0;          // cents
    float depth[3] = {.6f, .6f, .6f};      // L, C, R; 0 = voice off
    float delayMs = 7, tone = 0;           // tone: + cuts highs, - cuts lows
    float detMix = .5f, mixEnv = 0, rateEnv = 0;
    bool on = true, swirl = false, shiftSwirl = false, retrig = false, killDry = false, tails = false;
    int voicing = General;
    float lowKeep = 120, grit = 0, width = 1;
    double gridPhase = -1;                 // synced and playing: song position in LFO cycles
    float bStuck = 0, bCollapse = 0, bLeak = 0, bSlip = 0, bLock = 0, bComp = 0, bFeed = 0;
};

struct Biquad {                                                   // low- or high-pass, transposed direct form II
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void lowpass(float hz, float q, float fs) {
        const float k = std::tan(kPi * std::min(hz, .45f * fs) / fs), n = 1 / (1 + k / q + k * k);
        b0 = k * k * n; b1 = 2 * b0; b2 = b0; a1 = 2 * (k * k - 1) * n; a2 = (1 - k / q + k * k) * n;
    }
    void highpass(float hz, float q, float fs) {
        const float k = std::tan(kPi * std::min(hz, .45f * fs) / fs), n = 1 / (1 + k / q + k * k);
        b0 = n; b1 = -2 * n; b2 = n; a1 = 2 * (k * k - 1) * n; a2 = (1 - k / q + k * k) * n;
    }
    inline float tick(float x) { const float y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
    void clear() { z1 = z2 = 0; }
};

struct OnePole { float z = 0; inline float low(float g, float x) { z += g * (x - z); return z; } };

// A pair of all-pass chains 90 degrees apart (coefficients published by Olli Niemitalo), for the frequency shifter.
struct Hilbert {
    float x1[2][4]{}, x2[2][4]{}, y1[2][4]{}, y2[2][4]{}, late = 0;
    inline void tick(float in, float& i, float& q) {
        static const float k[2][4] = {{.6923878f, .9360654323f, .9882295227f, .9987488453f}, {.4021921162f, .8561710882f, .9722909546f, .9952884791f}};
        float out[2];
        for (int c = 0; c < 2; c++) {
            float v = in;
            for (int s = 0; s < 4; s++) {
                const float y = k[c][s] * k[c][s] * (v + y2[c][s]) - x2[c][s];
                x2[c][s] = x1[c][s]; x1[c][s] = v; y2[c][s] = y1[c][s]; y1[c][s] = y; v = y;
            }
            out[c] = v;
        }
        i = late; late = out[0]; q = out[1];
    }
};

// What the engine last did, for the tests.
struct Look { float delayMs[3] = {0, 0, 0}, phase = 0, rate = 0, amount = 1; int resets = 0; };

class Engine {
public:
    Look look;

    void prepare(float rate) {
        sr = clampf(rate, 8000, 384000);
        size_t n = 1;
        while (n < size_t(sr * .26f)) n <<= 1;
        mask = int(n) - 1;
        for (auto& b : line) b.assign(n, 0.f);
        size_t m = 1;
        while (m < size_t(sr * .12f)) m <<= 1;
        for (auto& r : ring) r.size(int(m));
        for (auto& s : shift) s.prepare(sr);
        reset();
    }

    void reset() {
        for (auto& b : line) std::fill(b.begin(), b.end(), 0.f);
        for (auto& r : ring) r.forget();
        for (auto& s : shift) s.reset();
        for (auto& v : pre) for (auto& f : v) f.clear();
        for (auto& f : post) f.clear();
        for (auto& f : hp) f.z = 0;
        for (auto& f : keep) f.z = 0;
        for (auto& f : keep2) f.z = 0;
        for (auto& f : tlp) f.z = 0;
        for (auto& f : thp) f.z = 0;
        std::memset(ap, 0, sizeof ap);
        hil[0] = Hilbert(); hil[1] = Hilbert();
        w = 0; ph = phS = phF = 0; fresh = true; vel[0] = vel[1] = vel[2] = 0;
        for (int c = 0; c < 2; c++) { sink[c] = std::fabs(lastAdd[c]) < 4 ? lastAdd[c] : 0; lastAdd[c] = 0; }      // no step where the old sound stops
        env = envSlow = 0; holdoff = 0; fbv[0] = fbv[1] = fbv[2] = 0; apz[0] = apz[1] = 0;
        oscR = 1; oscI = 0; rs = 0x1234567; held = 0; holdT = 0; slipNow = slipWant = 0; slipT = 0; leakT = 0; leakHold[0] = leakHold[1] = leakHold[2] = 0; whine = 0;
        look = Look();
    }

    void process(const Settings& panel, const float* inL, const float* inR, float* outL, float* outR, int n) {
        for (int at = 0; at < n;) {
            const int m = std::min(n - at, kChunk);
            chunk(panel, inL + at, inR + at, outL + at, outR + at, m, at);
            at += m;
        }
    }

private:
    // what is ramped across a chunk
    struct Ramp {
        float d[3], g[3], amt[2], det, dg[2], wg, swirl, shiftT, inGain, wetOn, fx, level, width, grit, lowDry, tUp, tDn, gLp, gHp;
    };
    float sr = 44100;
    int mask = 0, w = 0, holdoff = 0, holdT = 0, slipT = 0, leakT = 0;
    std::vector<float> line[3];
    tzs::Ring ring[2];
    tzs::Shifter shift[2];
    Biquad pre[3][2], post[3];
    OnePole hp[3], keep[2], tlp[4], thp[4], keep2[2];
    float ap[2][6]{};
    Hilbert hil[2];
    float ph = 0, phS = 0, phF = 0, env = 0, envSlow = 0, fbv[3]{}, apz[2]{}, oscR = 1, oscI = 0, held = 0, slipNow = 0, slipWant = 0, leakHold[3]{}, whine = 0;
    float base = 7, depthS[3]{}, present[3]{}, apC[2]{}, sink[2]{}, lastAdd[2]{};
    uint32_t rs = 1;
    bool fresh = true;
    Ramp now{};

    float rnd() { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return float(int32_t(rs)) * 4.6566129e-10f; }
    float onePole(float hz) const { return 1 - std::exp(-6.2831853f * std::min(hz, .45f * sr) / sr); }

    void voicing(float top) {
        for (int i = 0; i < 3; i++) {
            pre[i][0].lowpass(top, .5412f, sr); pre[i][1].lowpass(top, 1.3066f, sr);
            post[i].lowpass(top * 1.15f, .7071f, sr);
        }
        topNow = top;
    }

    void chunk(const Settings& panel, const float* inL, const float* inR, float* outL, float* outR, int n, int at) {
        const float dt = n / sr;
        Settings s = panel;
        {
            float* const to[7] = {&s.bStuck, &s.bCollapse, &s.bLeak, &s.bSlip, &s.bLock, &s.bComp, &s.bFeed};
            for (int i = 0; i < 7; i++) {
                bends[i] += (*to[i] - bends[i]) * (fresh ? 1.f : std::min(1.f, dt / (.03f + dt)));
                if (std::fabs(bends[i] - *to[i]) < 1e-3f) bends[i] = *to[i];
                *to[i] = bends[i];
            }
        }
        auto glide = [&](float& v, float target, float seconds) { v += (target - v) * (fresh ? 1.f : std::min(1.f, dt / (seconds + dt))); };
        const int voi = s.voicing < 0 || s.voicing > 3 ? 0 : s.voicing;
        static const float top[4] = {10000, 12000, 7000, 6000}, bot[4] = {25, 25, 110, 45};
        glide(topS, top[voi], .03f);
        if (std::fabs(topS - topNow) > 1) voicing(topS);
        glide(botS, bot[voi], .03f);

        // ---- how loud is the playing ----------------------------------------------------------------------------------
        float pk = 0;
        for (int i = 0; i < n; i++) pk = std::max(pk, std::max(std::fabs(inL[i]), std::fabs(inR[i])));
        if (!(pk < 16)) pk = 0;
        env += (pk - env) * std::min(1.f, dt / (pk > env ? .004f : .28f));
        envSlow += (env - envSlow) * std::min(1.f, dt / .09f);
        holdoff = std::max(0, holdoff - n);
        if (s.retrig && env > .02f && env > envSlow * 1.8f && holdoff == 0) { ph = phS = phF = 0; holdoff = int(sr * .15f); look.resets++; }
        const float loud = env > 1e-5f ? clampf((20 * std::log10(env) + 40) / 32, 0, 1) : 0.f;

        const float amount = s.mixEnv < 0 ? 1 + s.mixEnv * loud : (1 - s.mixEnv) + s.mixEnv * loud;
        glide(rateS, clampf(s.rate, .1f, 20), .05f);
        float rate = rateS;
        if (s.rateEnv < 0) rate *= 1 + .9f * s.rateEnv * loud;
        else if (s.rateEnv > 0) rate = .1f * std::pow(rate / .1f, (1 - s.rateEnv) + s.rateEnv * loud);

        // ---- the clocks ------------------------------------------------------------------------------------------------
        const float fS = clampf(rate * .5f, .1f, 2.f), fF = clampf(rate * 8, 3.f, 8.f);
        if (s.gridPhase >= 0 && s.rateEnv == 0) ph = float(s.gridPhase + at / double(sr) * rate - std::floor(s.gridPhase + at / double(sr) * rate));
        ph = wrap(ph + rate * dt); phS = wrap(phS + fS * dt); phF = wrap(phF + fF * dt);

        const bool vib = s.mix > 100.5f;
        const float m = clampf((vib ? 200 - s.mix : s.mix) * .01f, 0, 1);
        static float const offs[3] = {-1.f / 3, 0, 1.f / 3};
        glide(chorale, vib ? 1.f : 0.f, .08f);
        const float sine = std::max(chorale, clampf((m - .75f) / .25f, 0, 1));
        glide(base, clampf(s.delayMs, .39f, 200), .07f);
        glide(toneS, clampf(s.tone, -1, 1), .04f);

        // bent: the left clock sticks and steps
        if (s.bStuck > 0 && (holdT -= n) <= 0) { held = rnd(); holdT = int(sr * (.08f + .9f * s.bStuck * (.3f + std::fabs(rnd())))); }

        Ramp to{};
        for (int i = 0; i < 3; i++) {
            const float k = clampf(s.depth[i], 0, 1);
            glide(present[i], k > .004f ? 1.f : 0.f, .02f);
            glide(depthS[i], k, .05f);
            const float off = offs[i] * (1 - s.bCollapse), dk = depthS[i];
            static const float span[3] = {.68f, 1.f, 1.42f};            // no two bucket lines are the same length: no single deep comb in mono
            const float d = std::min(200.f, base * span[i]) * (1 - .6f * chorale * dk), shape = dk * std::sqrt(dk);
            const float p = wrap(ph + off);
            const float tri = 1 - 4 * std::min(p, 1 - p), sn = std::cos(2 * kPi * p);
            float amp = shape * std::min(6.f, 30.f / (6.2831853f * rate));                        // at most about 50 cents
            float aS = chorale * dk * std::min(2.5f, 6.f / (6.2831853f * fS)), aF = chorale * dk * std::min(.7f, 6.f / (6.2831853f * fF));
            amp *= 1 - .3f * chorale;
            const float fit = std::min(1.f, .9f * d / (amp + aS + aF + 1e-9f));
            float wobble = amp * (tri + (sn - tri) * sine);
            if (aS > 0) wobble += aS * std::cos(2 * kPi * (phS + off)) + aF * std::cos(2 * kPi * (phF + off));
            wobble *= fit;
            if (i == 0 && s.bStuck > 0) wobble += (held * std::min(d * .9f, 4.f) - wobble) * s.bStuck;
            const float want = clampf((d + wobble) * .001f * sr, 4.f, float(mask - 8));
            // the read point never moves faster than 0.35 samples a sample, and never changes its speed at a stroke
            const float sp = clampf((want - now.d[i]) / n, -.35f, .35f);
            vel[i] = fresh ? 0 : vel[i] + clampf(sp - vel[i], -.0025f * n, .0025f * n);
            to.d[i] = fresh ? want : clampf(now.d[i] + vel[i] * n, 4.f, float(mask - 8));
            to.g[i] = present[i];
            look.delayMs[i] = to.d[i] * 1000 / sr;
        }
        look.phase = ph; look.rate = rate; look.amount = amount;

        // ---- levels -------------------------------------------------------------------------------------------------------
        const float me = m * amount;
        const float wg = .91f * std::pow(std::max(0.f, std::sin(me * kPi / 2)), 1.3f), dgM = me > .9995f ? 0.f : std::pow(std::cos(me * kPi / 2), 1.3f);
        const float any = std::max(present[0], std::max(present[1], present[2]));
        float det = s.detMix * clampf(s.detune / 2, 0, 1) * amount;
        const float trim = 1 / std::sqrt(1 + 1.6f * det * det);
        for (int c = 0; c < 2; c++) {                                  // a side with no voice keeps its dry sound
            const float here = std::max(present[c * 2], present[1]);
            to.dg[c] = s.killDry ? 0.f : (1 + (dgM - 1) * here) * trim;
        }
        to.wg = wg * trim * any;
        to.det = det * trim;
        glide(swirlS, s.swirl ? 1.f : 0.f, .03f);
        glide(typeS, s.shiftSwirl ? 1.f : 0.f, .03f);
        float sa = swirlS * std::max(me, det) * (.7f + .3f * clampf(rate / 6, 0, 1));
        sa = std::max(sa, s.bLock * std::min(1.f, 1.6f * std::max(me, det)));     // nothing to lock onto at Mix 0
        to.swirl = clampf(sa, 0, 1); to.shiftT = typeS;
        to.fx = s.on ? 1.f : 0.f;
        to.inGain = s.on || !s.tails ? 1.f : 0.f;
        to.wetOn = s.on || s.tails ? 1.f : 0.f;
        to.level = s.level; to.width = s.width; to.grit = s.grit; to.lowDry = s.killDry ? 0.f : 1.f;
        // the on / off fade is a straight line, so that off really arrives
        const float step = dt / .015f;
        auto lin = [&](float v, float t) { return fresh ? t : v + clampf(t - v, -step, step); };
        to.fx = lin(now.fx, to.fx); to.wetOn = lin(now.wetOn, to.wetOn); to.inGain = lin(now.inGain, to.inGain);
        if (!fresh) for (float Ramp::* f : {&Ramp::wg, &Ramp::det, &Ramp::swirl, &Ramp::level, &Ramp::width, &Ramp::grit, &Ramp::lowDry}) to.*f = now.*f + (to.*f - now.*f) * std::min(1.f, dt / .012f);
        if (!fresh) for (int c = 0; c < 2; c++) to.dg[c] = now.dg[c] + (to.dg[c] - now.dg[c]) * std::min(1.f, dt / .012f);
        if (fresh) now = to;

        // ---- detune ------------------------------------------------------------------------------------------------------
        if (s.bSlip > 0) { if ((slipT -= n) <= 0) { slipWant = rnd() * 180 * s.bSlip; slipT = int(sr * (.05f + .3f * std::fabs(rnd()))); } }
        else slipWant = 0;
        glide(slipNow, slipWant, .015f);
        glide(cents, clampf(s.detune, 0, 40), .03f);
        shift[0].set(std::pow(2.f, (-cents + slipNow) / 1200), .010f * sr);
        shift[1].set(std::pow(2.f, (cents + s.offset - slipNow) / 1200), .012f * sr);
        const bool detOn = now.det > 1e-5f || to.det > 1e-5f;

        // ---- swirl and tone coefficients ----------------------------------------------------------------------------------
        const float swRate = rate * (1 - .97f * s.bLock);
        phW = wrap(phW + swRate * dt);
        float apTo[2];
        for (int c = 0; c < 2; c++) {
            const float l = .5f + .5f * std::cos(2 * kPi * (phW + c * .25f));
            const float t = std::tan(kPi * std::min(220.f * std::pow(2.f, 4.f * l), .45f * sr) / sr);
            apTo[c] = (t - 1) / (t + 1);
            if (fresh) apC[c] = apTo[c];
        }
        const float wStep = 6.2831853f * swRate / sr, cw = std::cos(wStep), sw = std::sin(wStep);
        const float tone = toneS;
        const float gLp = onePole(18000 * std::pow(2.f, -4.6f * std::max(0.f, tone))), gHp = onePole(30 * std::pow(2.f, 5.f * std::max(0.f, -tone)));
        to.tUp = tone > 0 ? std::min(1.f, tone * 8) : 0.f; to.tDn = tone < 0 ? std::min(1.f, -tone * 8) : 0.f;
        to.gLp = gLp; to.gHp = gHp;
        if (fresh) { now.tUp = to.tUp; now.tDn = to.tDn; now.gLp = to.gLp; now.gHp = to.gHp; }
        glide(keepS, clampf(s.lowKeep, 20, 500), .03f);
        const float gKeep = onePole(keepS), gHpV = onePole(botS);
        const float fb = s.bFeed * .82f;
        const int crush = 1 + int(s.bLeak * 7);

        const float inv = 1.f / n;
        for (int k = 0; k < n; k++) {
            const float f = (k + 1) * inv;
            auto at_ = [&](float a, float b) { return a + (b - a) * f; };
            const float inLv = inL[k], inRv = inR[k];
            float x[2] = {inLv == inLv ? clampf(inLv, -8, 8) : 0.f, inRv == inRv ? clampf(inRv, -8, 8) : 0.f};
            float low[2], src[2];
            for (int c = 0; c < 2; c++) { low[c] = keep2[c].low(gKeep, keep[c].low(gKeep, x[c])); src[c] = (x[c] - low[c]) * at_(now.inGain, to.inGain); }

            // ---- the three voices
            const float grit = at_(now.grit, to.grit);
            const float feed[3] = {src[0], .5f * (src[0] + src[1]), src[1]};
            float v[3];
            for (int i = 0; i < 3; i++) {
                float in = feed[i] - hp[i].low(gHpV, feed[i]);
                in = pre[i][1].tick(pre[i][0].tick(in + 1e-20f));
                if (grit > 0) in += (soft(in * (1 + 5 * grit)) / (1 + 3 * grit) - in) * grit;
                if (fb > 0) in = soft(in + fb * fbv[(i + 1) % 3]);
                line[i][size_t(w)] = in;
                const float d = at_(now.d[i], to.d[i]);
                const int di = int(d);
                const float fr = d - di;
                const float* m_ = line[i].data();
                const float xm = m_[(w - di + 1) & mask], x0 = m_[(w - di) & mask], x1 = m_[(w - di - 1) & mask], x2 = m_[(w - di - 2) & mask];
                const float c1 = .5f * (x1 - xm), c2 = xm - 2.5f * x0 + 2 * x1 - .5f * x2, c3 = .5f * (x2 - xm) + 1.5f * (x0 - x1);
                float y = post[i].tick(((c3 * fr + c2) * fr + c1) * fr + x0);
                if (s.bLeak > 0) {
                    if (leakT % crush == 0) leakHold[i] = y;
                    y += (leakHold[i] - y) * s.bLeak;
                }
                fbv[i] = y;
                v[i] = y * at_(now.g[i], to.g[i]);
            }
            w = (w + 1) & mask;
            leakT = (leakT + 1) % 840;

            const float gL = at_(now.g[0], to.g[0]), gC = at_(now.g[1], to.g[1]), gR = at_(now.g[2], to.g[2]);
            float wet[2];
            wet[0] = (v[0] + .7071f * v[1]) / std::sqrt(std::max(.5f, gL * gL + .5f * gC * gC));
            wet[1] = (v[2] + .7071f * v[1]) / std::sqrt(std::max(.5f, gR * gR + .5f * gC * gC));
            if (s.bLeak > 0) {                                        // clock whine, only while there is sound
                whine = wrap(whine + 5300.f / sr);
                const float z = (std::fabs(whine - .5f) - .25f) * .06f * s.bLeak * std::min(1.f, env * 4);
                wet[0] += z; wet[1] += z;
            }
            if (s.bComp > 0) {                                        // the compander no longer undoes itself
                const float c = 1 - s.bComp + s.bComp * std::min(1.8f, std::sqrt(std::max(0.f, envSlow)) * 3.f);
                wet[0] *= c; wet[1] *= c;
            }

            // ---- detune pair, fed by the voices (by the plain input when every voice is off)
            float dv[2] = {0, 0};
            for (int c = 0; c < 2; c++) {
                const float here = std::max(c ? gR : gL, gC);
                ring[c].put(wet[c] * here + src[c] * (1 - here));
                if (detOn) dv[c] = shift[c].tick(ring[c], 1 << 24);
            }

            const float wgv = at_(now.wg, to.wg), dt_ = at_(now.det, to.det);
            float e[2] = {wet[0] * wgv + dv[0] * dt_, wet[1] * wgv + dv[1] * dt_};

            // ---- swirl, on the effect part together with its share of the dry sound
            const float dry0 = src[0] * at_(now.dg[0], to.dg[0]), dry1 = src[1] * at_(now.dg[1], to.dg[1]);
            float sum[2] = {e[0] + dry0, e[1] + dry1};
            const float sam = at_(now.swirl, to.swirl);
            const float c_ = oscR * cw - oscI * sw, sn_ = oscI * cw + oscR * sw;
            oscR = c_; oscI = sn_;
            if (sam > 1e-5f) {
                const float type = at_(now.shiftT, to.shiftT);
                for (int c = 0; c < 2; c++) {
                    float a = apC[c] + (apTo[c] - apC[c]) * f;
                    float y = sum[c] + apz[c] * (.25f + .55f * s.bLock);
                    for (int st = 0; st < 6; st++) { const float o = a * y + ap[c][st]; ap[c][st] = y - a * o; y = o; }
                    apz[c] = soft(y);
                    float hi, hq;
                    hil[c].tick(sum[c], hi, hq);
                    const float moved = hi * oscR + (c ? hq : -hq) * oscI;
                    const float other = y + (moved - y) * type;
                    sum[c] += (other - sum[c]) * sam * .42f;
                }
            }
            // back to "what was added": everything that is not the dry sound
            e[0] = sum[0] - dry0; e[1] = sum[1] - dry1;

            // ---- tone and width, on the added part only
            for (int c = 0; c < 2; c++) {
                const float lpG = at_(now.gLp, to.gLp), hpG = at_(now.gHp, to.gHp);
                const float a = tlp[c + 2].low(lpG, tlp[c].low(lpG, e[c]));
                e[c] += (a - e[c]) * at_(now.tUp, to.tUp);
                const float b = e[c] - thp[c].low(hpG, e[c]);
                e[c] += (b - thp[c + 2].low(hpG, b) - e[c]) * at_(now.tDn, to.tDn);
            }
            const float wd = at_(now.width, to.width), wn = wd > 1 ? std::sqrt(2 / (1 + wd * wd)) : 1.f;        // wider, not louder
            const float mid = .5f * (e[0] + e[1]) * wn, side = .5f * (e[0] - e[1]) * wd * wn;
            e[0] = mid + side; e[1] = mid - side;

            const float fx = at_(now.fx, to.fx), wo = at_(now.wetOn, to.wetOn), lv = at_(now.level, to.level);
            float o[2];
            for (int c = 0; c < 2; c++) {
                const float dryC = (c ? dry1 : dry0) + low[c] * at_(now.inGain, to.inGain) * at_(now.lowDry, to.lowDry);
                lastAdd[c] = e[c];
                e[c] += sink[c]; sink[c] *= .996f;
                float y = dryC + e[c];
                y = ceiling(y * lv, .845f, .055f);
                const float bypass = x[c];
                // off with Tails: the dry sound is back at full and what is in the lines rings out on top
                if (wo >= 1 && fx < 1) y = y * fx + (bypass + e[c] * lv) * (1 - fx);
                else if (fx < 1) y = bypass + (y - bypass) * fx;
                o[c] = fx <= 0 && wo <= 0 ? (c ? inRv : inLv) : y;
            }
            outL[k] = o[0]; outR[k] = o[1];
        }
        apC[0] = apTo[0]; apC[1] = apTo[1];
        const float mag = oscR * oscR + oscI * oscI;
        const float fix = 1.5f - .5f * mag;
        oscR *= fix; oscI *= fix;
        now = to;
        fresh = false;
    }

    float toneS = 0, vel[3]{}, rateS = 1, topS = 10000, topNow = 0, botS = 25, keepS = 100, chorale = 0, swirlS = 0, typeS = 0, cents = 0, phW = 0, bends[7]{};
};

}  // namespace tz
