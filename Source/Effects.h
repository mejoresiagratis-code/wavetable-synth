#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>
#include <algorithm>

// Cadena de efectos, siempre en este orden:
// distorsión -> EQ -> compresor -> chorus -> delay -> reverb -> volumen.
// No depende de JUCE, para poder probarla por separado.
namespace fx
{

constexpr int block = 16;           // los mandos se recalculan cada 16 muestras
constexpr float pi = 3.14159265f;

enum class DistMode { soft, hard, fold, crush };

struct Params
{
    struct { bool on = false; DistMode mode = DistMode::soft; float drive = 0.3f, tone = 1.0f, mix = 1.0f; } dist;
    struct { bool on = false; float low = 0.0f, midHz = 1000.0f, mid = 0.0f, high = 0.0f; } eq;   // ganancias en dB
    struct { bool on = false; float threshold = -18.0f, ratio = 4.0f, attackMs = 10.0f, releaseMs = 120.0f, makeup = 0.0f; } comp;
    struct { bool on = false; float rateHz = 0.6f, depth = 0.4f, mix = 0.5f; } chorus;
    struct { bool on = false; float seconds = 0.375f, feedback = 0.35f, tone = 0.7f, mix = 0.25f; bool pingPong = true; } delay;
    struct { bool on = false; float size = 0.6f, decay = 2.5f, damping = 0.4f, preDelayMs = 10.0f, mix = 0.25f; } reverb;
    float gain = 1.0f;
};

//==============================================================================
// Mando suavizado. Devuelve una rampa lineal dentro de cada bloque.
struct Smooth
{
    float value = 0.0f, from = 0.0f, step = 0.0f;
    void set (float v) { value = from = v; step = 0.0f; }
    void advance (float target, float coef, int n)
    {
        from = value;
        value += (target - value) * coef;
        if (std::abs (target - value) < 1.0e-5f) value = target;
        step = (value - from) / (float) n;
    }
    float at (int i) const { return from + step * (float) (i + 1); }
    bool silent() const { return std::abs (from) < 1.0e-9f && std::abs (value) < 1.0e-9f; }
};

struct OnePole
{
    float z = 0.0f;
    float process (float x, float c) { z += (x - z) * c; return z; }
    static float coef (float hz, float sr) { return 1.0f - std::exp (-2.0f * pi * std::min (hz, 0.49f * sr) / sr); }
};

//==============================================================================
class DelayLine
{
public:
    void resize (int samples)
    {
        size_t n = 1;
        while (n < (size_t) samples + 4) n <<= 1;
        data.assign (n, 0.0f);
        mask = n - 1;
        pos = 0;
    }
    void clear() { std::fill (data.begin(), data.end(), 0.0f); }
    void push (float x) { pos = (pos + 1) & mask; data[pos] = x; }

    // Lee hace d muestras; 0 es la última que entró.
    float read (int d) const { return data[(pos - (size_t) d) & mask]; }
    float readSmooth (float d) const     // interpolación cúbica; d >= 1
    {
        const int i = (int) d;
        const float f = d - (float) i;
        const float a = read (i - 1), b = read (i), c = read (i + 1), e = read (i + 2);
        const float c1 = 0.5f * (c - a), c2 = a - 2.5f * b + 2.0f * c - 0.5f * e, c3 = 0.5f * (e - a) + 1.5f * (b - c);
        return ((c3 * f + c2) * f + c1) * f + b;
    }
    int capacity() const { return (int) data.size() - 4; }

private:
    std::vector<float> data;
    size_t mask = 0, pos = 0;
};

//==============================================================================
// Distorsión a 4 veces la frecuencia de muestreo, para no generar aliasing.
class Distortion
{
public:
    static constexpr int latency = 32;    // muestras; la señal limpia se retrasa igual

