// Motor del compresor (C++ puro, sin JUCE).
#pragma once
#include "Params.h"
#include "Dsp.h"
namespace dz {
class Engine {
public:
    static constexpr int kChunk = 32;
    struct Meters { double inPk = 0, outPk = 0, grDb[2] = {0, 0}, protectDb = 0; };
    Meters meters;                                       // máximos desde la última llamada a resetMeters()
    void resetMeters() { meters = {}; }

    void prepare(double sampleRate, int factor) {
        fs = sampleRate; L = factor; fsOs = fs * L; phase = 0; first = true;
        laBase = (int) std::lround(0.005 * fs);
        lim.prepare(fs);
        for (auto& c : ch) {
            c = Channel();
            c.os.prepare(fs, L, kChunk); c.scOs.prepare(fs, L, kChunk); c.lsOs.prepare(fs, L, kChunk);
            const size_t n = (size_t) kChunk * L;
            for (auto* v : { &c.X, &c.E, &c.Y, &c.D }) v->assign(n, 0.0);
            c.hpf.set(120.0, fsOs); c.lpf.set(18000.0, fsOs);
            c.preReal.prepare(fsOs); c.preVirt.prepare(fsOs); c.post.prepare(fsOs);
        }
        osLat = ch[0].os.latency();
        for (auto& c : ch) {
            c.laAudio.prepare(laBase * L); c.laGain.prepare(laBase * L);
            c.dry.prepare(osLat + laBase); c.raw.prepare(latency()); c.listen.prepare(laBase + lim.latency());
        }
        rateCoef(); pIn = pOut = 0; autoMk = 0; msNow = 0; msFade = 1; msHold = 0; lsWarm = 0; startCount = -1;
    }
    int latency() const { return osLat + laBase + lim.latency(); }
    int oversampling() const { return L; }
    void setValues(const Values& v) { tgt = v; }
    void fadeIn() { startCount = 0; }                    // tras cambiar de oversampling en marcha

    void process(double* left, double* right, const double* scL, const double* scR, int n) {
        int pos = 0;
        while (pos < n) {
            if (phase == 0) updateTargets();
            const int m = std::min(n - pos, kChunk - phase);
            chunk(left + pos, right + pos, scL ? scL + pos : nullptr, scR ? scR + pos : nullptr, m);
            pos += m; phase = (phase + m) % kChunk;
        }
    }
private:
    struct Ramp {
        double v = 0, inc = 0;
        void aim(double t, double c, int len) { if (std::abs(t - v) < 1e-6) { v = t; inc = 0; return; } inc = (t - v) * c / len; }
        double next() { return v += inc; }
    };
    struct Channel {
        Oversampler os, scOs, lsOs; std::vector<double> X, E, Y, D;
        Delay laAudio, laGain, dry, raw, listen;
        Svf hpf, lpf; Saturator preReal, preVirt, post;
        double peak = 0, msq = 0, alpha = 0, level = 0;                      // detector
        double gr = 0, slow = 0, sm = 0, avg = 0, evMs = 0, gPrev = 1;       // envolvente
        double aAtt = 0, aRel = 0, aSm = 0; int hold = 0, holdLen = 0;
        double dcX = 0, dcY = 0;
    };
    double coef(double seconds, double rate) const { return std::exp(-1.0 / (std::max(seconds, 1e-6) * rate)); }
    void rateCoef() {
        cPeak = coef(0.010, fsOs); cRms = coef(0.010, fsOs); cFast = coef(0.060, fsOs);
        cSlowA = coef(0.200, fsOs); cSlowR = coef(1.2, fsOs); cAvg = coef(0.5, fs); cAlpha = coef(0.030, fs);
        cMsOut = 1.0 - coef(0.4, fs); cAuto = 1.0 - coef(2.0, fs); dcR = std::exp(-2.0 * kPi * 5.0 / fs);
    }
    bool on(int p) const { return tgt[p] > 0.5f; }

    void updateTargets() {
        const double c = 1.0 - std::exp(-kChunk / (0.005 * fs));
        const bool first_ = first; first = false;
        auto aim = [&](Ramp& r, double t) { if (first_) { r.v = t; r.inc = 0; } else r.aim(t, c, kChunk); };
        aim(inGain, dbToLin(tgt[InputGain])); aim(scGain, dbToLin(tgt[ScGain])); aim(mix, tgt[Mix] / 100.0);
        aim(laMix, on(Lookahead)); aim(byp, on(Bypass)); aim(lis, on(Listen) && lsWarm >= latency() + 64); aim(preMix, on(PreOn)); aim(postMix, on(PostOn));
        aim(preMod, on(PreModel)); aim(postMod, on(PostModel)); aim(autoDrv, on(SatAuto));
        aim(hpfMix, on(ScHpf)); aim(lpfMix, on(ScLpf)); aim(blend, tgt[Blend] / 100.0);
        aim(thr, tgt[Threshold]); aim(slope, 1.0 - 1.0 / std::max(1.0f, tgt[Ratio]));
        aim(preDrv, tgt[Drive] / 100.0 * tgt[PreAmount] / 100.0); aim(postDrv, tgt[Drive] / 100.0 * tgt[PostAmount] / 100.0);
        aim(mk, dbToLin(on(MakeupAuto) ? autoMk : tgt[Makeup]));
        if (first_) { msNow = on(MidSide); msFade = 1; }
        else if (on(MidSide) != (msNow > 0.5) && msFade <= 0.0) msNow = on(MidSide);
        aim(link, !on(DualMono) && msNow <= 0.5);
    }

