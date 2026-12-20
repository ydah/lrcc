#ifndef LRCC_PP_H
#define LRCC_PP_H

#include "src/lrcc.h"
#include <ctype.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static inline bool is(Token *t, const char *s) {
    return t && !strcmp(t->text, s);
}

static inline bool ident_start(unsigned char ch) {
    return ch == '_' || isalpha(ch) || ch >= 128;
}

typedef struct Embed {
    size_t length, index;
    bool comma;
    Token **cache;
    unsigned char data[];
} Embed;

char *read_input(Parser *p, FILE *fp, Token *where, size_t limit, size_t *length);
Token *tokenize(Parser *p, const char *file, const char *src);

typedef struct Macro Macro;
typedef struct PP {
    Parser *p;
    Macro *macros[1024];
    const char **dirs;
    int count, angle;
    Token *once;
    int depth, include_depth, found;
    const char *path;
} PP;

static inline void *reserve(PP *pp, size_t size) {
    return alloc_mem(&pp->p->unit, size);
}
static inline Token *copy(PP *pp, Token *t) {
    Token *r = reserve(pp, sizeof *r);
    *r = *t;
    r->next = NULL;
    return r;
}
static inline bool ident(Token *t) {
    return t && (ident_start(*t->text) || *t->text == '\\') && !strpbrk(t->text, "'\"");
}
Token *expand(PP *pp, Token *t);
Token *number(PP *pp, Token *at, long value);
void define(PP *pp, Token *name);
void undefine(PP *pp, Token *name);
bool defined(PP *pp, Token *name);
void init_macros(PP *pp);

uintmax_t pp_evaluate(PP *pp, Token *cmd, Token *t);
int probe(PP *pp, Token *op, Token *arg);
#endif