    Distortion()
    {
        // Paso bajo FIR (sinc con ventana de Blackman) con el corte justo bajo la Nyquist original.
        const int half = taps / 2;
        float sum = 0.0f;
        for (int i = 0; i < taps; ++i)
        {
            const float x = (float) (i - half), w = 2.0f * pi * (float) i / (float) (taps - 1);
            const float cutoff = 0.21f;    // respecto a la frecuencia alta (0.25 = Nyquist original)
            const float sinc = i == half ? cutoff : std::sin (pi * cutoff * x) / (pi * x);
            fir[(size_t) i] = sinc * (0.42f - 0.5f * std::cos (w) + 0.08f * std::cos (2.0f * w));
            sum += fir[(size_t) i];
        }
        for (auto& c : fir) c /= sum;
    }

    void prepare (float sampleRate) { sr = sampleRate; reset(); }

    void reset()
    {
        for (auto& c : ch) c = {};
        mix.set (0.0f); drive.set (0.3f); tone.set (1.0f);
    }

    void process (float* l, float* r, int n, const Params& p, float coef)
    {
        mix.advance (p.dist.on ? p.dist.mix : 0.0f, coef, n);
        drive.advance (p.dist.drive, coef, n);
        tone.advance (p.dist.tone, coef, n);
        const bool active = ! mix.silent();
        const float toneCoef = tone.value >= 0.999f ? 1.0f : OnePole::coef (500.0f * std::pow (40.0f, tone.value), sr);

        float* io[2] = { l, r };
        for (size_t c = 0; c < 2; ++c)
        {
            auto& s = ch[c];
            if (active && ! s.running) { s.up.fill (0.0f); s.down.fill (0.0f); s.toneState.z = 0.0f; }
            s.running = active;

            for (int i = 0; i < n; ++i)
            {
                const float x = io[c][i];
                s.dryPos = (s.dryPos + 1) % latency;
                const float dry = s.dry[(size_t) s.dryPos];
                s.dry[(size_t) s.dryPos] = x;

                if (! active) { io[c][i] = dry; continue; }

                const float wet = s.toneState.process (oversampled (s, x, p.dist.mode, drive.at (i)), toneCoef);
                io[c][i] = dry + (wet - dry) * mix.at (i);
            }
        }
    }

private:
    static constexpr int factor = 4, taps = 129;
    static constexpr int upLength = taps / factor + 1;

    struct Channel
    {
        std::array<float, (size_t) upLength> up {};
        std::array<float, (size_t) taps * 2> down {};     // duplicado, para leerlo seguido
        int downPos = 0, dryPos = 0;
        std::array<float, (size_t) latency> dry {};
        OnePole toneState;
        bool running = false;
    };

    float oversampled (Channel& s, float x, DistMode mode, float d)
    {
        for (size_t i = (size_t) upLength - 1; i > 0; --i) s.up[i] = s.up[i - 1];
        s.up[0] = x;

        const float pre = std::pow (10.0f, d * 2.0f);               // hasta +40 dB
        const float post = 1.0f / std::pow (pre, 0.35f);            // compensa parte de la subida
        float out = 0.0f;
        for (int phase = 0; phase < factor; ++phase)
        {
            float u = 0.0f;
            for (int k = 0; k * factor + phase < taps; ++k)
                u += fir[(size_t) (k * factor + phase)] * s.up[(size_t) k];
            const float y = shape (u * (float) factor, mode, pre, post, d);
            s.downPos = s.downPos == 0 ? taps - 1 : s.downPos - 1;
            s.down[(size_t) s.downPos] = s.down[(size_t) (s.downPos + taps)] = y;

            // Se diezma en la fase 0: así el retraso total es exacto, (taps - 1) / factor muestras.
            if (phase == 0)
            {
                const float* h = s.down.data() + s.downPos;
                for (int k = 0; k < taps; ++k) out += fir[(size_t) k] * h[k];
            }
        }
        return out;
    }

    static float shape (float x, DistMode mode, float pre, float post, float d)
    {
        switch (mode)
        {
            case DistMode::soft: return std::tanh (x * pre) * post;
            case DistMode::hard: return std::clamp (x * pre, -1.0f, 1.0f) * post;
            case DistMode::fold: return std::sin (x * pre * 0.5f * pi) * post;
            case DistMode::crush:
            {
                const float steps = std::exp2 (8.0f - 6.5f * d);   // de 8 bits a 1,5
                return std::round (x * steps) / steps;
            }
        }
        return x;
    }

