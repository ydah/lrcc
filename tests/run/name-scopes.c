typedef int T;
struct T { int field; };
int value = 1;
int inner(int value) {
    struct T t = {value};
    {
        int T = 3;
        int value = T;
        t.field += value;
    }
    T n = value;
    return t.field + n;
}
int main(void) {
    T n = 19;
    return inner(n) + value;
}
