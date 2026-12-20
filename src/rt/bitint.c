#include "bitint.h"
#include <string.h>

static int precision(int width) { return width < 0 ? -width : width; }

static void extend(uint64_t *out, int count, const uint64_t *a, int width) {
    int bits = precision(width);
    int n = (bits + 63) / 64;
    int copy = count < n ? count : n;
    memcpy(out, a, copy * 8);
    if (count < n) return;
    uint64_t sign = (uint64_t)1 << ((bits - 1) % 64);
    uint64_t fill = width < 0 && (a[n - 1] & sign) ? UINT64_MAX : 0;
    uint64_t mask = sign * 2 - 1;
    out[n - 1] = (out[n - 1] & mask) | (fill & ~mask);
    for (int j = n; j < count; j++) out[j] = fill;
}

static void trim(uint64_t *a, int bits) {
    if (bits % 64) a[bits / 64] &= ((uint64_t)1 << (bits % 64)) - 1;
}

static int compare(const uint64_t *a, const uint64_t *b, int n) {
    for (int i = n - 1; i >= 0; i--)
        if (a[i] != b[i]) return a[i] < b[i] ? -1 : 1;
    return 0;
}

static void add(uint64_t *out, const uint64_t *a, const uint64_t *b, int n, int sub) {
    uint64_t carry = sub;
    for (int i = 0; i < n; i++) {
        uint64_t x = a[i], y = sub ? ~b[i] : b[i];
        uint64_t sum = x + y + carry;
        carry = sum < x || (carry && sum == x);
        out[i] = sum;
    }
}

static void negate(uint64_t *a, int n) {
    uint64_t carry = 1;
    for (int i = 0; i < n; i++) {
        a[i] = ~a[i] + carry;
        carry = carry && !a[i];
    }
}

static void shift_left(uint64_t *a, int n, uint64_t bit) {
    for (int j = 0; j < n; j++) {
        uint64_t next = a[j] >> 63;
        a[j] = (a[j] << 1) | bit;
        bit = next;
    }
}

static int bit_at(const uint64_t *a, int i) {
    return (a[i / 64] >> (i % 64)) & 1;
}

static void set_bit(uint64_t *a, int i) {
    a[i / 64] |= (uint64_t)1 << (i % 64);
}

// Convert directly to binary32, binary64 or x87 extended to avoid rounding twice.
static uint64_t to_float(uint64_t *a, int bits, int negative, int fraction, uint64_t *out) {
    int bias = fraction == 63 ? 16383 : fraction == 52 ? 1023 : 127;
    int exponent = bits - 1;
    while (exponent >= 0 && !bit_at(a, exponent)) exponent--;
    if (exponent < 0) return 0;
    int shift = exponent - fraction;
    uint64_t significand = 0;
    for (int j = 0; j < fraction; j++)
        if (shift + j >= 0 && bit_at(a, shift + j)) set_bit(&significand, j);
    if (shift > 0 && bit_at(a, shift - 1)) {
        int sticky = significand & 1;
        for (int i = 0; !sticky && i < shift - 1; i++) sticky = bit_at(a, i);
        significand += sticky;
    }
    if (fraction == 63) {
        exponent += significand >> 63;
        out[1] = (exponent + bias) | (negative << 15);
        return significand | ((uint64_t)1 << 63);
    }
    uint64_t sign = (uint64_t)negative << (fraction == 52 ? 63 : 31);
    if (exponent > bias) return sign | ((uint64_t)(bias * 2 + 1) << fraction);
    return sign | (((uint64_t)(exponent + bias) << fraction) + significand);
}

static int from_float(uint64_t *out, int width, const uint64_t *src, int fraction) {
    uint64_t value = src[0];
    int bits = precision(width);
    int bias = fraction == 63 ? 16383 : fraction == 52 ? 1023 : 127;
    int field = fraction == 63 ? src[1] : value >> fraction;
    int negative = (field & (2 * bias + 2)) != 0;
    int exponent = (field & (2 * bias + 1)) - bias;
    if (exponent < 0) return 1;
    if (exponent > bias || exponent >= bits || (negative && width > 0)) return 0;
    if (width < 0 && exponent == bits - 1 &&
        (!negative || (value & (((uint64_t)1 << fraction) - 1)))) return 0;
    set_bit(out, exponent);
    for (int j = 1; j <= fraction && j <= exponent; j++)
        if (bit_at(&value, fraction - j)) set_bit(out, exponent - j);
    if (negative) negate(out, (bits + 63) / 64);
    return 1;
}

