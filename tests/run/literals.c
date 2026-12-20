#if u8'\xff' != 255 || u'\xffff' != 65535
#error incorrect escape decoding
#endif
static_assert(_Generic(u8'*', unsigned char: 1, default: 0));
static_assert(_Generic("a" u8"b", unsigned char *: 1, default: 0));
int main(void) {
    if ((unsigned char)'\377' != 255 || u8'\xFF' != 255) return 1;
    const unsigned char *s = u8"\x02" "(" u8"!";
    return s[2] == '!' ? s[0] + s[1] : 2;
}
