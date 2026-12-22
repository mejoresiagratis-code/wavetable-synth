#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>
#include <algorithm>
#include "UserWavetable.h"
#include "WavetableBank.h"

// Motor de sonido. No depende de JUCE, para poder probarlo por separado.
namespace synth
{

constexpr int controlBlock = 16;   // la modulación se recalcula cada 16 muestras
constexpr int numVoices    = 16;
constexpr int maxUnison    = 16;
constexpr int numSlots     = 8;    // filas de la matriz de modulación
constexpr int numLfos      = 2;
constexpr int numMacros    = 4;

enum class FilterType { lp12, lp24, hp12, hp24, bp12, notch };
enum class LfoShape   { sine, triangle, sawUp, sawDown, square, sampleHold };
enum class VoiceMode  { poly, mono, legato };

enum class ModSource { none, env1, env2, lfo1, lfo2, velocity, modWheel, note, aftertouch, random,
                       macro1, macro2, macro3, macro4, count };

enum class ModDest
{
    none, posA, posB, pitchAll, pitchA, pitchB, levelA, levelB, panA, panB,
    detuneA, detuneB, sub, noise, cutoff, resonance, lfo1Rate, lfo2Rate, count
};

struct OscParams
{
    int table = 0;
    const UserWavetable* user = nullptr;   // si no es nulo, suena esta en lugar de table
    int unison = 1;
    float position = 0.0f;  // 0..1
    float tune = 0.0f;      // semitonos
    float fine = 0.0f;      // cents
    float level = 0.0f;     // 0..1
    float pan = 0.0f;       // -1..1
    float detune = 0.2f;    // 0..1
    float width = 0.8f;     // 0..1
};

struct EnvParams { float attack = 0.005f, decay = 0.3f, sustain = 0.7f, release = 0.25f; };

struct LfoParams
{
    LfoShape shape = LfoShape::sine;
    float rateHz = 2.0f;
    bool retrigger = true;   // true: empieza de cero en cada nota
    // Si beats > 0, el LFO va sincronizado al tempo y un ciclo dura esos beats.
    float beats = 0.0f;
};

struct ModSlot { ModSource source = ModSource::none; ModDest dest = ModDest::none; float amount = 0.0f; };

struct Params
{
    std::array<OscParams, 2> osc;
    int subShape = 0;        // seno, triángulo, sierra, cuadrada
    int subOctave = -1;
    float subLevel = 0.0f;
    float noiseLevel = 0.0f;
    float noiseColor = 1.0f;

    bool filterOn = false;
    FilterType filterType = FilterType::lp24;
    float cutoffHz = 20000.0f;
    float resonance = 0.0f;
    float drive = 0.0f;
    float keytrack = 0.0f;
    float filterEnv = 0.0f;  // cantidad de Env 2 sobre el corte, -1..1

    std::array<EnvParams, 2> env;
    std::array<LfoParams, numLfos> lfo;
    std::array<ModSlot, numSlots> mod;
    std::array<float, numMacros> macro {};

    VoiceMode mode = VoiceMode::poly;
    float glide = 0.0f;      // segundos
    float bendRange = 2.0f;  // semitonos
    float gain = 0.35f;      // lineal
    double bpm = 120.0;
};

//==============================================================================
struct Random
{
    uint32_t state = 0x9e3779b9u;
    uint32_t next() { state ^= state << 13; state ^= state >> 17; state ^= state << 5; return state; }
    float bipolar() { return (float) (int32_t) next() * (1.0f / 2147483648.0f); }
};

//==============================================================================
class Envelope
{
public:
    void reset()   { stage = Stage::idle; value = 0.0f; }
    void noteOn()  { stage = Stage::attack; }   // arranca desde el nivel actual: sin clics
    void noteOff() { if (stage != Stage::idle) stage = Stage::release; }
    bool isActive() const { return stage != Stage::idle; }
    float current() const { return value; }

