#include "pp.h"
#include <errno.h>
#include <inttypes.h>
#include <limits.h>

/* Preprocessing arithmetic uses intmax_t and uintmax_t. Keep the bits unsigned
   during arithmetic, and interpret the sign for comparison, division and shift. */
typedef struct {
    uintmax_t bits;
    bool uns;
} Value;

typedef struct {
    PP *pp;
    Token *cmd, *t;
    int depth;
} Expr;

static int precedence(Token *op) {
    if (!op) return 0;
    static const char *const ops[][5] = {
        {NULL}, {"?"}, {"||"}, {"&&"}, {"|"}, {"^"}, {"&"}, {"==", "!="},
        {"<", ">", "<=", ">="}, {"<<", ">>"}, {"+", "-"}, {"*", "/", "%"}
    };
    for (size_t i = 1; i < sizeof ops / sizeof *ops; ++i)
        for (int j = 0; ops[i][j]; ++j)
            if (is(op, ops[i][j])) return (int)i;
    return 0;
}

static uintmax_t character(Expr *e, Token *t, const char *s) {
    uintmax_t value = (unsigned char)*s++;
    if (value == '\\') {
        const char *escapes = "abfnrtv\\'\"?";
        const char *escape = strchr(escapes, *s);
        if (*s && escape) {
            value = "\a\b\f\n\r\t\v\\'\"?"[escape - escapes];
            ++s;
        } else {
            int base = (*s == 'x' || *s == 'u' || *s == 'U') ? 16 : 8;
            if (base == 16) ++s;
            char *end;
            value = strtoumax(s, &end, base);
            uintmax_t max = t->text[0] == '\'' || t->text[1] == '8' ? UINT8_MAX :
                            t->text[0] == 'u' ? UINT16_MAX : UINT32_MAX;
            if (s == end) error_at(e->pp->p, t, "invalid escape");
            else if (value > max) error_at(e->pp->p, t, "escape sequence out of range");
            s = end;
        }
    }
    if (*s != '\'' || s[1]) error_at(e->pp->p, t, "invalid character constant");
    return value;
}

static Value constant(Expr *e, Token *t) {
    const char *s = t->text;
    if (!isdigit((unsigned char)*s)) {
        const char *quote = strchr(s, '\'');
        if (quote && quote[1]) return (Value){ .bits = character(e, t, quote + 1) };
        if (ident(t)) return (Value){ .bits = is(t, "true") };
        error_at(e->pp->p, t, "expected integer constant");
        return (Value){0};
    }
    if (strchr(s, '\'')) {
        char *buf = reserve(e->pp, strlen(s) + 1), *dst = buf;
        for (; *s; ++s) if (*s != '\'') *dst++ = *s;
        s = buf;
    }
    bool binary = s[0] == '0' && (s[1] == 'b' || s[1] == 'B');
    if (binary) s += 2;
    char *end;
    errno = 0;
    uintmax_t bits = strtoumax(s, &end, binary ? 2 : 0);
    if (errno || s == end || end[strspn(end, "UuLlWwBb")])
        error_at(e->pp->p, t, "invalid preprocessing integer");
    return (Value){ bits, bits > INTMAX_MAX || strpbrk(end, "uU") };
}

static Value binary(Expr *e, Token *op, Value a, Value b, bool eval) {
    bool uns = a.uns || b.uns;
    uintmax_t x = a.bits, y = b.bits, n = 0;
    intmax_t sx = (intmax_t)x, sy = (intmax_t)y;
    if (is(op, "&&")) return (Value){ .bits = x && y };
    if (is(op, "||")) return (Value){ .bits = x || y };
    if (is(op, "==")) return (Value){ .bits = x == y };
    if (is(op, "!=")) return (Value){ .bits = x != y };
    if (is(op, "<")) return (Value){ .bits = uns ? x < y : sx < sy };
    if (is(op, ">")) return (Value){ .bits = uns ? x > y : sx > sy };
    if (is(op, "<=")) return (Value){ .bits = uns ? x <= y : sx <= sy };
    if (is(op, ">=")) return (Value){ .bits = uns ? x >= y : sx >= sy };
    if (is(op, "+")) n = x + y;
    else if (is(op, "-")) n = x - y;
    else if (is(op, "*")) n = x * y;
    else if (is(op, "&")) n = x & y;
    else if (is(op, "^")) n = x ^ y;
    else if (is(op, "|")) n = x | y;
    else if (is(op, "<<") || is(op, ">>")) {
        uns = a.uns;
        if (y >= sizeof x * CHAR_BIT) {
            if (eval) error_at(e->pp->p, op, "invalid shift count");
        } else if (is(op, "<<")) n = x << y;
        else n = uns ? x >> y : (uintmax_t)(sx >> y);
    } else if (!y) {
        if (eval) error_at(e->pp->p, op, "division by zero");
    } else if (!uns && sx == INTMAX_MIN && sy == -1) {
        if (eval) error_at(e->pp->p, op, "division overflow");
    } else if (is(op, "/")) n = uns ? x / y : (uintmax_t)(sx / sy);
    else n = uns ? x % y : (uintmax_t)(sx % sy);
    return (Value){ n, uns };
}

