int printf(const char *, ...);
float twice(float x) { return x * 2; }
double mix(int a, float b, int c, double d, int e, float f, int g, double h,
           int i, double j, int k, float l, int m, double n, float o, double p) {
    return a+b+c+d+e+f+g+h+i+j+k+l+m+n+o+p;
}
int main(void) {
    double v = mix(1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16);
    if (v != 136.0 || twice(0.5) != 1) return 1;
    if (printf("%.1f %.1f\n", twice(0.25f), 2.5) != 8) return 2;
    return twice(21);
}
