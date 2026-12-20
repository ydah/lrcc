enum Small : unsigned char;
static_assert(sizeof(enum Small) == 1);
enum Small : unsigned char { zero, max = 255 };
enum Large { first = 0xffffffffU, next, more = next + 1 };
enum Sign { low = -1, high = 0xffffffffU };
static_assert(sizeof(enum Large) == 8);
static_assert(sizeof(enum Sign) == 8);
int main(void) {
    enum Small s = max;
    enum Large l = more;
    enum Sign i = low;
    if (i >= 0 || high < 1 || s != 255 || l != 4294967297L) return 1;
    return 42;
}
