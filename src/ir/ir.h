#ifndef LRCC_IR_H
#define LRCC_IR_H

#include "src/lrcc.h"
#include <string.h>

static inline bool is(Node *n, const char *kind) {
    return n && !strcmp(n->kind, kind);
}

typedef struct {
    int value;
} Sem;

typedef struct Inst {
    const char *op;
    int dest, a, b;
    struct Inst *next;
} Inst;

typedef struct {
    Parser *p;
    const char *name;
    bool local, returns_void;
    int slots;
    Inst *first, *last;
} Function;

void lower(Function *, Node *);
void emit_x86(Function *);

#endif
