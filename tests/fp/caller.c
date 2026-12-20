#include <complex.h>
long double extended(int,int,int,int,int,int,int,long double,...);
float _Complex single(float _Complex);
double _Complex pair(double _Complex);
long double _Complex quad(long double _Complex);
struct wrapper { long double value; };
struct wrapper record(struct wrapper);
int main(void) {
    if (extended(1,2,3,4,5,6,7,1.5L,2.5L) != 11) return 1;
    if (single(1 + 2*I) != 2 + 2*I) return 2;
    if (pair(1 + 2*I) != 2 + 2*I) return 3;
    if (quad(1 + 2*I) != 2 + 2*I) return 4;
    struct wrapper x = { 1.5L };
    if (record(x).value != 2.5L) return 5;
    return 0;
}
