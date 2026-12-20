#ifndef LRCC_PP_H
#define LRCC_PP_H

#include "src/lrcc.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

static inline bool is(Token *t, const char *s) {
    return t && !strcmp(t->text, s);
}

static inline bool ident_start(unsigned char ch) {
    return ch == '_' || isalpha(ch) || ch >= 128;
}

char *read_input(Parser *p, FILE *fp, Token *where, size_t *length);
Token *tokenize(Parser *p, const char *file, const char *src);

#endif
