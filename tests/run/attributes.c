#if __has_c_attribute(__nodiscard__) != 202311L
#error missing alternate spelling
#endif
[[vendor::extension(1, [2])]];
struct [[nodiscard]] Pair { [[maybe_unused]] int n; };
enum [[maybe_unused]] State { OLD [[deprecated("use " "NEW")]], NEW };
typedef int Action(int);
Action [[reproducible]] first;
[[nodiscard]] Action second;
Action third [[nodiscard]];
[[noreturn]] void stop(void);
[[_Noreturn]] void halt(void);
[[__nodiscard__("use the result")]] int answer([[maybe_unused]] int ignored) [[reproducible]] {
    return 40;
}
int main(void) {
    int (*fn)(int) [[unsequenced]] = answer;
    [[maybe_unused, maybe_unused]] int n = fn(0);
    switch (n) {
    case 40:
        if (n) { ++n; [[fallthrough]]; }
    case 41:
        ++n;
        [[fallthrough]];
    default:
        break;
    }
    [[maybe_unused]] done: return n;
}
