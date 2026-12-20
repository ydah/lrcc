typedef int T;
int (f)(int T) { T = 1; return T; }
int g(void) {
    for (int T = 2; T; --T) { int x = T; }
    T x = 0;
    { int T = 1, y = T * 2; }
    return x;
}
