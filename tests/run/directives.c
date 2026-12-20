#define TEXT(x) #x
#define HEADER <stddef.h>
#define SELF "directives.c"
#if defined(UNSET) || !defined HEADER || !defined(SELF)
#error incorrect macro state
#endif
#undef HEADER
#if defined HEADER || __has_c_attribute(vendor::unknown) || !__has_c_attribute(nodiscard)
#error incorrect query result
#endif
#define HEADER <stddef.h>
#if !__has_include(HEADER) || __has_embed(SELF limit(0)) != __STDC_EMBED_EMPTY__
#error incorrect macro-expanded query
#endif
#if __has_embed(SELF vendor::custom(1))
#error unexpected custom parameter
#endif
#if !__has_include(<stddef.h>) || !__has_embed("directives.c" limit(1))
#error Missing resource
#endif
static const unsigned char first[] = {
#embed "directives.c" limit(1) prefix(1,) suffix(,2) if_empty(0)
};
static const unsigned char empty[] = {
#embed SELF limit(0) if_empty(42)
};
static const unsigned char bytes[] = {
#embed SELF limit(2)
};
static_assert(sizeof(empty) == 1 && sizeof(bytes) == 2);
int main(void) {
    if (empty[0] != 42 || bytes[0] != '#' || bytes[1] != 'd') return 2;
    int \u03b1 = u8'*';
    return sizeof(first) == 3 && first[1] == TEXT(#)[0] ? \u03b1 : 1;
}
