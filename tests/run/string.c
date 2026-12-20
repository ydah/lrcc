int printf(const char *, ...);
int main(void) {
    const char *s = "te" "st";
    if (s[1] != 'e' || s[4] != '\0' || sizeof("abc") != 4) return 1;
    if (printf("%s %d\n", s, 42) != 8) return 2;
    return '\x2a';
}
