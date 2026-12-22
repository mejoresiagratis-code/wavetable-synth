#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include "SynthEngine.h"

// Arpegiador y secuenciador por pasos. Recibe las teclas y decide qué notas tocan el motor.
// No depende de JUCE, para poder probarlo por separado.
namespace pattern
{

constexpr int maxSteps = 32;
constexpr int numSlots = 8;

struct Step
{
    bool on = false;
    int pitch = 0;           // semitonos respecto a la tecla, -24..24
    float velocity = 0.8f;   // 0..1
    float length = 0.8f;     // parte del paso que suena
    bool tie = false;        // se une con el paso siguiente

    bool operator== (const Step& o) const
    {
        return on == o.on && pitch == o.pitch && velocity == o.velocity && length == o.length && tie == o.tie;
    }
};

struct Pattern
{
    int steps = 16;
    std::array<Step, maxSteps> step {};
    bool operator== (const Pattern& o) const { return steps == o.steps && step == o.step; }
};

using Bank = std::array<Pattern, numSlots>;

enum class Mode { arp, pattern };
enum class Direction { up, down, upDown, asPlayed, random, chord };

struct Params
{
    bool on = false;
    Mode mode = Mode::pattern;
    Direction direction = Direction::up;
    int octaves = 2;
    double stepBeats = 0.25;   // duración de un paso en negras
    float swing = 0.0f;        // retraso de los pasos pares, en partes de un paso
    float gate = 0.8f;
    bool hold = false;
    bool restart = true;       // cada acorde nuevo empieza por el primer paso
};

class Player
{
public:
    void prepare (double sr) { sampleRate = sr; reset(); }

    void reset()
    {
        numKeys = numSounding = 0;
        pedal = running = false;
        position = 0.0;
        nextStep = 0;
        currentStep = -1;
    }

    void setParams (const Params& p, const Pattern& pat, double tempo, synth::Engine& engine)
    {
        if (p.on != params.on)
        {
            engine.releaseAll();
            const bool keepPedal = pedal;
            reset();
            pedal = keepPedal;
            engine.setSustainPedal (p.on ? false : pedal);
        }
        const bool gridChanged = p.stepBeats != params.stepBeats || p.swing != params.swing;
        params = p;
        current = &pat;
        beatsPerSample = std::max (1.0, tempo) / 60.0 / sampleRate;
        if (gridChanged && running) nextStep = firstStepFrom (position);
        if (! latching()) dropReleasedKeys (engine);
    }

    // Se llama al principio de cada bloque. Con la canción en marcha y Restart apagado, el patrón sigue su compás.
    void setSongPosition (bool playing, double ppq, synth::Engine& engine)
    {
        songPlaying = playing;
        if (! playing || params.restart) return;
        const bool jumped = std::abs (ppq - position) > 0.02;
        position = ppq;
        if (jumped && running)
        {
            stopSounding (engine);
            nextStep = firstStepFrom (position - lateBy());
        }
    }

    void noteOn (int note, float velocity, synth::Engine& engine)
    {
        const bool fresh = ! anyPhysical();
        if (fresh && numKeys > 0) numKeys = 0;     // Hold: un acorde nuevo sustituye al anterior
        removeKey (note);
        if (numKeys < (int) keys.size()) keys[(size_t) numKeys++] = { note, velocity, true };

        if (! running || (fresh && params.restart))
        {
            stopSounding (engine);
            if (params.restart || ! songPlaying) { position = 0.0; nextStep = 0; }
            // Una nota que llega un poco tarde, o justo en el paso, no se lo pierde.
            else nextStep = firstStepFrom (position - lateBy());
            running = true;
        }
    }

    void noteOff (int note, synth::Engine& engine)
    {
        for (int i = 0; i < numKeys; ++i)
            if (keys[(size_t) i].note == note) keys[(size_t) i].physical = false;
        if (! latching()) dropReleasedKeys (engine);
    }

    // Con el patrón encendido, el pedal mantiene el acorde en lugar de alargar cada nota.
    void setPedal (bool down, synth::Engine& engine)
    {
        pedal = down;
        if (! latching()) dropReleasedKeys (engine);
    }

    void releaseAll (synth::Engine& engine)
    {
        numKeys = 0;
        stop (engine);
    }

