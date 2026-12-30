// Renders our own drum loop, 808, chord and bass line through some programs into build/demos/ (16-bit stereo WAV),
// and prints the level of each against its input.
#define TRITOPZ_NO_ENTRY
#include "../src/Tritopz.cpp"
#include <cstdint>
#include <cstdio>
static const int kSr = 44100;
static uint32_t rs = 3;
static float nz() { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return float(int32_t(rs)) * 4.6566129e-10f; }
static float tone(float hz, float t) { return float(std::sin(6.283185307179586 * double(hz) * t)); }
static std::vector<float> source(int k, int n)
{
    std::vector<float> v(n, 0.f);
    for (int i = 0; i < n * 3 / 4; i++) {                    // the last quarter is silent: the tail
        const float t = float(i) / kSr, beat = t * 2, b = beat - int(beat), e8 = beat * 2 - int(beat * 2);
        float x = 0;
        if (k == 0) {                                        // drums
            x = .6f * tone(55 + 90 * std::exp(-b * 30), b * .5f) * std::exp(-b * 9) + .12f * nz() * std::exp(-e8 * 14);
            if (int(beat) & 1) x += .3f * nz() * std::exp(-b * 10);
        } else if (k == 1) { const float p = t - int(t); x = .55f * tone(41 + 30 * std::exp(-p * 18), p) * std::exp(-p * 2.2f) * std::min(1.f, p * 300); }
        else if (k == 2) { for (float f : {220.f, 261.63f, 329.63f, 392.f}) x += .07f * (tone(f, t) + .3f * tone(f * 2, t) + .12f * tone(f * 3, t)); x *= std::min(1.f, t * 20); }
        else { static const float n4[8] = {55, 55, 82.41f, 65.41f, 55, 98, 73.42f, 82.41f}; const float f = n4[int(beat) & 7]; x = .3f * (tone(f, t) + .4f * tone(2 * f, t) + .2f * tone(3 * f, t)) * std::min(1.f, b * 100) * std::exp(-b * 3); }
        v[size_t(i)] = x;
    }
    return v;
}
static void wav(const std::string& path, const std::vector<float>& l, const std::vector<float>& r)
{
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return;
    const uint32_t data = uint32_t(l.size() * 4), riff = data + 36, fmt = 16, sr = kSr, bps = kSr * 4;
    const uint16_t one = 1, two = 2, align = 4, bits = 16;
    std::fwrite("RIFF", 1, 4, f); std::fwrite(&riff, 4, 1, f); std::fwrite("WAVEfmt ", 1, 8, f); std::fwrite(&fmt, 4, 1, f); std::fwrite(&one, 2, 1, f); std::fwrite(&two, 2, 1, f);
    std::fwrite(&sr, 4, 1, f); std::fwrite(&bps, 4, 1, f); std::fwrite(&align, 2, 1, f); std::fwrite(&bits, 2, 1, f); std::fwrite("data", 1, 4, f); std::fwrite(&data, 4, 1, f);
    for (size_t i = 0; i < l.size(); i++) for (float x : {l[i], r[i]}) { const int16_t s = int16_t(std::max(-1.f, std::min(1.f, x)) * 32767); std::fwrite(&s, 2, 1, f); }
    std::fclose(f);
}
int main()
{
    const char* names[4] = {"drums", "808", "chord", "bass"};
    Tritopz probe;
    const int progs = probe.numPrograms();
    for (int src = 0; src < 4; src++) {
        const auto in = source(src, kSr * 12);
        double sin2 = 0; for (size_t i = 0; i < in.size() * 3 / 4; i++) sin2 += double(in[i]) * in[i];
        std::printf("%-6s", names[src]);
        float lo = 99, hi = -99, top = 0; std::string loName, hiName;
        for (int k = 0; k < progs; k++) {
            Tritopz p; p.prepare(kSr, 128); p.setProgram(k);
            std::vector<float> l, r;
            for (size_t at = 0; at + 128 <= in.size(); at += 128) {
                float a[128], b[128]; for (int i = 0; i < 128; i++) a[i] = b[i] = in[at + size_t(i)];
                const float* ip[] = {a, b}; float* op[] = {a, b}; mpc::ProcessContext c; c.inputs = ip; c.outputs = op; c.numInputs = c.numOutputs = 2; c.numFrames = 128; c.sampleRate = kSr;
                c.transport.valid = c.transport.tempoValid = true; c.transport.bpm = 120;
                p.process(c); l.insert(l.end(), a, a + 128); r.insert(r.end(), b, b + 128);
            }
            double s2 = 0; float pk = 0; for (size_t i = 0; i < in.size() * 3 / 4 && i < l.size(); i++) { s2 += .5 * (double(l[i]) * l[i] + double(r[i]) * r[i]); pk = std::max(pk, std::max(std::fabs(l[i]), std::fabs(r[i]))); }
            const float db = float(10 * std::log10(s2 / sin2 + 1e-12));
            const std::string nm = p.programName(k);
            if (nm != "") { if (db < lo) { lo = db; loName = nm; } if (db > hi) { hi = db; hiName = nm; } }
            top = std::max(top, pk);
            wav("build/demos/" + std::string(names[src]) + "_" + std::to_string(k) + ".wav", l, r);
        }
        std::printf(" programs %+.1f dB (%s) .. %+.1f dB (%s) of the input, highest peak %.2f\n", lo, loName.c_str(), hi, hiName.c_str(), top);
        wav("build/demos/" + std::string(names[src]) + "_dry.wav", in, in);
    }
    return 0;
}
