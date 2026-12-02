#pragma once
// Small linear circuit simulator (modified nodal analysis, trapezoidal-rule capacitors,
// i.e. the same discretisation as a bilinear transform). Used to run the real tone
// stack / volume / bright-cap network from the schematic sample by sample.
#include <array>
#include <cmath>
#include <vector>

namespace bassman {

template <int NumNodes>
class LinearCircuit {
public:
    static constexpr int GND = -1;

    void clear() { resistors.clear(); caps.clear(); }
    int addResistor (int a, int b, double ohms) { resistors.push_back ({ a, b, 1.0 / std::max (ohms, 1.0) }); return (int) resistors.size() - 1; }
    int addCapacitor (int a, int b, double farads) { caps.push_back ({ a, b, farads, 0.0 }); return (int) caps.size() - 1; }
    void setResistance (int idx, double ohms) { resistors[(size_t) idx].g = 1.0 / std::max (ohms, 1.0); dirty = true; }
    void setCapacitance (int idx, double farads) { caps[(size_t) idx].c = farads; dirty = true; }
    // input: an ideal voltage source behind a series resistance, driving node `node`
    void setInput (int node, double seriesOhms) { inNode = node; inG = 1.0 / seriesOhms; dirty = true; }
    void setOutput (int node) { outNode = node; }
    void prepare (double sampleRate) { T = 1.0 / sampleRate; dirty = true; reset(); }
    void reset() { for (auto& c : caps) { c.j = 0.0; } }

    double process (double vin) {
        if (dirty) rebuild();
        std::array<double, NumNodes> rhs {};
        rhs[(size_t) inNode] += vin * inG;
        for (auto& c : caps) {
            if (c.a != GND) rhs[(size_t) c.a] += c.j;
            if (c.b != GND) rhs[(size_t) c.b] -= c.j;
        }
        std::array<double, NumNodes> v {};
        for (int r = 0; r < NumNodes; ++r) {
            double s = 0.0;
            for (int k = 0; k < NumNodes; ++k) s += inv[(size_t) r][(size_t) k] * rhs[(size_t) k];
            v[(size_t) r] = s;
        }
        for (auto& c : caps) {
            const double gc = 2.0 * c.c / T;
            const double vc = (c.a != GND ? v[(size_t) c.a] : 0.0) - (c.b != GND ? v[(size_t) c.b] : 0.0);
            const double i = gc * vc - c.j;
            c.j = gc * vc + i;
        }
        return v[(size_t) outNode];
    }

private:
    struct R { int a, b; double g; };
    struct C { int a, b; double c, j; };
    std::vector<R> resistors;
    std::vector<C> caps;
    std::array<std::array<double, NumNodes>, NumNodes> inv {};
    int inNode = 0, outNode = 0;
    double inG = 1e-5, T = 1.0 / 192000.0;
    bool dirty = true;

    static void stamp (std::array<std::array<double, NumNodes>, NumNodes>& m, int a, int b, double g) {
        if (a != GND) m[(size_t) a][(size_t) a] += g;
        if (b != GND) m[(size_t) b][(size_t) b] += g;
        if (a != GND && b != GND) { m[(size_t) a][(size_t) b] -= g; m[(size_t) b][(size_t) a] -= g; }
    }

    void rebuild() {
        std::array<std::array<double, NumNodes>, NumNodes> m {};
        for (auto& r : resistors) stamp (m, r.a, r.b, r.g);
        for (auto& c : caps) stamp (m, c.a, c.b, 2.0 * c.c / T);
        m[(size_t) inNode][(size_t) inNode] += inG;
        // Gauss-Jordan inverse with partial pivoting
        std::array<std::array<double, NumNodes>, NumNodes> id {};
        for (int i = 0; i < NumNodes; ++i) id[(size_t) i][(size_t) i] = 1.0;
        for (int col = 0; col < NumNodes; ++col) {
            int piv = col;
            for (int r = col + 1; r < NumNodes; ++r)
                if (std::abs (m[(size_t) r][(size_t) col]) > std::abs (m[(size_t) piv][(size_t) col])) piv = r;
            std::swap (m[(size_t) col], m[(size_t) piv]); std::swap (id[(size_t) col], id[(size_t) piv]);
            const double d = m[(size_t) col][(size_t) col];
            for (int k = 0; k < NumNodes; ++k) { m[(size_t) col][(size_t) k] /= d; id[(size_t) col][(size_t) k] /= d; }
            for (int r = 0; r < NumNodes; ++r) {
                if (r == col) continue;
                const double f = m[(size_t) r][(size_t) col];
                if (f == 0.0) continue;
                for (int k = 0; k < NumNodes; ++k) { m[(size_t) r][(size_t) k] -= f * m[(size_t) col][(size_t) k]; id[(size_t) r][(size_t) k] -= f * id[(size_t) col][(size_t) k]; }
            }
        }
        inv = id;
        dirty = false;
    }
};

} // namespace bassman
