#pragma once
// Front-of-amp clean boost, tempo delay and plate reverb. Plain C++ (no JUCE).
#include <vector>
#include <cmath>
#include <algorithm>

namespace bassman {

// ---------------------------------------------------------------------------
// Clean boost modeled on the classic single-NPN common-emitter boost
// (2N5088-style, 9 V): 0.1uF input cap into the bias divider, inverting gain
// stage of up to ~+20 dB, collector swing limited by the 9 V rail (asymmetric),
// 0.1uF output cap into the level pot. Runs at the oversampled rate.
class CleanBoost {
public:
    void prepare (double fs) {
        inHP = std::exp (-2.0 * M_PI * 40.0 / fs);   // 0.1uF into ~39k bias network
        outHP = std::exp (-2.0 * M_PI * 16.0 / fs);  // 0.1uF into 100k level pot
        reset();
    }
    void reset() { z1 = z2 = 0.0; }
    void setLevel (double knob0to10) { gain = std::pow (10.0, (knob0to10 / 10.0) * 20.0 / 20.0); }
    double process (double x) {
        z1 = x + inHP * (z1 - x);
        double v = x - z1;                          // input coupling high-pass
        v = -gain * v;                              // inverting common-emitter stage
        // collector headroom: ~+4.2 V up to the rail, ~-3.6 V down toward saturation
        v = v >= 0 ? 4.2 * std::tanh (v / 4.2) : -3.6 * std::tanh (-v / 3.6);
        z2 = v + outHP * (z2 - v);
        return v - z2;
    }
private:
    double gain = 1.0, inHP = 0, outHP = 0, z1 = 0, z2 = 0;
};

// ---------------------------------------------------------------------------
// Tempo delay: fractional read with smoothed time (glides like a tape/BBD delay
// when the time changes), filtered and gently saturated feedback.
class TempoDelay {
public:
    void prepare (double sampleRate) {
        fs = sampleRate;
        buf.assign ((size_t) (fs * 2.6) + 8, 0.0f);
        w = 0; curDelay = targetDelay = fs * 0.375;
        smooth = std::exp (-1.0 / (0.08 * fs));
        lpZ = hpZ = 0.0;
        hpA = std::exp (-2.0 * M_PI * 90.0 / fs);
        setTone (6.0);
    }
    void setTimeSeconds (double s) { targetDelay = std::clamp (s, 0.02, 2.5) * fs; }
    void setFeedback (double f) { fb = std::clamp (f, 0.0, 0.95); }
    void setTone (double knob0to10) {           // feedback low-pass 1.2 kHz .. 12 kHz
        const double fc = 1200.0 * std::pow (10.0, knob0to10 / 10.0);
        lpA = std::exp (-2.0 * M_PI * fc / fs);
    }
    // returns the wet signal only
    float process (float x) {
        curDelay = targetDelay + smooth * (curDelay - targetDelay);
        const size_t n = buf.size();
        double rp = (double) w - curDelay;
        while (rp < 0) rp += (double) n;
        const size_t i0 = (size_t) rp % n, i1 = (i0 + 1) % n;
        const double f = rp - std::floor (rp);
        const double y = buf[i0] + f * (buf[i1] - buf[i0]);
        double loop = y;
        lpZ = loop + lpA * (lpZ - loop); loop = lpZ;
        hpZ = loop + hpA * (hpZ - loop); loop = loop - hpZ;
        loop = std::tanh (loop * 1.2) / 1.2;
        buf[w] = (float) (x + fb * loop);
        w = (w + 1) % n;
        return (float) y;
    }
    void clear() { std::fill (buf.begin(), buf.end(), 0.0f); lpZ = hpZ = 0; }
private:
    std::vector<float> buf;
    size_t w = 0;
    double fs = 48000, curDelay = 0, targetDelay = 0, smooth = 0, fb = 0.35;
    double lpA = 0, lpZ = 0, hpA = 0, hpZ = 0;
};

// ---------------------------------------------------------------------------
// Plate reverb: Dattorro's plate topology ("Effect Design Part 1", 1997),
// delay lengths scaled from the 29761 Hz reference. Mono in, stereo out.
class PlateReverb {
public:
    void prepare (double sampleRate) {
        fs = sampleRate;
        const double k = fs / 29761.0;
        auto len = [k] (double n) { return (size_t) std::max (1.0, std::round (n * k)); };
        pre.init ((size_t) (fs * 0.25) + 4);
        const double inLens[4] = { 142, 107, 379, 277 };
        for (int i = 0; i < 4; ++i) inAp[i].init (len (inLens[i]));
        exc = 16.0 * k;
        apL1.init (len (672) + (size_t) exc + 4); apR1.init (len (908) + (size_t) exc + 4);
        apL1Len = 672 * k; apR1Len = 908 * k;
        dL1.init (len (4453)); apL2.init (len (1800)); dL2.init (len (3720));
        dR1.init (len (4217)); apR2.init (len (2656)); dR2.init (len (3163));
        auto t = [&] (double n) { return (size_t) std::round (n * k); };
        tL = { t (266), t (2974), t (1913), t (1996), t (1990), t (187), t (1066) };
        tR = { t (353), t (3627), t (1228), t (2673), t (2111), t (335), t (121) };
        lfoInc = 2.0 * M_PI * 0.9 / fs;
        setPreDelayMs (20); setDecay (5); setTone (6);
        clear();
    }
    void setPreDelayMs (double ms) { preLen = std::clamp (ms * 0.001 * fs, 1.0, (double) pre.size() - 2); }
    void setDecay (double knob0to10) { decay = 0.2 + 0.68 * (knob0to10 / 10.0); }
    void setTone (double knob0to10) { damping = 0.65 * std::pow (1.0 - knob0to10 / 10.0, 1.5) + 0.01; }
    void clear() {
        for (auto* d : { &pre, &dL1, &dL2, &dR1, &dR2 }) d->clear();
        for (auto& a : inAp) a.clear();
        for (auto* a : { &apL1, &apR1, &apL2, &apR2 }) a->clear();
        bwZ = dampL = dampR = 0; fbL = fbR = 0; lfo = 0;
    }

