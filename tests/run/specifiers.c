extern thread_local int shared;
extern _Thread_local int shared;
static inline int read_value(register const int *restrict p) {
    return *p;
}
static int internal = 42;
inline int result(void) { return internal; }
extern int result(void);
int main(void) {
    static auto x = 42UL;
    static_assert(sizeof(x) == sizeof(long));
    unsigned long long int y = 42;
    if (y != x || result() != x) return 1;
    int i = 42;
    extern int internal;
    return read_value(&i) + internal - 42;
}
