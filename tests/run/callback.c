typedef int (*Callback)(int);
struct Handler { Callback cb; };
static int plus(int x) { return x + 1; }
static Callback get(void) { return plus; }
static int apply(Callback fn, int n) { return fn(n); }
int main(void) {
    struct Handler h = {plus};
    return get()((*h.cb)(apply(&plus, 39)));
}
