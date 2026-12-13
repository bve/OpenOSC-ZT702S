// Host check of src/rfft.cpp against CMSIS-DSP's arm_rfft_fast_f32 and an exact (double) DFT. Run from the repository:
//   clang++ -std=c++17 -O2 -D__GNUC_PYTHON__ -DARM_DSP_CONFIG_TABLES -DARM_FFT_ALLOW_TABLES -DARM_TABLE_TWIDDLECOEF_F32_1024
//     -DARM_TABLE_BITREVIDX_FLT_1024 -DARM_TABLE_TWIDDLECOEF_RFFT_F32_2048 -Ivendor/cmsis_dsp/Include
//     -Ivendor/cmsis_dsp/PrivateInclude boards/zt702s/tests/rfft_check.cpp <the CMSIS sources of scripts/cmsis_dsp.py>
// It prints the worst error of each against the exact DFT, relative to the largest bin, and fails when ours is worse
// than CMSIS-DSP's by more than a factor of 4 or above 1e-5.
#include "arm_math.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

#define arm_rfft_fast_init_f32 own_rfft_fast_init_f32
#define arm_rfft_fast_f32 own_rfft_fast_f32
#include "../src/rfft.cpp"
#undef arm_rfft_fast_init_f32
#undef arm_rfft_fast_f32

constexpr unsigned N = 2048;

static void exact(const std::vector<float> &x, std::vector<double> &out) { // the same packed layout
    out.assign(N, 0);
    for (unsigned k = 0; k <= N / 2; ++k) {
        double re = 0, im = 0;
        for (unsigned n = 0; n < N; ++n) {
            const double a = -2 * M_PI * double((unsigned long long)k * n % N) / N;
            re += x[n] * std::cos(a); im += x[n] * std::sin(a);
        }
        if (k == 0) out[0] = re;
        else if (k == N / 2) out[1] = re;
        else { out[2 * k] = re; out[2 * k + 1] = im; }
    }
}

static double worst(const std::vector<float> &got, const std::vector<double> &want) {
    double peak = 0, error = 0;
    for (unsigned i = 0; i < N; ++i) peak = std::fmax(peak, std::fabs(want[i]));
    for (unsigned i = 0; i < N; ++i) error = std::fmax(error, std::fabs(got[i] - want[i]));
    return peak ? error / peak : error;
}

int main() {
    arm_rfft_fast_instance_f32 cmsis, own;
    if (arm_rfft_fast_init_f32(&cmsis, N) != ARM_MATH_SUCCESS || own_rfft_fast_init_f32(&own, N) != ARM_MATH_SUCCESS ||
        own_rfft_fast_init_f32(&own, 1024) == ARM_MATH_SUCCESS || own_rfft_fast_init_f32(&own, N) != ARM_MATH_SUCCESS) return 2;
    std::srand(1);
    const char *names[] = {"random", "sine 37.3 bins + DC", "8-bit codes", "impulse", "Nyquist"};
    bool ok = true;
    for (unsigned c = 0; c < 5; ++c) {
        std::vector<float> x(N), a(N), b(N), in(N), outC(N), outO(N);
        for (unsigned n = 0; n < N; ++n)
            x[n] = c == 0 ? float(std::rand()) / RAND_MAX - 0.5f
                 : c == 1 ? float(100 * std::sin(2 * M_PI * 37.3 * n / N) + 12)
                 : c == 2 ? float(std::lround(100 * std::sin(2 * M_PI * 101 * n / N) + 3 * (float(std::rand()) / RAND_MAX - 0.5f)))
                 : c == 3 ? (n == 5 ? 1.0f : 0.0f) : (n & 1 ? -1.0f : 1.0f);
        std::vector<double> want;
        exact(x, want);
        in = x; arm_rfft_fast_f32(&cmsis, in.data(), outC.data(), 0);
        in = x; own_rfft_fast_f32(&own, in.data(), outO.data(), 0);
        bool kept = true;
        for (unsigned n = 0; n < N; ++n) kept &= in[n] == x[n];
        const double ec = worst(outC, want), eo = worst(outO, want);
        const bool pass = kept && eo <= 1e-5 && eo <= 4 * ec + 1e-7;
        ok &= pass;
        std::printf("%-22s CMSIS %.2e  own %.2e  input kept %s  %s\n", names[c], ec, eo, kept ? "yes" : "NO", pass ? "OK" : "FAIL");
    }
    std::puts(ok ? "rfft OK" : "rfft FAILED");
    return ok ? 0 : 1;
}