    // Lanza lo que toca ahora mismo y dice cuántas muestras se pueden generar hasta lo siguiente.
    int advance (int maxSamples, synth::Engine& engine)
    {
        if (! params.on || ! running) return maxSamples;

        const double now = position + beatsPerSample * 1.0e-3;
        for (int i = numSounding; --i >= 0;)
            if (sounding[(size_t) i].end <= now) silence (i, engine);
        while (stepStart (nextStep) <= now)
            fire (nextStep++, engine);
        // Un paso atrasado puede haber terminado ya.
        double event = stepStart (nextStep);
        for (int i = 0; i < numSounding; ++i) event = std::min (event, sounding[(size_t) i].end);

        const double wait = std::ceil ((event - position) / beatsPerSample - 1.0e-3);
        const int n = (int) std::clamp (wait, 1.0, (double) maxSamples);
        position += n * beatsPerSample;
        return n;
    }

    int playingStep() const { return params.on && running ? currentStep : -1; }

private:
    struct Key { int note; float velocity; bool physical; };
    struct Sounding { int note; double end; };

    Params params;
    const Pattern* current = nullptr;
    std::array<Key, 128> keys {};
    std::array<Sounding, 160> sounding {};
    int numKeys = 0, numSounding = 0;
    bool pedal = false, running = false, songPlaying = false;
    double sampleRate = 44100.0, beatsPerSample = 1.0e-4, position = 0.0;
    int64_t nextStep = 0;
    int currentStep = -1;
    synth::Random rng;

    bool latching() const { return params.hold || pedal; }
    double lateBy() const { return params.stepBeats * 0.25; }

    bool anyPhysical() const
    {
        return std::any_of (keys.begin(), keys.begin() + numKeys, [] (const Key& k) { return k.physical; });
    }

    void removeKey (int note)
    {
        const auto end = std::remove_if (keys.begin(), keys.begin() + numKeys, [note] (const Key& k) { return k.note == note; });
        numKeys = (int) (end - keys.begin());
    }

    void dropReleasedKeys (synth::Engine& engine)
    {
        const auto end = std::remove_if (keys.begin(), keys.begin() + numKeys, [] (const Key& k) { return ! k.physical; });
        numKeys = (int) (end - keys.begin());
        if (numKeys == 0 && running) stop (engine);
    }

    void stop (synth::Engine& engine)
    {
        stopSounding (engine);
        running = false;
        currentStep = -1;
    }

    void silence (int index, synth::Engine& engine)
    {
        engine.noteOff (sounding[(size_t) index].note);
        sounding[(size_t) index] = sounding[(size_t) --numSounding];
    }

    void stopSounding (synth::Engine& engine)
    {
        while (numSounding > 0) silence (numSounding - 1, engine);
    }

    double stepStart (int64_t k) const
    {
        return ((double) k + ((k & 1) != 0 ? (double) params.swing : 0.0)) * params.stepBeats;
    }

    int64_t firstStepFrom (double beat) const
    {
        auto k = (int64_t) std::floor (beat / params.stepBeats) - 1;
        while (stepStart (k) < beat - 1.0e-6) ++k;
        return k;
    }

    static int wrap (int64_t k, int n) { return (int) (((k % n) + n) % n); }

    // Notas de un paso, sin repetidas.
    struct Notes
    {
        std::array<Key, 128> list;
        int count = 0;
        void add (int note, float velocity)
        {
            if (note < 0 || note > 127) return;
            for (int i = 0; i < count; ++i)
                if (list[(size_t) i].note == note) return;
            list[(size_t) count++] = { note, velocity, true };
        }
    };

    void arpNotes (int64_t k, Notes& out)
    {
        const int octaves = std::clamp (params.octaves, 1, 4);
        if (params.direction == Direction::chord)
        {
            for (int i = 0; i < numKeys; ++i)
                out.add (keys[(size_t) i].note + 12 * wrap (k, octaves), keys[(size_t) i].velocity);
            return;
        }

        std::array<Key, 128> order = keys;
        if (params.direction != Direction::asPlayed)
            std::sort (order.begin(), order.begin() + numKeys, [] (const Key& a, const Key& b) { return a.note < b.note; });

        const int total = numKeys * octaves;
        int i = 0;
        switch (params.direction)
        {
            case Direction::down:   i = total - 1 - wrap (k, total); break;
            case Direction::random: i = (int) (rng.next() % (uint32_t) total); break;
            case Direction::upDown:
                i = wrap (k, std::max (1, 2 * total - 2));
                if (i >= total) i = 2 * total - 2 - i;
                break;
            case Direction::up: case Direction::asPlayed: case Direction::chord: i = wrap (k, total); break;
        }
        const auto& key = order[(size_t) (i % numKeys)];
        out.add (key.note + 12 * (i / numKeys), key.velocity);
    }

