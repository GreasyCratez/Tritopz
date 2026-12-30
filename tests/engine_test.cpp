// The engine and the plugin, measured. Every line that says "ok"/"FAIL" is a limit; the numbers go into docs/DESIGN.md.
#define TRITOPZ_NO_ENTRY
#include "../src/Tritopz.cpp"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <functional>
using namespace tz;
static int fails = 0;
static void check(bool ok, const char* what) { std::printf("  %s  %s\n", ok ? "ok  " : "FAIL", what); if (!ok) ++fails; }
static const float kSr = 44100;
static uint32_t rs = 7;
static float noise() { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return float(int32_t(rs)) * 4.6566129e-10f; }
using Src = std::function<float(int)>;
static Src sine(float hz, float a = .3f) { return [=](int i) { return a * float(std::sin(6.283185307179586 * double(hz) * i / double(kSr))); }; }
static Src hiss(float a = .2f) { return [=](int) { return a * noise(); }; }
static Src quiet() { return [](int) { return 0.f; }; }
struct Rig {
    Engine e; Settings s; std::vector<float> l, r; int t = 0;
    Rig() { e.prepare(kSr); s.detMix = 0; }
    void run(float sec, const Src& src, bool keepIt = true, int block = 128) {
        std::vector<float> a(block), b(block);
        for (int left = int(sec * kSr); left > 0; left -= block) {
            const int n = std::min(block, left);
            for (int i = 0; i < n; i++) a[i] = b[i] = src(t++);
            e.process(s, a.data(), b.data(), a.data(), b.data(), n);
            if (keepIt) { l.insert(l.end(), a.begin(), a.begin() + n); r.insert(r.end(), b.begin(), b.begin() + n); }
        }
    }
    void clear() { l.clear(); r.clear(); }
    void voices(float a, float b, float c) { s.depth[0] = a; s.depth[1] = b; s.depth[2] = c; }
};
static float rms(const std::vector<float>& v, size_t from = 0) { double s = 0; for (size_t i = from; i < v.size(); i++) s += double(v[i]) * v[i]; return float(std::sqrt(s / double(v.size() - from + 1e-9))); }
static float peak(const std::vector<float>& v) { float p = 0; for (float x : v) p = std::max(p, std::fabs(x)); return p; }
static float db(float x) { return 20 * std::log10(x + 1e-9f); }
// lone steps: the second difference against the median of its neighbourhood (handbook, "Click tests that can see clicks")
static int steps(const std::vector<float>& v) {
    std::vector<float> d(v.size(), 0.f);
    for (size_t i = 1; i + 1 < v.size(); i++) d[i] = std::fabs(v[i + 1] - 2 * v[i] + v[i - 1]);
    int k = 0;
    for (size_t i = 220; i + 220 < d.size(); i++) {
        if (d[i] <= .0006f) continue;
        std::vector<float> m(d.begin() + i - 220, d.begin() + i + 220);
        std::nth_element(m.begin(), m.begin() + 220, m.end());
        if (d[i] / (m[220] + 1e-6f) > 6) { if (getenv("DBG") && k < 4) std::printf("      at %zu: d2 %.5f ratio %.1f\n", i, d[i], d[i] / (m[220] + 1e-6f)); k++; i += 220; }
    }
    return k;
}
static float freq(const std::vector<float>& v, size_t a, size_t b) {
    double first = -1, last = -1; int n = 0;
    for (size_t i = a + 1; i < b; i++) if (v[i - 1] <= 0 && v[i] > 0) { const double x = i - 1 + v[i - 1] / (v[i - 1] - v[i]); if (first < 0) first = x; else n++; last = x; }
    return n > 0 ? float(n * double(kSr) / (last - first)) : 0;
}
static void fft(std::vector<double>& re, std::vector<double>& im) {
    const size_t n = re.size();
    for (size_t i = 1, j = 0; i < n; i++) { size_t bit = n >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; if (i < j) { std::swap(re[i], re[j]); std::swap(im[i], im[j]); } }
    for (size_t len = 2; len <= n; len <<= 1) {
        const double a = -6.283185307179586 / double(len);
        for (size_t i = 0; i < n; i += len) for (size_t k = 0; k < len / 2; k++) {
            const double c = std::cos(a * double(k)), s = std::sin(a * double(k)), ur = re[i + k], ui = im[i + k];
            const double vr = re[i + k + len / 2] * c - im[i + k + len / 2] * s, vi = re[i + k + len / 2] * s + im[i + k + len / 2] * c;
            re[i + k] = ur + vr; im[i + k] = ui + vi; re[i + k + len / 2] = ur - vr; im[i + k + len / 2] = ui - vi;
        }
    }
}
// long-term power spectrum, Hann frames of 8192
static std::vector<double> power(const std::vector<float>& v, size_t from = 4096) {
    const size_t N = 8192; std::vector<double> p(N / 2, 0); int k = 0;
    for (size_t at = from; at + N <= v.size(); at += N / 2, k++) {
        std::vector<double> re(N), im(N, 0);
        for (size_t i = 0; i < N; i++) re[i] = v[at + i] * (.5 - .5 * std::cos(6.283185307179586 * double(i) / N));
        fft(re, im);
        for (size_t i = 0; i < N / 2; i++) p[i] += re[i] * re[i] + im[i] * im[i];
    }
    for (double& x : p) x /= std::max(1, k);
    return p;
}
// deepest third-octave hole of b against a, 60 Hz .. 8 kHz
static float hole(const std::vector<float>& a, const std::vector<float>& b, float* at = nullptr) {
    const auto A = power(a), B = power(b);
    float worst = 100;
    for (float f = 60; f < 8000; f *= 1.26f) {
        double x = 0, y = 0;
        for (size_t i = size_t(f / 1.122f * 8192 / kSr); i <= size_t(f * 1.122f * 8192 / kSr) + 1; i++) { x += A[i]; y += B[i]; }
        const float d = float(10 * std::log10(y / (x + 1e-20) + 1e-20));
        if (d < worst) { worst = d; if (at) *at = f; }
    }
    return worst;
}
static std::vector<float> monoOf(const Rig& g) { std::vector<float> m(g.l.size()); for (size_t i = 0; i < m.size(); i++) m[i] = .5f * (g.l[i] + g.r[i]); return m; }

