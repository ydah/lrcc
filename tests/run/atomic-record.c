struct Pair { long x, y; };
struct Tiny { short a, b; };
struct Three { char c[3]; };
int main(void) {
    struct Pair p = {7, 6};
    _Atomic(struct Pair) pair = p;
    struct Pair q = pair;
    if (q.x * q.y != 42 || alignof(_Atomic(struct Pair)) != 16) return 1;
    pair = (struct Pair){3, 4};
    q = pair;
    if (q.x != 3 || q.y != 4) return 2;
    _Atomic(struct Tiny) tiny;
    tiny = (struct Tiny){14, 3};
    struct Tiny r = tiny;
    if (r.a * r.b != 42) return 3;
    _Atomic(struct Three) three;
    three = (struct Three){{1, 2, 3}};
    struct Three t = three;
    if (t.c[0] != 1 || t.c[1] != 2 || t.c[2] != 3) return 4;
    return 42;
}
