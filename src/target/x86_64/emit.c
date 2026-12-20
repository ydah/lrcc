#include "src/ir/ir.h"
#include <assert.h>
#include <inttypes.h>

static const char *arg_regs[] = {"%rdi", "%rsi", "%rdx", "%rcx", "%r8", "%r9"};

static void normalize(FILE *out, Type *t) {
    if (t->kind == FLOAT_T && t->size == 4) fputs("\tmovl %eax, %eax\n", out);
    else if (t->kind == BOOL_T) fputs("\ttestq %rax, %rax\n\tsetne %al\n\tmovzbl %al, %eax\n", out);
    else if (t->size == 1) fputs(t->unsig ? "\tmovzbq %al, %rax\n" : "\tmovsbq %al, %rax\n", out);
    else if (t->size == 2) fputs(t->unsig ? "\tmovzwq %ax, %rax\n" : "\tmovswq %ax, %rax\n", out);
    else if (t->size == 4) fputs(t->unsig ? "\tmovl %eax, %eax\n" : "\tcltq\n", out);
}

static void binary(FILE *out, Inst *i) {
    Type *t = i->type;
    bool u = t->unsig;
    const char *op = i->op;
    const char *mnemonic = NULL;
    if (!strcmp(op, "+")) mnemonic = "add";
    else if (!strcmp(op, "-")) mnemonic = "sub";
    else if (!strcmp(op, "*")) mnemonic = "imul";
    else if (!strcmp(op, "&")) mnemonic = "and";
    else if (!strcmp(op, "|")) mnemonic = "or";
    else if (!strcmp(op, "^")) mnemonic = "xor";
    if (mnemonic) {
        fprintf(out, "\t%sq %%rcx, %%rax\n", mnemonic);
    } else if (!strcmp(op, "/") || !strcmp(op, "%")) {
        if (u && t->size == 4) fputs("\tmovl %eax, %eax\n\tmovl %ecx, %ecx\n", out);
        fputs(u ? "\txorl %edx, %edx\n\tdivq %rcx\n" : "\tcqto\n\tidivq %rcx\n", out);
        if (*op == '%') fputs("\tmovq %rdx, %rax\n", out);
    } else if (!strcmp(op, "<<") || !strcmp(op, ">>")) {
        if (u && t->size == 4) fputs("\tmovl %eax, %eax\n", out);
        fprintf(out, "\t%sq %%cl, %%rax\n", *op == '<' ? "shl" : u ? "shr" : "sar");
    } else {
        const char *cc = NULL;
        if (!strcmp(op, "==")) cc = "e";
        if (!strcmp(op, "!=")) cc = "ne";
        if (!strcmp(op, ">")) cc = u ? "a" : "g";
        if (!strcmp(op, ">=")) cc = u ? "ae" : "ge";
        if (!strcmp(op, "<")) cc = u ? "b" : "l";
        if (!strcmp(op, "<=")) cc = u ? "be" : "le";
        assert(cc);
        fputs(t->size == 4 ? "\tcmpl %ecx, %eax\n" : "\tcmpq %rcx, %rax\n", out);
        fprintf(out, "\tset%s %%al\n\tmovzbl %%al, %%eax\n", cc);
    }
}

typedef struct {
    int gp, vec, stack;
} Arguments;

// Negative locations denote successive eight-byte stack arguments.
static int location(Arguments *args, Type *t) {
    if (t->kind == FLOAT_T) {
        if (args->vec < 8) return args->vec++;
    } else if (args->gp < 6) return args->gp++;
    return -(++args->stack);
}

static void call(Function *f, Inst *i) {
    FILE *out = f->p->out;
    int count = (int)i->imm;
    Arguments args = {0};
    int *loc = alloc_mem(&f->p->function, (count + 1) * sizeof(int));
    for (int k = 0; k < count; k++) loc[k] = location(&args, i->arg_types[k]);
    if (args.stack % 2) fputs("\tsubq $8, %rsp\n", out);
    for (int k = count - 1; k >= 0; k--) {
        int off = i->args[k] * 8;
        if (loc[k] < 0) fprintf(out, "\tpushq -%d(%%rbp)\n", off);
        else if (i->arg_types[k]->kind == FLOAT_T)
            fprintf(out, "\tmovq -%d(%%rbp), %%xmm%d\n", off, loc[k]);
        else fprintf(out, "\tmovq -%d(%%rbp), %s\n", off, arg_regs[loc[k]]);
    }
    fprintf(out, "\tmovl $%d, %%eax\n\tcall %s%s\n", args.vec, f->p->darwin ? "_" : "", i->name);
    if (args.stack) fprintf(out, "\taddq $%d, %%rsp\n", (args.stack + args.stack % 2) * 8);
    if (i->type->kind == FLOAT_T) fputs("\tmovq %xmm0, %rax\n", out);
}

