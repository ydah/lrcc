#define _POSIX_C_SOURCE 200809L
#include "src/lrcc.h"
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

typedef struct Diagnostic {
    struct Diagnostic *next;
    int line;
    const char *level;
    char message[];
} Diagnostic;

static void report(Parser *p, Token *t, bool error, const char *fmt, va_list args) {
    if (error) ++p->errors;
    const char *level = error ? "error" : "warning";
    int line = t ? t->line : 1;
    if (!p->verify) {
        fprintf(stderr, "%s:%d:%d: %s: ", t && t->file ? t->file : p->path,
                line, t ? t->column : 1, level);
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

bool verify_diagnostics(Parser *p) {
    FILE *file = fopen(p->path, "r");
    if (!file) {
        perror(p->path);
        return false;
    }
    char *line = NULL;
    size_t size = 0;
    int number = 0;
    bool ok = true, none = false, any = false;
    while (getline(&line, &size, file) >= 0) {
        ++number;
        char *at = strstr(line, "//");
        while (at && (at = strstr(at, "expected-"))) {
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
            while (*d && ((*d)->line != number || strcmp((*d)->level, at) ||
                          !strstr((*d)->message, start + 3))) d = &(*d)->next;
            if (*d) *d = (*d)->next;
            else {
                fprintf(stderr, "%s:%d: missing %s: %s\n", p->path, number, at, start + 3);
                ok = false;
            }
            at = end + 2;
        }
    }
    if (ferror(file)) ok = false;
    free(line);
    fclose(file);
    if (none == any) {
        fprintf(stderr, "%s: missing or conflicting expectations\n", p->path);
        ok = false;
    }
    for (Diagnostic *d = p->diagnostics; d; d = d->next) {
        fprintf(stderr, "%s:%d: unexpected %s: %s\n", p->path, d->line, d->level, d->message);
        ok = false;
    }
    return ok;
}
