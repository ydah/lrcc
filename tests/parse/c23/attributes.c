[[nodiscard("use it")]] int f(int x [[maybe_unused]]) {
    [[gnu::const, vendor::test(a, [2], {nested(1)})]] int y = x;
    [[maybe_unused]] next: return y;
}