    void setParams (const EnvParams& p, double sampleRate)
    {
        const auto sr = (float) sampleRate;
        attackInc   = 1.0f / (std::max (p.attack, 0.001f) * sr);
        decayCoef   = 1.0f - std::exp (-5.0f / (std::max (p.decay, 0.001f) * sr));
        releaseCoef = std::exp (-6.9f / (std::max (p.release, 0.001f) * sr));
        sustain     = p.sustain;
    }

    float next()
    {
        switch (stage)
        {
            case Stage::idle: break;
            case Stage::attack:
                value += attackInc;
                if (value >= 1.0f) { value = 1.0f; stage = Stage::decay; }
                break;
            case Stage::decay:   // incluye el sustain: tiende a él y se queda
                value += (sustain - value) * decayCoef;
                break;
            case Stage::release:
                value *= releaseCoef;
                if (value < 1.0e-4f) reset();
                break;
        }
        return value;
    }

private:
    enum class Stage { idle, attack, decay, release };
    Stage stage = Stage::idle;
    float value = 0.0f, attackInc = 0.0f, decayCoef = 0.0f, releaseCoef = 0.0f, sustain = 0.0f;
};

//==============================================================================
// Filtro de estado variable (topología TPT), estable al modular el corte.
struct Svf
{
    float s1 = 0.0f, s2 = 0.0f;
    void reset() { s1 = s2 = 0.0f; }

    struct Out { float lp, bp, hp; };
    Out process (float x, float g, float k, float norm)
    {
        const float hp = (x - (g + k) * s1 - s2) * norm;
        const float v1 = g * hp;
        const float bp = v1 + s1;
        s1 = bp + v1;
        const float v2 = g * bp;
        const float lp = v2 + s2;
        s2 = lp + v2;
        return { lp, bp, hp };
    }
};

//==============================================================================
struct Voice
{
    bool active = false;
    bool held = false;       // la tecla sigue pulsada
    bool sustained = false;  // soltada, pero el pedal la mantiene
    int note = -1;
    float velocity = 0.0f;
    float randomValue = 0.0f;
    float pitch = 60.0f;     // nota actual, con glide
    uint64_t age = 0;

    std::array<std::array<uint32_t, maxUnison>, 2> phase {};
    uint32_t subPhase = 0;
    float noiseState = 0.0f;

    std::array<Envelope, 2> env;
    std::array<double, numLfos> lfoPhase {};
    std::array<float, numLfos> lfoHold {};

    std::array<std::array<Svf, 2>, 2> filter; // [canal][etapa]

    // Últimos valores, para interpolar sin saltos dentro de cada bloque.
    bool fresh = true;
    std::array<float, 2> lastPos {};
    std::array<std::array<float, 2>, 2> lastGain {};  // [osc][canal]
    float lastSub = 0.0f, lastNoise = 0.0f, lastG = 0.0f, lastK = 1.0f;

    // Para dibujarlo en la ventana.
    std::array<float, (size_t) ModDest::count> lastMod {};
    float lastCutoffHz = 0.0f, lastResonance = 0.0f;
};

// Lo que está moviendo la modulación ahora mismo, para dibujarlo. Es de la última nota tocada.
struct Monitor
{
    bool active = false;
    std::array<float, (size_t) ModDest::count> mod {};    // en las unidades de cada destino
    std::array<float, numLfos> lfoPhase {}, lfoValue {};
    float cutoffHz = 0.0f, resonance = 0.0f;
};

//==============================================================================
class Engine
{
public:
    explicit Engine (const WavetableBank& b) : bank (b) {}

    void prepare (double sr)
    {
        sampleRate = sr;
        smoothingReady = false;
        bend = modWheel = aftertouch = 0.0f;
        reset();
    }

    void reset()
    {
        for (auto& v : voices) killVoice (v);
        heldNotes.clear();
        heldNotes.reserve (128);
        pedal = false;
        lastPitch = -1.0f;
    }

