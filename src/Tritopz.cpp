// Tritopz - three choruses 120 degrees apart, a detuner and a swirl. The sound is made in tz_engine.h; this file is the
// front panel: parameters, programs and the clock.
//
// in -> three delayed voices (L, C, R) -> detune pair -> Mix -> Swirl -> Tone -> Level
//
// MIT, (c) 2026 GreasyCratez.
#include "mpc_plugin.h"
#include "gc_preset_report.h"
#include "tz_engine.h"

#include <cstdio>
#include <initializer_list>
#include <utility>

namespace {
// Order and ids are permanent once released.
enum P { pLevel, pMix, pRate, pDetune, pLeft, pCenter, pRight, pOn, pSwirl, pSync, pDelay, pTone, pOffset, pDetMix, pMixEnv, pRateEnv,
         pSwType, pVoicing, pLowKeep, pGrit, pWidth, pRetrig, pKillDry, pTails,
         bStuck, bCollapse, bLeak, bSlip, bLock, bComp, bFeed, bBend, kCount };
constexpr int kDivs = 11;
const float kBeats[kDivs] = {16, 8, 4, 2, 1.5f, 1, .75f, 2.f / 3, .5f, .25f, .125f};      // quarter notes per LFO cycle
const char* const kDiv[kDivs] = {"4 Bars", "2 Bars", "1 Bar", "1/2", "1/4.", "1/4", "1/8.", "1/4T", "1/8", "1/16", "1/32"};
inline float freeRate(float pos) { return .1f * std::pow(200.f, tz::clampf(pos * .01f, 0, 1)); }
inline int divOf(float pos) { return std::min(kDivs - 1, std::max(0, int(pos * .01f * kDivs))); }
}

class Tritopz : public mpc::Plugin
{
    static mpc::PluginInfo infoForHost()
    {
        mpc::PluginInfo i;
        i.name = "Tritopz"; i.vendor = "GreasyCratez";
        i.uniqueId = MPC_FOURCC('T', 't', 'p', 'z');
        i.version = 1000; i.isInstrument = false;
        i.numInputs = i.numOutputs = 2; i.tailSamples = 44100;
        return i;
    }

public:
    tz::Engine engine;                     // public: the tests look at what it did
    float bpm = 120;

    Tritopz() : mpc::Plugin(infoForHost())
    {
        addParam(mpc::floatParam("level", "Level", -24, 12, 0, "", 1));             // harmless when the host nudges it
        addParam(mpc::intParam("mix", "Mix", 0, 200, 50, ""));                       // chorus .. vibrato (100) .. chorale
        addParam(mpc::floatParam("rate", "Rate", 0, 100, 34, "", 1));                // Hz, or a note value
        addParam(mpc::floatParam("detune", "Detune", 0, 40, 9, "", 1));              // cents, down left, up right
        addParam(mpc::intParam("left", "Left", 0, 100, 60, ""));                     // voice depths, 0 = off
        addParam(mpc::intParam("center", "Center", 0, 100, 55, ""));
        addParam(mpc::intParam("right", "Right", 0, 100, 60, ""));
        addParam(mpc::boolParam("on", "On", true));
        addParam(mpc::boolParam("swirl", "Swirl", false));
        addParam(mpc::choiceParam("sync", "Sync", {"Free", "Sync"}, 0));
        addParam(mpc::logParam("delay", "Delay", .39f, 200, 7, "", 2));
        addParam(mpc::intParam("tone", "Tone", -100, 100, 0, ""));                   // + cuts highs, - cuts lows
        addParam(mpc::floatParam("offset", "Offset", -4, 4, 0, "", 1));              // right voice's detune, cents
        addParam(mpc::intParam("det_mix", "Det Mix", 0, 100, 40, ""));
        addParam(mpc::intParam("mix_env", "Mix Env", -100, 100, 0, ""));
        addParam(mpc::intParam("rate_env", "Rate Env", -100, 100, 0, ""));
        addParam(mpc::choiceParam("swirl_type", "Swirl Type", {"Phase", "Shift"}, 0));
        addParam(mpc::choiceParam("voicing", "Voicing", {"General", "Synth", "Guitar", "Bass"}, 0));
        addParam(mpc::intParam("low_keep", "Low Keep", 0, 100, 0, ""));              // lows left alone, 120 to 360 Hz
        addParam(mpc::intParam("grit", "Grit", 0, 100, 0, ""));
        addParam(mpc::intParam("width", "Width", 0, 200, 100, ""));
        addParam(mpc::boolParam("retrig", "Retrigger", false));
        addParam(mpc::boolParam("kill_dry", "Kill Dry", false));
        addParam(mpc::boolParam("tails", "Tails", false));
        addParam(mpc::intParam("b_stuck", "Stuck Clk", 0, 100, 0, ""));
        addParam(mpc::intParam("b_collapse", "Collapse", 0, 100, 0, ""));
        addParam(mpc::intParam("b_leak", "Leak", 0, 100, 0, ""));
        addParam(mpc::intParam("b_slip", "Slip", 0, 100, 0, ""));
        addParam(mpc::intParam("b_lock", "Lock", 0, 100, 0, ""));
        addParam(mpc::intParam("b_comp", "Compander", 0, 100, 0, ""));
        addParam(mpc::intParam("b_feed", "Feed", 0, 100, 0, ""));
        addParam(mpc::boolParam("b_bend", "Bend", false));
        programs();
    }

