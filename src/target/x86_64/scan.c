#include "abi.h"
#include "src/opt/opt.h"

typedef struct {
    int end;
    bool memory;
} Interval;

static bool simple(Inst *i) {
    if (i->type && (indirect(i->type) || i->type->kind == FLOAT_T)) return false;
    if (i->from && (indirect(i->from) || i->from->kind == FLOAT_T)) return false;
    return op(i, "const") || op(i, "alloca") || op(i, "symbol") || op(i, "phi") ||
           op(i, "cast") || op(i, "load") || op(i, "store") || op(i, "!") ||
           op(i, "incoming") || wide_op(i->op) >= 0;
}

// Allocate within straight-line regions. Keep stack homes across jumps and calls.
void allocate_registers(Function *f) {
    size_t n = f->slots + 1;
    Interval *live = alloc_mem(&f->p->function, n * sizeof(Interval));
    f->reg = alloc_mem(&f->p->function, n * sizeof(*f->reg));
    int pos = 0;
    for (Inst *i = f->first; i; i = i->next) {
        pos++;
        if (i->dest && live[i->dest].end) live[i->dest].memory = true;
        if (i->a) live[i->a].end = pos;
        if (i->b) live[i->b].end = pos;
        if (i->args && !op(i, "phi"))
            for (int k = 0; k < i->imm; k++) live[i->args[k]].memory = true;
        if (op(i, "wide") || op(i, "call") || (i->type && indirect(i->type))) {
            live[i->a].memory = true;
            live[i->b].memory = true;
        }
    }
    int end[2] = {0};
    int limit = 0;
    pos = 0;
    for (Inst *i = f->first; i; i = i->next) {
        pos++;
        if (pos >= limit) {
            limit = pos;
            for (Inst *j = i; j && simple(j); j = j->next) limit++;
        }
        Interval v = live[i->dest];
        if (pos == limit || !i->dest || v.memory || v.end <= pos || v.end > limit) continue;
        if (v.end == pos + 1 && i->next->a == i->dest) {
            f->reg[i->dest] = "%rax";
        } else {
            for (int k = 0; k < 2; k++) {
                if (end[k] > pos) continue;
                f->reg[i->dest] = k ? "%r11" : "%r10";
                end[k] = v.end;
                break;
            }
        }
    }
}
