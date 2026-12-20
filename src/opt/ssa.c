#include "opt.h"

typedef struct Definition {
    int slot, incoming, current, last;
    struct Definition *next;
} Definition;

static Definition *definition(Graph *g, BlockIR *b, int slot) {
    for (Definition *d = b->defs; d; d = d->next)
        if (d->slot == slot) return d;
    Definition *d = reserve_ir(g, sizeof *d);
    d->slot = slot;
    d->next = b->defs;
    b->defs = d;
    return d;
}

static int incoming(Graph *g, BlockIR *b, int slot, Type *t);

static int outgoing(Graph *g, BlockIR *b, int slot, Type *t) {
    Definition *d = definition(g, b, slot);
    return d->last ? d->last : incoming(g, b, slot, t);
}

// Create joins only on paths that lead to a read before the next write.
static int incoming(Graph *g, BlockIR *b, int slot, Type *t) {
    Definition *d = definition(g, b, slot);
    if (d->incoming) return d->incoming;
    Edge *pred = NULL;
    int n = 0;
    for (Edge *e = b->pred; e; e = e->next)
        if (e->src->reachable) { pred = e; n++; }
    if (n == 1) return d->incoming = outgoing(g, pred->src, slot, t);
    Inst *i = reserve_ir(g, sizeof *i);
    i->type = t;
    i->op = n ? "phi" : "const";
    i->dest = d->incoming = ++g->fn->slots;
    i->next = b->first;
    b->first = i;
    if (n) {
        i->args = reserve_ir(g, n * sizeof(int));
        for (Edge *e = b->pred; e; e = e->next)
            if (e->src->reachable) i->args[i->imm++] = outgoing(g, e->src, slot, t);
    }
    return i->dest;
}

static bool scalar(Type *t) {
    return t && t->size <= 8 && !t->nonatomic &&
        (t->kind == INT_T || t->kind == BOOL_T || t->kind == PTR_T || t->kind == FLOAT_T);
}

void promote_locals(Graph *g) {
    size_t n = g->fn->slots + 1;
    int *address = reserve_ir(g, n * sizeof(int));
    bool *escaped = reserve_ir(g, n * sizeof(bool));
    escaped[0] = true;
    for (int j = 0; j < g->count; j++) {
        BlockIR *b = &g->blocks[j];
        if (!b->reachable) continue;
        for (Inst *i = b->first; i; i = i->next) {
            if (op(i, "call") && i->name && strstr(i->name, "setjmp")) return;
            if (op(i, "alloca") && scalar(i->from)) address[i->dest] = i->imm;
            bool memory = op(i, "load") || op(i, "store");
            for (int k = memory; operand(i, k); k++)
                escaped[address[*operand(i, k)]] = true;
        }
    }
    for (int j = 0; j < g->count; j++) {
        BlockIR *b = &g->blocks[j];
        if (!b->reachable) continue;
        for (Inst *i = b->first; i; i = i->next) {
            if (op(i, "param") && scalar(i->type) && !escaped[i->dest]) {
                // The ABI only guarantees the low bits of narrow arguments.
                Inst *cast = reserve_ir(g, sizeof *cast);
                cast->op = "cast";
                cast->type = cast->from = i->type;
                cast->dest = ++g->fn->slots;
                cast->a = i->dest;
                cast->next = i->next;
                i->next = cast;
                if (b->last == i) b->last = cast;
                Definition *d = definition(g, b, i->dest);
                d->last = d->current = cast->dest;
                i = cast;
            } else if (op(i, "store") && !escaped[address[i->a]])
                definition(g, b, address[i->a])->last = i->dest;
        }
    }
    for (int j = 0; j < g->count; j++) {
        BlockIR *b = &g->blocks[j];
        if (!b->reachable) continue;
        for (Inst *i = b->first; i; i = i->next) {
            if (!op(i, "store") && !op(i, "load")) continue;
            int slot = address[i->a];
            if (escaped[slot]) continue;
            Definition *d = definition(g, b, slot);
            if (op(i, "store")) {
                d->current = i->dest;
                i->a = i->b;
                i->b = 0;
            } else i->a = d->current ? d->current : incoming(g, b, slot, i->type);
            i->op = "copy";
        }
    }
}
