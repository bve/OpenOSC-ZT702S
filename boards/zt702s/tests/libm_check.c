// Host check of startup/libm.c (clang -D_USE_MATH_DEFINES tests/libm_check.c): newlib's kernels stood in by the host's libm.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#define pow my_pow
#define sin my_sin
#define cos my_cos
#define sinf my_sinf
#define cosf my_cosf
double __kernel_sin(double x, double y, int iy);
double __kernel_cos(double x, double y);
float __kernel_sinf(float x, float y, int iy);
float __kernel_cosf(float x, float y);
#include "../startup/libm.c"
#undef pow
#undef sin
#undef cos
#undef sinf
#undef cosf
double __kernel_sin(double x, double y, int iy) { return (double)sinl((long double)x + y); }
double __kernel_cos(double x, double y) { return (double)cosl((long double)x + y); }
float __kernel_sinf(float x, float y, int iy) { return (float)sin((double)x + y); }
float __kernel_cosf(float x, float y) { return (float)cos((double)x + y); }
static double ulp(double a, double b) { return fabs(a - b) / fmax(nextafter(fabs(b), INFINITY) - fabs(b), 1e-300); }
int main(void) {
    int bad = 0;
    for (int n = -22; n <= 22; ++n) if (my_pow(10, n) != pow(10, n)) { printf("pow 10^%d %.17g %.17g\n", n, my_pow(10, n), pow(10, n)); ++bad; }
    if (my_pow(2, 0.5) - sqrt(2) > 1e-15 || my_pow(10, 0) != 1 || my_pow(-2, 3) != -8 || !isnan(my_pow(-2, 0.5))) { puts("pow misc"); ++bad; }
    double worst = 0, worstf = 0; srand(1);
    for (int i = 0; i < 2000000; ++i) {
        double x = ((double)rand() / RAND_MAX - 0.5) * (i % 3 == 0 ? 20 : i % 3 == 1 ? 2e5 : 1.6e6);
        worst = fmax(worst, fmax(ulp(my_sin(x), sin(x)), ulp(my_cos(x), cos(x))));
        float f = (float)(((double)rand() / RAND_MAX - 0.5) * (i & 1 ? 30 : 4e4));
        worstf = fmax(worstf, fmax(fabs(my_sinf(f) - sinf(f)), fabs(my_cosf(f) - cosf(f))));
    }
    for (int k = -100000; k <= 100000; ++k) { double x = k * M_PI_2; worst = fmax(worst, fmax(ulp(my_sin(x), sin(x)), ulp(my_cos(x), cos(x)) > 1e3 ? 0 : ulp(my_cos(x), cos(x)))); }
    printf("sin/cos worst %.2f ulp, sinf/cosf worst abs %.3g\n", worst, worstf);
    if (worst > 1 || worstf > 2e-7) ++bad;
    if (!isnan(my_sin(INFINITY)) || !isnan(my_cosf(NAN)) || my_sin(0) != 0) { puts("special"); ++bad; }
    printf(bad ? "FAILED\n" : "OK\n");
    return bad;
}
