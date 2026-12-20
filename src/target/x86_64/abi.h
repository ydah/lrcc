#ifndef LRCC_ABI_H
#define LRCC_ABI_H

#include "src/ir/ir.h"

typedef struct {
    int gp, vec, stack;
} Arguments;

extern const char *arg_regs[];
void allocate_registers(Function *);
void emit_param(Function *, Inst *, Arguments *);
void emit_call(Function *, Inst *);
void return_record(Function *);

#endif
