#include "pp.h"
#include <time.h>

struct Macro {
    Token *name, *params, *body;
    bool function, variadic;
    Macro *next;
};

typedef struct Hide {
    Macro *macro;
    struct Hide *next;
} Hide;

typedef struct Arg {
    const char *name;
    Token *raw, *expanded;
    bool ready;
    struct Arg *next;
} Arg;

static Macro **lookup(PP *pp, const char *name) {
    unsigned hash = 0;
    for (const char *s = name; *s; ++s) hash = 31 * hash + (unsigned char)*s;
    Macro **slot = &pp->macros[hash % 1024];
    while (*slot && !is((*slot)->name, name)) slot = &(*slot)->next;
    return slot;
}

bool defined(PP *pp, Token *name) {
    return name && (*lookup(pp, name->text) || is(name, "__LINE__") || is(name, "__FILE__")
                    || is(name, "__has_builtin") || is(name, "__has_c_attribute")
                    || is(name, "__has_include_next") || is(name, "__has_include") || (pp->p->standard >= 23 && is(name, "__has_embed")));
}

void undefine(PP *pp, Token *name) {
    if (!ident(name) || name->next) {
        error_at(pp->p, name, "expected one macro name");
        return;
    }
    Macro **slot = lookup(pp, name->text);
    if (*slot) *slot = (*slot)->next;
}

static bool same_tokens(Token *a, Token *b, bool replacement) {
    bool separate = false;
    while (a && b) {
        if (!is(a, b->text) || (separate && a->space != b->space)) return false;
        separate = replacement;
        a = a->next;
        b = b->next;
    }
    return !a && !b;
}

void define(PP *pp, Token *name) {
    if (!ident(name)) {
        error_at(pp->p, name, "expected macro name");
        return;
    }
    Macro *m = reserve(pp, sizeof *m);
    m->name = name;
    Token *t = name->next;
    if (is(t, "(") && !t->space) {
        m->function = true;
        Token **param = &m->params;
        t = t->next;
        if (!is(t, ")")) for (;;) {
            if (is(t, "...")) {
                *param = copy(pp, t);
                (*param)->text = "__VA_ARGS__";
                m->variadic = true;
                t = t->next;
                break;
            }
            if (!ident(t)) {
                error_at(pp->p, name, "expected macro parameter");
                return;
            }
            for (Token *a = m->params; a; a = a->next)
                if (is(a, t->text)) error_at(pp->p, t, "duplicate macro parameter");
            *param = copy(pp, t);
            param = &(*param)->next;
            t = t->next;
            if (is(t, "...")) {
                m->variadic = true;
                t = t->next;
                break;
            }
            if (!is(t, ",")) break;
            t = t->next;
        }
        if (!is(t, ")")) {
            error_at(pp->p, name, "expected ')' after macro parameters");
            return;
        }
        t = t->next;
    } else if (t && !t->space) {
        error_at(pp->p, name, "missing whitespace after macro name");
        return;
    }
    m->body = t;
    int depth = 0;
    for (; t; t = t->next) {
        if (is(t, "##") && (t == m->body || !t->next))
            error_at(pp->p, t, "paste operator at end of replacement list");
        if (m->function && is(t, "#") && !is(t->next, "__VA_OPT__")) {
            Token *a = m->params;
            while (a && !is(t->next, a->text)) a = a->next;
            if (!a) error_at(pp->p, t, "expected parameter after '#'");
        }
        if (depth) {
            if (is(t, "__VA_OPT__")) error_at(pp->p, t, "nested __VA_OPT__");
            if (is(t, "##") && depth == 1 && is(t->next, ")"))
                error_at(pp->p, t, "paste operator at end of __VA_OPT__");
            depth += is(t, "(") - is(t, ")");
        } else if (is(t, "__VA_OPT__")) {
            if (pp->p->standard < 23) error_at(pp->p, t, "__VA_OPT__ requires C23");
            if (!is(t->next, "(")) error_at(pp->p, t, "expected '(' after __VA_OPT__");
            else {
                t = t->next;
                depth = 1;
                if (is(t->next, "##")) error_at(pp->p, t, "paste operator at start of __VA_OPT__");
            }
            if (!m->variadic) error_at(pp->p, t, "expected variadic macro");
        }
        if (!m->variadic && is(t, "__VA_ARGS__"))
            error_at(pp->p, t, "expected variadic macro");
    }
    if (depth) error_at(pp->p, name, "unterminated __VA_OPT__");
    Macro **slot = lookup(pp, name->text);
    Macro *old = *slot;
    if (old) {
        if (m->function != old->function || m->variadic != old->variadic ||
            !same_tokens(m->params, old->params, false) || !same_tokens(m->body, old->body, true))
            error_at(pp->p, name, "incompatible macro redefinition of '%s'", name->text);
        return;
    }
    *slot = m;
}

