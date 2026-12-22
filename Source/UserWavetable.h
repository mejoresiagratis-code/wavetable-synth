#pragma once
#include <array>
#include <cmath>
#include <complex>
#include <vector>
#include "WavetableBank.h"

// Una wavetable dibujada o importada por el usuario: 32 formas de onda de 2048 muestras,
// más sus versiones con menos armónicos para que no haya aliasing en los agudos.
class UserWavetable
{
public:
    static constexpr int size = WavetableBank::tableSize, frames = WavetableBank::numFrames;
    static constexpr int levels = WavetableBank::numLevels, stride = WavetableBank::frameStride;
    using Shape = std::array<float, (size_t) size>;

    UserWavetable() : source ((size_t) frames), data ((size_t) levels * frames * stride, 0.0f) {}

    const Shape& shape (int f) const { return source[(size_t) f]; }
    const float* frame (int level, int f) const { return data.data() + (size_t) ((level * frames + f) * stride); }

    void setShape (int f, const Shape& shape)
    {
        source[(size_t) f] = shape;
        std::array<std::complex<double>, (size_t) size> spectrum, work;
        for (size_t i = 0; i < shape.size(); ++i) spectrum[i] = (double) shape[i];
        fft (spectrum, false);
        for (int level = 0; level < levels; ++level)
        {
            const int top = WavetableBank::harmonicsForLevel (level);
            work.fill ({});     // sin componente continua
            for (int h = 1; h <= top; ++h)
            {
                work[(size_t) h] = spectrum[(size_t) h];
                work[(size_t) (size - h)] = spectrum[(size_t) (size - h)];
            }
            fft (work, true);
            float* out = data.data() + (size_t) ((level * frames + f) * stride);
            for (int i = 0; i < size; ++i) out[i] = (float) (work[(size_t) i].real() / size);
            out[size] = out[0];
        }
    }

    // Transformada rápida de Fourier de 2048 puntos, sin normalizar.
    static void fft (std::array<std::complex<double>, (size_t) size>& x, bool inverse)
    {
        static const auto twiddle = []
        {
            std::array<std::complex<double>, (size_t) size / 2> t;
            for (size_t i = 0; i < t.size(); ++i) t[i] = std::polar (1.0, -6.283185307179586 * (double) i / size);
            return t;
        }();

        const auto n = x.size();
        for (size_t i = 1, j = 0; i < n; ++i)
        {
            size_t bit = n >> 1;
            for (; (j & bit) != 0; bit >>= 1) j ^= bit;
            j ^= bit;
            if (i < j) std::swap (x[i], x[j]);
        }
        for (size_t len = 2; len <= n; len <<= 1)
            for (size_t i = 0; i < n; i += len)
                for (size_t k = 0; k < len / 2; ++k)
                {
                    const auto w = twiddle[k * (n / len)];
                    const auto a = x[i + k], b = x[i + k + len / 2] * (inverse ? std::conj (w) : w);
                    x[i + k] = a + b;
                    x[i + k + len / 2] = a - b;
                }
    }

private:
    std::vector<Shape> source;
    std::vector<float> data;
};
