#include "pp.h"

char *read_input(Parser *p, FILE *fp, Token *where, size_t limit, size_t *length) {
    size_t size = 8192, n = 0;
    char *buf = NULL;
    for (;;) {
        if (size - 1 > limit) size = limit + 1;
        char *next = realloc(buf, size);
        if (!next) {
            free(buf);
            error_at(p, where, "input too large");
            return NULL;
        }
        buf = next;
        n += fread(buf + n, 1, size - n - 1, fp);
        if (ferror(fp)) {
            free(buf);
            error_at(p, where, "cannot read input");
            return NULL;
        }
        if (n == limit || n < size - 1) break;
        if (size > SIZE_MAX / 2) {
            free(buf);
            error_at(p, where, "input too large");
            return NULL;
        }
        size *= 2;
    }
    buf[n] = 0;
    *length = n;
    return buf;
}

static int punct_len(const char *s) {
    static const char *const ops[] = {
        "%:%:", "...", "<<=", ">>=", "->", "++", "--", "<<", ">>", "<=", ">=",
        "==", "!=", "&&", "||", "*=", "/=", "%=", "+=", "-=", "&=", "^=", "|=",
        "##", "::", "<:", ":>", "<%", "%>", "%:"
    };
    for (size_t i = 0; i < sizeof ops / sizeof *ops; ++i)
        if (!strncmp(s, ops[i], strlen(ops[i]))) return (int)strlen(ops[i]);
    return 1;
}

static const char *literal(const char *s) {
    if (*s == 'u' && s[1] == '8') s += 2;
    else if (*s && strchr("LuU", *s)) ++s;
    return *s == '"' || *s == '\'' ? s : NULL;
}

static bool ucn(const char *s) {
    return *s == '\\' && (s[1] == 'u' || s[1] == 'U');
}

static const char *skip_ucn(Parser *p, Token *at, const char *s) {
    int count = s[1] == 'u' ? 4 : 8;
    s += 2;
    while (count-- > 0) {
        if (!isxdigit((unsigned char)*s)) {
            error_at(p, at, "invalid universal character name");
            break;
        }
        ++s;
    }
    return s;
}

static const char *end_token(Parser *p, Token *at, const char *s) {
    const char *quote = literal(s);
    if (quote) {
        s = quote + 1;
        while (*s && *s != '\n' && *s != *quote) {
            if (*s == '\\' && s[1]) ++s;
            ++s;
        }
        if (*s == *quote) return s + 1;
        error_at(p, at, "unterminated literal");
        return s;
    }
    if (isdigit((unsigned char)*s) || (*s == '.' && isdigit((unsigned char)s[1]))) {
        ++s;
        while (*s) {
            if ((*s == '+' || *s == '-') && strchr("eEpP", s[-1])) ++s;
            else if (p->standard >= 23 && *s == '\'' && (ident_start(s[1]) || isdigit((unsigned char)s[1]))) s += 2;
            else if (*s == '.' || ident_start(*s) || isdigit((unsigned char)*s)) ++s;
            else if (ucn(s)) s = skip_ucn(p, at, s);
            else break;
        }
        return s;
    }
    if (ident_start(*s) || ucn(s)) {
        while (ident_start(*s) || isdigit((unsigned char)*s) || ucn(s))
            s = ucn(s) ? skip_ucn(p, at, s) : s + 1;
        return s;
    }
    if (p->standard < 23 && s[0] == ':' && s[1] == ':') return s + 1;
    return s + punct_len(s);
}

static const char *identifier(Parser *p, Token *at, const char *s, const char *end) {
    if (!memchr(s, '\\', end - s)) return intern(p, s, end - s);
    char *buf = alloc_mem(&p->unit, end - s + 1), *dest = buf;
    while (s < end) {
        if (!ucn(s)) {
            *dest++ = *s++;
            continue;
        }
        int count = s[1] == 'u' ? 4 : 8;
        s += 2;
        if (end - s < count) break; /* diagnosed by skip_ucn */
        unsigned value = 0;
        while (count--) {
            unsigned char c = *s++;
            value = (value << 4) + (isdigit(c) ? c - '0' : tolower(c) - 'a' + 10);
        }
        if (value < 0xa0 || value > 0x10ffff || (value >= 0xd800 && value <= 0xdfff)) {
            error_at(p, at, "invalid code point in identifier");
            break;
        }
        if (value < 0x800) *dest++ = (char)(0xc0 | value >> 6);
        else {
            if (value < 0x10000) *dest++ = (char)(0xe0 | value >> 12);
            else {
                *dest++ = (char)(0xf0 | value >> 18);
                *dest++ = (char)(0x80 | ((value >> 12) & 63));
            }
            *dest++ = (char)(0x80 | ((value >> 6) & 63));
        }
        *dest++ = (char)(0x80 | (value & 63));
    }
    return intern(p, buf, dest - buf);
}