int main()
{
    char m[400];
    std::printf("three clocks\n");
    {   // each voice's delay over one cycle: where is its longest moment?
        Rig g; g.s.rate = .5f; g.s.mix = 50; g.voices(1, 1, 1); g.s.delayMs = 10;
        g.run(1, quiet(), false);
        float best[3] = {0, 0, 0}, lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {0, 0, 0}, when[3]{}, prev[3]{}, slope = 0;
        for (int k = 0; k < int(2 * kSr / 16); k++) {
            g.run(16 / kSr, quiet(), false, 16);
            for (int i = 0; i < 3; i++) {
                const float d = g.e.look.delayMs[i];
                lo[i] = std::min(lo[i], d); hi[i] = std::max(hi[i], d);
                if (d > best[i]) { best[i] = d; when[i] = g.e.look.phase; }
                if (k) slope = std::max(slope, std::fabs(d - prev[i]) / (16 * 1000 / kSr));
                prev[i] = d;
            }
        }
        auto diff = [&](int a, int b) { float d = (when[a] - when[b]) * 360; while (d < -180) d += 360; while (d > 180) d -= 360; return d; };
        std::snprintf(m, sizeof m, "phases: L-C %+.1f, R-C %+.1f degrees (want +120 / -120 in clock position: L lags C by 120)", -diff(0, 1), -diff(2, 1));
        check(std::fabs(std::fabs(diff(0, 1)) - 120) < 3 && std::fabs(std::fabs(diff(2, 1)) - 120) < 3 && diff(0, 1) * diff(2, 1) < 0, m);
        std::snprintf(m, sizeof m, "full depth at 0.5 Hz, 10 ms: delay %.2f..%.2f ms, pitch up to %.1f cents", lo[1], hi[1], 1200 * std::log2(1 + slope));
        check(hi[1] - lo[1] > 8 && 1200 * std::log2(1 + slope) < 80, m);
    }
    for (float rate : {.1f, 2.f, 20.f}) {
        Rig g; g.s.rate = rate; g.voices(0, 1, 0); g.s.delayMs = 10; g.run(.5f, quiet(), false);
        float lo = 1e9f, hi = 0, slope = 0, prev = g.e.look.delayMs[1];
        for (int k = 0; k < int(std::max(1.f, 1.2f / rate) * kSr / 16); k++) {
            g.run(16 / kSr, quiet(), false, 16); const float d = g.e.look.delayMs[1];
            lo = std::min(lo, d); hi = std::max(hi, d); slope = std::max(slope, std::fabs(d - prev) / (16 * 1000 / kSr)); prev = d;
        }
        std::printf("        rate %5.1f Hz full depth: +-%.2f ms, %.1f cents\n", rate, (hi - lo) / 2, 1200 * std::log2(1 + slope));
    }
    {   // the sound really is delayed by what the panel says
        for (float ms : {.39f, 7.f, 200.f}) {
            Rig g; g.s.mix = 100; g.voices(0, .001f * 6, 0); g.s.delayMs = ms; g.s.rate = .1f; g.run(1, quiet(), false);
            const int start = g.t; g.run(.5f, [&](int i) { return i == start ? .9f : 0.f; });
            size_t at = 0; for (size_t i = 0; i < g.l.size(); i++) if (std::fabs(g.l[i]) > std::fabs(g.l[at])) at = i;
            const float got = at * 1000 / kSr;
            std::snprintf(m, sizeof m, "delay %.2f ms: an impulse arrives after %.2f ms (filters add a little)", ms, got);
            check(got > ms - .1f && got < ms + .2f + ms * .001f, m);
        }
    }
    std::printf("detune\n");
    {
        for (float c : {5.f, 16.f, 40.f}) {
            Rig g; g.voices(0, 0, 0); g.s.killDry = true; g.s.detMix = 1; g.s.detune = c; g.s.offset = 0;
            g.run(1, sine(1000), false); g.run(4, sine(1000));
            const float l = 1200 * std::log2(freq(g.l, 0, g.l.size()) / 1000), r = 1200 * std::log2(freq(g.r, 0, g.r.size()) / 1000);
            std::snprintf(m, sizeof m, "detune %.0f: left %+.2f cents, right %+.2f", c, l, r);
            check(std::fabs(l + c) < 1 && std::fabs(r - c) < 1, m);
        }
        Rig g; g.voices(0, 0, 0); g.s.killDry = true; g.s.detMix = 1; g.s.detune = 16; g.s.offset = 3;
        g.run(1, sine(1000), false); g.run(4, sine(1000));
        const float l = 1200 * std::log2(freq(g.l, 0, g.l.size()) / 1000), r = 1200 * std::log2(freq(g.r, 0, g.r.size()) / 1000);
        std::snprintf(m, sizeof m, "offset +3: left %+.2f, right %+.2f cents", l, r); check(std::fabs(l + 16) < 1 && std::fabs(r - 19) < 1, m);
    }
    std::printf("levels\n");
    {
        float lv[5]; int k = 0;
        const float sets[5][3] = {{.6f, .6f, .6f}, {.6f, 0, .6f}, {.6f, .6f, 0}, {0, .6f, 0}, {0, 0, 0}};
        for (auto& v : sets) {
            Rig g; g.s.mix = 100; g.voices(v[0], v[1], v[2]); g.run(1, hiss(), false); g.run(6, hiss()); Rig d; d.voices(0, 0, 0); d.run(6, hiss());
            lv[k] = db(std::sqrt((rms(g.l) * rms(g.l) + rms(g.r) * rms(g.r)) / 2) / rms(d.l));
            std::printf("        wet only, depths %.1f %.1f %.1f: %+.2f dB (L %+.2f, R %+.2f)\n", v[0], v[1], v[2], lv[k], db(rms(g.l) / rms(d.l)), db(rms(g.r) / rms(d.l))); k++;
        }
        float lo = 99, hi = -99; for (int i = 0; i < 4; i++) { lo = std::min(lo, lv[i]); hi = std::max(hi, lv[i]); }
        std::snprintf(m, sizeof m, "voices off are made up: spread %.2f dB", hi - lo); check(hi - lo < 2, m);
        std::snprintf(m, sizeof m, "every voice off leaves the dry sound at %+.2f dB", lv[4]); check(std::fabs(lv[4]) < .1f, m);
        float worst = -99, low = 99;
        for (int mix : {10, 25, 50, 75, 90, 100, 120, 150, 175}) for (int lf : {0, 1}) {
            Rig g, d; g.s.mix = float(mix); d.voices(0, 0, 0);
            Src src = lf ? sine(110) : hiss(); g.run(1, src, false); g.t = 0; rs = 11; g.run(6, src); d.t = 0; rs = 11; d.run(6, src);
            const float v = db(std::sqrt((rms(g.l) * rms(g.l) + rms(g.r) * rms(g.r)) / 2) / rms(d.l));
            worst = std::max(worst, v); if (!lf) low = std::min(low, v);
        }
        std::snprintf(m, sizeof m, "any Mix, noise or a 110 Hz note: at most %+.2f dB over the input, noise never under %+.2f", worst, low);
        check(worst < 1.5f && low > -5.f, m);                // white noise loses its top above the 10 kHz bucket band
    }
    {   // loud playing, then quiet: the chorus follows, nothing pumps (the lines hold no compander)
        Rig g, d; d.voices(0, 0, 0); float out[2], in[2];
        for (int k = 0; k < 2; k++) { const float lv = k ? .03f : .3f; g.run(2, sine(330, lv), false); g.clear(); g.run(3, sine(330, lv)); out[k] = db(rms(g.l)); d.clear(); d.run(3, sine(330, lv)); in[k] = db(rms(d.l)); }
        std::snprintf(m, sizeof m, "20 dB quieter playing comes out %.2f dB quieter", out[0] - out[1]); check(std::fabs((out[0] - out[1]) - (in[0] - in[1])) < 1.5f, m);
    }
    std::printf("envelopes\n");
    {
        auto run = [](float mixEnv, float rateEnv, float level, float& amt, float& rate) {
            Rig g; g.s.mixEnv = mixEnv; g.s.rateEnv = rateEnv; g.s.rate = 5; g.run(1, sine(220, level), false); amt = g.e.look.amount; rate = g.e.look.rate; };
        float a0, a1, r0, r1;
        run(1, 0, .5f, a1, r1); run(1, 0, .004f, a0, r0); std::snprintf(m, sizeof m, "Mix Env +100: quiet %.2f, loud %.2f", a0, a1); check(a0 < .1f && a1 > .9f, m);
        run(-1, 0, .5f, a1, r1); run(-1, 0, .004f, a0, r0); std::snprintf(m, sizeof m, "Mix Env -100: quiet %.2f, loud %.2f", a0, a1); check(a0 > .9f && a1 < .15f, m);
        run(0, 1, .5f, a1, r1); run(0, 1, .004f, a0, r0); std::snprintf(m, sizeof m, "Rate Env +100 at 5 Hz: quiet %.2f Hz, loud %.2f Hz", r0, r1); check(r0 < .2f && r1 > 4.5f, m);
        run(0, -1, .5f, a1, r1); run(0, -1, .004f, a0, r0); std::snprintf(m, sizeof m, "Rate Env -100 at 5 Hz: quiet %.2f Hz, loud %.2f Hz", r0, r1); check(r0 > 4.5f && r1 < 1.2f, m);
        Rig g; g.s.retrig = true; for (int k = 0; k < 4; k++) { g.run(.4f, sine(220), false); g.run(.6f, quiet(), false); }
        std::snprintf(m, sizeof m, "Retrigger: 4 notes restarted the clocks %d times", g.e.look.resets); check(g.e.look.resets == 4, m);
    }
    std::printf("mono sum (deepest third-octave hole on noise, 60 Hz .. 8 kHz, against the input)\n");
    {
        struct C { const char* n; float mix, det, detMix, width, delay; bool sw, shift; };
        const C cases[] = {{"init chorus 50", 50, 9, .4f, 1, 7, false, false}, {"vibrato", 100, 0, 0, 1, 7, false, false}, {"chorale 60", 140, 9, .3f, 1, 14, false, false},
                           {"detune only", 0, 20, .8f, 1, 7, false, false}, {"wide 200", 60, 9, .4f, 2, 9, false, false}, {"swirl phase", 60, 9, .3f, 1, 7, true, false}, {"swirl shift", 60, 9, .3f, 1, 7, true, true}};
        float holes[2] = {0, 0};
        for (const C& c : cases) {
            Rig g, d; d.voices(0, 0, 0); g.s.mix = c.mix; g.s.detune = c.det; g.s.detMix = c.detMix; g.s.width = c.width; g.s.delayMs = c.delay; g.s.swirl = c.sw; g.s.shiftSwirl = c.shift; g.s.rate = .7f;
            rs = 21; g.run(10, hiss()); rs = 21; d.run(10, hiss());
            float at = 0; const float h = hole(d.l, monoOf(g), &at);
            // the shortest moment: how far the level falls in any tenth of a second
            float low = 99; const auto mn = monoOf(g);
            for (size_t i = 8192; i + 4410 < mn.size(); i += 4410) { std::vector<float> x(mn.begin() + i, mn.begin() + i + 4410), y(d.l.begin() + i, d.l.begin() + i + 4410); low = std::min(low, db(rms(x) / rms(y))); }
            std::printf("        %-15s deepest %+.1f dB at %.0f Hz; quietest tenth of a second %+.1f dB\n", c.n, h, at, low);
            if (c.sw) holes[c.shift ? 1 : 0] = low; else { std::snprintf(m, sizeof m, "%s: mono hole %.1f dB", c.n, h); check(h > -6, m); }
            if (c.sw && !c.shift) { std::snprintf(m, sizeof m, "%s (default type): mono hole %.1f dB", c.n, h); check(h > -6, m); }
        }
        std::snprintf(m, sizeof m, "Swirl default chosen: quietest tenth in mono, phase %.1f dB, shift %.1f dB", holes[0], holes[1]); check(holes[0] > holes[1], m);
    }
    std::printf("swirl\n");
    {
        Rig g; g.voices(0, 0, 0); g.s.detMix = 1; g.s.detune = 2; g.s.killDry = true; g.s.swirl = true; g.s.shiftSwirl = true; g.s.rate = 20;
        g.run(1, sine(1000), false); g.run(2, sine(1000));
        Rig h; h.voices(0, 0, 0); h.s.detMix = 1; h.s.detune = 2; h.s.killDry = true; h.run(1, sine(1000), false); h.run(2, sine(1000));
        const auto a = power(g.l), b = power(h.l);
        auto band = [&](const std::vector<double>& p, float f) { const int i = int(f * 8192 / kSr + .5f); double s = 0; for (int k = -1; k <= 1; k++) s += p[size_t(i + k)]; return s; };
        const float side = float(10 * std::log10(std::max(band(a, 1020), band(a, 980)) / (std::max(band(b, 1020), band(b, 980)) + 1e-9)));
        std::snprintf(m, sizeof m, "shift type at 20 Hz adds a tone 20 Hz away (%+.0f dB over the plain sound there)", side); check(side > 6, m);
    }
    std::printf("folding: tones above the bucket line's band, at full vibrato and +-40 cents (everything that comes out, dB under the input)\n");
    for (float hz : {18000.f, 19500.f, 21000.f}) {
        float worst = -200;
        for (float rate : {.5f, 3.f, 20.f}) {
            Rig g; g.s.mix = 100; g.voices(1, 1, 1); g.s.rate = rate; g.s.detMix = 1; g.s.detune = 40; g.s.voicing = Synth;
            g.run(.5f, sine(hz), false); g.run(2, sine(hz));
            std::vector<float> l(g.l.begin() + 8192, g.l.end());
            worst = std::max(worst, db(rms(l) / (.3f / std::sqrt(2.f))));
        }
        std::snprintf(m, sizeof m, "%.0f Hz: %.1f dB", hz, worst); check(worst < -50, m);
    }
    std::printf("no clicks (lone steps on a 220 Hz sine)\n");
    {
        auto sweep = [&](const char* name, std::function<void(Settings&, int)> move, std::function<void(Settings&)> setup) {
            Rig g; setup(g.s); g.run(.5f, sine(220), false);
            for (int k = 0; k < 40; k++) { move(g.s, k); g.run(.06f, sine(220)); }
            const int n = steps(g.l) + steps(g.r); std::snprintf(m, sizeof m, "%s: %d", name, n); check(n == 0, m); };
        auto none = [](Settings&) {};
        sweep("Swirl on and off (phase)", [](Settings& s, int k) { s.swirl = (k / 3) & 1; }, none);
        sweep("Swirl on and off (shift)", [](Settings& s, int k) { s.swirl = (k / 3) & 1; }, [](Settings& s) { s.shiftSwirl = true; });
        sweep("Swirl type while on", [](Settings& s, int k) { s.shiftSwirl = (k / 4) & 1; }, [](Settings& s) { s.swirl = true; });
        sweep("Mix slowly across noon", [](Settings& s, int k) { s.mix = 80.f + k; }, [](Settings& s) { s.detune = 9; s.detMix = .4f; });
        sweep("Mix jumping across noon", [](Settings& s, int k) { s.mix = (k / 3) & 1 ? 130.f : 70.f; }, none);
        sweep("voices on and off", [](Settings& s, int k) { s.depth[0] = (k & 2) ? .6f : 0; s.depth[1] = (k & 4) ? .6f : 0; s.depth[2] = (k & 8) ? .6f : 0; }, none);
        sweep("On / off", [](Settings& s, int k) { s.on = (k / 3) & 1; }, none);
        sweep("On / off with Tails", [](Settings& s, int k) { s.on = (k / 3) & 1; }, [](Settings& s) { s.tails = true; });
        sweep("Delay turned", [](Settings& s, int k) { s.delayMs = .39f * std::pow(200 / .39f, k / 39.f); }, none);
        sweep("Rate, Detune, Tone, Width, Level turned", [](Settings& s, int k) { s.rate = .1f + k * .4f; s.detune = float(k); s.tone = (k - 20) / 20.f; s.width = k / 20.f; s.level = .5f + k / 80.f; s.detMix = k / 40.f; }, none);
        sweep("Low Keep, Grit, Kill Dry, Voicing", [](Settings& s, int k) { s.lowKeep = k > 20 ? 200.f : 0; s.grit = k / 80.f; s.killDry = (k / 9) & 1; }, none);
    }
    std::printf("safety\n");
    {
        Rig g; g.s.on = false; rs = 5; std::vector<float> in(4096); for (float& x : in) x = noise();
        g.run(.02f, quiet(), false); g.clear(); const int t0 = g.t; g.run(4096 / kSr, [&](int i) { return in[size_t(i - t0) % 4096]; });
        check(g.l == in && g.r == in, "off: the output is the input, bit for bit");
        Rig a, b; b.s.bStuck = b.s.bCollapse = 0; a.run(3, sine(330)); b.run(3, sine(330)); check(a.l == b.l, "Bend off: the same, bit for bit");
        Rig x; x.s.bStuck = x.s.bCollapse = x.s.bLeak = x.s.bSlip = x.s.bLock = x.s.bComp = x.s.bFeed = 1; x.s.mix = 130; x.s.swirl = true; x.s.detMix = 1; x.s.detune = 40; x.s.grit = 1; x.s.level = 4;
        x.run(30, hiss(.9f)); std::snprintf(m, sizeof m, "every bend full, loud noise 30 s: peak %.2f", peak(x.l)); check(peak(x.l) < 1.21f && peak(x.l) > 0, m);
        x.s.level = 1; x.clear(); x.run(8, quiet()); std::vector<float> end(x.l.end() - 44100, x.l.end()); std::snprintf(m, sizeof m, "then silence: %.0f dB after 7 s", db(peak(end))); check(peak(end) < 1e-4f, m);
        Rig y; y.run(1, [](int i) { return i % 1000 == 0 ? NAN : i % 1001 == 0 ? INFINITY : .2f; }); y.clear(); y.run(1, sine(220));
        bool fine = true; for (float v : y.l) fine = fine && std::isfinite(v); check(fine && rms(y.l) > .05f, "NaN and infinity at the input do no lasting harm");
        Rig p, q; p.s.rate = q.s.rate = 1; rs = 9; p.run(2, hiss(), true, 512); rs = 9; q.run(2, hiss(), true, 33);
        float d = 0; for (size_t i = 22050; i < std::min(p.l.size(), q.l.size()); i++) d = std::max(d, std::fabs(p.l[i] - q.l[i]));
        std::snprintf(m, sizeof m, "block 512 against 33: largest difference %.3f", d); check(d < .12f, m);
        for (float r : {48000.f, 96000.f}) { Engine e; e.prepare(r); Settings s; s.delayMs = 200; std::vector<float> l(512, .3f), rr(512, .3f); for (int k = 0; k < 200; k++) e.process(s, l.data(), rr.data(), l.data(), rr.data(), 512); }
        check(true, "48 and 96 kHz run");
    }
    std::printf("plugin\n");
    {
        Tritopz p; p.prepare(kSr, 128);
        std::snprintf(m, sizeof m, "%d programs, %d parameters", p.numPrograms(), p.numParams()); check(p.numPrograms() >= 24 && p.numParams() == kCount, m);
        check(std::fabs(freeRate(0) - .1f) < 1e-4f && std::fabs(freeRate(100) - 20) < 1e-3f, "Rate runs from 0.1 to 20 Hz");
        std::vector<float> l(128), r(128); p.set(pSync, 1); p.set(pRate, 50.f);
        const float* in[] = {l.data(), r.data()}; float* out[] = {l.data(), r.data()};
        mpc::ProcessContext c; c.inputs = in; c.outputs = out; c.numInputs = c.numOutputs = 2; c.numFrames = 128; c.sampleRate = kSr; c.transport.valid = c.transport.tempoValid = true; c.transport.bpm = 90;
        p.process(c);
        std::snprintf(m, sizeof m, "Sync 1/4 at 90 BPM: %.3f Hz", p.engine.look.rate); check(std::fabs(p.engine.look.rate - 1.5f) < .001f, m);
    }
    {
        Tritopz p; p.prepare(kSr, 128); p.internalResume(); std::vector<float> l, r; int t = 0;
        auto run = [&](float sec) { const Src src = sine(220); for (int k = 0; k < int(sec * kSr / 128); k++) { float a[128], b[128]; for (int i = 0; i < 128; i++) a[i] = b[i] = src(t++);
            float* io[] = {a, b}; p.internalProcess(io, io, 128); l.insert(l.end(), a, a + 128); r.insert(r.end(), b, b + 128); } };
        run(.5f);
        // a step = a second difference far beyond the tone's own (0.3 sine at 220 Hz: 0.0003)
        float worst = 0; int after = 0; std::string who;
        auto d2 = [&](size_t from) { float w = 0; for (size_t i = from; i + 1 < l.size(); i++) w = std::max(w, std::max(std::fabs(l[i + 1] - 2 * l[i] + l[i - 1]), std::fabs(r[i + 1] - 2 * r[i] + r[i - 1]))); return w; };
        for (int k = 0; k < p.numPrograms() + 4; k++) {
            const int prog = k < p.numPrograms() ? k : 3;
            const bool bent = std::string(p.programName(prog)).rfind("Bent", 0) == 0;
            const size_t a = l.size(); p.setProgram(prog); run(.4f);
            if (!bent && d2(a) > worst) { worst = d2(a); who = p.programName(prog); }
            const size_t b = l.size(); run(.4f);
            if (!bent) { std::vector<float> x(l.begin() + b, l.end()), y(r.begin() + b, r.end()); after += steps(x) + steps(y); }
        }
        std::snprintf(m, sizeof m, "every preset in turn (bent ones aside), one again and again: largest corner %.4f (%s), %d lone steps once settled", worst, who.c_str(), after);
        check(worst < .012f && after == 0, m);
    }
    {
        double best = 1e9;
        for (int rep = 0; rep < 5; rep++) {
            Rig g; g.s.mix = 140; g.s.detMix = 1; g.s.detune = 20; g.s.swirl = true; g.s.shiftSwirl = true; g.s.grit = .5f; g.s.lowKeep = 100; g.s.tone = .3f;
            std::vector<float> a(128), b(128); rs = 3; for (float& x : a) x = .3f * noise(); b = a;
            std::vector<float> ol(128), orr(128);
            const auto t0 = std::chrono::steady_clock::now();
            for (int k = 0; k < 3445; k++) g.e.process(g.s, a.data(), b.data(), ol.data(), orr.data(), 128);
            best = std::min(best, std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() / (3445 * 128 / double(kSr)));
        }
        std::snprintf(m, sizeof m, "CPU, everything on: %.2f %% of one core (best of 5)", best * 100); check(best < .02, m);
    }
    std::printf("%d failures\n", fails);
    return fails ? 1 : 0;
}
