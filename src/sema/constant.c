#include "src/ir/ir.h"
#include <ctype.h>

static unsigned digit(int c) {
    return isdigit(c) ? c - '0' : tolower(c) - 'a' + 10;
}

static unsigned escape(Parser *p, Node *n, const char **cursor) {
    const char *str = *cursor;
    unsigned c = (unsigned char)*str++;
    if (c == '\\') {
        c = (unsigned char)*str++;
        const char *codes = "abfnrtv\\'\"?";
        const char *pos = strchr(codes, c);
        if (!c) error_at(p, n->tok, "incomplete escape sequence");
        else if (pos) c = "\a\b\f\n\r\t\v\\'\"?"[pos - codes];
        else if (c == 'x') {
            if (!isxdigit((unsigned char)*str)) error_at(p, n->tok, "invalid hex escape");
            c = 0;
            while (isxdigit((unsigned char)*str)) c = c * 16 + digit(*str++);
        } else if (c >= '0' && c <= '7') {
            c -= '0';
            for (int i = 0; i < 2 && *str >= '0' && *str <= '7'; i++)
                c = c * 8 + digit(*str++);
        } else error_at(p, n->tok, "unknown escape sequence");
    }
    *cursor = str;
    return c;
}

int literal_bytes(Parser *p, Node *n, unsigned char **bytes) {
    size_t size = strlen(n->tok->text) + 1;
    for (Node *s = n->child; s; s = s->next) size += strlen(s->tok->text);
    *bytes = alloc_mem(&p->unit, size);
    int len = 0;
    for (Node *s = n; s; s = s == n ? n->child : s->next) {
        const char *str = s->tok->text;
        if (!strncmp(str, "u8", 2)) str += 2;
        if (*str != '\'' && *str != '"') {
            error_at(p, s->tok, "unsupported literal prefix");
            return 0;
        }
        int quote = *str++;
        while (*str && *str != quote) (*bytes)[len++] = escape(p, s, &str);
    }
    return len;
}

int64_t convert_integer(Type *t, int64_t value) {
    if (t->kind == BOOL_T) return !!value;
    if (t->bits && t->bits < 64) {
        uint64_t sign = (uint64_t)1 << (t->bits - 1);
        uint64_t low = (uint64_t)value & (sign * 2 - 1);
        return (int64_t)(!t->unsig && (low & sign) ? low - sign * 2 : low);
    }
    switch (t->size) {
    case 1: return t->unsig ? (uint8_t)value : (int8_t)value;
    case 2: return t->unsig ? (uint16_t)value : (int16_t)value;
    case 4: return t->unsig ? (int64_t)(uint32_t)value : (int32_t)value;
    default: return value;
    }
}

bool fold_binary(const char *op, Type *t, int64_t lhs, int64_t rhs, int64_t *value) {
    int64_t x = convert_integer(t, lhs), y = convert_integer(t, rhs);
    uint64_t a = (uint64_t)x, b = (uint64_t)y, z;
    if (!strcmp(op, "+")) z = a + b;
    else if (!strcmp(op, "-")) z = a - b;
    else if (!strcmp(op, "*")) z = a * b;
    else if (!strcmp(op, "&")) z = a & b;
    else if (!strcmp(op, "|")) z = a | b;
    else if (!strcmp(op, "^")) z = a ^ b;
    else if (!strcmp(op, "==")) z = x == y;
    else if (!strcmp(op, "!=")) z = x != y;
    else if (!strcmp(op, ">=")) z = t->unsig ? a >= b : x >= y;
    else if (!strcmp(op, "<=")) z = t->unsig ? a <= b : x <= y;
    else if (!strcmp(op, ">")) z = t->unsig ? a > b : x > y;
    else if (!strcmp(op, "<")) z = t->unsig ? a < b : x < y;
    else if (!strcmp(op, "<<") && b < 64) z = a << b;
    else if (!strcmp(op, ">>") && b < 64) z = t->unsig ? a >> b : (uint64_t)(x >> b);
    else if (y && !(x == INT64_MIN && y == -1)) {
        if (!strcmp(op, "/")) z = t->unsig ? a / b : (uint64_t)(x / y);
        else if (!strcmp(op, "%")) z = t->unsig ? a % b : (uint64_t)(x % y);
        else return false;
    } else return false;
    *value = convert_integer(t, (int64_t)z);
    return true;
}

int wide_op(const char *op) {
    static const char *ops[] = {"+", "-", "*", "/", "%", "neg", "~", "&", "|", "^",
                                "<<", ">>", "==", "!=", "<", "<=", ">", ">="};
    for (int i = 0; i < (int)(sizeof ops / sizeof *ops); i++)
        if (!strcmp(ops[i], op)) return W_ADD + i;
    return -1;
}

static bool truth(Node *, int64_t *);