Token *tokenize(Parser *p, const char *file, const char *src) {
    if (!strncmp(src, "\xef\xbb\xbf", 3)) src += 3;
    size_t n = strlen(src);
    char *buf = alloc_mem(&p->unit, n + 1);
    /* Retain physical line starts, including those removed by splicing. */
    size_t lines = 1;
    for (const char *s = src; *s; ++s) lines += *s == '\n' || *s == '\r';
    const char **starts = alloc_mem(&p->unit, (lines + 1) * sizeof *starts);
    char *dst = buf;
    static const char trigraphs[] = "=/'()!<>-";
    starts[0] = dst;
    size_t row = 0;
    while (*src) {
        if (*src == '\n' || *src == '\r') {
            if (src[0] == '\r' && src[1] == '\n') ++src;
            if (dst != buf && dst[-1] == '\\') --dst;
            else *dst++ = '\n';
            starts[++row] = dst;
            ++src;
        } else if (p->standard < 23 && src[0] == '?' && src[1] == '?' && src[2] &&
                   strchr(trigraphs, src[2])) {
            *dst++ = "#\\^[]|{}~"[strchr(trigraphs, src[2]) - trigraphs];
            src += 3;
        } else *dst++ = *src++;
    }
    *dst = 0;
    starts[row + 1] = dst + 1;
    row = 0;
    Token head = {0}, *tail = &head;
    bool bol = true, space = false;
    Token *previous = &head, *directive = NULL;
    for (const char *s = buf; *s;) {
        if (isspace((unsigned char)*s)) {
            if (*s == '\n') {
                bol = true;
                directive = NULL;
            } else if (directive && *s != ' ' && *s != '\t')
                error_at(p, directive, "invalid whitespace in directive");
            space = true;
            ++s;
            continue;
        }
        while (s >= starts[row + 1]) ++row;
        if (s[0] == '/' && s[1] == '/') {
            size_t len = strcspn(s, "\n");
            if (p->collect_comments) record_comment(p, (int)row + 1, s, len);
            s += len;
            continue;
        }
        Token t = { .file = file, .line = (int)row + 1,
                    .column = (int)(s - starts[row]) + 1, .bol = bol, .space = space };
        if (s[0] == '/' && s[1] == '*') {
            const char *end = strstr(s + 2, "*/");
            if (!end) {
                error_at(p, &t, "unterminated comment");
                break;
            }
            s = end + 2;
            space = true;
            continue;
        }
        bool header = *s == '<' && ((previous->bol && is(previous, "#") &&
            (is(tail, "include") || is(tail, "include_next") || is(tail, "embed"))) ||
            (is(tail, "(") && (is(previous, "__has_include") ||
             is(previous, "__has_include_next") || is(previous, "__has_embed"))));
        const char *end = header ? s + strcspn(s, ">\n") : end_token(p, &t, s);
        if (header && *end == '>') ++end;
        t.text = !literal(s) && (ident_start(*s) || ucn(s))
            ? identifier(p, &t, s, end) : intern(p, s, end - s);
        if (is(&t, "%:")) t.text = "#";
        if (is(&t, "%:%:")) t.text = "##";
        previous = tail;
        tail = tail->next = alloc_mem(&p->unit, sizeof t);
        *tail = t;
        if (bol && is(tail, "#")) directive = tail;
        s = end;
        space = bol = false;
    }
    return head.next;
}

Token *take_embed(Parser *p) {
    Token *source = p->cur;
    Embed *e = source->embed;
    /* Repeated values have identical spellings and source locations, and the
       AST retains pointers to them after the lexer advances. */
    if (!e->cache) e->cache = alloc_mem(&p->unit, 257 * sizeof *e->cache);
    unsigned value = e->comma ? 256 : e->data[e->index++];
    Token *t = e->cache[value];
    if (!t) {
        t = e->cache[value] = alloc_mem(&p->unit, sizeof *t);
        t->file = source->file;
        t->line = source->line;
        t->column = source->column;
        if (e->comma) t->text = ",";
        else {
            char buf[4];
            int n = snprintf(buf, sizeof buf, "%u", value);
            t->text = intern(p, buf, n);
        }
    }
    e->comma = !e->comma;
    if (e->index == e->length) p->cur = source->next;
    return t;
}

/* Attribute arguments are retained as text instead of individual tokens. */
void spell_embed(Parser *p, Token *t) {
    Embed *e = t->embed;
    if (e->length > SIZE_MAX / 4) {
        error_at(p, t, "embedded attribute too large");
        return;
    }
    char *buf = alloc_mem(&p->unit, 4 * e->length), *s = buf;
    for (size_t i = 0; i < e->length; ++i) {
        if (i) *s++ = ',';
        s += snprintf(s, 4, "%u", (unsigned)e->data[i]);
    }
    t->text = buf;
    t->embed = NULL;
}

static bool needs_space(Token *a, Token *b) {
    const char *left = a->text, *right = b->text;
    size_t n = strlen(left);
    if (!n || !*right) return false;
    unsigned char x = left[n - 1], y = *right;
    if (ident_start(x) || isdigit(x)) {
        if (ident_start(y) || isdigit(y) || y == '\\') return true;
        if (isdigit((unsigned char)*left) && (y == '.' || (strchr("eEpP", x) && strchr("+-", y)))) return true;
        if ((y == '\'' || y == '"') && (is(a, "u") || is(a, "u8") || is(a, "L") || is(a, "U"))) return true;
    }
    if (x == '.' && (y == '.' || isdigit(y))) return true;
    if (x == '/' && (y == '/' || y == '*')) return true;
    if (n > 3 || !ispunct(x) || !ispunct(y)) return false;
    char pair[5] = {0};
    memcpy(pair, left, n);
    pair[n] = y;
    return punct_len(pair) > (int)n;
}

void print_tokens(FILE *out, Token *t, bool no_markers) {
    const char *file = NULL;
    int line = 0;
    Token *prev = NULL;
    for (; t; t = t->next) {
        bool changed = !file || strcmp(file, t->file);
        if (file && (t->bol || changed)) fputc('\n', out);
        if (!no_markers && (changed || (t->bol && t->line != line + 1)))
            fprintf(out, "# %d \"%s\"\n", t->line, t->file);
        if (prev && !changed && !t->bol && (t->space || needs_space(prev, t))) fputc(' ', out);
        prev = t;
        fputs(t->text, out);
        if (t->embed)
            for (size_t i = 1; i < t->embed->length; ++i)
                fprintf(out, ",%u", (unsigned)t->embed->data[i]);
        file = t->file;
        line = t->line;
    }
    if (file) fputc('\n', out);
}
