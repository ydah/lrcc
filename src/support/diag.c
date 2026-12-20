#include "src/lrcc.h"
#include <stdarg.h>
#include <string.h>

typedef struct Diagnostic {
    struct Diagnostic *next;
    int line;
    const char *file, *level;
    char message[];
} Diagnostic;

static void report(Parser *p, Token *t, bool error, const char *fmt, va_list args) {
    if (error) ++p->errors;
    const char *level = error ? "error" : "warning";
    const char *file = t && t->file ? t->file : p->path;
    int line = t ? t->line : 1;
    if (!p->verify) {
        fprintf(stderr, "%s:%d:%d: %s: ", file, line, t ? t->column : 1, level);
        vfprintf(stderr, fmt, args);
        fputc('\n', stderr);
        return;
    }
    va_list copy;
    va_copy(copy, args);
    int len = vsnprintf(NULL, 0, fmt, copy);
    va_end(copy);
    if (len < 0) len = 0;
    Diagnostic *d = alloc_mem(&p->unit, sizeof *d + len + 1);
    d->file = file;
    d->line = line;
    d->level = level;
    vsnprintf(d->message, len + 1, fmt, args);
    d->next = p->diagnostics;
    p->diagnostics = d;
}

void error_at(Parser *p, Token *t, const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    report(p, t, true, fmt, args);
    va_end(args);
}

void warning_at(Parser *p, Token *t, const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    report(p, t, p->werror, fmt, args);
    va_end(args);
}

typedef struct VerifyComment {
    struct VerifyComment *next;
    int line;
    char text[];
} VerifyComment;

void record_comment(Parser *p, int line, const char *text, size_t len) {
    VerifyComment *c = alloc_mem(&p->unit, sizeof *c + len + 1);
    c->line = line;
    memcpy(c->text, text, len);
    c->next = p->verify_comments;
    p->verify_comments = c;
}

bool verify_diagnostics(Parser *p) {
    bool ok = true, none = false, any = false;
    for (VerifyComment *c = p->verify_comments; c; c = c->next) {
        int number = c->line;
        char *at = c->text;
        while ((at = strstr(at, "expected-"))) {
            at += 9;
            if (!strncmp(at, "no-diagnostics", 14)) {
                none = true;
                continue;
            }
            char *start = strstr(at, " {{");
            char *end = start ? strstr(start + 3, "}}") : NULL;
            if (!end) {
                fprintf(stderr, "%s:%d: malformed expectation\n", p->path, number);
                ok = false;
                break;
            }
            any = true;
            *start = *end = 0;
            Diagnostic **d = &p->diagnostics;
            while (*d && ((*d)->line != number || strcmp((*d)->file, p->path) ||
                          strcmp((*d)->level, at) ||
                          !strstr((*d)->message, start + 3))) d = &(*d)->next;
            if (*d) *d = (*d)->next;
            else {
                fprintf(stderr, "%s:%d: missing %s: %s\n", p->path, number, at, start + 3);
                ok = false;
            }
            at = end + 2;
        }
    }
    if (none == any) {
        fprintf(stderr, "%s: missing or conflicting expectations\n", p->path);
        ok = false;
    }
    for (Diagnostic *d = p->diagnostics; d; d = d->next) {
        fprintf(stderr, "%s:%d: unexpected %s: %s\n", d->file, d->line, d->level, d->message);
        ok = false;
    }
    return ok;
}