    double saturate(Saturator& s, double tube, double x, double drive, double mixAmt) {
        if (mixAmt <= 0.0 || drive <= 0.0) return x;
        const double y = tube <= 0.0 ? s.tick(0, x, drive) : tube >= 1.0 ? s.tick(1, x, drive)
                       : (1.0 - tube) * s.tick(0, x, drive) + tube * s.tick(1, x, drive);
        return x + mixAmt * (y - x);
    }

    // Actualización a frecuencia base: mezcla Peak/RMS, Hold y tiempos adaptativos.
    void control(Channel& c, bool fb, double S, bool autoRel) {
        const double rms = std::sqrt(2.0 * c.msq);
        const double crest = (rms > 1e-7) ? linToDbFast(c.peak / rms) : 0.0;
        const double t = std::clamp((crest - 1.0) / 8.0, 0.0, 1.0), a = t * t * (3 - 2 * t);
        c.alpha = a > c.alpha ? a : cAlpha * c.alpha + (1 - cAlpha) * a;
        c.avg = cAvg * c.avg + (1 - cAvg) * c.gr;
        const double comp = fb ? 1.0 / std::max(1.0 - S, 0.05) : 1.0;     // FB: el bucle acorta el ataque en 1+k
        const double attS = tgt[Attack] * 0.001 * (1.0 - 0.3 * c.alpha) * comp;
        c.aAtt = coef(attS, fsOs); c.aSm = coef(std::min(0.1 * attS, 0.0005), fsOs);
        const double dens = std::clamp(c.avg / std::max(c.gr, 0.1), 0.0, 1.0);
        c.aRel = autoRel ? cFast : coef(tgt[Release] * 0.001 * (0.7 + 0.8 * dens), fsOs);
        const double intensity = std::max(0.0, c.gr - c.avg);
        const double holdMs = std::min(30.0, (0.5 + 1.5 * intensity * c.alpha) / (1.0 + c.evMs / 100.0));
        c.holdLen = (int) (holdMs * 0.001 * fsOs);
    }
    static double linToDbFast(double v) { return 6.0205999132796239 * fastLog2(std::max(v, 1e-12)); }

    void detect(Channel& c, double s) {
        const double a = std::abs(s);
        c.peak = std::max(a, c.peak * cPeak);
        c.msq = cRms * c.msq + (1 - cRms) * s * s;
        c.level = c.alpha * c.peak + (1 - c.alpha) * std::sqrt(2.0 * c.msq);
    }
    double envelope(Channel& c, double level, bool fb, double S, double T, int family, double W, bool autoRel) {
        double target = 0.0;
        if (level > 1e-6 && S > 0.0) {
            const double o = kneeOver(linToDbFast(level) - T, W);
            target = curveGr(family, o, S);
            if (fb) target /= std::max(1.0 - S, 0.05);    // k = ratio - 1
        }
        target = std::min(target, 90.0);
        c.slow = target + (target > c.slow ? cSlowA : cSlowR) * (c.slow - target);
        if (target > c.gr) { c.gr = target + c.aAtt * (c.gr - target); c.hold = c.holdLen; c.evMs += 1000.0 / fsOs; }
        else if (c.hold > 0) --c.hold;
        else {
            c.gr = target + c.aRel * (c.gr - target); if (autoRel) c.gr = std::max(c.gr, c.slow);
            if (c.gr < 0.1) c.evMs = 0;
        }
        if (c.gr < 1e-9) c.gr = 0;
        c.sm = c.gr + c.aSm * (c.sm - c.gr);
        if (c.sm < 1e-9) c.sm = 0;
        return c.sm;
    }

