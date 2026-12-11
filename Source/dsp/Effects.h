#pragma once
// Pedals (1176-style compressor, clean boost, JFET preamp), tempo delay and plate reverb. Plain C++ (no JUCE).
#include <vector>
#include <cmath>
#include <algorithm>
#include <array>

namespace bassman {

// ---------------------------------------------------------------------------
// 1176-style FET compressor pedal. Like the 1176LN: fixed threshold, so Input
// sets how hard you hit it; Attack ~800us (1) .. ~20us (7) and Release ~1.1 s (1)
// .. ~50 ms (7), faster clockwise; ratios 4/8/12/20 with a soft knee; "All" mode
// (all buttons in) = very high ratio, wide knee, release overshoot and extra grit.
// Program-dependent release, mild output-transformer saturation, optional
// parallel (dry+wet) mix. Runs at the oversampled rate on guitar-level volts.
class FetCompressor {
public:
    void prepare (double sampleRate) { fs = sampleRate; reset(); set (4, 5, 4, 4, 0, false); }
    void reset() { env = 0.0; grDb = 0.0; slowGr = 0.0; }
    // input/output 0..10, attack/release 1..7, ratioIdx 0..4 (4,8,12,20,All)
    void set (double input, double output, double attack, double release, int ratioIdx, bool parallelMix) {
        inGain = std::pow (10.0, ((input - 4.0) * 5.0) / 20.0);        // -20 .. +30 dB
        outGain = std::pow (10.0, ((output - 5.0) * 4.0) / 20.0);      // -20 .. +20 dB
        const double a = std::clamp ((attack - 1.0) / 6.0, 0.0, 1.0), r = std::clamp ((release - 1.0) / 6.0, 0.0, 1.0);
        const double tA = 800e-6 * std::pow (20e-6 / 800e-6, a);
        const double tR = 1.1 * std::pow (0.05 / 1.1, r);
        atk = std::exp (-1.0 / (tA * fs));
        rel = std::exp (-1.0 / (tR * fs));
        relSlow = std::exp (-1.0 / (tR * 4.0 * fs));
        static const double ratios[] = { 4.0, 8.0, 12.0, 20.0, 60.0 };
        ratioIdx = std::clamp (ratioIdx, 0, 4);
        ratio = ratios[ratioIdx];
        allButtons = ratioIdx == 4;
        knee = allButtons ? 14.0 : 6.0;
        parallel = parallelMix;
    }
    double gainReductionDb() const { return grDb; }

