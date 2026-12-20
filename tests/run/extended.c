#include <float.h>
#include <stdarg.h>
int printf(const char *, ...);
static long double precise = 1.0000000000000000001L;
static const long double high = LDBL_MAX;
static long double fetch(int first, ...) {
    va_list ap;
    va_start(ap, first);
    long double x = va_arg(ap, long double);
    double y = va_arg(ap, double);
    va_end(ap);
    return x + y;
}
int main(void) {
    if (precise - 1 != LDBL_EPSILON || high <= 1e4000L || LDBL_TRUE_MIN <= 0) return 1;
    long double x = fetch(0, 10.5L, 0.5f);
    if (x++ != 11 || ++x != 13 || -x != -13 || (int)-1.25L != -1) return 2;
    x *= 8;
    if (x / 4 != 26 || !(x > 20 && x >= 104 && x < 105 && x <= 104)) return 3;
    if (printf("%.2Lf\n", x) != 7) return 4;
    unsigned long u = -1;
    if ((unsigned long)(long double)u != u || (long double)u != 0xffffffffffffffffUL) return 5;
    long double zero = -0.0L, nan = zero / zero;
    if (zero || !nan || nan == nan || nan <= 0 || nan > 0 || !(nan != nan)) return 6;
    if ((double)precise != 1 || (float)x != 104.0f || (long double)(float)x != 104) return 7;
    unsigned _BitInt(128) n = (unsigned _BitInt(128))u << 10;
    if ((unsigned _BitInt(128))(long double)n != n) return 8;
    return x - 62;
}
