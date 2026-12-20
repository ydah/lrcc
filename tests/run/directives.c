#define TEXT(x) #x
#if !__has_include(<stddef.h>) || !__has_embed("directives.c" limit(1))
#error Missing resource
#endif
static const unsigned char first[] = {
#embed "directives.c" limit(1) prefix(1,) suffix(,2) if_empty(0)
};
int main(void) {
    int \u03b1 = u8'*';
    return sizeof(first) == 3 && first[1] == TEXT(#)[0] ? \u03b1 : 1;
}
