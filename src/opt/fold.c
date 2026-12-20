#include "opt.h"

enum { UNKNOWN, CONSTANT, VARYING };
typedef struct {
    int state;
    int64_t value;
} Value;

static Value merge(Value a, Value b) {
    if (!a.state) return b;
    if (!b.state || (a.state == b.state && a.value == b.value)) return a;
    return (Value){VARYING, 0};
}

static Value evaluate(BlockIR *b, Inst *i, Value *values) {
    Value a = values[i->a], r = values[i->b];
    Value varying = {VARYING, 0};
    if (op(i, "copy")) return a;
    if (op(i, "phi")) {
        int k = 0;
        Value v = {0};
        for (Edge *e = b->pred; e; e = e->next) {
            if (!e->src->reachable) continue;
            if (e->active) v = merge(v, values[i->args[k]]);
            k++;
        }
        return v;
    }
    Type *t = i->type;
    if ((t->kind != INT_T && t->kind != BOOL_T) || indirect(t)) return varying;
    int64_t result;
    if (op(i, "const")) result = i->imm;
    else if (op(i, "cast") || op(i, "!") || op(i, "neg") || op(i, "~")) {
        if (a.state != CONSTANT) return a;
        if (op(i, "!")) result = !a.value;
        else if (op(i, "~")) result = ~a.value;
        else if (op(i, "neg")) {
            if (!fold_binary("-", t, 0, a.value, &result)) return varying;
        } else result = a.value;
    } else if (i->b && wide_op(i->op) >= 0) {
        if (a.state == VARYING || r.state == VARYING) return varying;
        if (!a.state || !r.state) return (Value){0};
        if (!fold_binary(i->op, t, a.value, r.value, &result)) return varying;
    } else return varying;
    return (Value){CONSTANT, convert_integer(t, result)};
}

static bool activate(Edge *e) {
    if (!e->dst || e->active) return false;
    e->active = e->dst->live = true;
    return true;
}

void propagate(Graph *g) {
    Value *values = reserve_ir(g, (g->fn->slots + 1) * sizeof(Value));
    g->blocks[0].live = true;
    bool changed = true;
    while (changed) {
        changed = false;
        for (int j = 0; j < g->count; j++) {
            BlockIR *b = &g->blocks[j];
            if (!b->live) continue;
            for (Inst *i = b->first; i; i = i->next) {
                if (!i->dest || values[i->dest].state == VARYING) continue;
                Value *v = &values[i->dest];
                Value next = merge(*v, evaluate(b, i, values));
                if (next.state != v->state) {
                    *v = next;
                    changed = true;
                }
            }
            if (b->out[0].dst && b->out[1].dst) {
                Value test = values[b->last->a];
                if (!test.state) continue;
                if (test.state == CONSTANT) {
                    int taken = op(b->last, "jz") == !test.value;
                    changed |= activate(&b->out[taken]);
                    continue;
                }
            }
            changed |= activate(&b->out[0]);
            changed |= activate(&b->out[1]);
        }
    }
    for (int j = 0; j < g->count; j++) {
        BlockIR *b = &g->blocks[j];
        if (!b->live) continue;
        for (Inst *i = b->first; i; i = i->next) {
            Value v = values[i->dest];
            if (v.state == CONSTANT) {
                i->op = "const";
                i->imm = v.value;
                i->args = NULL;
                i->a = i->b = 0;
            } else if (op(i, "phi")) {
                int k = 0;
                i->imm = 0;
                for (Edge *e = b->pred; e; e = e->next) {
                    if (!e->src->reachable) continue;
                    if (e->active) i->args[i->imm++] = i->args[k];
                    k++;
                }
            }
        }
        if (b->out[0].dst && b->out[1].dst) {
            assert(b->out[0].active || b->out[1].active);
            if (!b->out[0].active) {
                b->last->op = "jmp";
                b->last->a = 0;
            } else if (!b->out[1].active) b->last->op = "nop";
        }
    }
}

static int source(int *copy, int value) {
    int v = value;
    while (copy[v]) v = copy[v];
    if (value != v) copy[value] = v;
    return v;
}

static bool pure(Inst *i) {
    if (op(i, "nop") || op(i, "const") || op(i, "copy") || op(i, "alloca") ||
        op(i, "phi") || op(i, "global") || op(i, "symbol")) return true;
    if (!i->type || i->type->kind == FLOAT_T) return false;
    if (op(i, "cast")) return i->from->kind != FLOAT_T;
    return op(i, "!") || wide_op(i->op) >= 0;
}

void eliminate(Graph *g) {
    size_t n = g->fn->slots + 1;
    int *copy = reserve_ir(g, n * sizeof(int));
    Inst **def = reserve_ir(g, n * sizeof(Inst *));
    bool changed = true;
    while (changed) {
        changed = false;
        for (int j = 0; j < g->count; j++) {
            BlockIR *b = &g->blocks[j];
            if (!b->live) continue;
            for (Inst *i = b->first; i; i = i->next) {
                if (!i->dest || copy[i->dest]) continue;
                def[i->dest] = i;
                int v = 0;
                if (op(i, "copy")) v = source(copy, i->a);
                if (op(i, "phi")) {
                    for (int k = 0; k < i->imm; k++) {
                        int arg = source(copy, i->args[k]);
                        if (arg == i->dest) continue;
                        if (v && v != arg) { v = 0; break; }
                        v = arg;
                    }
                }
                if (v && v != i->dest) {
                    copy[i->dest] = v;
                    changed = true;
                }
            }
        }
    }
    bool *used = reserve_ir(g, n * sizeof(bool));
    int *work = reserve_ir(g, n * sizeof(int));
    int count = 0;
    for (int j = 0; j < g->count; j++) {
        BlockIR *b = &g->blocks[j];
        if (!b->live) continue;
        for (Inst *i = b->first; i; i = i->next) {
            for (int k = 0; operand(i, k); k++) {
                int *p = operand(i, k);
                *p = source(copy, *p);
                if (!pure(i) && *p && !used[*p]) {
                    work[count++] = *p;
                    used[*p] = true;
                }
            }
        }
    }
    while (count) {
        Inst *i = def[work[--count]];
        for (int k = 0; operand(i, k); k++) {
            int v = *operand(i, k);
            if (v && !used[v]) {
                used[v] = true;
                work[count++] = v;
            }
        }
    }
    for (int j = 0; j < g->count; j++) {
        BlockIR *b = &g->blocks[j];
        if (!b->live) continue;
        b->last = NULL;
        for (Inst **link = &b->first; *link;) {
            Inst *i = *link;
            if (!used[i->dest] && pure(i)) *link = i->next;
            else { b->last = i; link = &i->next; }
        }
    }
}