    void setParams (const Params& p)
    {
        if (p.mode != target.mode)
        {
            releaseAll();
        }
        target = p;
        for (auto& v : voices)
            for (size_t i = 0; i < 2; ++i)
                v.env[i].setParams (p.env[i], sampleRate);
    }

    // Posición de la canción en beats: los LFOs libres y sincronizados la siguen.
    void setSongPosition (double ppq)
    {
        for (size_t i = 0; i < numLfos; ++i)
            if (target.lfo[i].beats > 0.0f)
            {
                const double cycles = ppq / target.lfo[i].beats;
                globalLfoPhase[i] = cycles - std::floor (cycles);
            }
    }

    void setPitchBend (float bipolar)   { bend = bipolar; }
    void setModWheel (float value)      { modWheel = value; }
    void setAftertouch (float value)    { aftertouch = value; }

    void noteOn (int note, float velocity)
    {
        if (target.mode == VoiceMode::poly)
        {
            auto& v = allocateVoice();
            startVoice (v, note, velocity, true);
            return;
        }

        const bool wasHeld = ! heldNotes.empty();
        removeHeld (note);
        if (heldNotes.size() < 128) heldNotes.push_back ({ note, velocity });

        auto& v = voices[0];
        const bool legato = target.mode == VoiceMode::legato && wasHeld && v.active;
        startVoice (v, note, velocity, ! legato);
    }

    void noteOff (int note)
    {
        if (target.mode == VoiceMode::poly)
        {
            for (auto& v : voices)
                if (v.active && v.held && v.note == note)
                    releaseVoice (v);
            return;
        }

        removeHeld (note);
        auto& v = voices[0];
        if (! v.active || v.note != note) return;

        if (heldNotes.empty())
            releaseVoice (v);
        else   // vuelve a la nota que sigue pulsada
            startVoice (v, heldNotes.back().note, heldNotes.back().velocity, target.mode == VoiceMode::mono);
    }

    void setSustainPedal (bool down)
    {
        pedal = down;
        if (! down)
            for (auto& v : voices)
                if (v.active && v.sustained) { v.sustained = false; noteOffEnvelopes (v); }
    }

    void releaseAll()
    {
        heldNotes.clear();
        for (auto& v : voices)
            if (v.active) { v.held = v.sustained = false; noteOffEnvelopes (v); }
    }

    int activeVoices() const
    {
        return (int) std::count_if (voices.begin(), voices.end(), [] (const Voice& v) { return v.active; });
    }

    Monitor monitor() const
    {
        const Voice* newest = nullptr;
        for (auto& v : voices)
            if (v.active && ! v.fresh && (newest == nullptr || v.age > newest->age)) newest = &v;
        Monitor m;
        for (size_t i = 0; i < numLfos; ++i)
        {
            m.lfoPhase[i] = (float) (newest != nullptr ? newest->lfoPhase[i] : target.lfo[i].retrigger ? 0.0 : globalLfoPhase[i]);
            m.lfoValue[i] = lfoValue (target.lfo[i].shape, m.lfoPhase[i], newest != nullptr ? newest->lfoHold[i] : 0.0f);
        }
        if (newest == nullptr) return m;
        m.active = true;
        m.mod = newest->lastMod;
        m.cutoffHz = newest->lastCutoffHz;
        m.resonance = newest->lastResonance;
        return m;
    }

    // Suma el sonido en left/right (que ya deben venir a cero).
    void render (float* left, float* right, int numSamples)
    {
        while (numSamples > 0)
        {
            const int n = std::min (numSamples, controlBlock);
            smoothParams (n);

            for (auto& v : voices)
                if (v.active) renderVoice (v, left, right, n);

            for (int i = 0; i < n; ++i)
            {
                const float g = lastMaster + (current.gain - lastMaster) * (float) (i + 1) / (float) n;
                left[i] *= g;
                right[i] *= g;
            }
            lastMaster = current.gain;

            for (size_t i = 0; i < numLfos; ++i)
            {
                globalLfoPhase[i] += lfoHz (target.lfo[i]) * n / sampleRate;
                globalLfoPhase[i] -= std::floor (globalLfoPhase[i]);
            }

            left += n; right += n; numSamples -= n;
        }
    }

private:
    struct Held { int note; float velocity; };

