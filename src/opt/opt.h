#ifndef LRCC_OPT_H
#define LRCC_OPT_H

#include "src/ir/ir.h"
#include <assert.h>

typedef struct BlockIR BlockIR;
typedef struct Edge {
    BlockIR *src, *dst;
    struct Edge *next;
    bool active;
} Edge;

struct BlockIR {
    Inst *label, *first, *last;
    Edge out[2], *pred;
    struct Definition *defs;
    bool reachable, live;
    int order;
    BlockIR *dom;
};

typedef struct {
    Function *fn;
    BlockIR *blocks;
    int count;
} Graph;

static inline bool op(Inst *i, const char *name) { return i && !strcmp(i->op, name); }

static inline void *reserve_ir(Graph *g, size_t bytes) {
    return alloc_mem(&g->fn->p->function, bytes);
}

static inline int *operand(Inst *i, int k) {
    if (k == 0) return &i->a;
    if (k == 1) return &i->b;
    return i->args && k - 2 < i->imm ? &i->args[k - 2] : NULL;
}

void promote_locals(Graph *);
void propagate(Graph *);
void eliminate(Graph *);
#endif