    std::array<float, (size_t) taps> fir {};
    std::array<Channel, 2> ch;
    Smooth mix, drive, tone;
    float sr = 48000.0f;
};

//==============================================================================
class Equaliser
{
public:
    void prepare (float sampleRate) { sr = sampleRate; reset(); }
    void reset() { for (auto& c : state) c = {}; low.set (0); mid.set (0); high.set (0); logHz.set (std::log2 (1000.0f)); }

    void process (float* l, float* r, int n, const Params& p, float coef)
    {
        low.advance (p.eq.on ? p.eq.low : 0.0f, coef, n);
        mid.advance (p.eq.on ? p.eq.mid : 0.0f, coef, n);
        high.advance (p.eq.on ? p.eq.high : 0.0f, coef, n);
        logHz.advance (std::log2 (p.eq.midHz), coef, n);
        if (low.silent() && mid.silent() && high.silent()) { for (auto& c : state) c = {}; return; }

        const std::array<Coefs, 3> bands { shelf (120.0f, low.value, false), peak (std::exp2 (logHz.value), mid.value),
                                           shelf (6000.0f, high.value, true) };
        float* io[2] = { l, r };
        for (size_t c = 0; c < 2; ++c)
            for (size_t b = 0; b < 3; ++b)
            {
                auto& s = state[c][b];
                const auto& k = bands[b];
                for (int i = 0; i < n; ++i)
                {
                    const float x = io[c][i], y = k.b0 * x + s.z1;
                    s.z1 = k.b1 * x - k.a1 * y + s.z2;
                    s.z2 = k.b2 * x - k.a2 * y;
                    io[c][i] = y;
                }
            }
    }

private:
    struct Coefs { float b0, b1, b2, a1, a2; };
    struct State { float z1 = 0.0f, z2 = 0.0f; };

    Coefs peak (float hz, float db) const
    {
        const float A = std::pow (10.0f, db / 40.0f), w = 2.0f * pi * std::min (hz, 0.45f * sr) / sr;
        const float alpha = std::sin (w) / (2.0f * 0.9f), c = std::cos (w), a0 = 1.0f + alpha / A;
        return { (1.0f + alpha * A) / a0, -2.0f * c / a0, (1.0f - alpha * A) / a0, -2.0f * c / a0, (1.0f - alpha / A) / a0 };
    }

    Coefs shelf (float hz, float db, bool isHigh) const
    {
        const float A = std::pow (10.0f, db / 40.0f), w = 2.0f * pi * std::min (hz, 0.45f * sr) / sr;
        const float s = isHigh ? -1.0f : 1.0f, c = std::cos (w), beta = 2.0f * std::sqrt (A) * std::sin (w) * 0.70710678f;
        const float a0 = (A + 1) + s * (A - 1) * c + beta;
        return { A * ((A + 1) - s * (A - 1) * c + beta) / a0,
                 s * 2.0f * A * ((A - 1) - s * (A + 1) * c) / a0,
                 A * ((A + 1) - s * (A - 1) * c - beta) / a0,
                 s * -2.0f * ((A - 1) + s * (A + 1) * c) / a0,
                 ((A + 1) + s * (A - 1) * c - beta) / a0 };
    }

    std::array<std::array<State, 3>, 2> state;
    Smooth low, mid, high, logHz;
    float sr = 48000.0f;
};

//==============================================================================
class Compressor
{
public:
    void prepare (float sampleRate) { sr = sampleRate; reset(); }
    void reset() { reduction = 0.0f; amount.set (0.0f); makeup.set (0.0f); }

