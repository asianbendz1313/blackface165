#pragma once
// Circuit model of the Fender Bassman AB165 (1964-67 blackface) Normal channel.
// Runs at the oversampled rate (about 4x 44.1/48 kHz). Signal is in volts.
//
// Signal path (values from the AB165 schematic):
//   input -> 68k grid stopper -> V3A 12AX7 (100k plate, 1.5k/25uF cathode)
//   -> tone stack (100k slope, 250pF treble, 0.1uF bass, 0.047uF mid,
//      250kA treble, 250kA bass, 6.8k fixed mid) -> 1MA volume with 120pF bright cap
//   -> V3B 12AX7 (100k plate, 1.5k/25uF) -> 220k mixing resistor
//   -> V2B 12AX7 mixer stage with 470k plate-to-grid (shunt) feedback, shared by both channels
//   -> V4 12AX7 long-tail phase inverter (82k / 100k plate loads)
//   -> 0.1uF / 220k grid networks, 1.5k grid stoppers -> 2x 6L6GC push-pull, fixed bias
//   -> output transformer -> 820 ohm / 100 ohm negative feedback back to the inverter.
#include "Tubes.h"
#include "LinearCircuit.h"
#include <cmath>
#include <algorithm>

namespace bassman {

struct OnePole {           // simple one-pole low/high pass (matched-z)
    double a = 0, z = 0;
    void setLowpass (double fc, double fs) { a = std::exp (-2.0 * M_PI * fc / fs); }
    double lp (double x) { z = x + a * (z - x); return z; }
    double hp (double x) { return x - lp (x); }
    void reset() { z = 0; }
};

class BassmanCore {
public:
    struct Params {
        double volume = 4.0;   // 1..10 as on the panel
        double treble = 6.0;   // 1..10
        double bass   = 4.0;   // 1..10
        bool bright = false;
    };

    void prepare (double oversampledRate) {
        fs = oversampledRate;
        const double T = 1.0 / fs;

        v3a.configure (270.0, 100e3, 1.5e3, 25e-6);
        v3b.configure (270.0, 100e3, 1.5e3, 25e-6);
        v2b.configure (270.0, 100e3, 1.5e3, 25e-6);
        v3a.prepare (fs); v3b.prepare (fs); v2b.prepare (fs);

        // input: 68k grid stopper with ~100pF Miller capacitance at the V3A grid
        inputLP.setLowpass (1.0 / (2.0 * M_PI * 68e3 * 100e-12), fs);

        // ---- tone stack + volume + bright cap: nodes ----
        // 0 P (V3A plate)  1 T (treble pot top)  2 W (treble wiper / volume top)
        // 3 B (treble pot bottom / bass pot)  4 N1  5 N3 (mid)  6 V (volume wiper -> V3B grid)
        stack.clear();
        stack.addCapacitor (0, 1, 250e-12);          // treble cap
        rTrebleTop = stack.addResistor (1, 2, 125e3);
        rTrebleBot = stack.addResistor (2, 3, 125e3);
        stack.addResistor (0, 4, 100e3);             // slope resistor
        stack.addCapacitor (4, 3, 0.1e-6);           // bass cap
        stack.addCapacitor (4, 5, 0.047e-6);         // mid cap
        rBass = stack.addResistor (3, 5, 125e3);     // bass pot (rheostat)
        stack.addResistor (5, decltype (stack)::GND, 6.8e3);  // fixed "middle" resistor
        rVolTop = stack.addResistor (2, 6, 500e3);
        rVolBot = stack.addResistor (6, decltype (stack)::GND, 500e3);
        cBright = stack.addCapacitor (2, 6, 120e-12);
        stack.addCapacitor (6, decltype (stack)::GND, 70e-12);  // V3B Miller capacitance
        stack.setInput (0, v3a.outputResistance());
        stack.setOutput (6);
        stack.prepare (fs);

        // ---- V3B -> 0.1uF coupling cap -> 220k mixing resistor -> V2B mixer grid ----
        // The mixer grid node also sees the other channel's 220k mixing leg (to that
        // channel's plate, ~38k) and the 470k feedback resistor from V2B's own plate.
        {
            const double gIn = 1.0 / (220e3 + v3b.outputResistance());
            const double gOther = 1.0 / (220e3 + 38e3);
            const double gFb = 1.0 / 470e3;
            const double d = gIn + gOther + gFb;
            mixA = gIn / d; mixB = gFb / d;
        }
        mixCoupling.setLowpass (1.0 / (2.0 * M_PI * 0.1e-6 * (v3b.outputResistance() + 220e3 + 258e3)), fs);
        piCoupling.setLowpass (1.0 / (2.0 * M_PI * 0.02e-6 * (v2b.outputResistance() + 1e6)), fs);

        // ---- output transformer bandwidth (in the feedback loop) ----
        otHP.setLowpass (22.0, fs);
        otLP.setLowpass (16000.0, fs);
        sagLP.setLowpass (1.0 / (2.0 * M_PI * 0.035), fs);   // rectifier + filter cap time constant
        dcOut.setLowpass (8.0, fs);

        // ---- bias the 6L6s for ~36 mA idle each (a typical blackface setting) ----
        const double bIdle = bUnloaded - rSag * (2 * idleCurrent * 1.1 + 0.006);
        double lo = -80.0, hi = -10.0;
        for (int i = 0; i < 80; ++i) {
            const double mid = 0.5 * (lo + hi);
            (Koren6L6::plateCurrent (mid, bIdle, bIdle) > idleCurrent ? hi : lo) = mid;
        }
        biasVoltage = 0.5 * (lo + hi);
        tStep = T;
        reset();
        setParams (params, true);
    }

