// Pruebas automáticas de los efectos.
#include "../Source/Effects.h"
#include <chrono>
#include <complex>
#include <cstdio>

static int failures = 0;
static void check (bool ok, const char* what, double value)
{
    std::printf ("%s  %-62s %.5g\n", ok ? "OK   " : "FALLO", what, value);
    if (! ok) ++failures;
}

constexpr double sr = 48000.0;
using Buffer = std::vector<float>;
struct Audio { Buffer l, r; };

static Audio sine (double hz, double seconds, double amp = 0.5)
{
    Audio a; a.l.resize ((size_t) (seconds * sr));
    for (size_t i = 0; i < a.l.size(); ++i) a.l[i] = (float) (amp * std::sin (6.283185307179586 * hz * (double) i / sr));
    a.r = a.l; return a;
}
static Audio impulse (double seconds)
{
    Audio a; a.l.assign ((size_t) (seconds * sr), 0.0f); a.l[4800] = 1.0f; a.r = a.l; return a;
}
static Audio run (const fx::Params& p, Audio a, int size = 480)
{
    fx::Chain c; c.prepare (sr);
    for (size_t i = 0; i < a.l.size(); i += (size_t) size)
        c.process (a.l.data() + i, a.r.data() + i, (int) std::min ((size_t) size, a.l.size() - i), p);
    return a;
}
static double tone (const Buffer& x, double hz, double from, double to)
{
    std::complex<double> s; double w = 0; const auto a = (size_t) (from * sr), b = (size_t) (to * sr);
    for (size_t i = a; i < b && i < x.size(); ++i)
    {
        const double win = 0.5 - 0.5 * std::cos (6.283185307 * (double) (i - a) / (double) (b - a));
        s += (double) x[i] * win * std::polar (1.0, -6.283185307179586 * hz * (double) i / sr); w += win;
    }
    return 2.0 * std::abs (s) / w;
}
static double db (double x) { return 20.0 * std::log10 (std::max (x, 1e-12)); }
static double rms (const Buffer& x, double from, double to)
{
    double s = 0; size_t n = 0;
    for (auto i = (size_t) (from * sr); i < (size_t) (to * sr) && i < x.size(); ++i, ++n) s += (double) x[i] * x[i];
    return std::sqrt (s / (double) std::max<size_t> (n, 1));
}
static double peak (const Buffer& x) { double m = 0; for (float v : x) m = std::isfinite (v) ? std::max (m, (double) std::abs (v)) : 1e9; return m; }