    double process (double x) {
        const double dry = x;
        double v = x * inGain;
        // peak detector in dB (FET follows the waveform quickly)
        const double lvl = std::abs (v);
        env = lvl > env ? lvl + atk * (env - lvl) : lvl + rel * (env - lvl);
        const double over = 20.0 * std::log10 (env + 1e-9) - thresholdDb;
        double target = 0.0;   // gain reduction in dB (positive)
        const double slope = 1.0 - 1.0 / ratio;
        if (over > knee * 0.5) target = over * slope;
        else if (over > -knee * 0.5) target = slope * (over + knee * 0.5) * (over + knee * 0.5) / (2.0 * knee);
        if (allButtons) target *= 1.15;                       // all-buttons overshoot
        // program-dependent release: sustained compression recovers more slowly
        slowGr = target > slowGr ? target : target + relSlow * (slowGr - target);
        grDb = std::max (target, 0.6 * slowGr);
        v *= std::pow (10.0, -grDb / 20.0);
        // output transformer / FET colour; more grit with all buttons in
        const double drive = allButtons ? 1.8 : 1.0;
        v = std::tanh (v * 0.35 * drive) / (0.35 * drive);
        v *= outGain;
        return parallel ? 0.5 * (dry + v) : v;
    }
private:
    double fs = 192000, inGain = 1, outGain = 1, atk = 0, rel = 0, relSlow = 0;
    double ratio = 4, knee = 6, env = 0, grDb = 0, slowGr = 0;
    static constexpr double thresholdDb = -16.0;   // ~0.16 V at the jack after Input gain
    int ratioIdx = 0;
    bool allButtons = false, parallel = false;
};

// ---------------------------------------------------------------------------
// Clean boost modeled on the classic single-NPN common-emitter boost
// (EHX LPB-1 style, 2N5088, 9 V): 0.1uF input cap into the bias divider, inverting
// gain stage up to ~+20 dB, collector swing limited by the 9 V rail (asymmetric),
// 0.1uF output cap into the level pot. Runs at the oversampled rate.
class CleanBoost {
public:
    void prepare (double fs) {
        inHP = std::exp (-2.0 * M_PI * 40.0 / fs);   // 0.1uF into ~39k bias network
        outHP = std::exp (-2.0 * M_PI * 16.0 / fs);  // 0.1uF into 100k level pot
        reset();
    }
    void reset() { z1 = z2 = 0.0; }
    void setLevel (double knob0to10) { gain = std::pow (10.0, knob0to10 / 10.0); }   // 0 .. +20 dB
    double process (double x) {
        z1 = x + inHP * (z1 - x);
        double v = x - z1;
        v = -gain * v;
        v = v >= 0 ? 4.2 * std::tanh (v / 4.2) : -3.6 * std::tanh (-v / 3.6);
        z2 = v + outHP * (z2 - v);
        return v - z2;
    }
private:
    double gain = 1.0, inHP = 0, outHP = 0, z1 = 0, z2 = 0;
};

// ---------------------------------------------------------------------------
// J201 JFET common-source stage, 9 V supply: drain resistor Rd (set like the
// build doc's bias trimmers to hit a target drain voltage), unbypassed 1k source
// resistor. Shichman-Hodges model incl. the triode region, so the stage clips
// asymmetrically: softly into cutoff (drain toward 9 V), harder into the triode
// region near the source. Gate conduction clamps positive gate swing.
class JfetStage {
public:
    void configure (double targetDrain, double rs = 1.0e3) {
        Rs = rs;
        double lo = 1e3, hi = 200e3;                      // find Rd for the target drain voltage
        for (int i = 0; i < 60; ++i) {
            const double mid = 0.5 * (lo + hi);
            Rd = mid; const double vd = vdd - solve (0.0) * Rd;
            (vd > targetDrain ? lo : hi) = mid;
        }
        Rd = 0.5 * (lo + hi);
        id0 = solve (0.0);
        vd0 = vdd - id0 * Rd;
        for (int i = 0; i < N; ++i) table[(size_t) i] = solve (vMin + (vMax - vMin) * i / (N - 1));
    }
    // vg: AC gate voltage. Returns AC drain voltage (inverting).
    double process (double vg) {
        if (vg > 0.0) vg = 0.45 * std::log1p (vg / 0.45);   // gate-source diode conduction
        const double x = (std::clamp (vg, vMin, vMax) - vMin) / (vMax - vMin) * (N - 1);
        const int i = std::min ((int) x, N - 2);
        const double id = table[(size_t) i] + (x - i) * (table[(size_t) i + 1] - table[(size_t) i]);
        return (vdd - id * Rd) - vd0;
    }
    double drainResistor() const { return Rd; }
    double quiescentDrain() const { return vd0; }

private:
    static constexpr double vdd = 9.0, idss = 0.6e-3, vp = -0.8;   // typical J201
    static constexpr double vMin = -6.0, vMax = 3.0;
    static constexpr int N = 4096;
    double Rd = 15e3, Rs = 1e3, id0 = 0, vd0 = 4.5;
    std::array<double, N> table {};