    void reset() {
        mixVg = 0.0; v3a.reset(); v3b.reset(); v2b.reset(); stack.reset(); mixCoupling.reset(); piCoupling.reset();
        inputLP.reset(); otHP.reset(); otLP.reset(); dcOut.reset();
        vcA = vcB = 0; idPrev = 0; fb = 0;
        sagLP.z = 2 * idleCurrent * 1.1 + 0.006;
    }

    void setParams (const Params& p, bool force = false) {
        if (! force && p.volume == params.volume && p.treble == params.treble
            && p.bass == params.bass && p.bright == params.bright) return;
        params = p;
        const double t = audioTaper (knob (p.treble)), b = audioTaper (knob (p.bass)), v = audioTaper (knob (p.volume));
        stack.setResistance (rTrebleTop, (1.0 - t) * 250e3 + 50.0);
        stack.setResistance (rTrebleBot, t * 250e3 + 50.0);
        stack.setResistance (rBass, b * 250e3 + 50.0);
        stack.setResistance (rVolTop, (1.0 - v) * 1e6 + 50.0);
        stack.setResistance (rVolBot, v * 1e6 + 10.0);
        stack.setCapacitance (cBright, p.bright ? 120e-12 : 1e-18);
    }

    // one sample at the oversampled rate; vin in volts at the input jack
    double process (double vin) {
        // --- preamp ---
        double x = inputLP.lp (vin);
        x = v3a.process (x);
        x = stack.process (x);
        x = v3b.process (x);
        x = mixerStage (mixCoupling.hp (x));
        x = piCoupling.hp (x);

        // --- long-tail phase inverter with global negative feedback ---
        const double e = x - fbBeta * fb;
        const double pa = piClip (piGainA * e);
        const double pb = piClip (-piGainB * e);

        // --- grid networks: 0.1uF coupling cap, 220k grid leak to bias, grid conduction ---
        const double ga = gridNode (pa, vcA);
        const double gb = gridNode (pb, vcB);

        // --- push-pull 6L6GC with sagging supply, plate voltage swing via the OT ---
        const double bPlus = bUnloaded - rSag * sagLP.z;
        double ia = 0, ib = 0, id = idPrev;
        for (int it = 0; it < 3; ++it) {
            const double va = bPlus - kHalf * id, vb = bPlus + kHalf * id;
            ia = Koren6L6::plateCurrent (ga, bPlus - 470.0 * 0.12 * ia, va);
            ib = Koren6L6::plateCurrent (gb, bPlus - 470.0 * 0.12 * ib, vb);
            id = 0.5 * (id + (ia - ib));
        }
        id = ia - ib;
        idPrev = id;
        sagLP.lp ((ia + ib) * 1.1 + 0.006);

        // --- output transformer -> 4 ohm secondary ---
        double vsec = 2.0 * kHalf * id / turnsRatio;
        vsec = otLP.lp (otHP.hp (vsec));
        fb = vsec;
        return vsec;
    }