    const WavetableBank& bank;
    double sampleRate = 44100.0;
    std::array<Voice, numVoices> voices;
    std::vector<Held> heldNotes;
    uint64_t ageCounter = 0;
    Random rng;

    Params target, current;     // current = target con los mandos continuos suavizados
    bool smoothingReady = false;
    float currentCutoffLog = 14.0f, lastMaster = 0.0f;
    std::array<double, numLfos> globalLfoPhase {};
    float bend = 0.0f, modWheel = 0.0f, aftertouch = 0.0f;
    float lastPitch = -1.0f;
    bool pedal = false;

    //==========================================================================
    static void killVoice (Voice& v)
    {
        v.active = v.held = v.sustained = false;
        for (auto& e : v.env) e.reset();
    }

    static void noteOffEnvelopes (Voice& v) { for (auto& e : v.env) e.noteOff(); }

    void releaseVoice (Voice& v)
    {
        v.held = false;
        if (pedal) v.sustained = true;
        else noteOffEnvelopes (v);
    }

    void removeHeld (int note)
    {
        heldNotes.erase (std::remove_if (heldNotes.begin(), heldNotes.end(),
                                         [note] (const Held& h) { return h.note == note; }),
                         heldNotes.end());
    }

    // Voz libre; si no hay, la más antigua ya soltada; si no, la más antigua.
    Voice& allocateVoice()
    {
        Voice* best = nullptr;
        for (auto& v : voices)
        {
            if (! v.active) return v;
            if (best == nullptr
                || (! v.held && best->held)
                || (v.held == best->held && v.age < best->age))
                best = &v;
        }
        return *best;
    }

    void startVoice (Voice& v, int note, float velocity, bool retrigger)
    {
        const bool wasActive = v.active;
        v.note = note;
        v.velocity = velocity;
        v.held = true;
        v.sustained = false;
        v.age = ++ageCounter;

        if (! wasActive)
        {
            v.active = true;
            v.fresh = true;
            v.noiseState = 0.0f;
            v.subPhase = 0;
            for (size_t o = 0; o < 2; ++o)
                for (auto& ph : v.phase[o])
                    ph = target.osc[o].unison > 1 ? rng.next() : 0u;
            for (auto& ch : v.filter) for (auto& s : ch) s.reset();
            for (auto& e : v.env) e.reset();
        }

        // Con glide, la nota nueva empieza en la altura de la anterior.
        if (target.glide <= 0.001f || lastPitch < 0.0f)
            v.pitch = (float) note;
        else if (! wasActive || target.mode == VoiceMode::poly)
            v.pitch = lastPitch;
        glideFrom (v, note);
        lastPitch = (float) note;

        if (retrigger)
        {
            v.randomValue = rng.bipolar();
            for (auto& e : v.env) e.noteOn();
            for (size_t i = 0; i < numLfos; ++i)
            {
                v.lfoPhase[i] = target.lfo[i].retrigger ? 0.0 : globalLfoPhase[i];
                v.lfoHold[i] = rng.bipolar();
            }
        }
    }

    void glideFrom (Voice& v, int note)
    {
        const auto distance = std::abs ((float) note - v.pitch);
        glideRate[(size_t) (&v - voices.data())] =
            target.glide > 0.001f ? distance / (target.glide * (float) sampleRate) : 0.0f;
    }
    std::array<float, numVoices> glideRate {};