int main()
{
    {
        const auto in = sine (1000, 0.3); const auto out = run ({}, in);
        double e = 0; for (size_t i = 2000; i < in.l.size(); ++i) e = std::max (e, (double) std::abs (out.l[i] - in.l[i - fx::Chain::latency]));
        check (e < 1e-6, "Todo apagado: la señal pasa intacta", e);
    }
    {
        fx::Params p; p.dist.on = true; p.dist.drive = 0.0f; p.dist.mix = 0.5f;
        const auto in = sine (1000, 0.5, 0.01), out = run (p, in);
        check (std::abs (db (tone (out.l, 1000, 0.1, 0.5) / 0.01)) < 0.1, "Distorsion al minimo: ni sube ni se cancela (dB)", db (tone (out.l, 1000, 0.1, 0.5) / 0.01));
        p.dist.mix = 1.0f; const auto top = run (p, sine (15000, 0.5, 0.01));
        check (db (tone (top.l, 15000, 0.1, 0.5) / 0.01) > -1.0, "La distorsion conserva los agudos, 15 kHz (dB)", db (tone (top.l, 15000, 0.1, 0.5) / 0.01));
        p.dist.drive = 0.4f;
        const double f = 5000, lvl = tone (run (p, sine (f, 0.6)).l, f, 0.1, 0.6);
        double worst = -200; const auto x = run (p, sine (f, 0.6));
        for (double alias : { 13000.0, 3000.0, 7000.0, 17000.0 }) worst = std::max (worst, db (tone (x.l, alias, 0.1, 0.6) / lvl));  // 35k, 45k, 55k, 65k reflejados
        check (worst < -50, "Aliasing de la distorsion (dB)", worst);
    }
    {
        fx::Params p; p.eq.on = true; p.eq.low = 9; p.eq.mid = -9; p.eq.midHz = 1000; p.eq.high = 6;
        auto g = [&p] (double hz) { return db (tone (run (p, sine (hz, 0.8, 0.1)).l, hz, 0.2, 0.8) / 0.1); };
        check (std::abs (g (30) - 9) < 1, "EQ graves +9 dB", g (30));
        check (std::abs (g (1000) + 9) < 1, "EQ medios -9 dB", g (1000));
        check (std::abs (g (16000) - 6) < 1, "EQ agudos +6 dB", g (16000));
    }
    {
        fx::Params p; p.comp.on = true; p.comp.threshold = -20; p.comp.ratio = 4; p.comp.attackMs = 0.1f; p.comp.releaseMs = 1000;
        const double g = db (tone (run (p, sine (1000, 1.5, 1.0)).l, 1000, 1.0, 1.5));
        check (std::abs (g + 15) < 1, "Compresor 4:1 con umbral -20: baja 15 dB", g);
        const double q = db (tone (run (p, sine (1000, 0.6, 0.03)).l, 1000, 0.2, 0.6) / 0.03);
        check (std::abs (q) < 0.05, "Compresor: por debajo del umbral no toca nada", q);
    }
    {
        fx::Params p; p.chorus.on = true; p.chorus.mix = 1; auto a = run (p, sine (440, 2));
        double d = 0; for (size_t i = 0; i < a.l.size(); ++i) d += std::abs (a.l[i] - a.r[i]);
        check (d / (double) a.l.size() > 0.05 && peak (a.l) < 1.2, "El chorus abre el estereo sin subir de mas", peak (a.l));
    }
    {
        fx::Params p; p.delay.on = true; p.delay.seconds = 0.2f; p.delay.feedback = 0.5f; p.delay.tone = 1; p.delay.mix = 1; p.delay.pingPong = true;
        const auto a = run (p, impulse (1.2));
        auto at = [&a] (double t, bool left) { return rms (left ? a.l : a.r, 0.1 + t - 0.002, 0.1 + t + 0.004); };
        check (at (0.2, true) > 20 * at (0.2, false) && at (0.4, false) > 20 * at (0.4, true), "Ping-pong: izquierda, luego derecha", at (0.2, true));
        check (std::abs (at (0.4, false) / at (0.2, true) - 0.5) < 0.06, "Cada eco baja segun el feedback", at (0.4, false) / at (0.2, true));
        p.delay.feedback = 0.95f; p.delay.seconds = 0.01f;
        check (peak (run (p, sine (300, 6)).l) < 20, "Feedback maximo no se descontrola", peak (run (p, sine (300, 6)).l));
    }
    {
        fx::Params p; p.reverb.on = true; p.reverb.mix = 1; p.reverb.damping = 0;
        for (float decay : { 1.0f, 4.0f })
        {
            p.reverb.decay = decay; const auto a = run (p, impulse (decay + 1.0));
            const double drop = db (rms (a.l, 0.1 + 0.25 * decay, 0.1 + 0.35 * decay) / rms (a.l, 0.1 + 0.75 * decay, 0.1 + 0.85 * decay));
            check (std::abs (drop - 30) < 6, "Reverb: cae 30 dB en media duracion", drop);
        }
        p.reverb.decay = 20; p.reverb.size = 1; const auto a = run (p, sine (220, 12));
        check (peak (a.l) < 6, "Reverb maxima estable", peak (a.l));
        double lr = 0, ll = 0, rr = 0; for (size_t i = 48000; i < a.l.size(); ++i) { lr += a.l[i] * a.r[i]; ll += a.l[i] * a.l[i]; rr += a.r[i] * a.r[i]; }
        const auto t = run (p, impulse (2)); lr = ll = rr = 0;
        for (size_t i = 9600; i < t.l.size(); ++i) { lr += t.l[i] * t.r[i]; ll += t.l[i] * t.l[i]; rr += t.r[i] * t.r[i]; }
        check (std::abs (lr / std::sqrt (ll * rr)) < 0.3 && std::abs (db (std::sqrt (ll / rr))) < 2, "Reverb ancha y equilibrada", lr / std::sqrt (ll * rr));
    }
    {
        // Encender y apagar no debe dar chasquidos.
        fx::Params on; on.dist.on = on.eq.on = on.comp.on = on.chorus.on = on.delay.on = on.reverb.on = true; on.eq.low = 6; on.dist.drive = 0.0f;
        auto a = sine (100, 1.0, 0.3); fx::Chain c; c.prepare (sr);
        for (size_t i = 0, k = 0; i < a.l.size(); i += 480, ++k) c.process (a.l.data() + i, a.r.data() + i, 480, (k / 10) % 2 ? on : fx::Params {});
        double step = 0; for (size_t i = 100; i < a.l.size(); ++i) step = std::max (step, (double) std::abs (a.l[i] - a.l[i - 1]));
        check (step < 0.04, "Encender y apagar sin chasquidos (salto maximo)", step);

        auto b = sine (200, 10.0, 0.3); const auto t0 = std::chrono::steady_clock::now(); b = run (on, b);
        const double cpu = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count() * 10;
        check (cpu < 30, "CPU con los seis efectos a la vez (%)", cpu);
    }
    std::printf (failures == 0 ? "\nTodas las pruebas pasan.\n" : "\n%d pruebas fallan.\n", failures);
    return failures == 0 ? 0 : 1;
}
