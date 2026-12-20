#include "src/ir/ir.h"

typedef long double _Complex Number;

static Number round_to(Type *t, Number n) {
    if (t->kind == COMPLEX_T) {
        if (t->size == 8) return (float _Complex)n;
        if (t->size == 16) return (double _Complex)n;
        return n;
    }
    if (t->size == 4) return (float)n;
    if (t->size == 8) return (double)n;
    return (long double)n;
}

static bool evaluate(Node *n, Number *out) {
    Type *t = type(n);
    if (!floating(t)) {
        if (t->bits > 64) {
            uint64_t words[BITINT_WORDS], result[2];
            if (!eval_wide(n, t, words)) return false;
            __lrcc_wide(result, width(t), words, width(t), NULL, W_TO_EXTENDED);
            long double value;
            memcpy(&value, result, 16);
            *out = value;
        } else {
            int64_t v;
            if (!eval_integer(n, &v)) return false;
            *out = t->unsig ? (long double)(uint64_t)v : (long double)v;
        }
        return true;
    }
    if (is(n, "number") || (sem(n)->obj && sem(n)->obj->constant)) {
        Object *o = sem(n)->obj;
        const void *src = o ? &o->value : &sem(n)->value;
        if (indirect(t)) src = o ? (void *)o->bytes : (void *)sem(n)->limbs;
        if (!src) return false;
        if (t->kind == COMPLEX_T) {
            if (t->size == 8) {
                float _Complex x;
                memcpy(&x, src, 8);
                *out = x;
            } else if (t->size == 16) {
                double _Complex x;
                memcpy(&x, src, 16);
                *out = x;
            } else memcpy(out, src, 32);
        } else if (t->size == 4) {
            float x;
            memcpy(&x, src, 4);
            *out = x;
        } else if (t->size == 8) {
            double x;
            memcpy(&x, src, 8);
            *out = x;
        } else {
            long double x;
            memcpy(&x, src, 16);
            *out = x;
        }
        return true;
    }
    Node *a = n->child, *b = a ? a->next : NULL;
    Number x, y;
    if (is(n, "?:")) {
        int64_t cond;
        if (!eval_integer(a, &cond) || !evaluate(cond ? b : b->next, &x)) return false;
    } else if (is(n, "cast")) {
        if (!evaluate(b, &x)) return false;
    } else {
        if (!a || !sem(a) || !evaluate(a, &x)) return false;
        if (is(n, "neg")) x = -x;
        else if (is(n, "real")) x = __builtin_creall(x);
        else if (is(n, "imag")) x = __builtin_cimagl(x);
        else if (!is(n, "pos")) {
            if (!b || !sem(b) || !evaluate(b, &y)) return false;
            if (is(n, "complex")) x = __builtin_complex((long double)x, (long double)y);
            else {
                // Preserve each operand's domain so an implicit +0i cannot change signs or NaNs.
                bool cx = type(a)->kind == COMPLEX_T, cy = type(b)->kind == COMPLEX_T;
#define APPLY(T, U) do { \
    if (is(n, "+")) x = (T)x + (U)y; \
    else if (is(n, "-")) x = (T)x - (U)y; \
    else if (is(n, "*")) x = (T)x * (U)y; \
    else if (is(n, "/")) x = (T)x / (U)y; \
    else return false; \
} while (0)
#define CALCULATE(T) do { \
    if (cx && cy) APPLY(T _Complex, T _Complex); \
    else if (cx) APPLY(T _Complex, T); \
    else if (cy) APPLY(T, T _Complex); \
    else APPLY(T, T); \
} while (0)
                if (real_type(t)->size == 4) CALCULATE(float);
                else if (real_type(t)->size == 8) CALCULATE(double);
                else CALCULATE(long double);
#undef CALCULATE
#undef APPLY
            }
        }
    }
    *out = round_to(t, x);
    return true;
}

static void store_real(unsigned char *dest, Type *t, long double x) {
    if (t->size == 4) {
        float f = x;
        memcpy(dest, &f, 4);
    } else if (t->size == 8) {
        double d = x;
        memcpy(dest, &d, 8);
    } else memcpy(dest, &x, 10);
}

void float_initializer(Parser *p, Init *init, bool exact, unsigned char *dest) {
    Node *n = init->expr;
    Type *t = init->type;
    Number x;
    if (!evaluate(n, &x)) {
        error_at(p, n->tok, "unsupported floating constant expression");
        return;
    }
    if (exact && round_to(t, x) != x) error_at(p, n->tok, "initializer not exactly representable");
    store_real(dest, real_type(t), __builtin_creall(x));
    if (t->kind == COMPLEX_T) store_real(dest + t->base->size, t->base, __builtin_cimagl(x));
}

bool float_to_integer(Node *n, Type *t, uint64_t *out) {
    Number x;
    if (!evaluate(n, &x)) return false;
    if (t->kind == BOOL_T) {
        *out = x != 0;
        return true;
    }
    if (t->kind != INT_T) return false;
    long double re = (long double)x;
    uint64_t bits[2] = {0};
    memcpy(bits, &re, 10);
    return __lrcc_wide(out, width(t), bits, -128, NULL, W_FROM_EXTENDED);
}

bool float_comparison(Node *n, int64_t *result) {
    Type *t = sem(n)->op_type;
    Number x, y;
    if (!evaluate(n->child, &x) || !evaluate(n->child->next, &y)) return false;
    x = round_to(t, x);
    y = round_to(t, y);
    if (is(n, "==")) *result = x == y;
    else if (is(n, "!=")) *result = x != y;
    else if (is(n, "<")) *result = (long double)x < (long double)y;
    else if (is(n, ">")) *result = (long double)x > (long double)y;
    else if (is(n, "<=")) *result = (long double)x <= (long double)y;
    else if (is(n, ">=")) *result = (long double)x >= (long double)y;
    else return false;
    return true;
}