int __lrcc_wide(uint64_t *out, int width, const uint64_t *lhs, int source,
                const uint64_t *rhs, int op) {
    int bits = precision(width);
    int n = (bits + 63) / 64;
    uint64_t a[BITINT_WORDS], b[BITINT_WORDS];
    extend(a, n, lhs, source);
    if (op == W_BOOL) {
        for (int j = 0; j < n; j++) if (a[j]) return 1;
        return 0;
    }
    int neg_a = width < 0 && (a[n - 1] >> 63);
    if (op == W_TO_FLOAT || op == W_TO_DOUBLE || op == W_TO_EXTENDED) {
        if (op == W_TO_EXTENDED) out[1] = 0;
        if (neg_a) negate(a, n);
        *out = to_float(a, bits, neg_a, op == W_TO_FLOAT ? 23 : op == W_TO_DOUBLE ? 52 : 63, out);
        return 1;
    }
    if (rhs && op != W_SHL && op != W_SHR) extend(b, n, rhs, width);
    if (op >= W_EQ) {
        int neg_b = width < 0 && (b[n - 1] >> 63);
        int c = neg_a != neg_b ? (neg_a ? -1 : 1) : compare(a, b, n);
        if (op == W_EQ) return c == 0;
        if (op == W_NE) return c != 0;
        if (op == W_LT) return c < 0;
        if (op == W_LE) return c <= 0;
        if (op == W_GT) return c > 0;
        return c >= 0;
    }
    memset(out, 0, n * 8);
    if (op == W_CAST) memcpy(out, a, n * 8);
    else if (op == W_FROM_FLOAT || op == W_FROM_DOUBLE || op == W_FROM_EXTENDED) {
        if (!from_float(out, width, lhs, op == W_FROM_FLOAT ? 23 : op == W_FROM_DOUBLE ? 52 : 63)) return 0;
    } else if (op == W_ADD || op == W_SUB) add(out, a, b, n, op == W_SUB);
    else if (op == W_NEG) {
        memcpy(out, a, n * 8);
        negate(out, n);
    } else if (op == W_SHL || op == W_SHR) {
        if (*rhs >= (uint64_t)bits) return 0;
        int delta = (int)*rhs;
        for (int i = 0; i < bits; i++) {
            int j = op == W_SHL ? i - delta : i + delta;
            if (j >= 0 && (j < bits ? bit_at(a, j) : neg_a)) set_bit(out, i);
        }
    } else if (op == W_MUL) {
        for (int i = 0; i < bits; i++) {
            if (bit_at(b, i)) add(out, out, a, n, 0);
            shift_left(a, n, 0);
        }
    } else if (op == W_DIV || op == W_MOD) {
        int neg_b = width < 0 && (b[n - 1] >> 63);
        if (neg_a) negate(a, n);
        if (neg_b) negate(b, n);
        uint64_t rem[BITINT_WORDS] = {0};
        if (!compare(b, rem, n)) return 0;
        for (int j = bits - 1; j >= 0; j--) {
            shift_left(rem, n, bit_at(a, j));
            if (compare(rem, b, n) >= 0) {
                add(rem, rem, b, n, 1);
                set_bit(out, j);
            }
        }
        if (op == W_MOD) memcpy(out, rem, n * 8);
        if (op == W_MOD ? neg_a : neg_a != neg_b) negate(out, n);
    } else {
        for (int j = 0; j < n; j++) {
            if (op == W_NOT) out[j] = ~a[j];
            if (op == W_AND) out[j] = a[j] & b[j];
            if (op == W_OR) out[j] = a[j] | b[j];
            if (op == W_XOR) out[j] = a[j] ^ b[j];
        }
    }
    trim(out, bits);
    return 1;
}
