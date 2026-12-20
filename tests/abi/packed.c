struct __attribute__((packed)) Record { char tag; int value; };
struct Record update(struct Record x);
#ifdef CALLEE
struct Record update(struct Record x) {
    x.value += x.tag;
    return x;
}
#else
int main(void) {
    struct Record x = {1, 41};
    return update(x).value != 42;
}
#endif