static bool wide_expr(Node *n, Type *t, uint64_t *out) {
    Node *a = n->child;
    if (is(n, "number") && sem(n)->limbs) {
        memcpy(out, sem(n)->limbs, t->size);
        return true;
    }
    if (is(n, "id") && sem(n)->obj && sem(n)->obj->constant && sem(n)->obj->bytes) {
        memcpy(out, sem(n)->obj->bytes, t->size);
        return true;
    }
    if (!a) return false;
    if (is(n, "cast")) return eval_wide(a->next, t, out);
    if (is(n, "pos")) return eval_wide(a, t, out);
    if (is(n, "?:")) {
        int64_t cond;
        return truth(a, &cond) && eval_wide(cond ? a->next : a->next->next, t, out);
    }
    int op = wide_op(n->kind);
    if (op == -1 || (!a->next && op != W_NOT && op != W_NEG)) return false;
    uint64_t x[BITINT_WORDS], y[BITINT_WORDS];
    if (!eval_wide(a, t, x)) return false;
    if (op == W_SHL || op == W_SHR) {
        int64_t shift;
        if (!eval_integer(a->next, &shift)) return false;
        y[0] = shift;
    } else if (a->next && !eval_wide(a->next, t, y)) return false;
    int result = __lrcc_wide(out, width(t), x, width(t), a->next ? y : NULL, op);
    if (op < W_EQ) return result;
    *out = result;
    return true;
}

bool eval_wide(Node *n, Type *t, uint64_t *out) {
    Type *src = type(n);
    uint64_t x[BITINT_WORDS];
    if (src->kind == FLOAT_T) {
        bool neg = is(n, "neg");
        if (neg || is(n, "pos")) n = n->child;
        if (!is(n, "number") && !(is(n, "id") && sem(n)->obj && sem(n)->obj->constant))
            return false;
        x[0] = sem(n)->value;
        if (neg) x[0] ^= (uint64_t)1 << (src->size * 8 - 1);
        return __lrcc_wide(out, width(t), x, width(src), NULL,
                           src->size == 4 ? W_FROM_FLOAT : W_FROM_DOUBLE);
    }
    if (src->bits > 64) {
        if (width(src) == width(t)) return wide_expr(n, src, out);
        if (!wide_expr(n, src, x)) return false;
    } else {
        int64_t v;
        if (!eval_integer(n, &v)) return false;
        x[0] = v;
    }
    return __lrcc_wide(out, width(t), x, width(src), NULL, W_CAST);
}

bool narrow_constant(Node *n, Type *to, int64_t *v) {
    uint64_t x[BITINT_WORDS];
    Type *t = type(n);
    if (t->bits <= 64) {
        if (!wide_expr(n, sem(n)->op_type, x)) return false;
        *v = x[0];
    } else {
        if (!wide_expr(n, t, x)) return false;
        if (!to) {
            int64_t low = (int64_t)x[0];
            uint64_t high[BITINT_WORDS];
            __lrcc_wide(high, width(t), x, low < 0 && !t->unsig ? -64 : 64, NULL, W_CAST);
            if (memcmp(x, high, t->size)) return false;
            *v = low;
        } else if (to->kind == BOOL_T) *v = __lrcc_wide(NULL, width(t), x, width(t), NULL, W_BOOL);
        else if (to->kind == FLOAT_T) {
            uint64_t result;
            __lrcc_wide(&result, width(t), x, width(t), NULL, to->size == 4 ? W_TO_FLOAT : W_TO_DOUBLE);
            *v = (int64_t)result;
        } else *v = convert_integer(to, (int64_t)x[0]);
    }
    return true;
}

static bool truth(Node *n, int64_t *v) {
    return sem(n) && type(n)->bits > 64 ? narrow_constant(n, &bool_type, v) : eval_integer(n, v);
}

bool eval_integer(Node *n, int64_t *v) {
    if (!sem(n) || type(n)->kind == FLOAT_T) return false;
    Node *a = n->child;
    if (type(n)->bits > 64) return narrow_constant(n, NULL, v);
    if (is(n, "cast") && type(a->next)->bits > 64) return narrow_constant(a->next, type(n), v);
    if (sem(n)->op_type && sem(n)->op_type->bits > 64 && wide_op(n->kind) >= W_EQ)
        return narrow_constant(n, type(n), v);
    if (is(n, "sizeof") && type(a)->bound) return false;
    if (is(n, "number") || is(n, "char") || is(n, "true") || is(n, "false") ||
        is(n, "nullptr") || is(n, "sizeof") || is(n, "alignof")) {
        *v = sem(n)->value;
        return true;
    }
    if (is(n, "id") && sem(n)->obj && sem(n)->obj->constant) {
        *v = sem(n)->obj->value;
        return true;
    }
    if (!a) return false;
    if (is(n, "cast")) {
        if (!eval_integer(a->next, v)) return false;
        *v = convert_integer(type(n), *v);
        return true;
    }
    int64_t x, y;
    if (is(n, "!") || is(n, "?:") || is(n, "||") || is(n, "&&")) {
        if (!truth(a, &x)) return false;
    } else if (!eval_integer(a, &x)) return false;
    if (is(n, "?:")) {
        if (!eval_integer(x ? a->next : a->next->next, v)) return false;
        *v = convert_integer(type(n), *v);
        return true;
    }
    if (is(n, "pos")) *v = x;
    else if (is(n, "neg")) *v = convert_integer(type(n), (int64_t)(-(uint64_t)x));
    else if (is(n, "!")) *v = !x;
    else if (is(n, "~")) *v = convert_integer(type(n), ~x);
    else if (is(n, "&&") && !x) *v = 0;
    else if (is(n, "||") && x) *v = 1;
    else if (is(n, "&&") || is(n, "||")) {
        if (!truth(a->next, &y)) return false;
        *v = !!y;
    } else if (!a->next || !sem(n)->op_type || !eval_integer(a->next, &y)) return false;
    else return fold_binary(n->kind, sem(n)->op_type, x, y, v);
    return true;
}