    void process (float* l, float* r, int n, const Params& p, float coef)
    {
        amount.advance (p.comp.on ? 1.0f : 0.0f, coef, n);
        makeup.advance (p.comp.makeup, coef, n);
        if (amount.silent()) { reduction = 0.0f; return; }

        const float attack  = 1.0f - std::exp (-1000.0f / (std::max (p.comp.attackMs, 0.05f) * sr));
        const float release = 1.0f - std::exp (-1000.0f / (std::max (p.comp.releaseMs, 1.0f) * sr));
        const float slope = 1.0f - 1.0f / std::max (p.comp.ratio, 1.0f);
        constexpr float knee = 6.0f;

        for (int i = 0; i < n; ++i)
        {
            const float level = 20.0f * std::log10 (std::max (std::abs (l[i]), std::abs (r[i])) + 1.0e-6f);
            const float over = level - p.comp.threshold;
            const float goal = over <= -knee * 0.5f ? 0.0f
                             : over >=  knee * 0.5f ? over * slope
                             : slope * (over + knee * 0.5f) * (over + knee * 0.5f) / (2.0f * knee);
            reduction += (goal - reduction) * (goal > reduction ? attack : release);
            const float g = std::pow (10.0f, (makeup.at (i) - reduction) * 0.05f * amount.at (i));
            l[i] *= g;
            r[i] *= g;
        }
    }

private:
    float sr = 48000.0f, reduction = 0.0f;
    Smooth amount, makeup;
};

//==============================================================================
class Chorus
{
public:
    void prepare (float sampleRate)
    {
        sr = sampleRate;
        for (auto& d : line) d.resize ((int) (0.05f * sr));
        reset();
    }
    void reset() { for (auto& d : line) d.clear(); mix.set (0.0f); depth.set (0.4f); phase = 0.0f; }

    void process (float* l, float* r, int n, const Params& p, float coef)
    {
        mix.advance (p.chorus.on ? p.chorus.mix : 0.0f, coef, n);
        depth.advance (p.chorus.depth, coef, n);
        const bool active = ! mix.silent();
        const float inc = p.chorus.rateHz / sr;
        float* io[2] = { l, r };

        for (int i = 0; i < n; ++i)
        {
            for (size_t c = 0; c < 2; ++c)
            {
                line[c].push (io[c][i]);
                if (! active) continue;
                float wet = 0.0f;
                for (int v = 0; v < 2; ++v)    // dos copias por canal, con el vaivén repartido
                {
                    const float a = std::sin (2.0f * pi * (phase + 0.25f * (float) c + 0.5f * (float) v));
                    const float ms = (v == 0 ? 9.0f : 14.0f) + 6.0f * depth.at (i) * a;
                    wet += line[c].readSmooth (ms * 0.001f * sr);
                }
                const float m = mix.at (i);
                io[c][i] = io[c][i] * (1.0f - 0.5f * m) + wet * 0.7071f * m;
            }
            phase += inc;
            if (phase >= 1.0f) phase -= 1.0f;
        }
    }

private:
    std::array<DelayLine, 2> line;
    Smooth mix, depth;
    float sr = 48000.0f, phase = 0.0f;
};

//==============================================================================
class Delay
{
public:
    static constexpr float maxSeconds = 4.0f;

    void prepare (float sampleRate)
    {
        sr = sampleRate;
        for (auto& d : line) d.resize ((int) (maxSeconds * sr) + 8);
        reset();
    }
    void reset()
    {
        for (auto& d : line) d.clear();
        for (auto& t : lp) t.z = 0.0f;
        for (auto& t : hp) t.z = 0.0f;
        mix.set (0.0f); feedback.set (0.3f);
        samples = -1.0f;
    }

