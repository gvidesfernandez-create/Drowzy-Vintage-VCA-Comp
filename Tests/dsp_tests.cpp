// Pruebas del motor DSP. Imprime cada medición; devuelve 1 si algo falla.
#include <cstdio>
#include <cmath>
#include <vector>
#include <random>
#include <chrono>
#include <memory>
#include "../Source/dsp/Engine.h"
#if defined(__SSE2__) || defined(_M_X64)
#include <xmmintrin.h>
#endif
using namespace dz;
using Buf = std::vector<double>;
static int fails = 0, passes = 0;
static void check(const char* name, bool ok, const char* fmt, double a = 0, double b = 0) {
    char m[200]; std::snprintf(m, sizeof m, fmt, a, b);
    std::printf("[%s] %-46s %s\n", ok ? "OK " : "FALLA", name, m); ok ? ++passes : ++fails;
}
static const double FS = 48000;
static Values base() {                                   // compresor limpio y medible
    Values v = presetValues(true); v[Ratio] = 4; v[Threshold] = -18; v[Attack] = 10; v[Release] = 100; return v; }
static Buf sine(double db, double f, int n, double fs = FS) { Buf x(n); for (int i = 0; i < n; ++i) x[i] = dbToLin(db) * std::sin(2 * kPi * f * i / fs); return x; }
struct Out { Buf l, r; double gr0 = 0, gr1 = 0, prot = 0; int lat = 0; };
static Out run(const Values& v, Buf l, Buf r, const Buf* sc = nullptr, int os = 1, int block = 256, double fs = FS) {
    auto e = std::make_unique<Engine>(); e->prepare(fs, os); e->setValues(v);
    const int n = (int) l.size(); Out o; o.lat = e->latency();
    for (int p = 0; p < n; p += block) {
        if (p > n * 3 / 4 && p - block <= n * 3 / 4) e->resetMeters();
        const int m = std::min(block, n - p);
        e->process(l.data() + p, r.data() + p, sc ? sc->data() + p : nullptr, sc ? sc->data() + p : nullptr, m);
    }
    o.gr0 = e->meters.grDb[0]; o.gr1 = e->meters.grDb[1]; o.prot = e->meters.protectDb; o.l = l; o.r = r; return o;
}
static double amp(const Buf& x, double f, int from, double fs = FS) {   // amplitud de una componente (ventana Hann)
    double re = 0, im = 0, ws = 0; const int n = (int) x.size() - from;
    for (int i = 0; i < n; ++i) { const double w = 0.5 - 0.5 * std::cos(2 * kPi * i / n), ph = 2 * kPi * f * (i + from) / fs;
        re += w * x[from + i] * std::cos(ph); im += w * x[from + i] * std::sin(ph); ws += w; }
    return 2 * std::hypot(re, im) / ws;
}
static double peak(const Buf& x, int from) { double p = 0; for (int i = from; i < (int) x.size(); ++i) p = std::max(p, std::abs(x[i])); return p; }
static double diffDb(const Buf& a, const Buf& b, int delay, int from) {
    double p = 0; for (int i = from; i < (int) a.size(); ++i) p = std::max(p, std::abs(a[i] - b[i - delay])); return linToDb(p); }
