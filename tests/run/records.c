typedef struct { int a; } Small;
typedef struct { long a; int b; } Pair;
typedef struct { long a, b, c; int tail; } Large;
typedef struct { double x; int y; } Mixed;
typedef struct { char a, b, c; } Tiny;

static Small grow(Small a) {
    a.a++;
    return a;
}
static Pair plus(Pair a, int add) {
    Pair b = a;
    b.b += add;
    return b;
}
static Large move(Large a, Pair b, Mixed c) {
    a.b += b.a;
    a.c += c.x;
    return a;
}
static Mixed mixed(Mixed a, Mixed b) {
    a.x += b.x;
    a.y += b.y;
    return a;
}
static int spill(int a, int b, int c, int d, int e, Pair p, int f, Pair q) {
    return a+b+c+d+e+p.a+p.b+f+q.a+q.b;
}
static Tiny flip(Tiny v) {
    v.c = v.b;
    return v;
}
int main(void) {
    Small s = {41};
    Pair p = {5, 6};
    Large big = {1,2,3,4}, copy;
    Mixed value = {1.25,3};
    Tiny tiny = {1,2,3};
    if (grow(s).a != 42 || s.a != 41) return 1;
    if (plus(p, 1).b != 7 || p.b != 6) return 2;
    if (mixed(value, value).x != 2.5) return 3;
    copy = move(big, p, value);
    if (copy.b != 7 || copy.c != 4 || copy.tail != 4 || big.b != 2) return 4;
    if (flip(tiny).c != 2) return 5;
    return spill(1,2,3,4,5,p,5,p);
}
