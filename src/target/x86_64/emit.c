#include "src/ir/ir.h"
#include <assert.h>

static void instruction(FILE *out, Inst *i) {
    const char *op = i->op;
    if (!strcmp(op, "const")) {
        fprintf(out, "\tmovl $%d, %%eax\n", i->a);
    } else if (!strcmp(op, "ret")) {
        if (i->a) fprintf(out, "\tmovl -%d(%%rbp), %%eax\n", i->a * 8);
        else fputs("\txorl %eax, %eax\n", out);
        fputs("\tleave\n\tret\n", out);
        return;
    } else {
        fprintf(out, "\tmovl -%d(%%rbp), %%eax\n", i->a * 8);
        fprintf(out, "\tmovl -%d(%%rbp), %%ecx\n", i->b * 8);
        if (!strcmp(op, "+")) fputs("\taddl %ecx, %eax\n", out);
        else if (!strcmp(op, "-")) fputs("\tsubl %ecx, %eax\n", out);
        else if (!strcmp(op, "*")) fputs("\timull %ecx, %eax\n", out);
        else {
            assert(!strcmp(op, "/") || !strcmp(op, "%"));
            fputs("\tcltd\n\tidivl %ecx\n", out);
            if (*op == '%') fputs("\tmovl %edx, %eax\n", out);
        }
    }
    fprintf(out, "\tmovl %%eax, -%d(%%rbp)\n", i->dest * 8);
}

void emit_x86(Function *f) {
    FILE *out = f->p->out;
    const char *prefix = f->p->darwin ? "_" : "";
    fputs("\t.text\n", out);
    if (!f->local) fprintf(out, "\t.globl %s%s\n", prefix, f->name);
    if (!f->p->darwin) fprintf(out, "\t.type %s, @function\n", f->name);
    fprintf(out, "%s%s:\n", prefix, f->name);
    fputs("\tpushq %rbp\n\tmovq %rsp, %rbp\n", out);
    fprintf(out, "\tsubq $%d, %%rsp\n", (f->slots * 8 + 15) & ~15);
    for (Inst *i = f->first; i; i = i->next) instruction(out, i);
    if (!f->p->darwin) fprintf(out, "\t.size %s, .-%s\n", f->name, f->name);
}
