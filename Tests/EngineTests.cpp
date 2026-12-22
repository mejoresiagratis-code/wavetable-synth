// Pruebas automáticas del motor de sonido, sin FL Studio ni JUCE.
#include "../Source/SynthEngine.h"
#include <chrono>
#include <complex>
#include <cstdio>
#include <memory>

using namespace synth;

static int failures = 0;
static void check (bool ok, const char* what, double value)
{
    std::printf ("%s  %-62s %.5g\n", ok ? "OK   " : "FALLO", what, value);
    if (! ok) ++failures;
}

constexpr double sr = 48000.0;
struct Audio { std::vector<float> l, r; };

static const WavetableBank& bank() { static const auto b = std::make_unique<WavetableBank>(); return *b; }

static void add (Engine& e, Audio& a, double seconds, int block = 480)
{
    for (int left = (int) (seconds * sr); left > 0; left -= block)
    {
        const int n = std::min (block, left);
        const auto start = a.l.size();
        a.l.resize (start + (size_t) n); a.r.resize (start + (size_t) n);
        e.render (a.l.data() + start, a.r.data() + start, n);
    }
}

static Params basic()
{
    Params p;
    p.osc[0].level = 1.0f;
    p.gain = 0.5f;
    p.env[0] = { 0.002f, 0.1f, 1.0f, 0.05f };
    return p;
}

static Audio play (const Params& p, int note, double seconds)
{
    Engine e (bank());
    e.setParams (p); e.prepare (sr); e.setParams (p);
    e.noteOn (note, 1.0f);
    Audio a; add (e, a, seconds);
    return a;
}

static double peak (const std::vector<float>& x, size_t from = 0)
{
    double m = 0;
    for (size_t i = from; i < x.size(); ++i) m = std::isfinite (x[i]) ? std::max (m, (double) std::abs (x[i])) : 1e9;
    return m;
}

static double rms (const std::vector<float>& x, double from, double to)
{
    double s = 0; const auto a = (size_t) (from * sr), b = std::min (x.size(), (size_t) (to * sr));
    for (size_t i = a; i < b; ++i) s += (double) x[i] * x[i];
    return std::sqrt (s / (double) (b - a));
}

// Amplitud a una frecuencia concreta, con ventana Hann.
static double toneLevel (const std::vector<float>& x, double hz, double from, double to)
{
    std::complex<double> s; double w = 0;
    const auto a = (size_t) (from * sr), b = std::min (x.size(), (size_t) (to * sr));
    for (size_t i = a; i < b; ++i)
    {
        const double win = 0.5 - 0.5 * std::cos (6.283185307 * (double) (i - a) / (double) (b - a));
        s += (double) x[i] * win * std::polar (1.0, -6.283185307 * hz * (double) i / sr);
        w += win;
    }
    return 2.0 * std::abs (s) / w;
}
static double db (double x) { return 20.0 * std::log10 (std::max (x, 1e-12)); }

// Frecuencia por cruces por cero (solo vale para senos).
static double sineHz (const std::vector<float>& x, double from, double to)
{
    double first = -1, last = -1; int n = 0;
    for (auto i = (size_t) (from * sr) + 1; i < std::min (x.size(), (size_t) (to * sr)); ++i)
        if (x[i - 1] < 0 && x[i] >= 0)
        {
            const double t = (double) i - x[i] / (x[i] - x[i - 1]);
            if (first < 0) first = t; else ++n;
            last = t;
        }
    return n > 0 ? n * sr / (last - first) : 0;
}

static double maxStep (const std::vector<float>& x, double from, double to)
{
    double m = 0;
    for (auto i = (size_t) (from * sr) + 1; i < std::min (x.size(), (size_t) (to * sr)); ++i)
        m = std::max (m, (double) std::abs (x[i] - x[i - 1]));
    return m;
}

