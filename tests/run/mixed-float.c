#ifdef __STDC_IEC_60559_DFP__
#error decimal arithmetic is not enabled on this target
#endif
int main(void) {
    float f = 3.0f;
    double d = 4.0 - f;
    long double x = d * 2;
    x += f;
    return (x < 6.0 && 1.0 != f ? x : d) + 37;
}
