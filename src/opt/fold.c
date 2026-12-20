#include "src/ir/ir.h"
#include <assert.h>

typedef struct {
    bool defined, used, constant;
    int64_t value;
} Value;

static void use(Value *values, int slot) {
    assert(values[slot].defined);
    values[slot].used = true;
}

void fold_constants(Function *f) {
    Value *values = alloc_mem(&f->p->function, (f->slots + 1) * sizeof(Value));
    for (Inst *i = f->first; i; i = i->next) {
        Value a = values[i->a], b = values[i->b];
        int64_t result;
        if (a.constant && b.constant && i->type && i->type->kind == INT_T &&
            fold_binary(i->op, i->type, a.value, b.value, &result)) {
            i->op = "const";
            i->imm = result;
            i->a = i->b = 0;
        }
        if (i->a) use(values, i->a);
        if (i->b) use(values, i->b);
        if (i->args)
            for (int k = 0; k < i->imm; ++k) use(values, i->args[k]);
        if (i->dest) {
            Value *v = &values[i->dest];
            assert(!v->defined);
            v->defined = true;
            if (!strcmp(i->op, "const") && i->type->kind == INT_T) {
                v->constant = true;
                v->value = convert_integer(i->type, i->imm);
            }
        }
    }
    for (Inst **at = &f->first; *at;) {
        Inst *i = *at;
        Value v = values[i->dest];
        if (v.constant && !v.used) *at = i->next;
        else at = &i->next;
    }
}