int main()
{
    {
        auto a = play (basic(), 69, 1.0);
        check (std::abs (sineHz (a.l, 0.2, 0.9) - 440.0) < 0.05, "La4 suena a 440 Hz", sineHz (a.l, 0.2, 0.9));
        check (peak (a.l) > 0.4 && peak (a.l) < 0.5, "Volumen de una nota", peak (a.l));
    }
    {
        auto p = basic(); p.osc[0].position = 2.0f / 3.0f;   // sierra
        double worst = -200;
        for (int note : { 60, 84, 96, 103, 115 })
        {
            auto a = play (p, note, 1.0);
            const double f = 440.0 * std::exp2 ((note - 69) / 12.0), base = toneLevel (a.l, f, 0.3, 0.9);
            for (int h = 2; h < 60; ++h)     // armónicos que se reflejarían en Nyquist
            {
                const double hf = f * h; if (hf < sr / 2 || hf > sr) continue;
                const double alias = sr - hf;
                if (std::abs (std::remainder (alias, f)) < 15) continue;
                worst = std::max (worst, db (toneLevel (a.l, alias, 0.3, 0.9) / base));
            }
        }
        check (worst < -80, "Aliasing de la sierra (dB)", worst);
    }
    {
        auto p = basic(); p.osc[0].position = 0.66f; p.osc[0].unison = 7; p.osc[0].detune = 0.4f; p.osc[0].width = 1.0f;
        auto a = play (p, 57, 1.0);
        double diff = 0; for (size_t i = 0; i < a.l.size(); ++i) diff += std::abs (a.l[i] - a.r[i]);
        check (diff / (double) a.l.size() > 0.02, "El unison abre el estereo", diff / (double) a.l.size());
        p.osc[0].width = 0.0f; a = play (p, 57, 0.5);
        diff = 0; for (size_t i = 0; i < a.l.size(); ++i) diff += std::abs (a.l[i] - a.r[i]);
        check (diff / (double) a.l.size() < 1e-6, "Width 0 deja el unison en mono", diff);
    }
    {
        auto p = basic(); p.osc[0].level = 0.0f; p.osc[1].level = 1.0f; p.osc[1].tune = 7.0f;
        check (std::abs (sineHz (play (p, 57, 1.0).l, 0.2, 0.9) - 329.63) < 0.1, "Oscilador B afinado +7", sineHz (play (p, 57, 1.0).l, 0.2, 0.9));
        p.osc[1].level = 0.0f; p.subLevel = 1.0f;
        check (std::abs (sineHz (play (p, 57, 1.0).l, 0.2, 0.9) - 110.0) < 0.05, "Sub una octava abajo", sineHz (play (p, 57, 1.0).l, 0.2, 0.9));
        p.subLevel = 0.0f; p.noiseLevel = 1.0f;
        check (rms (play (p, 57, 0.5).l, 0.1, 0.5) > 0.1, "El ruido suena", rms (play (p, 57, 0.5).l, 0.1, 0.5));
    }
    {
        // Respuesta del filtro: seno a 4 kHz con el corte en 1 kHz.
        const int note = 107; const double f = 440.0 * std::exp2 ((note - 69) / 12.0);
        auto p = basic(); const double dry = toneLevel (play (p, note, 0.6).l, f, 0.2, 0.6);
        p.filterOn = true; p.cutoffHz = 1000.0f;
        p.filterType = FilterType::lp12; double r = db (toneLevel (play (p, note, 0.6).l, f, 0.2, 0.6) / dry);
        check (r < -22 && r > -27, "Paso bajo 12 a dos octavas (dB)", r);
        p.filterType = FilterType::lp24; r = db (toneLevel (play (p, note, 0.6).l, f, 0.2, 0.6) / dry);
        check (r < -45 && r > -54, "Paso bajo 24 a dos octavas (dB)", r);
        p.filterType = FilterType::hp24; r = db (toneLevel (play (p, note, 0.6).l, f, 0.2, 0.6) / dry);
        check (std::abs (r) < 0.5, "Paso alto 24 deja pasar agudos (dB)", r);
        p.filterType = FilterType::bp12; p.cutoffHz = (float) f; r = db (toneLevel (play (p, note, 0.6).l, f, 0.2, 0.6) / dry);
        check (std::abs (r) < 0.5, "Paso banda en su centro (dB)", r);
        p.filterType = FilterType::notch; r = db (toneLevel (play (p, note, 0.6).l, f, 0.2, 0.6) / dry);
        check (r < -30, "Notch en su centro (dB)", r);
    }
    {
        // Filtro al límite: resonancia máxima, drive y modulación rápida.
        double worst = 0;
        for (int type = 0; type < 6; ++type)
        {
            auto p = basic(); p.osc[0].position = 1.0f; p.filterOn = true; p.filterType = (FilterType) type;
            p.cutoffHz = 800; p.resonance = 1.0f; p.drive = 1.0f; p.lfo[0].rateHz = 30.0f; p.lfo[0].shape = LfoShape::square;
            p.mod[0] = { ModSource::lfo1, ModDest::cutoff, 1.0f };
            worst = std::max (worst, peak (play (p, 40, 2.0).l));
        }
        check (worst < 20, "El filtro no se descontrola (pico)", worst);
        auto p = basic(); p.filterOn = true; p.cutoffHz = 440; p.resonance = 1.0f;
        const double r = db (peak (play (p, 69, 1.0).l) / 0.45);
        check (r > 12 && r < 24, "Resonancia maxima: realce con limite (dB)", r);
    }
    {
        auto p = basic(); p.osc[0].position = 2.0f / 3.0f; p.filterOn = true; p.cutoffHz = 150; p.filterEnv = 0.8f;
        p.env[1] = { 0.001f, 0.3f, 0.0f, 0.1f };
        auto a = play (p, 45, 1.0);
        const double r = db (toneLevel (a.l, 1100, 0.0, 0.08) / toneLevel (a.l, 1100, 0.7, 1.0));
        check (r > 20, "Env 2 abre y cierra el filtro (dB)", r);
    }
    {
        // Matriz: LFO a volumen y a afinación.
        auto p = basic(); p.osc[0].level = 0.5f; p.lfo[0].shape = LfoShape::square; p.lfo[0].rateHz = 2.0f;
        p.mod[0] = { ModSource::lfo1, ModDest::levelA, 0.5f };
        auto a = play (p, 69, 0.5);
        check (rms (a.l, 0.05, 0.24) > 0.3 && rms (a.l, 0.3, 0.49) < 1e-3, "LFO sobre volumen: mitad si, mitad no", rms (a.l, 0.3, 0.49));
        p = basic(); p.lfo[0] = { LfoShape::square, 2.0f, true, 0.0f };
        p.mod[0] = { ModSource::lfo1, ModDest::pitchAll, std::sqrt (0.5f) };
        a = play (p, 69, 0.5);
        check (std::abs (sineHz (a.l, 0.02, 0.24) - 880) < 1 && std::abs (sineHz (a.l, 0.27, 0.49) - 220) < 1, "LFO sobre afinacion: +-12 semitonos", sineHz (a.l, 0.02, 0.24));
        p.lfo[0].beats = 1.0f; p.bpm = 60.0;   // un ciclo por segundo
        a = play (p, 69, 1.0);
        check (std::abs (sineHz (a.l, 0.3, 0.48) - 880) < 1 && std::abs (sineHz (a.l, 0.55, 0.95) - 220) < 1, "LFO sincronizado al tempo", sineHz (a.l, 0.3, 0.48));
    }
    {
        // Mono, legato y glide.
        auto p = basic(); p.mode = VoiceMode::legato;
        Engine e (bank()); e.setParams (p); e.prepare (sr); e.setParams (p);
        Audio a; e.noteOn (57, 1); add (e, a, 0.3); e.noteOn (69, 1); add (e, a, 0.3);
        check (e.activeVoices() == 1, "Legato usa una sola voz", e.activeVoices());
        check (std::abs (sineHz (a.l, 0.35, 0.6) - 440) < 0.5, "Legato pasa a la nota nueva", sineHz (a.l, 0.35, 0.6));
        e.noteOff (69); add (e, a, 0.3);
        check (std::abs (sineHz (a.l, 0.65, 0.9) - 220) < 0.5, "Al soltar vuelve a la nota pulsada", sineHz (a.l, 0.65, 0.9));
        e.noteOff (57); add (e, a, 0.3);
        check (e.activeVoices() == 0 && rms (a.l, 1.1, 1.2) == 0, "Al soltar todo, silencio", e.activeVoices());

        p.mode = VoiceMode::mono; p.glide = 0.4f; p.env[0].attack = 0.001f;
        Engine g (bank()); g.setParams (p); g.prepare (sr); g.setParams (p);
        Audio b; g.noteOn (57, 1); add (g, b, 0.2); g.noteOn (69, 1); add (g, b, 0.7);
        const double mid = sineHz (b.l, 0.38, 0.42);
        check (mid > 295 && mid < 327, "Glide: a mitad de camino (311 Hz)", mid);
        check (std::abs (sineHz (b.l, 0.65, 0.9) - 440) < 0.5, "Glide: llega a la nota", sineHz (b.l, 0.65, 0.9));
    }
    {
        // Pedal, muchas notas y robo de voces sin colgarse.
        auto p = basic();
        Engine e (bank()); e.setParams (p); e.prepare (sr); e.setParams (p);
        Audio a; e.setSustainPedal (true); e.noteOn (60, 1); e.noteOff (60); add (e, a, 0.3);
        check (e.activeVoices() == 1, "El pedal mantiene la nota", e.activeVoices());
        e.setSustainPedal (false); add (e, a, 0.3);
        check (e.activeVoices() == 0, "Al soltar el pedal, para", e.activeVoices());
        for (int n = 30; n < 90; ++n) { e.noteOn (n, 0.8f); add (e, a, 0.003, 7); }
        check (e.activeVoices() == numVoices, "Maximo de voces", e.activeVoices());
        for (int n = 30; n < 90; ++n) e.noteOff (n);
        add (e, a, 0.5);
        check (e.activeVoices() == 0, "No quedan notas colgadas", e.activeVoices());
    }
    {
        // Mover volumen de golpe no debe dar chasquidos.
        auto p = basic();
        Engine e (bank()); e.setParams (p); e.prepare (sr); e.setParams (p);
        Audio a; e.noteOn (45, 1); add (e, a, 0.3);
        p.osc[0].level = 0.0f; e.setParams (p); add (e, a, 0.2);
        const double normal = maxStep (a.l, 0.1, 0.29), change = maxStep (a.l, 0.29, 0.5);
        check (change < normal * 1.5, "Cambio de volumen sin chasquido", change / normal);
    }
    {
        // El peor caso: 16 voces, dos osciladores con 16 de unison, y filtro.
        auto p = basic(); p.gain = 0.05f; p.filterOn = true; p.cutoffHz = 3000; p.drive = 0.5f; p.subLevel = p.noiseLevel = 0.5f;
        for (auto& o : p.osc) { o.level = 1; o.unison = 16; o.position = 0.5f; }
        for (int uni : { 1, 7, 16 })
        {
            for (auto& o : p.osc) o.unison = uni;
            const int voices = uni == 16 ? 16 : 8;
            Engine e (bank()); e.setParams (p); e.prepare (sr); e.setParams (p);
            for (int i = 0; i < voices; ++i) e.noteOn (40 + i * 2, 1);
            Audio a; a.l.reserve (200000); a.r.reserve (200000);
            const auto t0 = std::chrono::steady_clock::now();
            add (e, a, 2.0);
            const double cpu = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count() / 2.0 * 100.0;
            std::printf ("INFO   CPU de un nucleo: %2d voces, 2 osciladores, unison %-2d       %.1f %%\n", voices, uni, cpu);
            if (uni == 16) check (cpu < 100 && peak (a.l) < 1e8, "El peor caso va en tiempo real (%)", cpu);
        }
    }

    std::printf (failures == 0 ? "\nTodas las pruebas pasan.\n" : "\n%d pruebas fallan.\n", failures);
    return failures == 0 ? 0 : 1;
}
