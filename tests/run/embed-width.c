#if __has_embed("../constraints/three.bin" lrcc::width(16)) != __STDC_EMBED_NOT_FOUND__
#error incomplete final word
#endif
#if __has_embed("../constraints/three.bin" lrcc::width(16) limit(1)) != __STDC_EMBED_FOUND__
#error expected one word
#endif
#if __has_embed("../constraints/three.bin" lrcc::width(16) limit(0)) != __STDC_EMBED_EMPTY__
#error expected no words
#endif
static const unsigned words[] = {
#embed "../constraints/three.bin" lrcc::width(16) limit(1) prefix(1,) suffix(,2)
};
static_assert(sizeof(words) == 3 * sizeof(unsigned));
int main(void) {
    return words[0] == 1 && words[1] == 0x6261 && words[2] == 2 ? 42 : 1;
}
