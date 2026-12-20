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

bool eval_integer(Node *n, int64_t *v) {
    if (!sem(n) || type(n)->kind == FLOAT_T) return false;
    Node *a = n->child;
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
    if (!eval_integer(a, &x)) return false;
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
    else if (!a->next || !sem(n)->op_type || !eval_integer(a->next, &y)) return false;
    else if (is(n, "&&") || is(n, "||")) *v = !!y;
    else return fold_binary(n->kind, sem(n)->op_type, x, y, v);
    return true;
}
