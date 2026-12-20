typedef __builtin_va_list va_list;
typedef double Wide;
struct File {
    int flags;
    unsigned mode : 4;
    char *buffer;
};
int flush(struct File *);
int read_args(char *, va_list);
float from_double(Wide);
int f(void *p) { return p == nullptr; }
int main(void) {
    struct File *file = nullptr;
    return f(file) + 41;
}