    // diagnostics
    double getBias() const { return biasVoltage; }
    const TriodeStage& stage1() const { return v3a; }

private:
    static double knob (double k) { return std::clamp ((k - 1.0) / 9.0, 0.0, 1.0); }  // panel 1..10 -> rotation
    static double audioTaper (double r) { const double k = 3.98; return (std::exp (k * r) - 1.0) / (std::exp (k) - 1.0); }
    static double piClip (double x) {   // inverter plate swing limits (cutoff vs. saturation)
        return x >= 0 ? 110.0 * std::tanh (x / 110.0) : -85.0 * std::tanh (-x / 85.0);
    }
    // V2B with shunt feedback: solve vg = mixA*vin + mixB*vp(vg). vp falls as vg rises, so
    // f(vg) = vg - mixA*vin - mixB*vp(vg) has slope >= 1 and Newton from last sample's vg converges fast.
    double mixerStage (double vin) {
        double vg = mixVg;
        for (int k = 0; k < 4; ++k) {
            const double vp = v2b.plateAt (vg);
            const double f = vg - mixA * vin - mixB * vp;
            const double slope = 1.0 - mixB * (v2b.plateAt (vg + 1e-3) - vp) / 1e-3;
            vg -= f / std::max (slope, 1.0);
        }
        mixVg = vg;
        return v2b.process (vg);
    }
    double gridNode (double vDrive, double& vc) {
        const double gs = 1.0 / 40e3, gl = 1.0 / 220e3, gon = 1.0 / (1.5e3 + 1.0e3);
        double vg = (gs * (vDrive - vc) + gl * biasVoltage) / (gs + gl);
        if (vg > 0.0) vg = (gs * (vDrive - vc) + gl * biasVoltage) / (gs + gl + gon);
        const double i = gs * (vDrive - vc - vg);
        vc += i * tStep / 0.1e-6;
        return vg;
    }

    TriodeStage v3a, v3b, v2b;
    LinearCircuit<7> stack;
    OnePole inputLP, otHP, otLP, sagLP, dcOut, mixCoupling, piCoupling;
    double mixA = 0.4, mixB = 0.2, mixVg = 0.0;
    int rTrebleTop = 0, rTrebleBot = 0, rBass = 0, rVolTop = 0, rVolBot = 0, cBright = 0;
    Params params;

    double fs = 192000.0, tStep = 1.0 / 192000.0;
    double vcA = 0, vcB = 0, idPrev = 0, fb = 0, biasVoltage = -50.0;

    // power section constants
    static constexpr double bUnloaded = 465.0;        // B+ with no load
    static constexpr double rSag = 230.0;             // GZ34 rectifier + transformer resistance
    static constexpr double idleCurrent = 0.036;      // per 6L6
    static constexpr double kHalf = 2000.0 / 4.0;     // 2k plate-to-plate primary
    static constexpr double turnsRatio = 22.36;       // sqrt(2000 / 4)
    static constexpr double fbBeta = 100.0 / (820.0 + 100.0);
    static constexpr double piGainA = 27.5;           // 82k plate side
    static constexpr double piGainB = 31.0;           // 100k plate side
};

} // namespace bassman
