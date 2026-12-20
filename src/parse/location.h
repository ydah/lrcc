#ifndef LRCC_LOCATION_H
#define LRCC_LOCATION_H
#include "src/lrcc.h"

/* Both grammars locate a reduction at its first token, or its predecessor if empty. */
#define YYLLOC_DEFAULT(cur, rhs, n) ((cur) = YYRHSLOC(rhs, (n) ? 1 : 0))
#define YYLOCATION_PRINT(out, loc, ctx) print_location(out, *(loc))

static inline void print_location(FILE *out, Token *t) {
    if (t) fprintf(out, "%s:%d:%d", t->file ? t->file : "<input>", t->line, t->column);
}
#endif
