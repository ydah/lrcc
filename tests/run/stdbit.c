#include <stdbit.h>

static_assert(__STDC_VERSION_STDBIT_H__ == 202311L);
static_assert(__STDC_ENDIAN_NATIVE__ == __STDC_ENDIAN_LITTLE__);
static_assert(__STDC_ENDIAN_BIG__ != __STDC_ENDIAN_LITTLE__);
static_assert(_Generic(stdc_bit_floor((unsigned char)3), unsigned char: 1, default: 0));
static_assert(_Generic(stdc_bit_ceil((unsigned short)3), unsigned short: 1, default: 0));
static_assert(_Generic(stdc_bit_floor(3UL), unsigned long: 1, default: 0));
static_assert(_Generic(stdc_bit_ceil(3ULL), unsigned long long: 1, default: 0));
static_assert(_Generic(stdc_bit_width(3UL), unsigned int: 1, default: 0));
static_assert(_Generic(stdc_has_single_bit(1U), bool: 1, default: 0));

int main(void) {
    unsigned char byte = 0xc3;
    if (stdc_leading_ones(byte) != 2 || stdc_trailing_ones(byte) != 2) return 1;
    if (stdc_first_leading_zero(byte) != 3 || stdc_first_trailing_zero(byte) != 3) return 2;
    if (stdc_first_leading_one_uc(0) || stdc_first_trailing_one_us(0)) return 3;
    if (stdc_first_leading_zero_uc(255) || stdc_first_trailing_zero_ui(~0U)) return 4;
    if (stdc_leading_zeros(0U) != 32 || stdc_trailing_zeros(0ULL) != 64) return 5;
    if (stdc_leading_ones_us(65535) != 16 || stdc_trailing_ones_ul(~0UL) != 64) return 6;
    if (stdc_first_leading_one(32U) != 27 || stdc_first_trailing_one(32U) != 6) return 7;
    if (stdc_count_ones(~0ULL) != 64 || stdc_count_zeros((unsigned short)3) != 14) return 8;
    if (stdc_has_single_bit(0U) || !stdc_has_single_bit(1UL << 63)) return 9;
    if (stdc_bit_width(0ULL) || stdc_bit_width_ull(~0ULL) != 64) return 10;
    if (stdc_bit_floor(0U) || stdc_bit_ceil(0U) != 1 || stdc_bit_ceil(1U) != 1) return 11;
    if (stdc_bit_floor(~0ULL) != 1ULL << 63 || stdc_bit_ceil(1ULL << 63) != 1ULL << 63)
        return 12;
    unsigned int n = 17;
    if (stdc_bit_ceil(n++) != 32 || n != 18 || stdc_bit_floor(n) != 16) return 13;
    return 42;
}