    void process (float* l, float* r, int n, const Params& p, float coef)
    {
        mix.advance (p.delay.on ? p.delay.mix : 0.0f, coef, n);
        feedback.advance (p.delay.feedback, coef, n);
        const float goal = std::clamp (p.delay.seconds, 0.001f, maxSeconds) * sr;
        if (mix.silent())
        {
            // Apagado del todo: se vacía una vez, para que al encenderlo no suenen ecos viejos.
            if (samples >= 0.0f) reset();
            return;
        }
        if (samples < 0.0f) samples = goal;

        const float glide = 1.0f - std::exp (-1.0f / (0.08f * sr));   // el tiempo cambia deslizándose, como una cinta
        const float lpCoef = p.delay.tone >= 0.999f ? 1.0f : OnePole::coef (400.0f * std::pow (45.0f, p.delay.tone), sr);
        const float hpCoef = OnePole::coef (60.0f, sr);

        for (int i = 0; i < n; ++i)
        {
            samples += (goal - samples) * glide;
            std::array<float, 2> tap { line[0].readSmooth (std::max (1.0f, samples)), line[1].readSmooth (std::max (1.0f, samples)) };
            for (size_t c = 0; c < 2; ++c)
            {
                tap[c] = lp[c].process (tap[c], lpCoef);
                tap[c] -= hp[c].process (tap[c], hpCoef);
            }

            const float fb = feedback.at (i);
            if (p.delay.pingPong)
            {
                line[0].push (0.5f * (l[i] + r[i]) + tap[1] * fb);
                line[1].push (tap[0] * fb);
            }
            else
            {
                line[0].push (l[i] + tap[0] * fb);
                line[1].push (r[i] + tap[1] * fb);
            }

            const float m = mix.at (i);
            l[i] += tap[0] * m;
            r[i] += tap[1] * m;
        }
    }

private:
    std::array<DelayLine, 2> line;
    std::array<OnePole, 2> lp, hp;
    Smooth mix, feedback;
    float sr = 48000.0f, samples = -1.0f;
};

//==============================================================================
// Reverb propia: difusores en serie y una red de 8 retardos realimentados.
class Reverb
{
public:
    void prepare (float sampleRate)
    {
        sr = sampleRate;
        pre.resize ((int) (0.25f * sr));
        for (size_t i = 0; i < 8; ++i) line[i].resize ((int) (lengths[i] * maxScale * 0.001f * sr) + 64);
        for (size_t c = 0; c < 2; ++c)
            for (size_t i = 0; i < 4; ++i) diffuser[c][i].resize ((int) (diffusion[i] * 1.2f * 0.001f * sr) + 8);
        reset();
    }

    void reset()
    {
        pre.clear();
        for (auto& d : line) d.clear();
        for (auto& c : diffuser) for (auto& d : c) d.clear();
        for (auto& d : damp) d.z = 0.0f;
        for (auto& d : lowCut) d.z = 0.0f;
        mix.set (0.0f);
        scale = -1.0f;
        phase = 0.0f;
    }