Token *number(PP *pp, Token *at, long value) {
    Token *r = copy(pp, at);
    char buf[32];
    int n = snprintf(buf, sizeof buf, "%ld", value);
    r->text = intern(pp->p, buf, n);
    return r;
}

static Token *stringify(PP *pp, Token *at, Token *t) {
    size_t n = 3;
    for (Token *it = t; it; it = it->next) n += strlen(it->text) * 2 + 1;
    char *buf = reserve(pp, n), *d = buf;
    *d++ = '"';
    for (Token *it = t; it; it = it->next) {
        if (!*it->text) continue;
        if (d != buf + 1 && (it->space || it->bol)) *d++ = ' ';
        for (const char *s = it->text; *s; ++s) {
            if (*s == '"' || *s == '\\') *d++ = '\\';
            *d++ = *s;
        }
    }
    *d++ = '"';
    Token *r = copy(pp, at);
    r->text = intern(pp->p, buf, d - buf);
    return r;
}

static Token *clone_list(PP *pp, Token *t) {
    Token head = {0}, *tail = &head;
    for (; t; t = t->next) tail = tail->next = copy(pp, t);
    return head.next;
}

static Arg *arguments(PP *pp, Macro *m, Token *call, Token **close) {
    Token *t = call->next->next;
    Arg head = {0}, *tail = &head;
    for (Token *param = m->params; param; param = param->next) {
        bool rest = m->variadic && !param->next;
        if (param != m->params) {
            if (is(t, ",")) t = t->next;
            else if (!rest || pp->p->standard < 23) {
                error_at(pp->p, call, "too few macro arguments");
                return NULL;
            }
        }
        tail = tail->next = reserve(pp, sizeof *tail);
        tail->name = param->text;
        int depth = 0;
        Token **arg = &tail->raw;
        while (t) {
            if (!depth && (is(t, ")") || (!rest && is(t, ",")))) break;
            depth += is(t, "(") - is(t, ")");
            *arg = copy(pp, t);
            arg = &(*arg)->next;
            t = t->next;
        }
    }
    if (!is(t, ")")) {
        error_at(pp->p, call, t ? "too many macro arguments" : "unterminated macro arguments");
        return NULL;
    }
    *close = t;
    return head.next;
}

static Arg *arg_named(Arg *args, Token *t) {
    for (; args; args = args->next)
        if (is(t, args->name)) return args;
    return NULL;
}

static Token *prescan(PP *pp, Arg *a) {
    if (!a->ready) {
        a->expanded = expand(pp, clone_list(pp, a->raw));
        a->ready = true;
    }
    return clone_list(pp, a->expanded);
}

static void paste(PP *pp, Token *left, Token *right) {
    char *buf = reserve(pp, strlen(left->text) + strlen(right->text) + 1);
    strcpy(buf, left->text);
    strcat(buf, right->text);
    Token *r = tokenize(pp->p, left->file, buf);
    if (!r || r->next)
        error_at(pp->p, left, "cannot paste '%s' and '%s'", left->text, right->text);
    else left->text = r->text;
}

