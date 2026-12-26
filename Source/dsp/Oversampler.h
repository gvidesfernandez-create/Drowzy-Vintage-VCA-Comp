// Sobremuestreo multietapa polifásico FIR de fase lineal. 264 = 2*2*2*3*11.
#pragma once
#include <vector>
#include <cmath>
#include <algorithm>
namespace dz {
inline constexpr double kPi = 3.14159265358979323846;
inline std::vector<int> stagesFor(int L) {
    if (L == 264) return {2,2,2,3,11};
    std::vector<int> s; for (int f = 1; f < L; f *= 2) s.push_back(2); return s;
}
inline double besselI0(double x) { double s = 1, t = 1; for (int k = 1; k < 64; ++k) { t *= (x / (2.0 * k)) * (x / (2.0 * k)); s += t; if (t < 1e-18 * s) break; } return s; }
// Kaiser, 120 dB. 'rate' es la frecuencia de entrada de la etapa.
inline std::vector<double> designStage(double rate, int M, double fs) {
    const double A = 120.0, beta = 0.1102 * (A - 8.7), hi = rate * M;
    const double fp = std::min(20000.0, 0.4545 * fs), stop = rate - fp;
    int N = (int) std::ceil((A - 7.95) / (14.36 * (stop - fp) / hi)) + 1;
    if (M == 2) { while (N % 4 != 3) ++N; } else if (N % 2 == 0) ++N;
    const double fc = (M == 2) ? 0.25 : 0.5 * (fp + stop) / hi;
    std::vector<double> h(N); const int c = (N - 1) / 2; double sum = 0;
    for (int n = 0; n < N; ++n) {
        const int m = n - c; const double r = (double) m / c;
        double v = (m == 0) ? 2.0 * fc : std::sin(2.0 * kPi * fc * m) / (kPi * m);
        if (M == 2 && m != 0 && (m % 2) == 0) v = 0.0;
        h[n] = v * besselI0(beta * std::sqrt(std::max(0.0, 1.0 - r * r))) / besselI0(beta);
        sum += h[n];
    }
    for (auto& v : h) v /= sum;
    return h;
}
struct UpStage {
    struct Phase { int first; std::vector<double> c; };
    int M = 2, K = 1; std::vector<Phase> ph; std::vector<double> z;
    void init(int m, const std::vector<double>& h, int maxIn) {
        M = m; K = (int) (h.size() + m - 1) / m; ph.clear();
        for (int q = 0; q < m; ++q) {
            std::vector<double> t(K, 0.0);
            for (int k = 0; k < K; ++k) { const size_t i = q + (size_t) k * m; if (i < h.size()) t[K - 1 - k] = h[i] * m; }
            int a = 0, b = K - 1; while (a < b && t[a] == 0.0) ++a; while (b > a && t[b] == 0.0) --b;
            ph.push_back({a, std::vector<double>(t.begin() + a, t.begin() + b + 1)});
        }
        z.assign(K - 1 + maxIn, 0.0);
    }
    void run(const double* in, int n, double* out) {
        std::copy(in, in + n, z.begin() + (K - 1));
        for (int q = 0; q < M; ++q) {
            const double* c = ph[q].c.data(); const int len = (int) ph[q].c.size(); const double* base = z.data() + ph[q].first;
            for (int i = 0; i < n; ++i) { double s = 0; for (int k = 0; k < len; ++k) s += c[k] * base[i + k]; out[i * M + q] = s; }
        }
        std::copy(z.begin() + n, z.begin() + n + (K - 1), z.begin());
    }
};
struct DownStage {
    int M = 2, N = 1; std::vector<double> h, z;
    void init(int m, const std::vector<double>& taps, int maxOut) { M = m; h = taps; N = (int) h.size(); z.assign(N - 1 + maxOut * m, 0.0); }
    void run(const double* in, int nOut, double* out) {
        std::copy(in, in + nOut * M, z.begin() + (N - 1));
        const int c = (N - 1) / 2;
        for (int i = 0; i < nOut; ++i) {
            const double* x = z.data() + (size_t) i * M; double s = h[c] * x[c];
            const int step = (M == 2) ? 2 : 1;            // media banda: la mitad de coeficientes son cero
            for (int k = 0; k < c; k += step) s += h[k] * (x[k] + x[N - 1 - k]);
            out[i] = s;
        }
        std::copy(z.begin() + nOut * M, z.begin() + nOut * M + (N - 1), z.begin());
    }
};
// Un canal: subida y/o bajada. La latencia total (subida + bajada) es un número entero de muestras base.
class Oversampler {
public:
    void prepare(double fs, int factor, int maxBase) {
        L = factor; up_.clear(); down_.clear();
        double rate = fs; int cum = 1; std::vector<std::pair<int,int>> info;
        std::vector<std::vector<double>> taps; std::vector<int> mult = stagesFor(L);
        for (int M : mult) {
            auto h = designStage(rate, M, fs);
            up_.emplace_back(); up_.back().init(M, h, maxBase * cum);
            taps.push_back(h); rate *= M; cum *= M; info.push_back({(int) h.size(), cum});
        }
        int c = cum;
        for (int s = (int) mult.size() - 1; s >= 0; --s) { c /= mult[s]; down_.emplace_back(); down_.back().init(mult[s], taps[s], maxBase * c); }
        long d = 0; for (auto& p : info) d += (long) (p.first - 1) * (L / p.second);
        upDelayTop = d / 2.0; const int pad = (int) ((L - d % L) % L);
        padBuf.assign((size_t) pad, 0.0); padPos = 0; latency_ = (int) ((d + pad) / L);
        a.assign((size_t) maxBase * L, 0.0); b.assign((size_t) maxBase * L, 0.0);
    }
    int latency() const { return latency_; }
    double upDelayBaseSamples() const { return upDelayTop / L; }
    void up(const double* in, int n, double* out) {
        if (L == 1) { std::copy(in, in + n, out); return; }
        const double* src = in; int len = n;
        for (size_t s = 0; s < up_.size(); ++s) {
            double* dst = (s + 1 == up_.size()) ? out : ((s & 1) ? b.data() : a.data());
            up_[s].run(src, len, dst); len *= up_[s].M; src = dst;
        }
    }
    void down(const double* in, int n, double* out) {
        if (L == 1) { std::copy(in, in + n, out); return; }
        int len = n * L; const double* src = in;
        if (!padBuf.empty()) {
            for (int i = 0; i < len; ++i) { a[i] = padBuf[padPos]; padBuf[padPos] = in[i]; if (++padPos == padBuf.size()) padPos = 0; }
            src = a.data();
        }
        for (size_t s = 0; s < down_.size(); ++s) {
            len /= down_[s].M;
            double* dst = (s + 1 == down_.size()) ? out : (src == a.data() ? b.data() : a.data());
            down_[s].run(src, len, dst); src = dst;
        }
    }
private:
    int L = 1, latency_ = 0; double upDelayTop = 0;
    std::vector<UpStage> up_; std::vector<DownStage> down_; std::vector<double> a, b, padBuf; size_t padPos = 0;
};
}
