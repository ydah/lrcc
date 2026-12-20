typedef unsigned U;
enum E : U;
enum E : U { ZERO, ONE [[deprecated]] = 1, };
struct Bits { enum E : 3; unsigned _BitInt(7) n : 7; };
static_assert(1);
constexpr int answer = 42;
thread_local alignas(8) int x;
bool b = true;
typeof_unqual(x) y = {};
typeof(int *) ptr = nullptr;
int f(int, ...) {
    label: auto n = (static int){1};
    return n;
    end:
}
int varargs(...) { return 0; }