static Token *substitute(PP *pp, Macro *m, Arg *args, Token *t, Token *end) {
    Token head = {0}, *tail = &head;
    bool join = false;
    for (; t != end; t = t->next) {
        if (is(t, "##")) {
            join = true;
            continue;
        }
        Token *piece;
        bool space = t->space;
        bool quote = m->function && is(t, "#");
        if (quote) t = t->next;
        Arg *a = arg_named(args, t);
        if (is(t, "__VA_OPT__")) {
            Token *start = t->next->next;
            int depth = 1;
            for (t = start; t != end; t = t->next) {
                depth += is(t, "(") - is(t, ")");
                if (!depth) break;
            }
            Arg *rest = args;
            while (rest && rest->next) rest = rest->next;
            piece = rest && prescan(pp, rest) ? substitute(pp, m, args, start, t) : NULL;
        } else if (a) {
            piece = quote || join || is(t->next, "##") ? clone_list(pp, a->raw) : prescan(pp, a);
        } else piece = copy(pp, t);

        if (quote) piece = stringify(pp, t, piece);
        if (!piece && (join || is(t->next, "##"))) {
            piece = copy(pp, t);
            piece->text = "";
        }
        if (piece) piece->space = space;
        if (join && tail != &head && piece) {
            if (!*tail->text) tail->text = piece->text;
            else if (*piece->text) paste(pp, tail, piece);
            piece = piece->next;
        }
        join = false;
        tail->next = piece;
        while (tail->next) tail = tail->next;
    }
    if (!end) {
        Token **slot = &head.next;
        while (*slot) {
            if (*(*slot)->text) slot = &(*slot)->next;
            else *slot = (*slot)->next;
        }
    }
    return head.next;
}

static bool hidden(Hide *set, Macro *m) {
    for (; set; set = set->next)
        if (set->macro == m) return true;
    return false;
}

static Hide *hide(PP *pp, Hide *set, Macro *m) {
    Hide *h = reserve(pp, sizeof *h);
    *h = (Hide){ m, set };
    return h;
}

Token *expand(PP *pp, Token *t) {
    if (++pp->depth > 200) {
        error_at(pp->p, t, "macro nesting too deep");
        --pp->depth;
        return NULL;
    }
    Token head = {0}, *tail = &head;
    while (t && !pp->p->errors) {
        Macro *m = ident(t) ? *lookup(pp, t->text) : NULL;
        if (!m || hidden(t->hide, m) || (m->function && !is(t->next, "("))) {
            if (is(t, "__LINE__")) tail = tail->next = number(pp, t, t->line);
            else if (is(t, "__FILE__")) {
                Token file = {.text = t->file};
                tail = tail->next = stringify(pp, t, &file);
            } else tail = tail->next = t;
            t = t->next;
            continue;
        }
        Token *close = t;
        Arg *args = m->function ? arguments(pp, m, t, &close) : NULL;
        if (pp->p->errors) break;
        Token *r = substitute(pp, m, args, m->body, NULL);
        Token **after = &r;
        for (Token *i = r; i; i = i->next) {
            i->file = t->file;
            i->line = t->line;
            i->column = t->column;
            i->bol = false;
            i->hide = hide(pp, i->hide, m);
            for (Hide *h = t->hide; h; h = h->next)
                if (!m->function || hidden(close->hide, h->macro))
                    i->hide = hide(pp, i->hide, h->macro);
            after = &i->next;
        }
        *after = close->next;
        if (r) {
            r->bol |= t->bol;
            r->space |= t->space;
            if (r != close->next) r->space = t->space;
        }
        t = r;
    }
    tail->next = NULL;
    --pp->depth;
    return head.next;
}

static void builtin(PP *pp, const char *name, const char *value) {
    Token *t = tokenize(pp->p, "<built-in>", name);
    t->next = tokenize(pp->p, "<built-in>", value);
    if (t->next) t->next->space = true;
    define(pp, t);
}

