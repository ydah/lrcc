#ifndef LRCC_ABI_H
#define LRCC_ABI_H

#include "src/ir/ir.h"

typedef struct {
    int gp, vec, stack;
} Arguments;

// Explicit asm labels bypass the Darwin C symbol prefix.
static inline const char *raw_name(const char *name) {
    return *name == '*' ? name + 1 : name;
}

static inline const char *prefix(Parser *p, const char *name) {
    return p->darwin && *name != '*' ? "_" : "";
}

extern const char *arg_regs[];
void allocate_registers(Function *);
void emit_param(Function *, Inst *, Arguments *);
void emit_call(Function *, Inst *);
void return_record(Function *);

#endif
