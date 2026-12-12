/* Smaller pieces of libm for the 702's flash, in place of newlib's: pow (3.2 KB) and the reduction of large angles
   behind sin, cos, sinf and cosf (__kernel_rem_pio2 and __kernel_rem_pio2f with their callers, 5.6 KB). The angle
   reduction is fdlibm's own for medium arguments; newlib's kernels compute the rest, so the results stay the same.
   Not built with LTO: these replace the library's symbols. */
#include <math.h>
#include <stdint.h>
#include <string.h>

#define PIO4 7.85398163397448278999e-01

double __kernel_sin(double x, double y, int iy);
double __kernel_cos(double x, double y);
float __kernel_sinf(float x, float y, int iy);
float __kernel_cosf(float x, float y);

/* OpenOSC asks for powers of ten alone (ui/scope/format.cpp, ui/components/meter_trend.cpp): an integer exponent is
   multiplied out, exact up to 10^22 and correctly rounded as a reciprocal below 1.
   shortcut: a fractional exponent takes exp(y log x), a few ulp off; a caller that needs better wants newlib's pow. */
double pow(double x, double y) {
    if (fabs(y) <= 1024 && y == (double)(int32_t)y) {
        int32_t n = (int32_t)y;
        uint32_t k = n < 0 ? -(uint32_t)n : (uint32_t)n;
        double r = 1, b = x;
        for (; k; k >>= 1, b *= b)
            if (k & 1) r *= b;
        return n < 0 ? 1 / r : r;
    }
    return exp(y * log(x));
}

static int exponent(double x) {
    uint64_t bits;
    memcpy(&bits, &x, sizeof bits);
    return (int)(bits >> 52) & 0x7FF;
}

static int exponentf(float x) {
    uint32_t bits;
    memcpy(&bits, &x, sizeof bits);
    return (int)(bits >> 23) & 0xFF;
}

/* x - n pi/2 as y[0] + y[1], fdlibm's medium case (e_rem_pio2.c): exact for |x| below 2^19 pi/2.
   shortcut: above that it loses accuracy (newlib's big reduction is gone); OpenOSC's angles stay far below. */
static int reduce(double x, double *y) {
    static const double invpio2 = 6.36619772367581382433e-01, pio2_1 = 1.57079632673412561417e+00,
                        pio2_1t = 6.07710050650619224932e-11, pio2_2 = 6.07710050630396597660e-11,
                        pio2_2t = 2.02226624879595063154e-21, pio2_3 = 2.02226624871116645580e-21,
                        pio2_3t = 8.47842766036889956997e-32;
    const int n = (int)(x * invpio2 + (x < 0 ? -0.5 : 0.5));
    const double fn = n;
    double r = x - fn * pio2_1, w = fn * pio2_1t;
    y[0] = r - w;
    if (exponent(x) - exponent(y[0]) > 16) { /* cancellation: the second and third part of pi/2 */
        double t = r;
        w = fn * pio2_2;
        r = t - w;
        w = fn * pio2_2t - ((t - r) - w);
        y[0] = r - w;
        if (exponent(x) - exponent(y[0]) > 49) {
            t = r;
            w = fn * pio2_3;
            r = t - w;
            w = fn * pio2_3t - ((t - r) - w);
            y[0] = r - w;
        }
    }
    y[1] = (r - y[0]) - w;
    return n;
}

double sin(double x) {
    if (fabs(x) <= PIO4) return __kernel_sin(x, 0, 0);
    if (!isfinite(x)) return x - x;
    double y[2];
    switch (reduce(x, y) & 3) {
    case 0: return __kernel_sin(y[0], y[1], 1);
    case 1: return __kernel_cos(y[0], y[1]);
    case 2: return -__kernel_sin(y[0], y[1], 1);
    default: return -__kernel_cos(y[0], y[1]);
    }
}

double cos(double x) {
    if (fabs(x) <= PIO4) return __kernel_cos(x, 0);
    if (!isfinite(x)) return x - x;
    double y[2];
    switch (reduce(x, y) & 3) {
    case 0: return __kernel_cos(y[0], y[1]);
    case 1: return -__kernel_sin(y[0], y[1], 1);
    case 2: return -__kernel_cos(y[0], y[1]);
    default: return __kernel_sin(y[0], y[1], 1);
    }
}

/* The float twin: fdlibm's medium case in float up to 2^7 pi/2 (e_rem_pio2f.c), beyond it the double one above. */
static int reducef(float x, float *y) {
    static const float invpio2 = 6.3661980629e-01f, pio2_1 = 1.5707855225e+00f, pio2_1t = 1.0804334124e-05f,
                       pio2_2 = 1.0804273188e-05f, pio2_2t = 6.0770999344e-11f, pio2_3 = 6.0770943833e-11f,
                       pio2_3t = 6.1232342629e-17f;
    if (fabsf(x) > 201.06193f) {
        double d[2];
        const int n = reduce(x, d);
        y[0] = (float)d[0];
        y[1] = (float)((d[0] - y[0]) + d[1]);
        return n;
    }
    const int n = (int)(x * invpio2 + (x < 0 ? -0.5f : 0.5f));
    const float fn = (float)n;
    float r = x - fn * pio2_1, w = fn * pio2_1t;
    y[0] = r - w;
    if (exponentf(x) - exponentf(y[0]) > 8) {
        float t = r;
        w = fn * pio2_2;
        r = t - w;
        w = fn * pio2_2t - ((t - r) - w);
        y[0] = r - w;
        if (exponentf(x) - exponentf(y[0]) > 25) {
            t = r;
            w = fn * pio2_3;
            r = t - w;
            w = fn * pio2_3t - ((t - r) - w);
            y[0] = r - w;
        }
    }
    y[1] = (r - y[0]) - w;
    return n;
}

float sinf(float x) {
    if (fabsf(x) <= (float)PIO4) return __kernel_sinf(x, 0, 0);
    if (!isfinite(x)) return x - x;
    float y[2];
    switch (reducef(x, y) & 3) {
    case 0: return __kernel_sinf(y[0], y[1], 1);
    case 1: return __kernel_cosf(y[0], y[1]);
    case 2: return -__kernel_sinf(y[0], y[1], 1);
    default: return -__kernel_cosf(y[0], y[1]);
    }
}

float cosf(float x) {
    if (fabsf(x) <= (float)PIO4) return __kernel_cosf(x, 0);
    if (!isfinite(x)) return x - x;
    float y[2];
    switch (reducef(x, y) & 3) {
    case 0: return __kernel_cosf(y[0], y[1]);
    case 1: return -__kernel_sinf(y[0], y[1], 1);
    case 2: return -__kernel_cosf(y[0], y[1]);
    default: return __kernel_sinf(y[0], y[1], 1);
    }
}