static Value parse(Expr *e, int min, bool eval) {
    Token *t = e->t;
    if (!t || e->depth >= 512) {
        error_at(e->pp->p, e->cmd, t ? "expression nested too deeply" : "missing operand");
        return (Value){0};
    }
    ++e->depth;
    e->t = t->next;
    Value a;
    if (is(t, "(")) {
        a = parse(e, 1, eval);
        if (is(e->t, ")")) e->t = e->t->next;
        else error_at(e->pp->p, t, "unmatched '('");
    } else if (is(t, "!") || is(t, "~") || is(t, "+") || is(t, "-")) {
        a = parse(e, 12, eval);
        if (is(t, "!")) a = (Value){ .bits = !a.bits };
        if (is(t, "~")) a.bits = ~a.bits;
        if (is(t, "-")) a.bits = -a.bits;
    } else a = constant(e, t);
    int prec;
    while (!e->pp->p->errors && (prec = precedence(e->t)) >= min) {
        Token *op = e->t;
        e->t = op->next;
        if (is(op, "?")) {
            Value b = parse(e, 1, eval && a.bits);
            if (!is(e->t, ":")) {
                error_at(e->pp->p, op, "expected ':'");
                break;
            }
            e->t = e->t->next;
            Value c = parse(e, 1, eval && !a.bits);
            a = (Value){ a.bits ? b.bits : c.bits, b.uns || c.uns };
        } else {
            bool skip = (is(op, "||") && a.bits) || (is(op, "&&") && !a.bits);
            Value b = parse(e, prec + 1, eval && !skip);
            a = binary(e, op, a, b, eval);
        }
    }
    --e->depth;
    return a;
}

static long test_feature(PP *pp, Token *op, Token *arg) {
    if (is(op, "__has_builtin")) return 0;
    if (is(op, "__has_c_attribute")) {
        static const char *const attrs[] = {
            "deprecated", "fallthrough", "maybe_unused", "nodiscard",
            "noreturn", "_Noreturn", "reproducible", "unsequenced", NULL
        };
        if (ident(arg) && is(arg->next, "::") && ident(arg->next->next) && !arg->next->next->next)
            return 0;
        if (!ident(arg) || arg->next) {
            error_at(pp->p, op, "expected attribute token");
            return 0;
        }
        for (int i = 0; attrs[i]; ++i)
            if (is(arg, attrs[i])) return 202311;
        return 0;
    }
    return probe(pp, op, arg);
}

uintmax_t pp_evaluate(PP *pp, Token *cmd, Token *t) {
    for (Token **slot = &t; *slot; slot = &(*slot)->next) {
        Token *op = *slot;
        // The inner limit expression must see defined before its value is substituted.
        if (is(op, "__has_embed") && is(op->next, "(")) {
            int depth = 0;
            do {
                slot = &(*slot)->next;
                depth += is(*slot, "(") - is(*slot, ")");
            } while (depth && (*slot)->next);
            continue;
        }
        if (!is(op, "defined")) continue;
        if (!is(cmd, "if") && !is(cmd, "elif")) {
            error_at(pp->p, op, "defined in embed limit");
            return 0;
        }
        bool paren = is(op->next, "(");
        Token *name = paren ? op->next->next : op->next;
        if (!ident(name) || (paren && !is(name->next, ")"))) {
            error_at(pp->p, op, "expected macro name after defined");
            return 0;
        }
        *slot = number(pp, op, defined(pp, name));
        (*slot)->next = paren ? name->next->next : name->next;
    }
    t = expand(pp, t);
    for (Token **slot = &t; *slot; slot = &(*slot)->next) {
        Token *op = *slot;
        if (!is(op, "__has_c_attribute") && !is(op, "__has_builtin") &&
            !is(op, "__has_include_next") && !is(op, "__has_include") && !is(op, "__has_embed")) continue;
        if (!is(op->next, "(")) {
            error_at(pp->p, op, "expected '('");
            return 0;
        }
        Token **end = &op->next->next;
        int depth = 1;
        while (*end) {
            depth += is(*end, "(") - is(*end, ")");
            if (!depth) break;
            end = &(*end)->next;
        }
        if (!*end) {
            error_at(pp->p, op, "expected ')'");
            return 0;
        }
        Token *next = (*end)->next;
        *end = NULL;
        *slot = number(pp, op, test_feature(pp, op, op->next->next));
        (*slot)->next = next;
    }
    Expr expr = { pp, cmd, t, 0 };
    Value value = parse(&expr, 1, true);
    if (expr.t) error_at(pp->p, expr.t, "unexpected preprocessing token");
    return value.bits;
}