    void process (float in, float& outL, float& outR) {
        // input: pre-delay, bandwidth filter, four input diffusers
        pre.push (in);
        double x = pre.tapFrac (preLen);
        bwZ += 0.7 * (x - bwZ);  x = bwZ;        // input bandwidth low-pass
        x = inAp[0].process (x, 0.75); x = inAp[1].process (x, 0.75);
        x = inAp[2].process (x, 0.625); x = inAp[3].process (x, 0.625);

        lfo += lfoInc; if (lfo > 2 * M_PI) lfo -= 2 * M_PI;
        const double m = exc * std::sin (lfo), m2 = exc * std::cos (lfo);

        // left half of the tank
        double l = x + fbR;
        l = apL1.processMod (l, -0.7, apL1Len + m);
        dL1.push (l); l = dL1.tap (dL1.size() - 1);
        dampL += (1.0 - damping) * (l - dampL); l = dampL * decay;
        l = apL2.process (l, 0.5);
        dL2.push (l); l = dL2.tap (dL2.size() - 1);
        const double newFbL = l * decay;

        // right half
        double r = x + fbL;
        r = apR1.processMod (r, -0.7, apR1Len + m2);
        dR1.push (r); r = dR1.tap (dR1.size() - 1);
        dampR += (1.0 - damping) * (r - dampR); r = dampR * decay;
        r = apR2.process (r, 0.5);
        dR2.push (r); r = dR2.tap (dR2.size() - 1);
        fbR = r * decay;
        fbL = newFbL;

        outL = (float) (0.6 * (dR1.tap (tL[0]) + dR1.tap (tL[1]) - apR2.tap (tL[2]) + dR2.tap (tL[3])
                                - dL1.tap (tL[4]) - apL2.tap (tL[5]) - dL2.tap (tL[6])));
        outR = (float) (0.6 * (dL1.tap (tR[0]) + dL1.tap (tR[1]) - apL2.tap (tR[2]) + dL2.tap (tR[3])
                                - dR1.tap (tR[4]) - apR2.tap (tR[5]) - dR2.tap (tR[6])));
    }

private:
    struct Delay {
        std::vector<double> b; size_t w = 0;
        void init (size_t n) { b.assign (n, 0.0); w = 0; }
        void clear() { std::fill (b.begin(), b.end(), 0.0); }
        size_t size() const { return b.size(); }
        void push (double x) { w = (w + 1) % b.size(); b[w] = x; }
        double tap (size_t d) const { d = std::min (d, b.size() - 1); return b[(w + b.size() - d) % b.size()]; }
        double tapFrac (double d) const {
            const size_t i = (size_t) d; const double f = d - (double) i;
            return tap (i) + f * (tap (i + 1) - tap (i));
        }
    };
    struct Allpass {
        Delay d;
        void init (size_t n) { d.init (n + 1); }
        void clear() { d.clear(); }
        double tap (size_t n) const { return d.tap (n); }
        double process (double x, double g) {          // fixed length = buffer length - 1
            const double y = d.tap (d.size() - 1);
            const double v = x + g * y;
            d.push (v);
            return y - g * v;
        }
        double processMod (double x, double g, double len) {
            const double y = d.tapFrac (len - 1.0);
            const double v = x + g * y;
            d.push (v);
            return y - g * v;
        }
    };

    double fs = 48000;
    Delay pre, dL1, dL2, dR1, dR2;
    Allpass inAp[4], apL1, apR1, apL2, apR2;
    double apL1Len = 0, apR1Len = 0, exc = 16, preLen = 1;
    std::vector<size_t> tL, tR;
    double bwZ = 0, dampL = 0, dampR = 0, fbL = 0, fbR = 0, lfo = 0, lfoInc = 0;
    double decay = 0.6, damping = 0.2;
};

} // namespace bassman
