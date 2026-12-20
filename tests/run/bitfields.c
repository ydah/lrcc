struct Flags {
    char before;
    unsigned a:4;
    signed b:4;
    unsigned c:15;
    unsigned d:3;
    unsigned :0;
    unsigned long e:63;
};
static_assert(sizeof(struct Flags) == 16);
static struct Flags initial = {3, 9, -5, 23, 7, 1UL << 62};
int main(void) {
    struct Flags f = {.before=3, .a=9, .b=-5, .c=23, .d=7, .e=1UL << 62};
    if (initial.a != f.a || f.b != -5 || initial.b != -5 || f.c != initial.c) return 1;
    if (f.e != initial.e || f.e != (1UL << 62)) return 2;
    if (f.d++ != 7 || f.d || (f.a = 19) != 3) return 3;
    if (f.a - 4 >= 0 || ~f.a != -4L) return 4;
    f.b += 6;
    return f.before + f.a + f.b + f.c + (initial.a + initial.d - 4);
}