    //==========================================================================
    void smoothParams (int n)
    {
        const float cutoffLog = std::log2 (target.cutoffHz);
        if (! smoothingReady)
        {
            current = target;
            currentCutoffLog = cutoffLog;
            lastMaster = target.gain;
            smoothingReady = true;
            return;
        }

        const float c = 1.0f - std::exp (-(float) n / (0.008f * (float) sampleRate));
        auto move = [c] (float& value, float goal) { value += (goal - value) * c; };

        for (size_t o = 0; o < 2; ++o)
        {
            auto smoothed = target.osc[o];
            const auto& old = current.osc[o];
            auto blend = [c] (float from, float to) { return from + (to - from) * c; };
            smoothed.position = blend (old.position, smoothed.position);
            smoothed.level    = blend (old.level,    smoothed.level);
            smoothed.pan      = blend (old.pan,      smoothed.pan);
            smoothed.detune   = blend (old.detune,   smoothed.detune);
            smoothed.width    = blend (old.width,    smoothed.width);
            current.osc[o] = smoothed;
        }
        move (current.subLevel, target.subLevel);
        move (current.noiseLevel, target.noiseLevel);
        move (current.noiseColor, target.noiseColor);
        move (current.resonance, target.resonance);
        move (current.drive, target.drive);
        move (current.filterEnv, target.filterEnv);
        move (current.gain, target.gain);
        for (size_t i = 0; i < numMacros; ++i) move (current.macro[i], target.macro[i]);
        move (currentCutoffLog, cutoffLog);
    }

    double lfoHz (const LfoParams& p) const
    {
        return p.beats > 0.0f ? target.bpm / 60.0 / p.beats : (double) p.rateHz;
    }

    static float lfoValue (LfoShape shape, double phase, float hold)
    {
        const auto p = (float) phase;
        switch (shape)
        {
            case LfoShape::sine:       return std::sin (6.2831853f * p);
            case LfoShape::triangle:   return p < 0.25f ? 4.0f * p : (p < 0.75f ? 2.0f - 4.0f * p : 4.0f * p - 4.0f);
            case LfoShape::sawUp:      return 2.0f * p - 1.0f;
            case LfoShape::sawDown:    return 1.0f - 2.0f * p;
            case LfoShape::square:     return p < 0.5f ? 1.0f : -1.0f;
            case LfoShape::sampleHold: return hold;
        }
        return 0.0f;
    }

    static float clamp01 (float x) { return std::clamp (x, 0.0f, 1.0f); }

    // Potencia constante, con ganancia 1 en el centro.
    static void panGains (float pan, float& l, float& r)
    {
        const float a = (std::clamp (pan, -1.0f, 1.0f) + 1.0f) * 0.78539816f;
        l = 1.41421356f * std::cos (a);
        r = 1.41421356f * std::sin (a);
    }

    static uint32_t phaseIncrement (double freq, double sr)
    {
        return (uint32_t) (std::clamp (freq / sr, 0.0, 0.499) * 4294967296.0);
    }

    static double noteToHz (double note) { return 440.0 * std::exp2 ((note - 69.0) / 12.0); }

    static float readTable (const float* frame, uint32_t phase)
    {
        constexpr int shift = 21;   // 2^32 / 2048
        static_assert ((1u << (32 - shift)) == (unsigned) WavetableBank::tableSize);
        const auto i = phase >> shift;
        const float fr = (float) (phase & ((1u << shift) - 1u)) * (1.0f / (float) (1u << shift));
        return frame[i] + (frame[i + 1] - frame[i]) * fr;
    }

