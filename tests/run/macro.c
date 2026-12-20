#define CONCAT(a,b) a ## b
#define APPLY(f, ...) f(40 __VA_OPT__(,) __VA_ARGS__)
#if __STDC_VERSION__ >= 202311L && true
#define ADD(x,y) ((x)+(y))
#else
#error C23 required
#endif
int main(void) {
    int CONCAT(an, swer) = APPLY(ADD, 2);
    return answer;
}
