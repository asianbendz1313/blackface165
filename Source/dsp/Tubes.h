#pragma once
// Koren tube models + precomputed triode gain-stage transfer curves.
// All quantities in volts / amps / ohms / seconds.
#include <cmath>
#include <vector>
#include <algorithm>

namespace bassman {

struct Koren12AX7 {
    static constexpr double mu = 100.0, ex = 1.4, kg1 = 1060.0, kp = 600.0, kvb = 300.0;
    static double plateCurrent (double vgk, double vpk) {
        if (vpk <= 0.0) return 0.0;
        const double e1 = (vpk / kp) * std::log1p (std::exp (kp * (1.0 / mu + vgk / std::sqrt (kvb + vpk * vpk))));
        return e1 > 0.0 ? 2.0 * std::pow (e1, ex) / kg1 : 0.0;
    }
};

struct Koren6L6 {
    static constexpr double mu = 8.7, ex = 1.35, kg1 = 1460.0, kp = 48.0, kvb = 12.0;
    static double plateCurrent (double vg1, double vg2, double vp) {
        if (vp <= 0.0 || vg2 <= 0.0) return 0.0;
        const double a = kp * (1.0 / mu + vg1 / vg2);
        const double sp = a > 30.0 ? a : std::log1p (std::exp (a));   // softplus, overflow-safe
        const double e1 = (vg2 / kp) * sp;
        return e1 > 0.0 ? 2.0 * std::pow (e1, ex) / kg1 * std::atan (vp / kvb) : 0.0;
    }
};

// A common-cathode 12AX7 stage: plate resistor Ra to supply B, cathode resistor Rk
// bypassed by Ck (the cathode voltage moves slowly, so the stage's bias shifts under
// heavy drive, like the real thing). The plate output is given as an AC Thevenin
// source (open-circuit plate swing) with output resistance rOut = Ra || rp.
class TriodeStage {
public:
    void configure (double supply, double plateR, double cathodeR, double cathodeC) {
        B = supply; Ra = plateR; Rk = cathodeR; Ck = cathodeC;
        // DC operating point: Vk = Ip*Rk, Vp = B - Ip*Ra, Vg = 0.
        double ip = 0.5e-3;
        for (int i = 0; i < 200; ++i) {           // damped fixed-point
            const double vkq = ip * Rk, vpq = B - ip * Ra;
            const double n = Koren12AX7::plateCurrent (-vkq, vpq - vkq);
            ip = 0.8 * ip + 0.2 * n;
        }
        ip0 = ip; vk0 = ip * Rk; vp0 = B - ip * Ra;
        // small-signal plate resistance
        const double d = 0.01;
        const double i1 = Koren12AX7::plateCurrent (-vk0, vp0 - vk0 + d);
        const double i2 = Koren12AX7::plateCurrent (-vk0, vp0 - vk0 - d);
        rp = (2.0 * d) / std::max (1e-12, i1 - i2);
        rOut = Ra * rp / (Ra + rp);
        buildTable();
    }

    void prepare (double sampleRate) { T = 1.0 / sampleRate; reset(); }
    void reset() { vk = vk0; }

    // vg: grid voltage (AC, relative to ground). Returns AC open-circuit plate voltage.
    double process (double vg) {
        double u = vg - vk;
        if (u > 0.0) u = gridC * std::log1p (u / gridC);   // grid conduction clamps positive swing
        const double ip = lookup (u);
        vk += T / Ck * (ip - vk / Rk);                      // cathode bypass cap charges
        return (B - ip * Ra) - vp0;
    }

    // AC plate voltage the stage would give for grid voltage vg right now, without advancing state
    double plateAt (double vg) const {
        double u = vg - vk;
        if (u > 0.0) u = gridC * std::log1p (u / gridC);
        return (B - lookup (u) * Ra) - vp0;
    }

    double outputResistance() const { return rOut; }
    double quiescentPlate() const { return vp0; }
    double quiescentCurrent() const { return ip0; }
    double smallSignalGain() const {
        const double d = 0.01;
        return -(lookup (-vk0 + d) - lookup (-vk0 - d)) / (2 * d) * Ra;
    }

private:
    static constexpr double uMin = -40.0, uMax = 4.0;
    static constexpr int N = 8192;
    static constexpr double gridC = 0.35;
    std::vector<double> table;

    void buildTable() {
        table.resize (N);
        const double bp = B - vk0;
        for (int i = 0; i < N; ++i) {
            const double u = uMin + (uMax - uMin) * i / (N - 1);
            double lo = 0.0, hi = bp / Ra;                   // solve w = bp - Ra*Ip(u, w)
            for (int k = 0; k < 60; ++k) {
                const double mid = 0.5 * (lo + hi);
                const double w = bp - Ra * mid;
                (Koren12AX7::plateCurrent (u, w) > mid ? lo : hi) = mid;
            }
            table[(size_t) i] = 0.5 * (lo + hi);
        }
    }
    double lookup (double u) const {
        const double x = (std::clamp (u, uMin, uMax) - uMin) / (uMax - uMin) * (N - 1);
        const int i = std::min ((int) x, N - 2);
        const double f = x - i;
        return table[(size_t) i] + f * (table[(size_t) i + 1] - table[(size_t) i]);
    }

    double B = 270, Ra = 100e3, Rk = 1.5e3, Ck = 25e-6, T = 1.0 / 192000.0;
    double ip0 = 0, vk0 = 0, vp0 = 0, rp = 62e3, rOut = 38e3, vk = 0;
};

} // namespace bassman
