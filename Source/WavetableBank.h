#pragma once
#include <cmath>
#include <vector>
#include <algorithm>

// Wavetables creados desde cero por código (matemática propia).
// No se usa ningún wavetable, código ni nombre de otros sintetizadores.
class WavetableBank
{
public:
    static constexpr int tableSize    = 2048;
    static constexpr int numFrames    = 32;
    static constexpr int numLevels    = 10;   // niveles anti-aliasing (por octavas)
    static constexpr int maxHarmonics = 512;
    static constexpr int numTables    = 4;

    static const char* tableName (int t)
    {
        static const char* names[numTables] = { "Basic Morph", "Vowels", "Digital Spectrum", "Glass" };
        return names[t];
    }

    WavetableBank()
    {
        data.assign ((size_t) numTables * numLevels * numFrames * (tableSize + 1), 0.0f);
        build();
    }

    // Elige el nivel adecuado para que no haya aliasing a esa frecuencia.
    static int levelForFrequency (double freq, double sampleRate)
    {
        const double allowed = sampleRate * 0.5 / std::max (freq, 1.0);
        int level = 0;
        while (level < numLevels - 1 && (maxHarmonics >> level) > allowed)
            ++level;
        return level;
    }

    // phase en [0,1), framePos en [0,1]
    float read (int table, int level, float framePos, float phase) const
    {
        const float fp = std::clamp (framePos, 0.0f, 1.0f) * (float) (numFrames - 1);
        const int f0 = std::min ((int) fp, numFrames - 1);
        const int f1 = std::min (f0 + 1, numFrames - 1);
        const float ff = fp - (float) f0;

        const float x = phase * (float) tableSize;
        const int i = std::min ((int) x, tableSize - 1);
        const float fr = x - (float) i;

        const float* a = frame (table, level, f0);
        const float* b = frame (table, level, f1);
        const float sa = a[i] + (a[i + 1] - a[i]) * fr;
        const float sb = b[i] + (b[i + 1] - b[i]) * fr;
        return sa + (sb - sa) * ff;
    }

private:
    std::vector<float> data;

    size_t offset (int table, int level, int f) const
    {
        return ((((size_t) table * numLevels + level) * numFrames) + f) * (tableSize + 1);
    }
    const float* frame (int table, int level, int f) const { return data.data() + offset (table, level, f); }

    static float lerp (float a, float b, float t) { return a + (b - a) * t; }
    static float sq (float x) { return x * x; }

    static float harmonicAmp (int table, float pos, int h)
    {
        const float fh = (float) h;
        const bool odd = (h % 2) != 0;

        switch (table)
        {
            case 0: // Basic Morph: seno -> triangulo -> sierra -> cuadrada
            {
                const float sine = (h == 1) ? 1.0f : 0.0f;
                const float tri  = odd ? ((((h - 1) / 2) % 2 == 0) ? 1.0f : -1.0f) / (fh * fh) : 0.0f;
                const float saw  = 1.0f / fh;
                const float squ  = odd ? 1.0f / fh : 0.0f;
                const float seg = pos * 3.0f;
                if (seg < 1.0f) return lerp (sine, tri, seg);
                if (seg < 2.0f) return lerp (tri, saw, seg - 1.0f);
                return lerp (saw, squ, std::min (seg - 2.0f, 1.0f));
            }
            case 1: // Vowels: sierra filtrada por formantes de vocales A E I O U
            {
                static const float f1[5] = { 800, 400, 270, 450, 325 };
                static const float f2[5] = { 1150, 1700, 2140, 800, 700 };
                const float s = std::min (pos * 4.0f, 3.999f);
                const int v = (int) s;
                const float t = s - (float) v;
                const float F1 = lerp (f1[v], f1[v + 1], t);
                const float F2 = lerp (f2[v], f2[v + 1], t);
                const float f0 = 110.0f;
                const float hz = fh * f0;
                const float env = std::exp (-sq ((hz - F1) / (0.15f * F1 + 60.0f)))
                                + 0.6f * std::exp (-sq ((hz - F2) / (0.12f * F2 + 80.0f)));
                return (1.0f / fh) * (0.04f + env);
            }
            case 2: // Digital Spectrum: un pico de armonicos que barre el espectro
            {
                const float c = 1.0f + pos * 30.0f;
                const float w = 1.5f + pos * 2.0f;
                return 0.15f / fh + std::exp (-sq ((fh - c) / w)) / std::sqrt (fh);
            }
            default: // Glass: mezcla de armonicos pares/impares con brillo
            {
                const float base = 1.0f / std::pow (fh, 1.2f);
                float a = odd ? base : pos * base;
                if (h % 7 == 0) a += 0.3f * pos / std::sqrt (fh);
                return a;
            }
        }
    }

    void build()
    {
        std::vector<float> sinT (tableSize);
        for (int i = 0; i < tableSize; ++i)
            sinT[(size_t) i] = (float) std::sin (6.283185307179586 * i / tableSize);

        std::vector<float> amps (maxHarmonics + 1, 0.0f);
        std::vector<float> tmp (tableSize);

        for (int t = 0; t < numTables; ++t)
        {
            for (int f = 0; f < numFrames; ++f)
            {
                const float pos = (float) f / (float) (numFrames - 1);
                for (int h = 1; h <= maxHarmonics; ++h)
                    amps[(size_t) h] = harmonicAmp (t, pos, h);

                float gain = 1.0f;
                for (int level = 0; level < numLevels; ++level)
                {
                    const int maxH = maxHarmonics >> level;
                    std::fill (tmp.begin(), tmp.end(), 0.0f);
                    for (int h = 1; h <= maxH; ++h)
                    {
                        const float a = amps[(size_t) h];
                        if (a == 0.0f) continue;
                        int idx = 0;
                        for (int n = 0; n < tableSize; ++n)
                        {
                            tmp[(size_t) n] += a * sinT[(size_t) idx];
                            idx = (idx + h) & (tableSize - 1);
                        }
                    }
                    if (level == 0)
                    {
                        float peak = 0.0f;
                        for (float s : tmp) peak = std::max (peak, std::abs (s));
                        gain = peak > 1.0e-6f ? 0.9f / peak : 1.0f;
                    }
                    float* dst = data.data() + offset (t, level, f);
                    for (int n = 0; n < tableSize; ++n) dst[n] = tmp[(size_t) n] * gain;
                    dst[tableSize] = dst[0]; // punto extra para interpolar sin saltos
                }
            }
        }
    }
};