    void chunk(double* left, double* right, const double* scL, const double* scR, int n) {
        double* io[2] = { left, right };
        double x[2][kChunk], e[2][kChunk], rawD[2][kChunk], dryD[2][kChunk], y[2][kChunk], ls[2][kChunk];
        double rLa[kChunk], rPre[kChunk], rPost[kChunk], rPd[kChunk], rQd[kChunk], rB[kChunk], rH[kChunk], rLp[kChunk];
        double rT[kChunk], rS[kChunk], rLk[kChunk], rPm[kChunk], rQm[kChunk], rAm[kChunk];
        const double* sc[2] = { scL, scR };
        const bool ext = scL != nullptr;
        for (int i = 0; i < n; ++i) {
            const double g = inGain.next(), sg = scGain.next();
            for (int k = 0; k < 2; ++k) {
                double in = io[k][i]; if (!std::isfinite(in)) in = 0; in = std::clamp(in, -64.0, 64.0);
                meters.inPk = std::max(meters.inPk, std::abs(in));
                rawD[k][i] = ch[k].raw.push(in);
                x[k][i] = in * g; dryD[k][i] = ch[k].dry.push(x[k][i]);
                double s = ext ? sc[k][i] : 0.0; if (!std::isfinite(s)) s = 0;
                e[k][i] = std::clamp(s, -64.0, 64.0) * sg;
            }
            rLa[i] = laMix.next(); rPre[i] = preMix.next(); rPost[i] = postMix.next(); rPd[i] = preDrv.next(); rQd[i] = postDrv.next();
            rB[i] = blend.next(); rH[i] = hpfMix.next(); rLp[i] = lpfMix.next(); rT[i] = thr.next(); rS[i] = slope.next();
            rLk[i] = link.next(); rPm[i] = preMod.next(); rQm[i] = postMod.next(); rAm[i] = autoDrv.next();
        }
        for (int k = 0; k < 2; ++k) {
            ch[k].os.up(x[k], n, ch[k].X.data());
            if (ext) ch[k].scOs.up(e[k], n, ch[k].E.data());     // sin externo conectado no hay nada que interpolar
            else std::fill(ch[k].E.begin(), ch[k].E.begin() + n * L, 0.0);
        }

        const bool fb = on(Topology), autoRel = on(AutoRelease), msWant = on(MidSide);
        const bool ms = msNow > 0.5;
        const int family = (int) std::lround(tgt[Curve]);
        const double W = 6.0 * std::lround(tgt[Knee]);
        // La matriz M/S se aplica despues de los retardos: nada guardado cambia de significado al conmutar.
        auto encode = [ms](double& a, double& b) { if (ms) { const double m = 0.5 * (a + b), s = 0.5 * (a - b); a = m; b = s; } };

        for (int i = 0; i < n; ++i) {
            const double b = rB[i], S = rS[i], T = rT[i];
            control(ch[0], fb, S, autoRel); control(ch[1], fb, S, autoRel);
            for (int j = 0; j < L; ++j) {
                const int t = i * L + j;
                double in2[2] = { ch[0].X[t], ch[1].X[t] }, ex2[2] = { ch[0].E[t], ch[1].E[t] };
                encode(in2[0], in2[1]); encode(ex2[0], ex2[1]);
                for (int k = 0; k < 2; ++k) {
                    Channel& c = ch[k];
                    double inner = in2[k], outer = ex2[k];
                    if (fb) {                                   // bucle sobre un VCA espejo sin retardo
                        const double f = 1.0 + rAm[i] * (std::min(c.sm / 12.0, 1.0) - 1.0);
                        inner = saturate(c.preVirt, rPm[i], inner, rPd[i] * f, rPre[i]) * c.gPrev; outer *= c.gPrev;
                    }
                    double s = inner + b * (outer - inner);
                    s += rH[i] * (c.hpf.tick(s, true) - s);
                    s += rLp[i] * (c.lpf.tick(s, false) - s);
                    c.D[t] = s; detect(c, s);
                }
                double grv[2];
                const double lm = rLk[i];                     // 1 = Stereo Link, 0 = independiente
                const bool linked = lm >= 1.0;
                const double mx = std::max(ch[0].level, ch[1].level);
                const bool same = linked && std::abs(ch[0].gr - ch[1].gr) < 1e-6 && std::abs(ch[0].sm - ch[1].sm) < 1e-6
                                         && std::abs(ch[0].slow - ch[1].slow) < 1e-6;
                grv[0] = envelope(ch[0], linked ? mx : ch[0].level, fb, S, T, family, W, autoRel);
                if (same) { Channel& o = ch[1]; const Channel& m = ch[0];
                            o.gr = m.gr; o.sm = m.sm; o.slow = m.slow; o.hold = m.hold; o.evMs = m.evMs; grv[1] = grv[0]; }
                else grv[1] = envelope(ch[1], linked ? mx : ch[1].level, fb, S, T, family, W, autoRel);
                if (lm > 0.0) { const double top = std::max(grv[0], grv[1]); grv[0] += lm * (top - grv[0]); grv[1] += lm * (top - grv[1]); }

                double au[2] = { ch[0].laAudio.push(ch[0].X[t]), ch[1].laAudio.push(ch[1].X[t]) };
                encode(au[0], au[1]);
                for (int k = 0; k < 2; ++k) {
                    Channel& c = ch[k];
                    const double g = fastExp(-0.11512925464970229 * grv[k]);
                    c.gPrev = g;
                    const double gd = c.laGain.push(1.0 - g);          // se guarda 1-g: el retardo arranca en ganancia 1
                    const double applied = (1.0 - gd) + rLa[i] * (g - (1.0 - gd));
                    const double f = rAm[i] > 0.0 ? 1.0 + rAm[i] * (std::clamp(-linToDbFast(applied) / 12.0, 0.0, 1.0) - 1.0) : 1.0;
                    const double v = saturate(c.preReal, rPm[i], au[k], rPd[i] * f, rPre[i]) * applied;
                    c.Y[t] = saturate(c.post, rQm[i], v, rQd[i] * f, rPost[i]);
                    if (j == 0) meters.grDb[k] = std::max(meters.grDb[k], -linToDbFast(applied));
                }
            }
        }
        if (ms) for (int i = 0; i < n * L; ++i) for (auto pr : { &Channel::Y, &Channel::D }) {
            double& a = (ch[0].*pr)[i]; double& b = (ch[1].*pr)[i]; const double l = a + b, r = a - b; a = l; b = r; }
        const bool listening = on(Listen) || lis.v > 0.0;
        lsWarm = listening ? std::min(lsWarm + n, 1 << 20) : 0;
        for (int k = 0; k < 2; ++k) {
            ch[k].os.down(ch[k].Y.data(), n, y[k]);
            if (listening) ch[k].lsOs.down(ch[k].D.data(), n, ls[k]); else std::fill(ls[k], ls[k] + n, 0.0);
        }

        for (int i = 0; i < n; ++i) {
            const double fadeStep = 1.0 / (0.005 * fs);
            if (msWant != (msNow > 0.5)) { msFade = std::max(0.0, msFade - fadeStep); msHold = laBase + osLat + kChunk; }
            else if (msHold > 0) --msHold;                        // espera a que se vacien los filtros y retardos
            else msFade = std::min(1.0, msFade + fadeStep);
            const double satOn = std::max(rPre[i] * (rPd[i] > 0), rPost[i] * (rQd[i] > 0));
            double wet[2], sqIn = 0, sqOut = 0;
            for (int k = 0; k < 2; ++k) {
                Channel& c = ch[k];
                c.dcY = y[k][i] - c.dcX + dcR * c.dcY; c.dcX = y[k][i];
                wet[k] = y[k][i] + satOn * (c.dcY - y[k][i]);
                sqIn += dryD[k][i] * dryD[k][i]; sqOut += wet[k] * wet[k];
            }
            pIn += cMsOut * (0.5 * sqIn - pIn); pOut += cMsOut * (0.5 * sqOut - pOut);
            if (pIn > 1e-6 && pOut > 1e-9) autoMk += cAuto * (std::clamp(10.0 * std::log10(pIn / pOut), -6.0, 12.0) - autoMk);
            const double g = mk.next(), w = mix.next(), bp = byp.next(), lm = lis.next();
            double o[2];
            for (int k = 0; k < 2; ++k) o[k] = (dryD[k][i] + w * (wet[k] * g - dryD[k][i])) * msFade;
            meters.protectDb = std::max(meters.protectDb, lim.tick(o[0], o[1]));
            double sf = 1.0;
            if (startCount >= 0) { sf = std::clamp((startCount - latency()) / (0.01 * fs), 0.0, 1.0); startCount = sf >= 1.0 ? -1 : startCount + 1; }
            for (int k = 0; k < 2; ++k) {
                const double mon = ch[k].listen.push(ls[k][i]);
                double v = o[k] + lm * (mon - o[k]);
                v += bp * (rawD[k][i] - v);
                v *= sf;
                io[k][i] = v; meters.outPk = std::max(meters.outPk, std::abs(v));
            }
        }
    }

    double fs = 48000, fsOs = 48000; int L = 1, laBase = 240, osLat = 0, phase = 0; bool first = true;
    Values tgt = presetValues(false);
    Channel ch[2]; TruePeakLimiter lim;
    Ramp inGain, scGain, mix, laMix, byp, lis, preMix, postMix, hpfMix, lpfMix, blend, thr, slope, preDrv, postDrv, mk;
    Ramp link, preMod, postMod, autoDrv; int msHold = 0, lsWarm = 0; long startCount = -1;
    double cPeak = 0, cRms = 0, cFast = 0, cSlowA = 0, cSlowR = 0, cAvg = 0, cAlpha = 0, cMsOut = 0, cAuto = 0, dcR = 0;
    double pIn = 0, pOut = 0, autoMk = 0, msNow = 0, msFade = 1;
};
}