enum { GP_BYTES = 6 * 8, SAVE_BYTES = GP_BYTES + 8 * 16 };

static int frame_size(Function *f) {
    return ((f->slots * 8 + 15) & ~15) + (f->variadic ? SAVE_BYTES : 0);
}

static void va_fetch(FILE *out, Type *type) {
    bool vector = type->kind == FLOAT_T;
    int field = vector ? 4 : 0;
    fprintf(out, "\tmovl %d(%%rax), %%ecx\n\tcmpl $%d, %%ecx\n\tjae 1f\n",
            field, vector ? SAVE_BYTES : GP_BYTES);
    fprintf(out, "\taddl $%d, %d(%%rax)\n\taddq 16(%%rax), %%rcx\n", vector ? 16 : 8, field);
    fputs("\tjmp 2f\n1:\n\tmovq 8(%rax), %rcx\n\taddq $8, 8(%rax)\n"
          "2:\n\tmovq (%rcx), %rax\n", out);
}

static void instruction(Function *f, Inst *i, Arguments *params) {
    FILE *out = f->p->out;
    const char *op = i->op;
    if (i->a) fprintf(out, "\tmovq -%d(%%rbp), %%rax\n", i->a * 8);
    if (i->b) fprintf(out, "\tmovq -%d(%%rbp), %%rcx\n", i->b * 8);
    if (!strcmp(op, "const")) {
        fprintf(out, "\tmovabsq $%" PRId64 ", %%rax\n", i->imm);
    } else if (!strcmp(op, "ret")) {
        if (!i->a) fputs("\txorl %eax, %eax\n", out);
        normalize(out, f->result);
        if (f->result->kind == FLOAT_T) fputs("\tmovq %rax, %xmm0\n", out);
        fputs("\tleave\n\tret\n", out);
        return;
    } else if (!strcmp(op, "label")) {
        fprintf(out, "L.%s.%d:\n", f->name, (int)i->imm);
        return;
    } else if (*op == 'j') {
        if (i->a) fputs("\ttestq %rax, %rax\n", out);
        fprintf(out, "\t%s L.%s.%d\n", op, f->name, (int)i->imm);
        return;
    } else if (!strcmp(op, "param")) {
        int k = location(params, i->type);
        if (k < 0) fprintf(out, "\tmovq %d(%%rbp), %%rax\n", (1 - k) * 8);
        else if (i->type->kind == FLOAT_T) fprintf(out, "\tmovq %%xmm%d, %%rax\n", k);
        else fprintf(out, "\tmovq %s, %%rax\n", arg_regs[k]);
    } else if (!strcmp(op, "va_start")) {
        fprintf(out, "\tmovl $%d, (%%rax)\n\tmovl $%d, 4(%%rax)\n",
                params->gp * 8, GP_BYTES + params->vec * 16);
        fprintf(out, "\tleaq %d(%%rbp), %%rcx\n\tmovq %%rcx, 8(%%rax)\n", 16 + params->stack * 8);
        fprintf(out, "\tleaq -%d(%%rbp), %%rcx\n\tmovq %%rcx, 16(%%rax)\n", frame_size(f));
    } else if (!strcmp(op, "va_arg")) {
        va_fetch(out, i->type);
    } else if (!strcmp(op, "va_copy")) {
        for (int off = 0; off < 24; off += 8)
            fprintf(out, "\tmovq %d(%%rcx), %%rdx\n\tmovq %%rdx, %d(%%rax)\n", off, off);
    } else if (!strcmp(op, "call")) {
        call(f, i);
    } else if (!strcmp(op, "alloca")) {
        fprintf(out, "\tleaq -%d(%%rbp), %%rax\n", (int)i->imm * 8);
    } else if (!strcmp(op, "global")) {
        fprintf(out, "\tmovq %s%s@GOTPCREL(%%rip), %%rax\n", f->p->darwin ? "_" : "", i->name);
    } else if (!strcmp(op, "symbol")) {
        fprintf(out, "\tleaq %s%s(%%rip), %%rax\n", f->p->darwin ? "_" : "", i->name);
    } else if (!strcmp(op, "zero")) {
        fprintf(out, "\tmovq %%rax, %%rdi\n\tmovl $%d, %%ecx\n", (int)i->imm);
        fputs("\txorl %eax, %eax\n\trep stosb\n", out);
        return;
    } else if (!strcmp(op, "load")) {
        switch (i->type->size) {
        case 1: fputs("\tmovzbq (%rax), %rax\n", out); break;
        case 2: fputs("\tmovzwq (%rax), %rax\n", out); break;
        case 4: fputs("\tmovl (%rax), %eax\n", out); break;
        case 8: fputs("\tmovq (%rax), %rax\n", out); break;
        default: assert(0);
        }
    } else if (!strcmp(op, "store")) {
        fputs("\txchgq %rcx, %rax\n", out);
        normalize(out, i->type);
        switch (i->type->size) {
        case 1: fputs("\tmovb %al, (%rcx)\n", out); break;
        case 2: fputs("\tmovw %ax, (%rcx)\n", out); break;
        case 4: fputs("\tmovl %eax, (%rcx)\n", out); break;
        case 8: fputs("\tmovq %rax, (%rcx)\n", out); break;
        default: assert(0);
        }
    } else if (!strcmp(op, "cast")) {
        if (i->from->kind == FLOAT_T || i->type->kind == FLOAT_T) emit_float_cast(out, i);
    } else if (i->type->kind == FLOAT_T) emit_float_op(out, i);
    else if (!strcmp(op, "neg")) fputs("\tnegq %rax\n", out);
    else if (!strcmp(op, "~")) fputs("\tnotq %rax\n", out);
    else if (!strcmp(op, "!")) {
        fputs("\ttestq %rax, %rax\n", out);
        fputs("\tsete %al\n\tmovzbl %al, %eax\n", out);
    } else binary(out, i);
    if (strcmp(op, "store")) normalize(out, i->type);
    fprintf(out, "\tmovq %%rax, -%d(%%rbp)\n", i->dest * 8);
}