    //==========================================================================
    void renderVoice (Voice& v, float* left, float* right, int n)
    {
        const auto idx = (size_t) (&v - voices.data());
        const float invN = 1.0f / (float) n;

        // --- Glide
        const auto goal = (float) v.note;
        const float step = glideRate[idx] * (float) n;
        if (step <= 0.0f || std::abs (goal - v.pitch) <= step) v.pitch = goal;
        else v.pitch += goal > v.pitch ? step : -step;

        // --- Fuentes de modulación
        std::array<float, (size_t) ModSource::count> src {};
        src[(size_t) ModSource::env1] = v.env[0].current();
        src[(size_t) ModSource::env2] = v.env[1].current();
        src[(size_t) ModSource::lfo1] = lfoValue (target.lfo[0].shape, v.lfoPhase[0], v.lfoHold[0]);
        src[(size_t) ModSource::lfo2] = lfoValue (target.lfo[1].shape, v.lfoPhase[1], v.lfoHold[1]);
        src[(size_t) ModSource::velocity] = v.velocity;
        src[(size_t) ModSource::modWheel] = modWheel;
        src[(size_t) ModSource::note] = ((float) v.note - 60.0f) / 60.0f;
        src[(size_t) ModSource::aftertouch] = aftertouch;
        src[(size_t) ModSource::random] = v.randomValue;
        for (size_t i = 0; i < numMacros; ++i) src[(size_t) ModSource::macro1 + i] = current.macro[i];

        std::array<float, (size_t) ModDest::count> mod {};
        for (const auto& s : target.mod)
        {
            // Para la altura, la cantidad va al cuadrado: así es fácil afinar un vibrato suave.
            const bool pitch = s.dest == ModDest::pitchAll || s.dest == ModDest::pitchA || s.dest == ModDest::pitchB;
            const float amount = pitch ? s.amount * std::abs (s.amount) * 24.0f : s.amount;
            mod[(size_t) s.dest] += src[(size_t) s.source] * amount;
        }
        v.lastMod = mod;
        auto m = [&mod] (ModDest d) { return mod[(size_t) d]; };

        // --- Envolventes
        float amp[controlBlock];
        for (int i = 0; i < n; ++i)
        {
            amp[i] = v.env[0].next() * v.velocity;
            v.env[1].next();
        }

        // --- LFOs
        for (size_t i = 0; i < numLfos; ++i)
        {
            const float rateMod = m (i == 0 ? ModDest::lfo1Rate : ModDest::lfo2Rate);
            const double hz = lfoHz (target.lfo[i]) * std::exp2 (4.0 * std::clamp (rateMod, -2.0f, 2.0f));
            v.lfoPhase[i] += hz * n / sampleRate;
            if (v.lfoPhase[i] >= 1.0)
            {
                v.lfoPhase[i] -= std::floor (v.lfoPhase[i]);
                v.lfoHold[i] = rng.bipolar();
            }
        }

        const double basePitch = (double) v.pitch + bend * target.bendRange + m (ModDest::pitchAll);

        float bufL[controlBlock] = {}, bufR[controlBlock] = {};

        // --- Osciladores
        for (size_t o = 0; o < 2; ++o)
        {
            const auto& p = current.osc[o];
            const bool a = o == 0;
            const float level = clamp01 (p.level + m (a ? ModDest::levelA : ModDest::levelB));
            const float pos   = clamp01 (p.position + m (a ? ModDest::posA : ModDest::posB));
            const float pan   = p.pan + m (a ? ModDest::panA : ModDest::panB);
            const float det   = clamp01 (p.detune + m (a ? ModDest::detuneA : ModDest::detuneB));

            float gl, gr;
            panGains (pan, gl, gr);
            gl *= level; gr *= level;
            if (v.fresh) { v.lastPos[o] = pos; v.lastGain[o] = { gl, gr }; }

            const double pitch = basePitch + p.tune + p.fine * 0.01 + m (a ? ModDest::pitchA : ModDest::pitchB);
            const bool audible = level > 0.0f || v.lastGain[o][0] > 0.0f || v.lastGain[o][1] > 0.0f;
            if (audible)
                renderOsc (v.phase[o], p, pitch, det, v.lastPos[o], pos, v.lastGain[o], { gl, gr }, bufL, bufR, n);

            v.lastPos[o] = pos;
            v.lastGain[o] = { gl, gr };
        }

        // --- Sub
        const float sub = clamp01 (current.subLevel + m (ModDest::sub));
        if (v.fresh) v.lastSub = sub;
        if (sub > 0.0f || v.lastSub > 0.0f)
        {
            const double hz = noteToHz (basePitch + 12.0 * target.subOctave);
            const auto inc = phaseIncrement (hz, sampleRate);
            const int level = WavetableBank::levelForFrequency (hz, sampleRate);
            const float framePos = (float) target.subShape / 3.0f * (float) (WavetableBank::numFrames - 1);
            const int f0 = (int) framePos;
            const int f1 = std::min (f0 + 1, WavetableBank::numFrames - 1);
            const float ff = framePos - (float) f0;
            const float* a = bank.frame (0, level, f0);
            const float* b = bank.frame (0, level, f1);
            for (int i = 0; i < n; ++i)
            {
                const float sa = readTable (a, v.subPhase), sb = readTable (b, v.subPhase);
                const float s = (sa + (sb - sa) * ff) * (v.lastSub + (sub - v.lastSub) * (float) (i + 1) * invN);
                bufL[i] += s; bufR[i] += s;
                v.subPhase += inc;
            }
        }
        v.lastSub = sub;

        // --- Ruido
        const float noise = clamp01 (current.noiseLevel + m (ModDest::noise));
        if (v.fresh) v.lastNoise = noise;
        if (noise > 0.0f || v.lastNoise > 0.0f)
        {
            const float hz = 200.0f * std::pow (100.0f, current.noiseColor);
            const float c = current.noiseColor >= 0.999f ? 1.0f
                                                          : 1.0f - std::exp (-6.2831853f * hz / (float) sampleRate);
            for (int i = 0; i < n; ++i)
            {
                v.noiseState += (rng.bipolar() - v.noiseState) * c;
                const float s = v.noiseState * 0.5f * (v.lastNoise + (noise - v.lastNoise) * (float) (i + 1) * invN);
                bufL[i] += s; bufR[i] += s;
            }
        }
        v.lastNoise = noise;

        // --- Filtro
        if (target.filterOn)
        {
            const float octaves = currentCutoffLog
                                + current.filterEnv * 7.0f * src[(size_t) ModSource::env2]
                                + target.keytrack * (v.pitch - 60.0f) / 12.0f
                                + m (ModDest::cutoff) * 7.0f;
            const float hz = std::clamp (std::exp2 (std::clamp (octaves, 0.0f, 20.0f)),
                                         16.0f, std::min (20000.0f, 0.45f * (float) sampleRate));
            const float reso = clamp01 (current.resonance + m (ModDest::resonance));
            const float g = std::tan (3.14159265f * hz / (float) sampleRate);
            const bool steep = target.filterType == FilterType::lp24 || target.filterType == FilterType::hp24;
            const float k = (steep ? 0.7654f : 1.4142f) * (1.0f - reso) + 0.1f * reso;
            if (v.fresh) { v.lastG = g; v.lastK = k; }
            applyFilter (v, bufL, bufR, n, g, k);
            v.lastG = g; v.lastK = k;
            v.lastCutoffHz = hz; v.lastResonance = reso;
        }

        for (int i = 0; i < n; ++i)
        {
            left[i]  += bufL[i] * amp[i];
            right[i] += bufR[i] * amp[i];
        }

        v.fresh = false;
        if (! v.env[0].isActive()) killVoice (v);
    }

