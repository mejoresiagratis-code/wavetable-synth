// Pruebas del arpegiador y del secuenciador: qué nota suena y en qué muestra exacta.
#include "../Source/PatternPlayer.h"
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

using namespace pattern;

static int failures = 0;
static void check (bool ok, const char* what, const std::string& detail = {})
{
    std::printf ("%s  %s%s%s\n", ok ? "OK   " : "FALLO", what, ok || detail.empty() ? "" : ": ", ok ? "" : detail.c_str());
    if (! ok) ++failures;
}

static const WavetableBank& bank() { static const auto b = std::make_unique<WavetableBank>(); return *b; }

constexpr double sr = 48000.0;   // a 120 bpm, un paso de 1/16 dura 6000 muestras
constexpr int step16 = 6000;

struct Rig
{
    synth::Engine engine { bank() };
    Player player;
    Params params;
    Pattern pat;
    double ppq = 0.0;
    bool songPlaying = false;
    long now = 0;
    std::vector<float> l, r;

    Rig()
    {
        synth::Params p;
        p.osc[0].level = 1.0f;
        p.gain = 0.5f;
        p.env[0] = { 0.001f, 0.1f, 1.0f, 0.001f };
        engine.setParams (p); engine.prepare (sr); engine.setParams (p);
        player.prepare (sr);
        params.on = true;
        params.gate = 1.0f;
        pat = Pattern();
        pat.steps = 4;
    }

    void run (int samples, int block = 512)
    {
        while (samples > 0)
        {
            const int n = std::min (samples, block);
            player.setParams (params, pat, 120.0, engine);
            player.setSongPosition (songPlaying, ppq, engine);
            for (int done = 0; done < n;)
            {
                const int k = player.advance (n - done, engine);
                const auto at = l.size();
                l.resize (at + (size_t) k); r.resize (at + (size_t) k);
                engine.render (l.data() + at, r.data() + at, k);
                done += k;
            }
            if (songPlaying) ppq += n * 120.0 / 60.0 / sr;
            samples -= n;
        }
    }

    void on (int note, float v = 1.0f) { player.setParams (params, pat, 120.0, engine); player.noteOn (note, v, engine); }
    void off (int note) { player.noteOff (note, engine); }

    // Nota MIDI que suena entre dos muestras (0 = silencio), por cruces por cero de un seno.
    int noteAt (long from, long to) const
    {
        double first = -1, last = -1; int n = 0; float peak = 0;
        for (long i = from + 1; i < to; ++i)
        {
            const float a = l[(size_t) i - 1], b = l[(size_t) i];
            peak = std::max (peak, std::abs (b));
            if (a < 0 && b >= 0)
            {
                const double t = (double) i - b / (b - a);
                if (first < 0) first = t; else ++n;
                last = t;
            }
        }
        if (peak < 0.01f || n == 0) return 0;
        return (int) std::lround (69.0 + 12.0 * std::log2 (n * sr / (last - first) / 440.0));
    }

    std::string steps (int count, double offset = 0.0) const
    {
        std::string s;
        for (int i = 0; i < count; ++i)
        {
            const long a = (long) ((i + offset) * step16);
            s += std::to_string (noteAt (a + 600, a + 3600)) + " ";
        }
        return s;
    }

    // Primera muestra con sonido a partir de una posición.
    long onset (long from) const
    {
        for (auto i = (size_t) from; i < l.size(); ++i) if (std::abs (l[i]) > 1.0e-5f) return (long) i;
        return -1;
    }
};

static void expect (const Rig& rig, int count, const std::string& wanted, const char* what, double offset = 0.0)
{
    const auto got = rig.steps (count, offset);
    check (got == wanted, what, got);
}

