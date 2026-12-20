struct Pair { int x, y; };
int f(__builtin_va_list ap) {
    return __builtin_va_arg(ap, int) + __builtin_offsetof(struct Pair, y);
}