    void fire (int64_t k, synth::Engine& engine)
    {
        Notes notes;
        Step step { true, 0, 1.0f, 1.0f, false };
        const int length = current != nullptr ? std::clamp (current->steps, 1, maxSteps) : 16;
        currentStep = wrap (k, length);

        if (params.mode == Mode::arp)
        {
            if (numKeys > 0) arpNotes (k, notes);
        }
        else if (current != nullptr)
        {
            step = current->step[(size_t) currentStep];
            if (step.on)
                for (int i = 0; i < numKeys; ++i)
                    notes.add (keys[(size_t) i].note + step.pitch, keys[(size_t) i].velocity * step.velocity);
        }

        const double start = stepStart (k), next = stepStart (k + 1);
        // Ligado: no termina aquí, sino cuando arranque el paso siguiente.
        const double end = step.tie ? 1.0e300
                                    : start + (next - start) * std::clamp (step.length * params.gate, 0.01f, 1.0f);

        // Lo que sigue sonando viene de un paso ligado. La misma nota continúa; las demás se
        // sueltan después de empezar las nuevas, para que Legato y Glide las unan.
        const int before = numSounding;
        std::array<bool, 160> keep {};
        for (int i = 0; i < notes.count; ++i)
        {
            const auto& n = notes.list[(size_t) i];
            int found = -1;
            for (int j = 0; j < before; ++j)
                if (sounding[(size_t) j].note == n.note) found = j;
            if (found >= 0)
            {
                keep[(size_t) found] = true;
                sounding[(size_t) found].end = end;
            }
            else if (n.velocity > 0.0f && numSounding < (int) sounding.size())
            {
                engine.noteOn (n.note, n.velocity);
                sounding[(size_t) numSounding++] = { n.note, end };
            }
        }
        for (int j = before; --j >= 0;)
            if (! keep[(size_t) j])
            {
                engine.noteOff (sounding[(size_t) j].note);
                std::copy (sounding.begin() + j + 1, sounding.begin() + numSounding, sounding.begin() + j);
                --numSounding;
            }
    }
};

//==============================================================================
// Patrones de fábrica: llenan los 8 huecos de un sonido nuevo.
struct FactoryPattern { const char* name; Pattern pattern; };

inline const std::array<FactoryPattern, numSlots>& factoryPatterns()
{
    static constexpr int rest = 99;
    auto make = [] (int steps, std::initializer_list<int> pitch, std::initializer_list<float> velocity,
                    std::initializer_list<float> length, const char* ties = "0")
    {
        Pattern p;
        p.steps = steps;
        const auto numTies = std::strlen (ties);
        for (size_t i = 0; i < p.step.size(); ++i)
        {
            const int n = pitch.begin()[i % pitch.size()];
            p.step[i] = Step { n != rest, n != rest ? n : 0, velocity.begin()[i % velocity.size()],
                          length.begin()[i % length.size()], ties[i % numTies] == '1' };
        }
        return p;
    };
    static const std::array<FactoryPattern, numSlots> list {{
        { "Night Walk", make (16, { 0, rest, 0, 12, rest, 0, 3, rest, 0, rest, 7, 0, rest, 10, 12, -2 },
                              { 1.0f, 0.5f, 0.6f, 0.9f, 0.5f, 0.7f, 0.85f, 0.5f }, { 0.7f, 0.5f, 0.4f, 0.9f }, "0000001000000100") },
        { "Steady Eighths", make (16, { 0, rest }, { 1.0f, 0.6f, 0.8f, 0.6f }, { 0.9f }) },
        { "Offbeat Push",   make (8,  { rest, rest, 0, rest }, { 1.0f }, { 1.0f }) },
        { "Octave Jump",    make (8,  { 0, 12 }, { 1.0f, 0.7f }, { 0.5f }) },
        { "Gallop",         make (16, { 0, rest, 0, 0 }, { 1.0f, 0.5f, 0.6f, 0.8f }, { 0.8f, 0.5f, 0.4f, 0.4f }) },
        { "Rising Fifths",  make (8,  { 0, 7, 12, 19, 0, 7, 12, 24 }, { 0.6f, 0.7f, 0.8f, 1.0f }, { 0.7f }) },
        { "Broken Minor",   make (8,  { 0, 3, 7, 12, rest, 7, 3, rest }, { 1.0f, 0.7f, 0.8f, 0.9f }, { 0.6f, 0.6f, 0.9f }) },
        { "Slow Slide",     make (16, { 0, 0, -5, -5, 3, 3, -2, -2 }, { 1.0f, 0.8f }, { 1.0f }, "10") },
    }};
    return list;
}

inline Bank defaultBank()
{
    Bank b;
    for (size_t i = 0; i < b.size(); ++i) b[i] = factoryPatterns()[i].pattern;
    return b;
}

} // namespace pattern