void init_macros(PP *pp) {
    static const char *const macros[] = {
        "__STDC__ 1", "__lrcc__ 1",
        "__STDC_UTF_16__ 1", "__STDC_UTF_32__ 1",
        "__x86_64__ 1", "__x86_64 1", "__amd64__ 1", "__amd64 1", "__linux__ 1",
        "__linux 1", "__gnu_linux__ 1", "__unix__ 1", "__unix 1", "__ELF__ 1",
        "__LP64__ 1", "_LP64 1", "__CHAR_BIT__ 8", "__SIZEOF_INT__ 4",
        "__SIZEOF_SHORT__ 2", "__SIZEOF_LONG__ 8", "__SIZEOF_LONG_LONG__ 8",
        "__SIZEOF_POINTER__ 8", "__SIZEOF_FLOAT__ 4", "__SIZEOF_DOUBLE__ 8",
        "__SIZEOF_LONG_DOUBLE__ 16", "__SIZEOF_SIZE_T__ 8", "__SIZEOF_PTRDIFF_T__ 8",
        "__BYTE_ORDER__ __ORDER_LITTLE_ENDIAN__", "__ORDER_LITTLE_ENDIAN__ 1234",
        "__ORDER_BIG_ENDIAN__ 4321", "__SIZE_TYPE__ long unsigned int",
        "__PTRDIFF_TYPE__ long int", "__WCHAR_TYPE__ int", "__WINT_TYPE__ unsigned int",
        "__INTMAX_TYPE__ long int", "__UINTMAX_TYPE__ long unsigned int", NULL
    };
    for (int i = 0; macros[i]; ++i) define(pp, tokenize(pp->p, "<built-in>", macros[i]));
    int std = pp->p->standard;
    builtin(pp, "__STDC_VERSION__", std == 11 ? "201112L" : std == 17 ? "201710L" : "202311L");
    if (std >= 23) {
        builtin(pp, "__STDC_EMBED_FOUND__", "1");
        builtin(pp, "__STDC_EMBED_EMPTY__", "2");
        builtin(pp, "__STDC_EMBED_NOT_FOUND__", "0");
    }
    if (!pp->p->gnu) builtin(pp, "__STRICT_ANSI__", "1");
    else {
        builtin(pp, "__USER_LABEL_PREFIX__", pp->p->darwin ? "_" : "");
        builtin(pp, "__GNUC__", "4");
        builtin(pp, "__GNUC_MINOR__", "2");
        builtin(pp, "__GNUC_PATCHLEVEL__", "1");
        builtin(pp, "__SIZEOF_INT128__", "16");
    }
    if (pp->p->no_atomics) builtin(pp, "__STDC_NO_ATOMICS__", "1");
    builtin(pp, "__STDC_HOSTED__", pp->p->freestanding ? "0" : "1");
    time_t now = time(NULL);
    struct tm *tm = localtime(&now);
    char buf[64];
    if (tm) {
        strftime(buf, sizeof buf, "\"%b %d %Y\"", tm);
        if (buf[5] == '0') buf[5] = ' ';
        builtin(pp, "__DATE__", buf);
        strftime(buf, sizeof buf, "\"%H:%M:%S\"", tm);
        builtin(pp, "__TIME__", buf);
    }
    for (int i = 0; i < pp->p->nopts; ++i) {
        const char *arg = pp->p->opts[i];
        if (!strncmp(arg, "-U", 2)) undefine(pp, tokenize(pp->p, "<command line>", arg + 2));
        if (!strncmp(arg, "-D", 2)) {
            char *s = reserve(pp, strlen(arg) + 1);
            strcpy(s, arg + 2);
            char *eq = strchr(s, '=');
            if (eq) *eq = ' ';
            else strcat(s, " 1");
            define(pp, tokenize(pp->p, "<command line>", s));
        }
    }
}