    void renderOsc (std::array<uint32_t, maxUnison>& phases, const OscParams& p, double pitch, float detune,
                    float posFrom, float posTo, std::array<float, 2> gainFrom, std::array<float, 2> gainTo,
                    float* outL, float* outR, int n) const
    {
        const float invN = 1.0f / (float) n;
        const int unison = std::clamp (p.unison, 1, maxUnison);
        const float spread = detune * detune;   // semitonos a cada lado (máximo 1)
        const float norm = 1.0f / std::sqrt ((float) unison);

        std::array<int, controlBlock> frameIndex;
        std::array<float, controlBlock> frameFrac;
        for (int i = 0; i < n; ++i)
        {
            const float fp = (posFrom + (posTo - posFrom) * (float) (i + 1) * invN) * (float) (WavetableBank::numFrames - 1);
            const int f = std::clamp ((int) fp, 0, WavetableBank::numFrames - 2);
            frameIndex[(size_t) i] = f;
            frameFrac[(size_t) i] = fp - (float) f;
        }

        float sumL[controlBlock] = {}, sumR[controlBlock] = {};
        for (int u = 0; u < unison; ++u)
        {
            const float offset = unison > 1 ? 2.0f * (float) u / (float) (unison - 1) - 1.0f : 0.0f;
            const double hz = noteToHz (pitch + offset * spread);
            const auto inc = phaseIncrement (hz, sampleRate);
            const int level = WavetableBank::levelForFrequency (hz, sampleRate);
            const float* table = p.user != nullptr ? p.user->frame (level, 0) : bank.frame (p.table, level, 0);

            float ul, ur;
            panGains (offset * p.width, ul, ur);
            ul *= norm; ur *= norm;

            auto ph = phases[(size_t) u];
            for (int i = 0; i < n; ++i)
            {
                const float* f = table + (size_t) frameIndex[(size_t) i] * WavetableBank::frameStride;
                const float sa = readTable (f, ph), sb = readTable (f + WavetableBank::frameStride, ph);
                const float s = sa + (sb - sa) * frameFrac[(size_t) i];
                sumL[i] += s * ul;
                sumR[i] += s * ur;
                ph += inc;
            }
            phases[(size_t) u] = ph;
        }

        for (int i = 0; i < n; ++i)
        {
            const float t = (float) (i + 1) * invN;
            outL[i] += sumL[i] * (gainFrom[0] + (gainTo[0] - gainFrom[0]) * t);
            outR[i] += sumR[i] * (gainFrom[1] + (gainTo[1] - gainFrom[1]) * t);
        }
    }