static double truePeak(const Buf& x, int from) {          // medidor independiente 16x
    Oversampler os; os.prepare(FS, 16, 1); double p = 0, u[16];
    for (int i = 0; i < (int) x.size(); ++i) { os.up(&x[i], 1, u); if (i >= from) for (double v : u) p = std::max(p, std::abs(v)); }
    return linToDb(p);
}
// GR a frecuencia base con un escalón: tiempo hasta recorrer el 63 %
static void stepTimes(bool fb, double attackMs, double releaseMs, double& att, double& rel) {
    Values v = base(); v[Topology] = fb; v[Attack] = (float) attackMs; v[Release] = (float) releaseMs; v[Knee] = 0;
    const int n = (int) FS * 3, on = (int) FS, off = (int) FS * 2; Buf x(n);
    for (int i = 0; i < n; ++i) x[i] = dbToLin((i >= on && i < off) ? -6 : -40) * std::sin(2 * kPi * 4000 * i / FS + 0.7);
    Buf l = x, r = x; auto e = std::make_unique<Engine>(); e->prepare(FS, 1); e->setValues(v); Buf gr(n);
    for (int i = 0; i < n; ++i) { e->resetMeters(); e->process(&l[i], &r[i], nullptr, nullptr, 1); gr[i] = e->meters.grDb[0]; }
    const double full = gr[off - 10]; att = rel = -1;
    for (int i = on; i < off; ++i) if (gr[i] >= 0.632 * full) { att = 1000.0 * (i - on) / FS; break; }
    for (int i = off; i < n; ++i) if (gr[i] <= 0.368 * full) { rel = 1000.0 * (i - off) / FS; break; }
}
int main(int argc, char** argv) {
#if defined(__SSE2__) || defined(_M_X64)
    _mm_setcsr(_mm_getcsr() | 0x8040);
#endif
    const bool bench = argc > 1; (void) argv;
    const int N = 48000; const Buf s6 = sine(-6, 1000, N), s12 = sine(-12, 1000, N), zero(N, 0.0);
    std::printf("== Curvas, Threshold, Ratio ==\n");
    for (float ratio : {2.f, 4.f, 10.f, 20.f}) { Values v = base(); v[Ratio] = ratio; auto o = run(v, s6, s6);
        const double want = 12.0 * (1 - 1.0 / ratio); check("GR estatica FF Clean Hard", std::abs(o.gr0 - want) < 0.5, "medido %.2f dB, teorico %.2f", o.gr0, want); }
    { Values v = base(); v[Ratio] = 1; auto o = run(v, s6, s6); check("Ratio 1:1 sin reduccion", o.gr0 < 1e-9, "GR %.4f dB", o.gr0); }
    for (float t : {-30.f, -10.f}) { Values v = base(); v[Threshold] = t; auto o = run(v, s6, s6); const double want = (-6 - t) * 0.75;
        check("Threshold", std::abs(o.gr0 - want) < 0.5, "medido %.2f dB, teorico %.2f", o.gr0, want); }
    const char* fam[] = {"Clean", "Vintage", "Punch", "Limiting"}; const char* kn[] = {"Hard", "Medium", "Soft"};
    for (int f = 0; f < 4; ++f) for (int k = 0; k < 3; ++k) { Values v = base(); v[Curve] = f; v[Knee] = k;
        auto near_ = run(v, sine(-18, 1000, N), sine(-18, 1000, N)); auto far_ = run(v, s6, s6); char nm[60]; std::snprintf(nm, 60, "Curva %s %s (en umbral / +12 dB)", fam[f], kn[k]);
        check(nm, far_.gr0 > near_.gr0 && far_.gr0 < 12.0, "%.2f / %.2f dB", near_.gr0, far_.gr0); }
    std::printf("== Topologias y tiempos ==\n");
    { Values v = base(); auto a = run(v, s6, s6); v[Topology] = 1; auto b = run(v, s6, s6);
      check("FB coincide con FF sobre el knee", std::abs(a.gr0 - b.gr0) < 0.8, "FF %.2f dB, FB %.2f dB", a.gr0, b.gr0);
      v[Ratio] = 20; v[Attack] = 0.1f; auto c = run(v, s6, s6); auto d = run(v, s6, s6);
      check("FB estable a 20:1 y ataque 0,1 ms", std::isfinite(peak(c.l, 0)) && c.gr0 < 13.0, "GR %.2f dB, pico %.3f", c.gr0, peak(c.l, N / 2)); }
    for (bool fb : {false, true}) for (double ms : {10.0, 50.0}) { double a, r; stepTimes(fb, ms, 200, a, r);
        check(fb ? "Ataque FB (63 %)" : "Ataque FF (63 %)", a > ms * 0.4 && a < ms * 1.8, "medido %.2f ms, perilla %.1f ms", a, ms);
        check(fb ? "Release FB (63 %)" : "Release FF (63 %)", r > 200 * 0.6 && r < 200 * 1.8, "medido %.1f ms, perilla %.0f ms", r, 200); }
    { Values v = base(); v[AutoRelease] = 1; v[Release] = 10; auto a = run(v, s6, s6); v[Release] = 2000; auto b = run(v, s6, s6);
      check("Auto Release ignora la perilla", diffDb(a.l, b.l, 0, 0) < -200, "diferencia %.0f dB", diffDb(a.l, b.l, 0, 0)); }
    std::printf("== Transparencia, latencia, mezcla, bypass ==\n");
    const Buf q = sine(-6, 997, N);
    { auto o = run(presetValues(true), q, q); check("Neutral 1x: nulo contra entrada retrasada", diffDb(o.l, q, o.lat, o.lat) < -200, "residuo %.0f dB, latencia %.0f", diffDb(o.l, q, o.lat, o.lat), o.lat); }
    for (int os : kOsFactors) { Values v = presetValues(true); const int n = os > 16 ? 8000 : 24000; const Buf x = sine(-6, 997, n); auto o = run(v, x, x, nullptr, os);
        char nm[60]; std::snprintf(nm, 60, "Neutral %dx: nulo", os); const double d = diffDb(o.l, x, o.lat, o.lat + 1000);
        check(nm, d < -80, "residuo %.1f dBFS, latencia %.0f muestras", d, o.lat);
        Buf imp(4000, 0.0); imp[100] = 0.5; auto p = run(v, imp, imp, nullptr, os); int at = 0; for (int i = 0; i < 4000; ++i) if (std::abs(p.l[i]) > std::abs(p.l[at])) at = i;
        std::snprintf(nm, 60, "Latencia informada %dx = medida", os); check(nm, at - 100 == p.lat, "informada %.0f, medida %.0f", p.lat, at - 100); }
    { Values v = base(); auto a = run(v, s6, s6); v[Lookahead] = 1; auto b = run(v, s6, s6); check("Lookahead no cambia la latencia", a.lat == b.lat, "%.0f / %.0f", a.lat, b.lat);
      Buf x(N, 0.0); for (int i = 0; i < N; ++i) x[i] = (i > 20000 ? dbToLin(-3) : dbToLin(-40)) * std::sin(2 * kPi * 4000 * i / FS);
      v[Attack] = 1; auto on_ = run(v, x, x); v[Lookahead] = 0; auto off_ = run(v, x, x);
      const double p1 = linToDb(peak(Buf(on_.l.begin() + 20000 + on_.lat, on_.l.begin() + 20000 + on_.lat + 48), 0)), p0 = linToDb(peak(Buf(off_.l.begin() + 20000 + off_.lat, off_.l.begin() + 20000 + off_.lat + 48), 0));
      check("Lookahead reduce el primer milisegundo", p1 < p0 - 3, "pico ON %.1f dB, OFF %.1f dB", p1, p0); }
    { Values v = base(); v[Ratio] = 1; v[Mix] = 50; for (int os : {4, 264}) { const Buf x = sine(-6, 997, 8000); auto o = run(v, x, x, nullptr, os);
        check("Dry/Wet alineado (mix 50 %, 1:1)", diffDb(o.l, x, o.lat, o.lat + 1000) < -80, "residuo %.1f dB a %.0fx", diffDb(o.l, x, o.lat, o.lat + 1000), os); } }
    { Values v = presetValues(false); v[Bypass] = 1; auto o = run(v, q, q, nullptr, 4); check("Bypass = entrada retrasada exacta", diffDb(o.l, q, o.lat, o.lat) < -200, "residuo %.0f dB", diffDb(o.l, q, o.lat, o.lat)); }
    // Conmutaciones: el mayor salto entre muestras no debe superar el de la propia señal estable
    { const int ids[] = {Bypass, Lookahead, Topology, MidSide, DualMono, PreModel, PostModel, SatAuto, PreOn, PostOn, AutoRelease, MakeupAuto, ScHpf, ScLpf, Listen, Curve, Knee};
      for (int id : ids) { auto e = std::make_unique<Engine>(); e->prepare(FS, 4); Values v = presetValues(false); v[Drive] = 80;
        Buf l = s6, r = sine(-20, 700, N); double jump = 0;
        for (int p = 0; p < N; p += 480) { if (p > 0 && p % 9600 == 0) v[id] = v[id] > 0.5f ? 0.f : 1.f; e->setValues(v); e->process(&l[p], &r[p], nullptr, nullptr, 480); }
        for (int i = 2000; i < N; ++i) jump = std::max({jump, std::abs(l[i] - l[i - 1]), std::abs(r[i] - r[i - 1])});
        char nm[60]; std::snprintf(nm, 60, "Sin clic al conmutar %s", kParams[id].name); check(nm, jump < 0.12, "salto max %.4f (limite %.2f)", jump, 0.12); } }
    { auto e = std::make_unique<Engine>(); e->prepare(FS, 4); e->fadeIn(); e->setValues(presetValues(true)); Buf l = s6, r = s6; e->process(l.data(), r.data(), nullptr, nullptr, N);
      double jump = 0; for (int i = 1; i < N; ++i) jump = std::max(jump, std::abs(l[i] - l[i - 1])); check("Arranque suave tras cambiar oversampling", jump < 0.07, "salto max %.4f (senoide %.4f)", jump, 0.0656); }
    std::printf("== Saturacion ==\n");
    for (int model = 0; model < 2; ++model) for (float drv : {30.f, 100.f}) { Values v = presetValues(true); v[PreOn] = 1; v[PreModel] = model; v[Drive] = drv; auto o = run(v, s12, s12, nullptr, 8);
        const double f = linToDb(amp(o.l, 1000, N / 2)), h2 = linToDb(amp(o.l, 2000, N / 2)) - f, h3 = linToDb(amp(o.l, 3000, N / 2)) - f;
        char nm[60]; std::snprintf(nm, 60, "%s drive %.0f %%: H2 > H3 (rel. fundamental)", model ? "Tube" : "Tape", drv); check(nm, h2 > h3 && h2 > -60, "H2 %.1f dB, H3 %.1f dB", h2, h3); }
    { Values v = presetValues(true); v[Drive] = 60; v[PreOn] = 1; auto a = run(v, s12, s12); v[PreOn] = 0; v[PostOn] = 1; v[PostModel] = 0; auto b = run(v, s12, s12);
      check("Pre y Post independientes (1:1: equivalentes)", diffDb(a.l, b.l, 0, N / 2) < -60, "diferencia %.1f dB", diffDb(a.l, b.l, 0, N / 2));
      v = presetValues(true); v[PostOn] = 1; v[Drive] = 100; v[SatAuto] = 1; auto c = run(v, s12, s12); const double h = linToDb(amp(c.l, 2000, N / 2) + 1e-12);
      check("Auto: sin GR no hay saturacion", h < -100, "H2 %.0f dBFS", h); }
    std::printf("== Sidechain y estereo ==\n");
    { Values v = base(); v[Blend] = 100; auto o = run(v, s6, s6); check("Blend 100 % sin externo: no comprime", o.gr0 < 1e-9, "GR %.3f dB", o.gr0);
      v[Blend] = 50; auto h = run(v, s6, s6); check("Blend 50 % sin externo: media señal", std::abs(h.gr0 - (12 - 6.02) * 0.75) < 0.5, "GR %.2f dB, teorico %.2f", h.gr0, (12 - 6.02) * 0.75);
      for (int fb = 0; fb < 2; ++fb) { v[Blend] = 100; v[Topology] = fb; const Buf sc = s6; auto x = run(v, s12, s12, &sc); check(fb ? "Sidechain externo en FB" : "Sidechain externo en FF", std::abs(x.gr0 - 9) < 0.8, "GR %.2f dB, teorico %.0f", x.gr0, 9); } }
    { Values v = base(); v[ScHpf] = 1; const Buf lo = sine(-6, 40, N); auto a = run(v, lo, lo); v[ScHpf] = 0; auto b = run(v, lo, lo); check("HPF 120 Hz actua en el detector", a.gr0 < b.gr0 - 4, "40 Hz: con %.2f dB, sin %.2f dB", a.gr0, b.gr0); }
    { Values v = base(); v[Listen] = 1; const Buf sc = sine(-10, 1000, N); v[Blend] = 100; auto o = run(v, s6, s6, &sc); const double a = linToDb(amp(o.l, 1000, N / 2));
      check("Listen entrega la señal del detector", std::abs(a + 10) < 0.2, "%.2f dBFS (externo -10)", a); }
    { Values v = base(); auto a = run(v, s6, s12); check("Stereo Link: misma GR", std::abs(a.gr0 - a.gr1) < 1e-9, "%.2f / %.2f dB", a.gr0, a.gr1);
      v[DualMono] = 1; auto b = run(v, s6, sine(-30, 1000, N)); check("Dual Mono: GR independiente", b.gr0 > 8 && b.gr1 < 0.01, "%.2f / %.2f dB", b.gr0, b.gr1);
      v[DualMono] = 0; v[MidSide] = 1; auto c = run(v, s6, s6); check("Mid/Side: Side sin señal no comprime", c.gr0 > 8 && c.gr1 < 0.01, "M %.2f / S %.2f dB", c.gr0, c.gr1); }
    std::printf("== Salida y robustez ==\n");
    for (double f : {997.0, 11997.0, 19000.0}) { Values v = presetValues(true); const Buf hot = sine(6, f, N); auto o = run(v, hot, hot);
        const double tp = truePeak(o.l, 4000); check("Proteccion True Peak <= -1 dBTP (16x)", tp <= -0.99, "%.3f dBTP a %.0f Hz", tp, f); }
    { std::mt19937 g(1); std::uniform_real_distribution<double> u(-2, 2); Buf x(N); for (auto& s : x) s = u(g);
      auto o = run(presetValues(false), x, x); const double tp = truePeak(o.l, 4000); check("Ruido caliente <= -1 dBTP", tp <= -0.99, "%.3f dBTP", tp);
      Values v = presetValues(false); v[Topology] = 1; v[Lookahead] = 1; v[MakeupAuto] = 1; auto a = run(v, x, x, nullptr, 2, 64), b = run(v, x, x, nullptr, 2, 517);
      check("Mismo resultado con bloques 64 y 517", diffDb(a.l, b.l, 0, 0) < -200, "diferencia %.0f dB", diffDb(a.l, b.l, 0, 0));
      bool ok = true; std::uniform_real_distribution<float> z(0, 1); auto e = std::make_unique<Engine>(); e->prepare(FS, 2); Buf l = x, r = x; l[10] = NAN; r[20] = INFINITY;
      for (int p = 0; p < N; p += 100) { Values w{}; for (int i = 0; i < NumParams; ++i) { const auto& d = kParams[i]; w[i] = d.min + z(g) * (d.max - d.min); if (d.type != Float) w[i] = std::round(w[i]); } e->setValues(w); e->process(&l[p], &r[p], nullptr, nullptr, 100); }
      for (double s : l) ok &= std::isfinite(s) && std::abs(s) < 70; check("500 cambios aleatorios + NaN/Inf de entrada", ok, "salida finita"); }
    for (double fs : {44100.0, 96000.0, 192000.0}) { const Buf x = sine(-6, 1000, (int) fs, fs); auto o = run(base(), x, x, nullptr, 2, 256, fs); check("GR correcta segun sample rate", std::abs(o.gr0 - 9) < 0.5, "%.2f dB a %.0f Hz", o.gr0, fs); }
    if (bench) { std::printf("== CPU (48 kHz, estereo, preset Vintage, %% de un nucleo) ==\n");
      for (int os : kOsFactors) for (int fb = 0; fb < 2; ++fb) { auto e = std::make_unique<Engine>(); e->prepare(FS, os); Values v = presetValues(false); v[Topology] = fb; e->setValues(v);
        const int n = os > 16 ? 12000 : 96000; Buf l = sine(-6, 1000, n), r = l; const auto t0 = std::chrono::steady_clock::now();
        for (int p = 0; p < n; p += 256) e->process(&l[p], &r[p], nullptr, nullptr, std::min(256, n - p));
        std::printf("%4dx %s  %6.1f %%\n", os, fb ? "FB" : "FF", 100.0 * std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() / (n / FS)); } }
    std::printf("\n%d correctas, %d fallidas\n", passes, fails);
    return fails ? 1 : 0;
}