    void prepare(double rate, int) override { engine.prepare(float(rate > 0 ? rate : 44100)); }
    // reset() is deliberately not overridden: the framework calls it after every preset pick, and emptying the lines there
    // would click. prepare() starts from empty.

    static float lowKeepHz(float v) { return 120.f * std::pow(3.f, v * .01f); }

    bool formatValue(int i, float v, std::string& out) override
    {
        char s[32];
        const int n = int(std::floor(v + .5f));
        switch (i)
        {
        case pLevel: std::snprintf(s, sizeof s, v > .04f ? "+%.1f dB" : v < -.04f ? "%.1f dB" : "0.0 dB", double(v)); break;
        case pMix:
            if (n == 100) std::snprintf(s, sizeof s, "Vibrato");
            else if (n < 100) std::snprintf(s, sizeof s, "Chorus %d", n);
            else std::snprintf(s, sizeof s, "Chorale %d", 200 - n);
            break;
        case pRate:
            if (getInt(pSync)) std::snprintf(s, sizeof s, "%s", kDiv[divOf(v)]);
            else std::snprintf(s, sizeof s, freeRate(v) < 10 ? "%.2f Hz" : "%.1f Hz", double(freeRate(v)));
            break;
        case pDetune: std::snprintf(s, sizeof s, "%.1f ct", double(v)); break;
        case pLeft: case pCenter: case pRight:
            if (n == 0) std::snprintf(s, sizeof s, "Off"); else std::snprintf(s, sizeof s, "%d", n);
            break;
        case pDelay: std::snprintf(s, sizeof s, v < 10 ? "%.2f ms" : "%.0f ms", double(v)); break;
        case pTone:
            if (n == 0) std::snprintf(s, sizeof s, "Flat"); else std::snprintf(s, sizeof s, n > 0 ? "Hi Cut %d" : "Lo Cut %d", std::abs(n));
            break;
        case pOffset: std::snprintf(s, sizeof s, "%+.1f ct", double(v)); break;
        case pMixEnv: case pRateEnv: if (n == 0) std::snprintf(s, sizeof s, "Off"); else std::snprintf(s, sizeof s, "%+d", n); break;
        case pLowKeep: std::snprintf(s, sizeof s, "%d Hz", int(lowKeepHz(v) + .5f)); break;
        case pOn: case pSwirl: case pSync: case pSwType: case pVoicing: case pRetrig: case pKillDry: case pTails: case bBend:
            return false;
        default: std::snprintf(s, sizeof s, "%d %%", n);
        }
        out = s;
        return true;
    }

