// Bloques básicos: matemáticas rápidas, curvas, filtros, saturación, retardos y limitador True Peak.
#pragma once
#include <cstdint>
#include <cstring>
#include "Oversampler.h"
namespace dz {
inline double fastLog2(double x) {                       // error < 1e-7
    uint64_t u; std::memcpy(&u, &x, 8); int e = (int) ((u >> 52) & 0x7ff) - 1023;
    u = (u & 0x000fffffffffffffULL) | 0x3ff0000000000000ULL; double m; std::memcpy(&m, &u, 8);
    if (m > 1.41421356237) { m *= 0.5; ++e; }
    const double t = (m - 1.0) / (m + 1.0), t2 = t * t;
    return e + 2.8853900817779268 * t * (1.0 + t2 * (1.0/3 + t2 * (0.2 + t2 * (1.0/7))));
}
inline double fastExp2(double x) {                       // error relativo < 2e-7
    x = std::clamp(x, -1000.0, 1000.0); const int64_t n = (int64_t) (x + 1023.5) - 1023; const double f = (x - (double) n) * 0.69314718055994531;
    const double p = 1 + f*(1 + f*(0.5 + f*(1.0/6 + f*(1.0/24 + f*(1.0/120 + f*(1.0/720))))));
    const uint64_t u = (uint64_t) (n + 1023) << 52; double s; std::memcpy(&s, &u, 8); return p * s;
}
inline double fastExp(double x) { return fastExp2(x * 1.4426950408889634); }
inline double dbToLin(double db) { return std::pow(10.0, db / 20.0); }
inline double linToDb(double v) { return 20.0 * std::log10(std::max(v, 1e-12)); }

// ---- Curvas (GR en dB, positiva) ----
inline double kneeOver(double d, double W) {
    if (W <= 0.0) return std::max(d, 0.0);
    if (d <= -0.5 * W) return 0.0;
    if (d < 0.5 * W) { const double t = d + 0.5 * W; return t * t / (2.0 * W); }
    return d;
}
inline double curveGr(int family, double o, double S) {
    if (o <= 0.0) return 0.0;
    switch (family) {
        case 1:  return S * o * (1.0 - 0.35 * fastExp(-o / 8.0));                                   // Vintage
        case 2:  return S * o * o / (o + 2.0);                                                      // Punch
        case 3:  return S * (o + 0.8 * (1.0 - S) * (o - 6.0 * (1.0 - fastExp(-o / 6.0))));          // Limiting
        default: return S * o;                                                                      // Clean
    }
}
// ---- Filtro SVF TPT Butterworth de 12 dB/oct ----
struct Svf {
    double a1 = 0, a2 = 0, a3 = 0, s1 = 0, s2 = 0; static constexpr double k = 1.41421356237;
    void set(double f, double fs) { const double g = std::tan(kPi * std::min(f, 0.49 * fs) / fs); a1 = 1.0 / (1.0 + g * (g + k)); a2 = g * a1; a3 = g * a2; }
    double tick(double x, bool highpass) {
        const double v3 = x - s2, v1 = a1 * s1 + a2 * v3, v2 = s2 + a2 * s1 + a3 * v3;
        s1 = 2 * v1 - s1; s2 = 2 * v2 - s2; return highpass ? x - k * v1 - v2 : v2;
    }
};
// ---- Saturación: ganancia unidad en pequeña señal; polarización = armónicos pares ----
struct Saturator {
    double s1 = 0, s2 = 0, a = 0, fbT = 0, dT = 1;
    void prepare(double fs) { const double g = std::tan(kPi * 4000.0 / fs); a = g / (1.0 + g); s1 = s2 = 0; fbT = tapeF(0.2); dT = std::pow(1.04, -1.5); }
    static double tapeF(double u) { return u / std::sqrt(1.0 + u * u); }
    static double tubeF(double u) { return u >= 0 ? u / (1.0 + 0.6 * u) : u / std::sqrt(1.0 + 0.25 * u * u); }
    double tick(int model, double x, double drive) {
        const double k = std::max(4.0 * drive, 1e-5);
        if (model == 1) { constexpr double b = 0.15, fb = b / (1.0 + 0.6 * b), d = 1.0 / ((1.0 + 0.6 * b) * (1.0 + 0.6 * b));
            return (tubeF(k * x + b) - fb) / (k * d); }
        // Tape: pre-énfasis de agudos, curva suave, des-énfasis exactamente inverso
        constexpr double G = 0.6, b = 0.2; 
        double v = (x - s1) * a; const double lp = v + s1; s1 = lp + v;
        const double w = (tapeF(k * (x + G * (x - lp)) + b) - fbT) / (k * dT);
        const double y = (w + G * (1.0 - a) * s2) / (1.0 + G * (1.0 - a));
        v = (y - s2) * a; s2 += 2.0 * v; return y;
    }
};
struct Delay {
    std::vector<double> buf; size_t pos = 0;
    void prepare(int n) { buf.assign((size_t) std::max(n, 0), 0.0); pos = 0; }
    double push(double x) { if (buf.empty()) return x; const double y = buf[pos]; buf[pos] = x; if (++pos == buf.size()) pos = 0; return y; }
};
// ---- Limitador True Peak enlazado: detección 8x, anticipación 1,5 ms ----
class TruePeakLimiter {
public:
    double ceiling = 0.881;                              // -1,1 dB (margen de 0,1 dB bajo -1 dBTP)
    void prepare(double sampleRate) {
        fs = sampleRate; W = std::max(8, (int) std::lround(0.0015 * fs));
        for (int c = 0; c < 2; ++c) os[c].prepare(fs, 8, 1);
        dd = (int) std::ceil(os[0].upDelayBaseSamples()); lat = W - 1 + dd;
        for (auto& d : dl) d.prepare(lat);
        req.assign((size_t) W + 2, 1.0); rel.assign((size_t) W, 1.0); ri = ai = 0; r = 1.0; activity = 0;
    }
    int latency() const { return lat; }
    double tick(double& l, double& rr) {                 // devuelve la reducción en dB
        double u[2][8]; os[0].up(&l, 1, u[0]); os[1].up(&rr, 1, u[1]);
        double pk = 0; for (int i = 0; i < 8; ++i) pk = std::max({pk, std::abs(u[0][i]), std::abs(u[1][i])});
        req[ri] = pk > ceiling ? ceiling / pk : 1.0; if (++ri == req.size()) ri = 0;
        const double m = *std::min_element(req.begin(), req.end());
        const double tau = 0.05 + 0.15 * std::min(1.0, activity * 4.0);
        r = m < r ? m : r + (1.0 - std::exp(-1.0 / (tau * fs))) * (m - r);
        rel[ai] = r; if (++ai == rel.size()) ai = 0;
        double g = 0; for (double v : rel) g += v; g /= W;
        activity += (1.0 - g - activity) * (1.0 / (0.3 * fs));
        l = std::clamp(dl[0].push(l) * g, -ceiling, ceiling); rr = std::clamp(dl[1].push(rr) * g, -ceiling, ceiling);
        return -linToDb(g);
    }
private:
    double fs = 48000, r = 1, activity = 0; int W = 72, dd = 0, lat = 0; size_t ri = 0, ai = 0;
    Oversampler os[2]; Delay dl[2]; std::vector<double> req, rel;
};
}
