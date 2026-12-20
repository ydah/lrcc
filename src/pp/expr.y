%{
#include "src/pp/pp.h"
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
    bool eval;
    uintmax_t result;
} Expr;

typedef Token *PP_LTYPE;
#define PP_LTYPE_IS_DECLARED 1
#include "src/parse/location.h"
#define PP_DEBUG 1
#define pp_debug (e->pp->p->trace_parser)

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
        if (ident(t)) return (Value){ .bits = e->pp->p->standard >= 23 && is(t, "true") };
        error_at(e->pp->p, t, "expected integer constant");
        return (Value){0};
    }
    if (strchr(s, '\'')) {
        char *buf = reserve(e->pp, strlen(s) + 1), *dst = buf;
        for (; *s; ++s) if (*s != '\'') *dst++ = *s;
        s = buf;
    }
    bool binary = s[0] == '0' && (s[1] == 'b' || s[1] == 'B');
    if (e->pp->p->standard < 23 && (binary || strpbrk(s, "wW")))
        error_at(e->pp->p, t, "integer constant requires C23");
    if (binary) s += 2;
    char *end;
    errno = 0;
    uintmax_t bits = strtoumax(s, &end, binary ? 2 : 0);
    if (errno || s == end || end[strspn(end, "UuLlWwBb")])
        error_at(e->pp->p, t, "invalid preprocessing integer");
    return (Value){ bits, bits > INTMAX_MAX || strpbrk(end, "uU") };
}

static Value binary(Expr *e, Token *op, Value a, Value b) {
    bool uns = a.uns || b.uns;
    uintmax_t x = a.bits, y = b.bits, n = 0;
    intmax_t sx = (intmax_t)x, sy = (intmax_t)y;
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
            if (e->eval) error_at(e->pp->p, op, "invalid shift count");
        } else if (is(op, "<<")) n = x << y;
        else n = uns ? x >> y : (uintmax_t)(sx >> y);
    } else if (!y) {
        if (e->eval) error_at(e->pp->p, op, "division by zero");
    } else if (!uns && sx == INTMAX_MIN && sy == -1) {
        if (e->eval) error_at(e->pp->p, op, "division overflow");
    } else if (is(op, "/")) n = uns ? x / y : (uintmax_t)(sx / sy);
    else n = uns ? x % y : (uintmax_t)(sx % sy);
    return (Value){ n, uns };
}

%}

%define api.prefix {pp_}
%define api.token.raw
%expect 0
%locations
%parse-param {Expr *e}
%lex-param {Expr *e}
%code provides {
static int pp_lex(PP_STYPE *, PP_LTYPE *, Expr *);
static void pp_error(PP_LTYPE *, Expr *, const char *);
}
%union {
    Value value;
    bool eval;
}
%token <value> CONSTANT "integer constant"
%token LPAREN "(" RPAREN ")" QUESTION "?" COLON ":"
%token OR "||" AND "&&" BOR "|" XOR "^" BAND "&" EQ "==" NE "!="
%token LT "<" GT ">" LE "<=" GE ">=" SHL "<<" SHR ">>"
%token PLUS "+" MINUS "-" MUL "*" DIV "/" MOD "%" NOT "!" INV "~"
%nterm <value> expr
%printer {
    if ($$.uns) fprintf(yyo, "%juU", $$.bits);
    else fprintf(yyo, "%jd", (intmax_t)$$.bits);
} <value>
%right "?" ":"
%left "||"
%left "&&"
%left "|"
%left "^"
%left "&"
%left "==" "!="
%left "<" ">" "<=" ">="
%left "<<" ">>"
%left "+" "-"
%left "*" "/" "%"
%precedence UNARY

/* Inline the operators so each production inherits its own precedence. */
%rule %inline op: "|" | "^" | "&" | "==" | "!=" | "<" | ">" | "<=" | ">="
                | "<<" | ">>" | "+" | "-" | "*" | "/" | "%" ;
%%
condition: expr { e->result = $expr.bits; } ;
expr: CONSTANT
    | "(" expr ")" { $$ = $2; }
    | "+" expr %prec UNARY { $$ = $2; }
    | "-" expr %prec UNARY { $$ = $2; $$.bits = -$$.bits; }
    | "~" expr %prec UNARY { $$ = $2; $$.bits = ~$$.bits; }
    | "!" expr %prec UNARY { $$ = (Value){ .bits = !$2.bits }; }
    | expr[a] op expr[b] { $$ = binary(e, @op, $a, $b); }
    /* Skipped operands still contribute their type and must parse successfully. */
    | expr[a] "&&" { $$ = e->eval; e->eval = e->eval && $a.bits; }[outer]<eval>
      expr[b] { e->eval = $outer; $$ = (Value){ .bits = $a.bits && $b.bits }; }
    | expr[a] "||" { $$ = e->eval; e->eval = e->eval && !$a.bits; }[outer]<eval>
      expr[b] { e->eval = $outer; $$ = (Value){ .bits = $a.bits || $b.bits }; }
    | expr[test] "?" { $$ = e->eval; e->eval = e->eval && $test.bits; }[outer]<eval>
      expr[yes] ":" { e->eval = $outer && !$test.bits; }
      expr[no] {
          e->eval = $outer;
          $$ = (Value){ $test.bits ? $yes.bits : $no.bits, $yes.uns || $no.uns };
      }
    ;
%%

static int pp_lex(PP_STYPE *value, PP_LTYPE *loc, Expr *e) {
    Token *t = e->t;
    *loc = t ? t : e->cmd;
    if (!t) return PP_EOF;
    e->t = t->next;
    static const struct { const char *text; int kind; } ops[] = {
        {"(", LPAREN}, {")", RPAREN}, {"?", QUESTION}, {":", COLON},
        {"||", OR}, {"&&", AND}, {"|", BOR}, {"^", XOR}, {"&", BAND},
        {"==", EQ}, {"!=", NE}, {"<", LT}, {">", GT}, {"<=", LE}, {">=", GE},
        {"<<", SHL}, {">>", SHR}, {"+", PLUS}, {"-", MINUS}, {"*", MUL},
        {"/", DIV}, {"%", MOD}, {"!", NOT}, {"~", INV}
    };
    for (size_t i = 0; i < sizeof ops / sizeof *ops; ++i)
        if (is(t, ops[i].text)) return ops[i].kind;
    value->value = constant(e, t);
    return CONSTANT;
}

static void pp_error(PP_LTYPE *loc, Expr *e, const char *msg) {
    error_at(e->pp->p, *loc, "preprocessing expression: %s", msg);
}

static long test_feature(PP *pp, Token *op, Token *arg) {
    if (is(op, "__has_builtin")) return 0;
    if (is(op, "__has_c_attribute")) {
        if (ident(arg) && is(arg->next, "::") && ident(arg->next->next) && !arg->next->next->next)
            return 0;
        if (!ident(arg) || arg->next) {
            error_at(pp->p, op, "expected attribute token");
            return 0;
        }
        return standard_attribute(arg->text) ? 202311 : 0;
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
    Expr expr = { .pp = pp, .cmd = cmd, .t = t, .eval = true };
    return pp_parse(&expr) ? 0 : expr.result;
}
