#include <stdarg.h>
long double extended(int a,int b,int c,int d,int e,int f,int g,long double x,...) {
    va_list ap;
    va_start(ap,x);
    long double y = va_arg(ap,long double);
    va_end(ap);
    return g + x + y;
}
float _Complex single(float _Complex x) { return x + 1; }
double _Complex pair(double _Complex x) { return x + 1; }
long double _Complex quad(long double _Complex x) { return x + 1; }
struct wrapper { long double value; };
struct wrapper record(struct wrapper x) {
    x.value += 1;
    return x;
}