    void applyFilter (Voice& v, float* l, float* r, int n, float gTo, float kTo) const
    {
        const float invN = 1.0f / (float) n;
        const float d = current.drive;
        const float pre = 1.0f + 9.0f * d;
        const float post = 1.0f / std::sqrt (pre);
        const float wet = std::min (1.0f, d * 10.0f);
        float* channels[2] = { l, r };

        for (int i = 0; i < n; ++i)
        {
            const float t = (float) (i + 1) * invN;
            const float g = v.lastG + (gTo - v.lastG) * t;
            const float k = v.lastK + (kTo - v.lastK) * t;
            const float norm = 1.0f / (1.0f + g * (g + k));
            constexpr float k1 = 1.8478f;   // primera etapa de los filtros de 24 dB
            const float norm1 = 1.0f / (1.0f + g * (g + k1));

            for (size_t ch = 0; ch < 2; ++ch)
            {
                float x = channels[ch][i];
                if (wet > 0.0f) x += (std::tanh (x * pre) * post - x) * wet;
                auto& f = v.filter[ch];
                switch (target.filterType)
                {
                    case FilterType::lp12:  x = f[0].process (x, g, k, norm).lp; break;
                    case FilterType::hp12:  x = f[0].process (x, g, k, norm).hp; break;
                    case FilterType::bp12:  x = f[0].process (x, g, k, norm).bp * k; break;
                    case FilterType::notch: { const auto o = f[0].process (x, g, k, norm); x = o.lp + o.hp; break; }
                    case FilterType::lp24:  x = f[1].process (f[0].process (x, g, k1, norm1).lp, g, k, norm).lp; break;
                    case FilterType::hp24:  x = f[1].process (f[0].process (x, g, k1, norm1).hp, g, k, norm).hp; break;
                }
                channels[ch][i] = x;
            }
        }
    }
};

} // namespace synth