    static double ids (double vgs, double vds) {
        const double vov = vgs - vp;
        if (vov <= 0.0 || vds <= 0.0) return 0.0;
        if (vds < vov) return idss * (2.0 * vov * vds - vds * vds) / (vp * vp);
        return idss * (vov * vov) / (vp * vp);
    }
    double solve (double vg) const {                       // Id with source degeneration + drain load
        double lo = 0.0, hi = vdd / (Rd + Rs);
        for (int k = 0; k < 50; ++k) {
            const double mid = 0.5 * (lo + hi);
            (ids (vg - mid * Rs, vdd - mid * (Rd + Rs)) > mid ? lo : hi) = mid;
        }
        return 0.5 * (lo + hi);
    }
};

// ---------------------------------------------------------------------------
// Three-J201 preamp pedal modeled on the Benson Preamp (via the documented
// "Son of Ben" parts list): Q1 -> 22n -> A1M Drive -> Q2 -> dual-gang B1M Bass
// (two 22n high-pass sections) -> Q3 -> A250K Treble (470p low-pass) ->
// 47k + A100K Volume. Bias: Q1 drain ~5.2 V, Q2/Q3 4.0 V on 9 V.
// Runs at the oversampled rate. Signal in volts.
class JfetPreamp {
public:
    void prepare (double sampleRate) {
        fs = sampleRate;
        q1.configure (5.2); q2.configure (4.0); q3.configure (4.0);
        inHP.setHighpass (1.0 / (2.0 * M_PI * 100e-9 * 1e6), fs);                     // 100n into 1M
        driveHP.setHighpass (1.0 / (2.0 * M_PI * 22e-9 * (q1.drainResistor() + 1e6)), fs); // 22n into Drive pot
        outHP.setHighpass (5.0, fs);
        setControls (5, 5, 5, 5);
        reset();
    }
    void reset() { for (auto* f : { &inHP, &driveHP, &bass1, &bass2, &treble, &outHP }) f->z = 0.0; }

    void setControls (double drive, double bass, double trebleKnob, double volume) {   // all 0..10
        driveGain = audioTaper (drive / 10.0) * 0.996 + 0.004;
        // dual-gang linear Bass pot: each gang is a 22n high-pass, ~480 Hz (thin, mid-focused) down to ~21 Hz (full)
        const double b = bass / 10.0;
        const double rb = 15e3 + b * b * (1e6 * 470e3 / (1e6 + 470e3));
        const double fb = 1.0 / (2.0 * M_PI * 22e-9 * rb);
        bass1.setHighpass (fb, fs); bass2.setHighpass (fb, fs);
        // Treble: A250K in series with Q3's drain resistance into 470p, ~1.3 kHz .. ~18 kHz
        const double tr = 1.0 - trebleKnob / 10.0;
        const double rt = q3.drainResistor() + tr * tr * 250e3;
        treble.setLowpass (1.0 / (2.0 * M_PI * 470e-12 * rt), fs);
        // 47k into the A100K Volume pot
        volGain = audioTaper (volume / 10.0) * 100e3 / (47e3 + 100e3);
    }

    double process (double x) {
        x = inHP.hp (x);
        x = q1.process (x);
        x = driveHP.hp (x) * driveGain;
        x = q2.process (x);
        x = bass2.hp (bass1.hp (x));
        x = q3.process (x);
        x = treble.lp (x);
        return outHP.hp (x * volGain);
    }

private:
    struct Pole {
        double a = 0, z = 0;
        void setLowpass (double fc, double fs) { a = std::exp (-2.0 * M_PI * std::min (fc, 0.45 * fs) / fs); }
        void setHighpass (double fc, double fs) { setLowpass (fc, fs); }
        double lp (double x) { z = x + a * (z - x); return z; }
        double hp (double x) { return x - lp (x); }
    };
    static double audioTaper (double r) { r = std::clamp (r, 0.0, 1.0); const double k = 3.98; return (std::exp (k * r) - 1.0) / (std::exp (k) - 1.0); }

    double fs = 192000, driveGain = 0.1, volGain = 0.1;
    JfetStage q1, q2, q3;
    Pole inHP, driveHP, bass1, bass2, treble, outHP;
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
