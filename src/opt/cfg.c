#include "opt.h"

static bool branch(Inst *i) { return i && *i->op == 'j'; }

static void connect(BlockIR *b, int taken, BlockIR *to) {
    Edge *e = &b->out[taken];
    e->src = b;
    e->dst = to;
    e->next = to->pred;
    to->pred = e;
}

static void split(Graph *g) {
    int n = 1;
    for (Inst *i = g->fn->first; i; i = i->next)
        if (op(i, "label") || branch(i) || op(i, "ret")) n++;
    g->blocks = reserve_ir(g, n * sizeof(BlockIR));
    BlockIR **label = reserve_ir(g, (g->fn->labels + 1) * sizeof(BlockIR *));
    BlockIR *b = g->blocks;
    for (Inst *i = g->fn->first; i;) {
        Inst *next = i->next;
        i->next = NULL;
        if (op(i, "label")) {
            label[i->imm] = ++b;
            b->label = i;
        } else {
            if (branch(b->last) || op(b->last, "ret")) b++;
            if (!b->first) b->first = i;
            else b->last->next = i;
            b->last = i;
        }
        i = next;
    }
    g->count = b - g->blocks + 1;
    for (int j = 0; j < g->count; j++) {
        b = &g->blocks[j];
        if (branch(b->last)) connect(b, 1, label[b->last->imm]);
        if (!op(b->last, "jmp") && !op(b->last, "ret")) connect(b, 0, b + 1);
    }
}

static void order_blocks(Graph *g, bool folded) {
    int n = g->count;
    BlockIR **stack = reserve_ir(g, n * sizeof(BlockIR *));
    int depth = 0;
    stack[depth++] = g->blocks;
    for (int j = 0; j < n; j++) g->blocks[j].order = 0;
    g->blocks->order = 1;
    int order = 0;
    int *edge = reserve_ir(g, n * sizeof(int));
    while (depth) {
        BlockIR *b = stack[depth - 1];
        int *next = &edge[b - g->blocks];
        if (*next == 2) {
            b->order = --order;
            depth--;
            continue;
        }
        Edge *e = &b->out[(*next)++];
        if (e->dst && !e->dst->order && (!folded || e->active)) {
            stack[depth++] = e->dst;
            e->dst->order = 1;
        }
    }
    if (!folded)
        for (int j = 0; j < n; j++) g->blocks[j].reachable = g->blocks[j].order != 0;
}

#ifndef NDEBUG
static BlockIR *intersect(BlockIR *a, BlockIR *b) {
    if (!a) return b;
    while (a != b) {
        while (a->order > b->order) a = a->dom;
        while (b->order > a->order) b = b->dom;
    }
    return a;
}

static bool enabled(Edge *e, bool folded) {
    return folded ? e->active : e->src->reachable;
}

static void verify(Graph *g, bool folded) {
    Arena scratch = NULL;
    int n = g->fn->slots + 1;
    BlockIR **defs = alloc_mem(&scratch, n * sizeof(BlockIR *));
    bool *seen = alloc_mem(&scratch, n * sizeof(bool));
    for (int j = 0; j < g->count; j++) {
        BlockIR *b = &g->blocks[j];
        b->dom = NULL;
        if (!(folded ? b->live : b->reachable)) continue;
        for (Inst *i = b->first; i; i = i->next) {
            assert(!i->next || (!branch(i) && !op(i, "ret")));
            assert(!!i->dest == !!i->type);
            if (op(i, "cast")) assert(i->from);
            if (!i->dest) continue;
            assert(i->dest > 0 && i->dest < n && !defs[i->dest]);
            defs[i->dest] = b;
        }
        bool jump = folded ? b->out[1].active : b->out[1].dst != NULL;
        bool fall = folded ? b->out[0].active : b->out[0].dst != NULL;
        assert(jump == branch(b->last));
        assert(fall == (!op(b->last, "ret") && !op(b->last, "jmp")));
    }
    g->blocks->dom = g->blocks;
    bool changed = true;
    while (changed) {
        changed = false;
        for (int j = 1; j < g->count; j++) {
            BlockIR *b = &g->blocks[j];
            BlockIR *dom = NULL;
            for (Edge *e = b->pred; e; e = e->next)
                if (enabled(e, folded) && e->src->dom) dom = intersect(dom, e->src);
            if (dom != b->dom) {
                b->dom = dom;
                changed = true;
            }
        }
    }
    for (int j = 0; j < g->count; j++) {
        BlockIR *b = &g->blocks[j];
        if (!b->dom) continue;
        for (Inst *i = b->first; i; i = i->next) {
            Edge *e = op(i, "phi") ? b->pred : NULL;
            for (int k = 0; operand(i, k); k++) {
                int v = *operand(i, k);
                if (!v) continue;
                assert(v > 0 && v < n && defs[v]);
                BlockIR *use = b;
                if (op(i, "phi")) {
                    while (e && !enabled(e, folded)) e = e->next;
                    assert(e);
                    use = e->src;
                    e = e->next;
                } else if (defs[v] == b) assert(seen[v]);
                assert(intersect(defs[v], use) == defs[v]);
            }
            seen[i->dest] = true;
        }
    }
    release(&scratch);
}
#else
#define verify(g, folded) ((void)0)
#endif

static void flatten(Graph *g) {
    Function *f = g->fn;
    bool *target = reserve_ir(g, (f->labels + 1) * sizeof(bool));
    for (int j = 0; j < g->count; j++) {
        BlockIR *b = &g->blocks[j];
        if (!b->live) continue;
        BlockIR *next = b->out[1].dst;
        if (b->out[1].active) {
            BlockIR *fall = b + 1;
            while (fall < g->blocks + g->count && !fall->live) fall++;
            if (next == fall) b->last->op = "nop";
            else target[b->last->imm] = true;
        }
        for (Inst *i = b->first; i; i = i->next) {
            if (!op(i, "phi")) continue;
            // Stage parallel edge copies separately from live phi values.
            i->result_slot = ++f->slots;
            int k = 0;
            for (Edge *e = b->pred; e; e = e->next) {
                if (!e->active) continue;
                Inst *move = reserve_ir(g, sizeof *move);
                move->op = "incoming";
                move->a = i->args[k++];
                move->imm = i->result_slot;
                BlockIR *src = e->src;
                Inst **at = &src->first;
                while (*at && !branch(*at)) at = &(*at)->next;
                move->next = *at;
                *at = move;
            }
        }
    }
    Inst **tail = &f->first;
    for (int j = 0; j < g->count; j++) {
        BlockIR *b = &g->blocks[j];
        if (!b->live) continue;
        if (b->label && target[b->label->imm]) {
            *tail = b->label;
            tail = &b->label->next;
        }
        for (Inst *i = b->first; i; i = i->next) {
            if (op(i, "nop")) continue;
            *tail = i;
            tail = &i->next;
        }
    }
    *tail = NULL;
}

void optimize(Function *f) {
    Graph g = {.fn = f};
    split(&g);
    order_blocks(&g, false);
    verify(&g, false);
    promote_locals(&g);
    verify(&g, false);
    propagate(&g);
#ifndef NDEBUG
    order_blocks(&g, true);
#endif
    verify(&g, true);
    eliminate(&g);
    verify(&g, true);
    flatten(&g);
}