int main()
{
    for (int block : { 512, 64, 6000, 333 })
    {
        Rig t;
        t.pat.step[0] = { true, 0, 1.0f, 0.5f, false };
        t.pat.step[2] = { true, 12, 1.0f, 0.5f, false };
        t.on (69); t.run (step16 * 8, block);
        expect (t, 8, "69 0 81 0 69 0 81 0 ", ("Patron de 4 pasos, bloque de " + std::to_string (block)).c_str());
        const long second = t.onset (step16 + 600);
        check (std::abs (second - 2 * step16) <= 2, "El paso empieza en su muestra exacta", std::to_string (second));
        check (t.noteAt (3400, 5900) == 0, "La duracion corta la nota a mitad del paso");
    }
    {
        Rig t;
        t.params.mode = Mode::arp; t.params.octaves = 2;
        auto play = [&] (Direction d) { Rig q; q.params = t.params; q.params.direction = d; q.on (76); q.on (69); q.on (72); q.run (step16 * 12); return q; };
        expect (play (Direction::up),       7, "69 72 76 81 84 88 69 ", "Arpegio hacia arriba");
        expect (play (Direction::down),     7, "88 84 81 76 72 69 88 ", "Arpegio hacia abajo");
        expect (play (Direction::upDown),  11, "69 72 76 81 84 88 84 81 76 72 69 ", "Arpegio arriba y abajo");
        expect (play (Direction::asPlayed), 7, "76 69 72 88 81 84 76 ", "Arpegio en el orden tocado");
        auto one = Rig(); one.params = t.params; one.params.octaves = 1; one.params.direction = Direction::upDown;
        one.on (69); one.run (step16 * 3);
        expect (one, 3, "69 69 69 ", "Arpegio con una sola nota");
        auto random = play (Direction::random);
        bool valid = true;
        for (int i = 0; i < 12; ++i) { const int n = random.noteAt (i * step16 + 600, i * step16 + 3600); const int d = (n - 69) % 12; valid = valid && n >= 69 && n <= 88 && (d == 0 || d == 3 || d == 7); }
        check (valid, "Arpegio al azar: solo notas del acorde", random.steps (12));
        Rig c; c.params.mode = Mode::arp; c.params.direction = Direction::chord; c.on (60); c.on (64); c.on (67); c.run (3000);
        check (c.engine.activeVoices() == 3, "Chord toca el acorde entero");
    }
    {
        Rig t;
        t.pat.step[0] = { true, 0, 1.0f, 0.3f, true };
        t.pat.step[1] = { true, 0, 1.0f, 0.5f, false };
        t.on (69); t.run (step16 * 4);
        float low = 1.0f;
        for (int i = 5000; i < 7000; i += 100) { float p = 0; for (int j = 0; j < 220; ++j) p = std::max (p, std::abs (t.l[(size_t) (i + j)])); low = std::min (low, p); }
        check (low > 0.4f && t.noteAt (9500, 11900) == 0, "La ligadura une dos pasos iguales sin corte");

        Rig g;
        auto p = synth::Params(); p.osc[0].level = 1.0f; p.gain = 0.5f; p.mode = synth::VoiceMode::legato; p.glide = 0.05f; p.env[0] = { 0.001f, 0.1f, 1.0f, 0.001f };
        g.engine.setParams (p);
        g.pat.step[0] = { true, 0, 1.0f, 1.0f, true }; g.pat.step[1] = { true, 12, 1.0f, 1.0f, false };
        g.on (57); g.run (step16 * 2);
        const int middle = g.noteAt (step16 + 700, step16 + 1700);
        check (middle > 58 && middle < 68, "Ligar notas distintas desliza con Legato y Glide", std::to_string (middle));
        check (g.noteAt (step16 + 3000, step16 + 5500) == 69, "Y llega a la nota nueva");
    }
    {
        Rig t;
        for (auto& s : t.pat.step) s = { true, 0, 1.0f, 0.5f, false };
        t.params.swing = 0.5f;
        t.on (69); t.run (step16 * 4);
        const long second = t.onset (step16 - 300), third = t.onset (2 * step16 - 100);
        check (std::abs (second - step16 * 3 / 2) <= 2 && std::abs (third - 2 * step16) <= 400, "Swing retrasa los pasos pares", std::to_string (second) + " " + std::to_string (third));
    }
    {
        Rig t;
        for (auto& s : t.pat.step) s = { true, 0, 1.0f, 0.5f, false };
        t.on (69); t.run (step16 + 1000); t.off (69); t.run (step16 * 2);
        check (t.noteAt (step16 * 2, step16 * 3) == 0 && t.engine.activeVoices() == 0, "Al soltar, para");
        check (t.player.playingStep() == -1, "Sin teclas no marca ningun paso");

        Rig h; h.pat = t.pat; h.params.hold = true;
        h.on (69); h.run (3000); h.off (69); h.run (step16 * 3 - 3000);
        expect (h, 3, "69 69 69 ", "Hold sigue al soltar");
        h.on (81); h.run (step16 * 2);
        expect (h, 2, "81 81 ", "Con Hold, una tecla nueva sustituye a la anterior", 3.0);
        h.off (81); h.params.hold = false; h.run (step16);
        check (h.engine.activeVoices() == 0, "Al quitar Hold, para");

        Rig d; d.pat = t.pat; d.on (69); d.player.setPedal (true, d.engine); d.off (69); d.run (step16 * 2);
        expect (d, 2, "69 69 ", "El pedal mantiene el patron");
        d.player.setPedal (false, d.engine); d.run (1000);
        check (d.engine.activeVoices() == 0, "Al soltar el pedal, para");
    }
    {
        // Con la canción en marcha y sin Restart, el paso sale del compás.
        Rig t; t.params.restart = false; t.songPlaying = true; t.ppq = 0.5;
        for (int i = 0; i < 4; ++i) t.pat.step[(size_t) i] = { true, i, 1.0f, 0.5f, false };
        t.run (512); t.player.setSongPosition (true, t.ppq, t.engine);
        t.on (69); t.run (step16 * 6 - 512);
        const auto got = t.steps (5, 512.0 / step16);
        check (t.noteAt (700, 2900) == 71 && t.noteAt (step16 + 700, step16 + 2900) == 72 && t.noteAt (2 * step16 + 700, 2 * step16 + 2900) == 69,
               "Sigue el compas y no pierde una nota que llega algo tarde", got);
        t.ppq = 8.0; const auto size = (long) t.l.size(); t.run (step16);
        check (t.noteAt (size + 600, size + 2900) == 69 && t.engine.activeVoices() <= 1, "Al volver atras en la cancion se recoloca", std::to_string (t.noteAt (size + 600, size + 2900)));
        t.songPlaying = false; t.run (step16 * 3);
        check (t.engine.activeVoices() <= 1, "Al parar la cancion no se acumulan notas");
    }
    {
        // Cambiarlo todo a la vez mientras suena: nada colgado.
        Rig t; synth::Random rng;
        for (int i = 0; i < 4000; ++i)
        {
            const auto x = rng.next();
            switch (x % 12)
            {
                case 0: case 1: t.on ((int) (x >> 8) % 128, 0.8f); break;
                case 2: case 3: t.off ((int) (x >> 8) % 128); break;
                case 4: t.params.on = (x >> 9) % 4 != 0; break;
                case 5: t.params.mode = (Mode) ((x >> 9) % 2); t.params.direction = (Direction) ((x >> 10) % 6); t.params.octaves = 1 + (int) ((x >> 14) % 4); break;
                case 6: t.params.stepBeats = ((x >> 9) % 2) ? 0.125 : 1.0 / 6.0; t.params.swing = (float) ((x >> 12) % 4) * 0.25f; break;
                case 7: t.params.hold = (x >> 9) % 2; t.params.restart = (x >> 10) % 2; break;
                case 8: t.songPlaying = (x >> 9) % 2; if ((x >> 11) % 4 == 0) t.ppq = (double) ((x >> 13) % 64) - 8.0; break;
                case 9: for (auto& s : t.pat.step) { const auto y = rng.next(); s = { (y & 3) != 0, (int) ((y >> 4) % 49) - 24, 0.7f, 0.05f + (float) ((y >> 12) % 20) * 0.05f, (y >> 20) % 5 == 0 }; } t.pat.steps = 1 + (int) ((x >> 9) % 32); break;
                case 10: t.player.setPedal ((x >> 9) % 2, t.engine); break;
                default: t.run (1 + (int) ((x >> 8) % 700));
            }
        }
        t.player.setPedal (false, t.engine); t.params.hold = false; t.run (64);
        for (int n = 0; n < 128; ++n) t.off (n);
        t.run (4000);
        check (t.engine.activeVoices() == 0, "4000 cambios al azar y ninguna nota colgada", std::to_string (t.engine.activeVoices()));
        bool finite = true; for (float x : t.l) finite = finite && std::isfinite (x) && std::abs (x) < 20.0f;
        check (finite, "Y el sonido no se descontrola");
    }

    std::printf (failures == 0 ? "\nTodas las pruebas pasan.\n" : "\n%d pruebas fallan.\n", failures);
    return failures == 0 ? 0 : 1;
}