void emit_object(Parser *p, Object *o) {
    FILE *out = p->out;
    const char *prefix = p->darwin ? "_" : "";
    if (o->readonly && o->defined)
        fputs(p->darwin ? "\t.const\n" : "\t.section .rodata\n", out);
    else fputs(o->defined || p->darwin ? "\t.data\n" : "\t.bss\n", out);
    if (!o->local) fprintf(out, "\t.globl %s%s\n", prefix, o->name);
    if (!p->darwin) fprintf(out, "\t.type %s, @object\n", o->name);
    fprintf(out, "\t.balign %d\n%s%s:\n", o->type->align, prefix, o->name);
    if (!o->defined) fprintf(out, "\t.zero %d\n", o->type->size);
    else if (o->bytes) {
        for (int k = 0; k < o->type->size; k++) fprintf(out, "\t.byte %u\n", o->bytes[k]);
    } else {
        const char *directive = o->type->size == 8 ? "quad" : o->type->size == 4 ? "long" :
                                o->type->size == 2 ? "short" : "byte";
        fprintf(out, "\t.%s %" PRId64 "\n", directive, o->value);
    }
    if (!p->darwin) fprintf(out, "\t.size %s, .-%s\n", o->name, o->name);
}

void emit_x86(Function *f) {
    FILE *out = f->p->out;
    const char *prefix = f->p->darwin ? "_" : "";
    fputs("\t.text\n", out);
    if (!f->local) fprintf(out, "\t.globl %s%s\n", prefix, f->name);
    if (!f->p->darwin) fprintf(out, "\t.type %s, @function\n", f->name);
    fprintf(out, "%s%s:\n", prefix, f->name);
    fputs("\tpushq %rbp\n\tmovq %rsp, %rbp\n", out);
    int frame = frame_size(f);
    fprintf(out, "\tsubq $%d, %%rsp\n", frame);
    if (f->variadic) {
        for (int k = 0; k < 6; k++)
            fprintf(out, "\tmovq %s, %d(%%rbp)\n", arg_regs[k], k * 8 - frame);
        for (int k = 0; k < 8; k++)
            fprintf(out, "\tmovaps %%xmm%d, %d(%%rbp)\n", k, GP_BYTES + k * 16 - frame);
    }
    Arguments params = {0};
    for (Inst *i = f->first; i; i = i->next) instruction(f, i, &params);
    if (!f->p->darwin) fprintf(out, "\t.size %s, .-%s\n", f->name, f->name);
}
