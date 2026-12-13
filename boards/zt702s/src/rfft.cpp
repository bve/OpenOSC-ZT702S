// ZT702S: CMSIS-DSP's real FFT without its tables (about 19.9 KB of flash): the twiddles come from sinf/cosf as needed.
// Same interface and packed output as arm_rfft_fast_f32 (src/acquisition/spectrum.cpp): out[0] DC, out[1] Nyquist, then
// re/im of bins 1..N/2-1, unscaled. tests/rfft_check.cpp compares it with CMSIS-DSP on a computer.
#include "arm_math.h"
#include <cmath>

namespace {
constexpr unsigned Points = 2048, Half = Points / 2;
constexpr float TwoPi = 6.28318530717958647692f;
}

extern "C" arm_status arm_rfft_fast_init_f32(arm_rfft_fast_instance_f32 *s, uint16_t points) {
    if (points != Points) return ARM_MATH_ARGUMENT_ERROR; // shortcut: 2048 points only, the Spectrum's one size; add sizes when it gets more.
    s->fftLenRFFT = points;
    return ARM_MATH_SUCCESS;
}

// Forward only: the Spectrum never asks for the inverse (ifftFlag 0). The input is left as it was.
extern "C" void arm_rfft_fast_f32(const arm_rfft_fast_instance_f32 *, float32_t *in, float32_t *out, uint8_t) {
    // z[n] = x[2n] + i x[2n+1], N/2 complex points, put into out in bit-reversed order.
    for (unsigned i = 0, j = 0; i < Half; ++i) {
        out[2 * j] = in[2 * i];
        out[2 * j + 1] = in[2 * i + 1];
        unsigned bit = Half >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
    }
    // Radix-2 decimation in time; each twiddle computed once per stage.
    for (unsigned length = 2; length <= Half; length <<= 1) {
        const unsigned step = length / 2;
        for (unsigned k = 0; k < step; ++k) {
            const float angle = -TwoPi * float(k) / float(length), wr = cosf(angle), wi = sinf(angle);
            for (unsigned b = k; b < Half; b += length) {
                float *u = out + 2 * b, *v = out + 2 * (b + step);
                const float tr = v[0] * wr - v[1] * wi, ti = v[0] * wi + v[1] * wr;
                v[0] = u[0] - tr; v[1] = u[1] - ti;
                u[0] += tr; u[1] += ti;
            }
        }
    }
    // Z to the real sequence's spectrum: X[k] = E + W^k O with E = (Z[k] + Z*[N/2-k]) / 2, O = -i (Z[k] - Z*[N/2-k]) / 2;
    // bin N/2-k takes E* and O*.
    const float z0r = out[0], z0i = out[1];
    out[0] = z0r + z0i; // DC
    out[1] = z0r - z0i; // Nyquist
    for (unsigned k = 1; k <= Half / 2; ++k) {
        const unsigned m = Half - k;
        const float ar = out[2 * k], ai = out[2 * k + 1], br = out[2 * m], bi = out[2 * m + 1];
        const float er = 0.5f * (ar + br), ei = 0.5f * (ai - bi);
        const float or_ = 0.5f * (ai + bi), oi = -0.5f * (ar - br);
        const float angle = -TwoPi * float(k) / float(Points), wr = cosf(angle), wi = sinf(angle);
        const float tr = wr * or_ - wi * oi, ti = wr * oi + wi * or_; // W^k O
        out[2 * k] = er + tr; out[2 * k + 1] = ei + ti;
        // W^(N/2-k) = -conj(W^k): X[m] = E* + W^m O* = E* - conj(W^k O).
        out[2 * m] = er - tr; out[2 * m + 1] = -ei + ti;
    }
}