    void process (float* l, float* r, int n, const Params& p, float coef)
    {
        mix.advance (p.reverb.on ? p.reverb.mix : 0.0f, coef, n);
        const float goal = 0.35f + (maxScale - 0.35f) * std::clamp (p.reverb.size, 0.0f, 1.0f);
        if (mix.silent())
        {
            if (scale >= 0.0f) reset();
            return;
        }
        if (scale < 0.0f) scale = goal;

        std::array<float, 8> gain;
        for (size_t i = 0; i < 8; ++i)     // cada línea pierde 60 dB en "decay" segundos
            gain[i] = std::pow (10.0f, -3.0f * lengths[i] * goal * 0.001f / std::max (p.reverb.decay, 0.05f));
        const float dampCoef = OnePole::coef (20000.0f * std::pow (0.04f, p.reverb.damping), sr);
        const float cutCoef = OnePole::coef (90.0f, sr);
        const float glide = 1.0f - std::exp (-1.0f / (0.15f * sr));
        const float preSamples = std::clamp (p.reverb.preDelayMs, 0.0f, 200.0f) * 0.001f * sr;

        for (int i = 0; i < n; ++i)
        {
            scale += (goal - scale) * glide;
            phase += 0.4f / sr;
            if (phase >= 1.0f) phase -= 1.0f;

            // Entrada: retardo previo (en mono) más algo de la señal estéreo, y difusión.
            const float side = 0.5f * (l[i] - r[i]);
            pre.push (0.5f * (l[i] + r[i]));
            const float mid = pre.readSmooth (1.0f + preSamples);
            float in[2] = { mid + side * 0.5f, mid - side * 0.5f };
            for (size_t c = 0; c < 2; ++c)
            {
                in[c] -= lowCut[c].process (in[c], cutCoef);
                for (size_t k = 0; k < 4; ++k)
                {
                    auto& d = diffuser[c][k];
                    const int len = (int) (diffusion[k] * (c == 0 ? 1.0f : 1.13f) * 0.001f * sr);
                    const float z = d.read (len - 1), v = in[c] - 0.6f * z;
                    d.push (v);
                    in[c] = z + 0.6f * v;
                }
            }

            std::array<float, 8> tap;
            float sum = 0.0f;
            for (size_t k = 0; k < 8; ++k)
            {
                // Un vaivén mínimo evita que la cola suene metálica.
                const float wobble = k < 4 ? 5.0f * triangle (phase + 0.25f * (float) k) + 5.0f : 0.0f;
                tap[k] = damp[k].process (line[k].readSmooth (lengths[k] * scale * 0.001f * sr + wobble), dampCoef) * gain[k];
                sum += tap[k];
            }
            sum *= 0.25f;   // matriz de Householder: conserva la energía
            for (size_t k = 0; k < 8; ++k)
                line[k].push (tap[k] - sum + in[k & 1] * 0.5f);

            const float wetL = tap[0] - tap[2] + tap[4] - tap[6], wetR = tap[1] - tap[3] + tap[5] - tap[7];
            const float m = mix.at (i);
            l[i] = l[i] * (1.0f - 0.5f * m) + wetL * m;
            r[i] = r[i] * (1.0f - 0.5f * m) + wetR * m;
        }
    }

private:
    static float triangle (float p) { p -= std::floor (p); return p < 0.5f ? 4.0f * p - 1.0f : 3.0f - 4.0f * p; }

    static constexpr float maxScale = 1.6f;
    static constexpr std::array<float, 8> lengths { 31.7f, 37.3f, 41.9f, 47.1f, 53.9f, 59.3f, 67.1f, 73.7f };  // ms
    static constexpr std::array<float, 4> diffusion { 4.77f, 3.59f, 12.73f, 9.31f };                           // ms

    DelayLine pre;
    std::array<DelayLine, 8> line;
    std::array<std::array<DelayLine, 4>, 2> diffuser;
    std::array<OnePole, 8> damp;
    std::array<OnePole, 2> lowCut;
    Smooth mix;
    float sr = 48000.0f, scale = -1.0f, phase = 0.0f;
};

//==============================================================================
class Chain
{
public:
    static constexpr int latency = Distortion::latency;

    void prepare (double sampleRate)
    {
        const auto s = (float) sampleRate;
        sr = s;
        dist.prepare (s); eq.prepare (s); comp.prepare (s); chorus.prepare (s); delay.prepare (s); reverb.prepare (s);
        first = true;
    }

    void reset()
    {
        dist.reset(); eq.reset(); comp.reset(); chorus.reset(); delay.reset(); reverb.reset();
        first = true;
    }

    void process (float* l, float* r, int numSamples, const Params& p)
    {
        while (numSamples > 0)
        {
            const int n = std::min (numSamples, block);
            // En el primer bloque los mandos van directos a su valor.
            const float coef = first ? 1.0f : 1.0f - std::exp (-(float) n / (0.01f * sr));
            if (first) gain.set (p.gain);
            first = false;

            dist.process (l, r, n, p, coef);
            eq.process (l, r, n, p, coef);
            comp.process (l, r, n, p, coef);
            chorus.process (l, r, n, p, coef);
            delay.process (l, r, n, p, coef);
            reverb.process (l, r, n, p, coef);

            gain.advance (p.gain, coef, n);
            for (int i = 0; i < n; ++i) { l[i] *= gain.at (i); r[i] *= gain.at (i); }

            l += n; r += n; numSamples -= n;
        }
    }

private:
    Distortion dist;
    Equaliser eq;
    Compressor comp;
    Chorus chorus;
    Delay delay;
    Reverb reverb;
    Smooth gain;
    float sr = 48000.0f;
    bool first = true;
};

} // namespace fx