    void process(mpc::ProcessContext& ctx) override
    {
        const int n = ctx.numFrames;
        if (n <= 0 || ctx.numOutputs < 1 || !ctx.outputs) return;
        float t[kCount];
        for (int i = 0; i < kCount; i++) t[i] = get(i);
        auto choice = [&](int i) { return int(t[i] + .5f); };

        const bool tempo = ctx.transport.valid && ctx.transport.tempoValid && ctx.transport.bpm >= 20 && ctx.transport.bpm <= 400;
        bpm = tempo ? float(ctx.transport.bpm) : 120.f;

        tz::Settings s;
        s.level = std::pow(10.f, t[pLevel] * .05f);
        s.mix = t[pMix];
        if (choice(pSync) == 1)
        {
            const float beats = kBeats[divOf(t[pRate])];
            s.rate = tz::clampf(bpm / 60.f / beats, .1f, 20.f);
            if (tempo && ctx.transport.playing && ctx.transport.ppqValid && ctx.transport.ppqPos >= 0) s.gridPhase = ctx.transport.ppqPos / beats;
        }
        else s.rate = freeRate(t[pRate]);
        s.detune = t[pDetune]; s.offset = t[pOffset]; s.detMix = t[pDetMix] * .01f;
        for (int k = 0; k < 3; k++) s.depth[k] = t[pLeft + k] * .01f;
        s.on = t[pOn] > .5f; s.swirl = t[pSwirl] > .5f; s.shiftSwirl = choice(pSwType) == 1;
        s.delayMs = t[pDelay]; s.tone = t[pTone] * .01f; s.mixEnv = t[pMixEnv] * .01f; s.rateEnv = t[pRateEnv] * .01f;
        s.voicing = choice(pVoicing); s.lowKeep = lowKeepHz(t[pLowKeep]); s.grit = t[pGrit] * .01f; s.width = t[pWidth] * .01f;
        s.retrig = t[pRetrig] > .5f; s.killDry = t[pKillDry] > .5f; s.tails = t[pTails] > .5f;
        if (t[bBend] > .5f)
        {
            s.bStuck = t[bStuck] * .01f; s.bCollapse = t[bCollapse] * .01f; s.bLeak = t[bLeak] * .01f; s.bSlip = t[bSlip] * .01f;
            s.bLock = t[bLock] * .01f; s.bComp = t[bComp] * .01f; s.bFeed = t[bFeed] * .01f;
        }

        // In-place buffers are fine: every frame is read before it is written.
        const float* in[2] = {nullptr, nullptr};
        for (int c = 0; c < 2; c++) if (ctx.inputs && ctx.numInputs > 0) in[c] = ctx.inputs[std::min(c, ctx.numInputs - 1)];
        float zero[64], spare[64];
        const double grid = s.gridPhase;
        for (int at = 0; at < n;)
        {
            const int m = std::min(n - at, 64);
            if (!in[0] || !in[1]) std::fill(zero, zero + m, 0.f);
            if (grid >= 0) s.gridPhase = grid + at / ctx.sampleRate * s.rate;
            engine.process(s, in[0] ? in[0] + at : zero, in[1] ? in[1] + at : zero, ctx.outputs[0] + at,
                           ctx.numOutputs > 1 && ctx.outputs[1] ? ctx.outputs[1] + at : spare, m);
            at += m;
        }
    }

private:
    using Set = std::initializer_list<std::pair<int, float>>;
    void prog(const char* name, Set set)
    {
        std::vector<float> v = {0, 50, 34, 9, 60, 55, 60, 1, 0, 0, 7, 0, 0, 40, 0, 0,  0, 0, 0, 0, 100, 0, 0, 0,  0, 0, 0, 0, 0, 0, 0, 0};
        for (auto& p : set) v[(size_t)p.first] = p.second;
        addProgram(name, v);
    }
    static float hz(float f) { return 100.f * std::log(f / .1f) / std::log(200.f); }       // Rate knob position
    static float dv(int i) { return 100.f * (float(i) + .5f) / kDivs; }
    void programs()
    {
        using namespace tz;
        prog("Init", {});
        // chorus
        prog("Fern Valley", {{pMix, 55}, {pRate, hz(.45f)}, {pDelay, 9}, {pLeft, 70}, {pCenter, 50}, {pRight, 70}, {pDetMix, 30}, {pDetune, 7}});
        prog("Studio Three", {{pMix, 45}, {pRate, hz(.8f)}, {pDelay, 5}, {pDetune, 0}, {pLeft, 55}, {pCenter, 55}, {pRight, 55}});
        prog("Slow Herd", {{pMix, 65}, {pRate, hz(.18f)}, {pDelay, 14}, {pLeft, 85}, {pCenter, 80}, {pRight, 85}, {pDetune, 12}, {pWidth, 140}});
        prog("Soft Keys", {{pMix, 40}, {pRate, hz(1.1f)}, {pDelay, 6}, {pLeft, 40}, {pCenter, 30}, {pRight, 40}, {pTone, 25}, {pVoicing, Synth}});
        prog("Clean Strum", {{pVoicing, Guitar}, {pMix, 50}, {pRate, hz(.7f)}, {pDelay, 8}, {pDetune, 6}, {pDetMix, 30}});
        prog("Low End Safe", {{pVoicing, Bass}, {pLowKeep, 55}, {pMix, 50}, {pRate, hz(.5f)}, {pDelay, 10}, {pDetune, 8}});
        prog("Just Left", {{pLeft, 80}, {pCenter, 0}, {pRight, 0}, {pMix, 70}, {pDetune, 0}, {pDelay, 12}});
        // vibrato
        prog("Pure Wobble", {{pMix, 100}, {pRate, hz(4.5f)}, {pLeft, 35}, {pCenter, 0}, {pRight, 35}, {pDetune, 0}, {pDelay, 5}});
        prog("Warped Record", {{pMix, 100}, {pRate, hz(.9f)}, {pLeft, 45}, {pCenter, 55}, {pRight, 45}, {pDetune, 0}, {pTone, 35}, {pGrit, 25}, {pLevel, -1}});
        prog("Seasick Three", {{pMix, 100}, {pRate, hz(2.2f)}, {pLeft, 60}, {pCenter, 60}, {pRight, 60}, {pDetune, 0}, {pWidth, 160}});
        // chorale
        prog("Big Chorale", {{pMix, 140}, {pRate, hz(.6f)}, {pDelay, 14}, {pLeft, 65}, {pCenter, 60}, {pRight, 65}, {pDetMix, 30}});
        prog("Ensemble Strings", {{pMix, 115}, {pRate, hz(.5f)}, {pDelay, 12}, {pLeft, 80}, {pCenter, 80}, {pRight, 80}, {pDetune, 0}, {pWidth, 130}, {pVoicing, Synth}});
        prog("Gentle Choir", {{pMix, 165}, {pRate, hz(.35f)}, {pDelay, 20}, {pLeft, 45}, {pCenter, 40}, {pRight, 45}, {pTone, 20}});
        // flange and slap
        prog("Jet Under Glass", {{pDelay, 1.2f}, {pRate, hz(.2f)}, {pMix, 40}, {pLeft, 80}, {pCenter, 0}, {pRight, 80}, {pDetune, 0}, {pVoicing, Synth}});
        prog("Slap Doubler", {{pDelay, 75}, {pRate, hz(.6f)}, {pMix, 42}, {pLeft, 30}, {pCenter, 0}, {pRight, 30}, {pDetune, 11}, {pDetMix, 45}});
        prog("Far Canyon", {{pDelay, 180}, {pRate, hz(.25f)}, {pMix, 35}, {pLeft, 50}, {pCenter, 40}, {pRight, 50}, {pTone, 45}, {pTails, 1}});
        // detune
        prog("Twin Cents", {{pMix, 0}, {pDetune, 14}, {pDetMix, 80}, {pDelay, 7}});
        prog("Fat Detune", {{pMix, 35}, {pDetune, 24}, {pDetMix, 75}, {pRate, hz(.3f)}, {pOffset, 2.5f}, {pWidth, 150}});
        // swirl
        prog("Swirl Pool", {{pSwirl, 1}, {pMix, 60}, {pRate, hz(.35f)}, {pDetMix, 30}});
        prog("Throbbing Shift", {{pSwirl, 1}, {pSwType, 1}, {pMix, 55}, {pRate, hz(1.6f)}, {pDetune, 0}});
        // that follow the playing and the tempo
        prog("Bloom On Hits", {{pMixEnv, 90}, {pMix, 75}, {pRate, hz(1.4f)}, {pLeft, 75}, {pRight, 75}});
        prog("Duck And Widen", {{pMixEnv, -75}, {pMix, 70}, {pDetune, 16}, {pDetMix, 60}, {pDelay, 11}});
        prog("Winds Up", {{pRateEnv, 85}, {pRate, hz(7)}, {pMix, 80}, {pLeft, 50}, {pCenter, 40}, {pRight, 50}});
        prog("Bar Tide", {{pSync, 1}, {pRate, dv(2)}, {pMix, 62}, {pDelay, 10}, {pLeft, 90}, {pCenter, 70}, {pRight, 90}});
        prog("Eighth Ripple", {{pSync, 1}, {pRate, dv(8)}, {pMix, 100}, {pLeft, 40}, {pCenter, 30}, {pRight, 40}, {pDetune, 0}, {pRetrig, 1}});
        prog("Wide Trio", {{pMix, 70}, {pRate, hz(.7f)}, {pDelay, 16}, {pLeft, 45}, {pCenter, 0}, {pRight, 45}, {pWidth, 170}});
        // bent
        prog("Bent: Stuck Horn", {{bBend, 1}, {bStuck, 85}, {bComp, 30}, {pMix, 60}, {pDelay, 9}});
        prog("Bent: One Skull", {{bBend, 1}, {bCollapse, 100}, {bFeed, 70}, {pDelay, 4}, {pRate, hz(.3f)}, {pMix, 60}});
        prog("Bent: Leaky Buckets", {{bBend, 1}, {bLeak, 80}, {bSlip, 45}, {pDetune, 12}, {pDetMix, 55}, {pDelay, 16}});
        prog("Bent: Tar Pit", {{bBend, 1}, {bLock, 80}, {bComp, 60}, {pMix, 130}, {pRate, hz(.5f)}});
    }
};
#ifndef TRITOPZ_NO_ENTRY
GC_PLUGIN_ENTRY(Tritopz)
#endif
