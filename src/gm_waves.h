// Gremlinz: band-limited single-cycle waves. Saw, triangle and square, each as twenty tables half an octave apart, so a note
// reads one whose top harmonic still fits under half the sample rate. The method (and the FFT) is our own from Vectorz.
// Built once in the constructor of the first instance; read only afterwards. SPDX-License-Identifier: MIT
#pragma once
#include <cmath>
#include <cstdint>
#include <utility>
#include <vector>

namespace gm {

enum Wave { W_SAW, W_TRI, W_SQR, W_SIN, kWaves };

struct Rom
{
    static constexpr int kLevels = 20, kTop = 1000;
    std::vector<float> data;
    int offset[kLevels], shift[kLevels], stride = 0;

    static int sizeOf(int k) { return k < 2 ? 8192 : k < 6 ? 4096 : k < 8 ? 2048 : k < 10 ? 1024 : 512; }
    static int harmonics(int k)
    {
        static const int h[kLevels] = {kTop, 724, 512, 362, 256, 181, 128, 90, 64, 45, 32, 22, 16, 11, 8, 5, 4, 3, 2, 1};
        return h[k];
    }
    const float* at(int wave, int level) const { return data.data() + (size_t)wave * (size_t)stride + offset[level] + 1; }
    // The fullest table whose top harmonic stays below half the sample rate for this phase step (2^32 = one cycle a sample).
    static int levelFor(float inc)
    {
        const float room = 2147483648.0f / (inc > 1.0f ? inc : 1.0f);
        int k = 0;
        while (k < kLevels - 1 && (float)harmonics(k) > room) ++k;
        return k;
    }

    Rom()
    {
        for (int k = 0; k < kLevels; ++k)
        {
            offset[k] = stride; stride += sizeOf(k) + 3;
            int s = 32; for (int n = sizeOf(k); n > 1; n >>= 1) --s;
            shift[k] = s;
        }
        data.assign((size_t)stride * kWaves, 0.0f);
        std::vector<double> re(8192), im(8192);
        for (int w = 0; w < kWaves; ++w) for (int k = 0; k < kLevels; ++k)
        {
            const int n = sizeOf(k), top = harmonics(k) < n / 2 ? harmonics(k) : n / 2 - 1;
            for (int i = 0; i < n; ++i) re[(size_t)i] = im[(size_t)i] = 0;
            for (int h = 1; h <= top; ++h)
            {
                const double pi = 3.14159265358979323846;
                double a = 0;
                switch (w)
                {
                    case W_SAW: a = 2.0 / (pi * h); break;                                            // falls from +1 to -1; jumps at phase 0
                    case W_TRI: a = (h & 1) ? ((h & 2) ? -8.0 : 8.0) / (pi * pi * h * h) : 0; break;  // rises through 0 at phase 0
                    case W_SQR: a = (h & 1) ? 4.0 / (pi * h) : 0; break;
                    default:    a = h == 1 ? 1.0 : 0; break;
                }
                const double x = top > 1 ? (double)h / (top + 1) : 0, sigma = x > 0 ? std::sin(pi * x) / (pi * x) : 1;   // calms the ringing at the edge
                a *= 0.35 + 0.65 * sigma;
                im[(size_t)h] = -0.5 * a; im[(size_t)(n - h)] = 0.5 * a;                              // a sin(2 pi h t)
            }
            fft(re.data(), im.data(), n);
            float* t = data.data() + (size_t)w * (size_t)stride + offset[k] + 1;
            for (int i = 0; i < n; ++i) t[i] = (float)re[(size_t)i];
            t[-1] = t[n - 1]; t[n] = t[0]; t[n + 1] = t[1];
        }
    }

    static void fft(double* re, double* im, int n)                                                    // sum of x[k] e^{+i 2 pi k t / n}
    {
        for (int i = 1, j = 0; i < n; ++i)
        {
            int bit = n >> 1;
            for (; j & bit; bit >>= 1) j ^= bit;
            j ^= bit;
            if (i < j) { std::swap(re[i], re[j]); std::swap(im[i], im[j]); }
        }
        const double pi = 3.14159265358979323846;
        for (int len = 2; len <= n; len <<= 1)
        {
            const double wr = std::cos(2 * pi / len), wi = std::sin(2 * pi / len);
            for (int i = 0; i < n; i += len)
            {
                double cr = 1, ci = 0;
                for (int k = 0; k < len / 2; ++k)
                {
                    const int a = i + k, b = a + len / 2;
                    const double xr = re[b] * cr - im[b] * ci, xi = re[b] * ci + im[b] * cr;
                    re[b] = re[a] - xr; im[b] = im[a] - xi;
                    re[a] += xr; im[a] += xi;
                    const double nr = cr * wr - ci * wi;
                    ci = cr * wi + ci * wr; cr = nr;
                }
            }
        }
    }
};
inline const Rom& rom() { static const Rom r; return r; }

inline float sin32(uint32_t ph)                                                                       // sine of a phase, within 0.1 %
{
    const float x = (float)(int32_t)ph * (1.0f / 2147483648.0f), y = 4.0f * x * (1.0f - std::fabs(x));
    return y + 0.225f * (y * std::fabs(y) - y);
}
inline float cosine(uint32_t ph)                                                                      // cosine of a phase, within 0.0004 %
{
    const float z = 0.5f - std::fabs((float)(int32_t)ph * (1.0f / 2147483648.0f)), q = z * z;
    return z * (3.14159265f + q * (-5.16771278f + q * (2.55016404f + q * (-0.59926453f + q * 0.08214589f))));
}

} // namespace gm
