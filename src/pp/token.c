#include "pp.h"

char *read_input(Parser *p, FILE *fp, Token *where, size_t *length) {
    size_t size = 8192, n = 0;
    char *buf = NULL;
    for (;;) {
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
        if (n < size - 1) break;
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
            else if (*s == '\'' && (ident_start(s[1]) || isdigit((unsigned char)s[1]))) s += 2;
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
    return s + punct_len(s);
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
    starts[0] = dst;
    size_t row = 0;
    while (*src) {
        if (*src == '\n' || *src == '\r') {
            if (src[0] == '\r' && src[1] == '\n') ++src;
            if (dst != buf && dst[-1] == '\\') --dst;
            else *dst++ = '\n';
            starts[++row] = dst;
            ++src;
        } else *dst++ = *src++;
    }
    *dst = 0;
    starts[row + 1] = dst + 1;
    row = 0;
    Token head = {0}, *tail = &head;
    bool bol = true, space = false;
    for (const char *s = buf; *s;) {
        if (isspace((unsigned char)*s)) {
            if (*s == '\n') bol = true;
            space = true;
            ++s;
            continue;
        }
        if (s[0] == '/' && s[1] == '/') {
            s += strcspn(s, "\n");
            continue;
        }
        while (s >= starts[row + 1]) ++row;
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
        const char *end = end_token(p, &t, s);
        t.text = intern(p, s, end - s);
        tail = tail->next = alloc_mem(&p->unit, sizeof t);
        *tail = t;
        s = end;
        space = bol = false;
    }
    return head.next;
}

void print_tokens(FILE *out, Token *t, bool no_markers) {
    const char *file = NULL;
    int line = 0;
    for (; t; t = t->next) {
        bool changed = !file || strcmp(file, t->file);
        if (file && (t->bol || changed)) fputc('\n', out);
        if (!no_markers && (changed || (t->bol && t->line != line + 1)))
            fprintf(out, "# %d \"%s\"\n", t->line, t->file);
        if (file && !changed && t->space && !t->bol) fputc(' ', out);
        fputs(t->text, out);
        file = t->file;
        line = t->line;
    }
    if (file) fputc('\n', out);
}
