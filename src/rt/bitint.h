#ifndef LRCC_BITINT_H
#define LRCC_BITINT_H

#include <stdint.h>

#define LRCC_BITINT_MAXWIDTH 4096
#define BITINT_WORDS (LRCC_BITINT_MAXWIDTH / 64)

enum {
    W_CAST, W_BOOL, W_FROM_FLOAT, W_FROM_DOUBLE, W_TO_FLOAT, W_TO_DOUBLE,
    W_FROM_EXTENDED, W_TO_EXTENDED,
    W_ADD, W_SUB, W_MUL, W_DIV, W_MOD, W_NEG, W_NOT, W_AND, W_OR, W_XOR,
    W_SHL, W_SHR, W_EQ, W_NE, W_LT, W_LE, W_GT, W_GE
};

// Little-endian limbs. Negative widths denote signed operands.
int __lrcc_wide(uint64_t *out, int width, const uint64_t *lhs, int source,
                const uint64_t *rhs, int op);
#endif
