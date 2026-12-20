#include "src/ir/ir.h"

static const char *suffix(Type *t) {
    return t->size == 4 ? "ss" : "sd";
}

static void compare_result(FILE *out, const char *op) {
    if (*op == '=') fputs("\tsete %al\n\tsetnp %cl\n\tandb %cl, %al\n", out);
    else if (*op == '!') fputs("\tsetne %al\n\tsetp %cl\n\torb %cl, %al\n", out);
    else fputs(op[1] ? "\tsetae %al\n" : "\tseta %al\n", out);
    fputs("\tmovzbl %al, %eax\n", out);
}

void emit_float_op(FILE *out, Inst *i) {
    const char *op = i->op;
    const char *width = suffix(i->type);
    if (!strcmp(op, "neg")) {
        fprintf(out, "\tbtcq $%d, %%rax\n", i->type->size * 8 - 1);
        return;
    }
    fputs("\tmovq %rax, %xmm0\n\tmovq %rcx, %xmm1\n", out);
    const char *arith = !strcmp(op, "+") ? "add" : !strcmp(op, "-") ? "sub" :
                        !strcmp(op, "*") ? "mul" : !strcmp(op, "/") ? "div" : NULL;
    if (arith) {
        fprintf(out, "\t%s%s %%xmm1, %%xmm0\n\tmovq %%xmm0, %%rax\n", arith, width);
        return;
    }
    // Unordered comparisons set ZF, PF and CF. Reverse < and <= so both use above.
    fprintf(out, "\tucomi%s %s\n", width, *op == '<' ? "%xmm0, %xmm1" : "%xmm1, %xmm0");
    compare_result(out, op);
}

void emit_float_cast(FILE *out, Inst *i) {
    Type *from = i->from, *to = i->type;
    if (from->kind == FLOAT_T && to->kind == BOOL_T) {
        // Discard the sign bit before the integer truth test, including for -0.0.
        fputs(from->size == 4 ? "\tshll %eax\n" : "\tshlq %rax\n", out);
    } else if (from->kind == FLOAT_T && to->kind == FLOAT_T) {
        if (from->size != to->size)
            fprintf(out, "\tmovq %%rax, %%xmm0\n\tcvt%s2%s %%xmm0, %%xmm0\n\tmovq %%xmm0, %%rax\n",
                    suffix(from), suffix(to));
    } else if (from->kind == FLOAT_T) {
        const char *s = suffix(from);
        fputs("\tmovq %rax, %xmm0\n", out);
        if (to->unsig && to->size == 8) {
            // Convert values in [2^63, 2^64) by subtracting 2^63 and restoring bit 63.
            fprintf(out, "\tmovabsq $%s, %%rax\n\tmovq %%rax, %%xmm1\n",
                    from->size == 4 ? "0x5f000000" : "0x43e0000000000000");
            fprintf(out, "\tucomi%s %%xmm1, %%xmm0\n\tjb 1f\n\tsub%s %%xmm1, %%xmm0\n", s, s);
            fprintf(out, "\tcvtt%s2siq %%xmm0, %%rax\n\tbtsq $63, %%rax\n\tjmp 2f\n1:\n", s);
        }
        fprintf(out, "\tcvtt%s2siq %%xmm0, %%rax\n", s);
        if (to->unsig && to->size == 8) fputs("2:\n", out);
    } else {
        const char *s = suffix(to);
        if (from->unsig && from->size == 8) {
            // Keep the discarded bit sticky for round-to-nearest.
            fputs("\ttestq %rax, %rax\n\tjns 1f\n\tmovl %eax, %ecx\n\tandl $1, %ecx\n"
                  "\tshrq %rax\n\torq %rcx, %rax\n", out);
            fprintf(out, "\tcvtsi2%sq %%rax, %%xmm0\n\tadd%s %%xmm0, %%xmm0\n\tjmp 2f\n1:\n", s, s);
        }
        fprintf(out, "\tcvtsi2%sq %%rax, %%xmm0\n", s);
        if (from->unsig && from->size == 8) fputs("2:\n", out);
        fputs("\tmovq %xmm0, %rax\n", out);
    }
}

// Only the operands of a single operation live on the x87 register stack.
void emit_extended(FILE *out, Inst *i) {
    const char *op = i->op;
    if (!strcmp(op, "cast") && !extended(i->from)) {
        Type *src = i->from;
        const char *load = src->kind != FLOAT_T ? "fildll" : src->size == 4 ? "flds" : "fldl";
        fprintf(out, "\t%s -%d(%%rbp)\n", load, 8 * i->a);
        if (src->unsig && src->size == 8) {
            // Add 2^64 if fild interpreted the unsigned operand as negative.
            fputs("\ttestq %rax, %rax\n\tjns 1f\n\tmovl $0x5f800000, -4(%rsp)\n"
                  "\tfadds -4(%rsp)\n1:\n", out);
        }
    } else if (!strcmp(op, "cast")) {
        Type *to = i->type;
        fputs("\tfldt (%rax)\n", out);
        if (to->kind == BOOL_T)
            fputs("\tfldz\n\tfucomip %st(1), %st\n\tfstp %st(0)\n"
                  "\tsetne %al\n\tsetp %cl\n\torb %cl, %al\n\tmovzbl %al, %eax\n", out);
        else if (to->kind == FLOAT_T) {
            if (extended(to)) fputs("\tfstp %st(0)\n", out);
            else fputs(to->size == 4 ? "\tfstps -4(%rsp)\n\tmovl -4(%rsp), %eax\n" :
                                      "\tfstpl -8(%rsp)\n\tmovq -8(%rsp), %rax\n", out);
        } else {
            bool high = to->unsig && to->size == 8;
            if (high) {
                fputs("\tmovl $0x5f000000, -4(%rsp)\n\tflds -4(%rsp)\n\tfucomip %st(1), %st\n"
                      "\tsetbe %cl\n\tja 1f\n\tfsubs -4(%rsp)\n1:\n", out);
            }
            fputs("\tfisttpq -8(%rsp)\n\tmovq -8(%rsp), %rax\n", out);
            if (high) fputs("\tshlq $63, %rcx\n\torq %rcx, %rax\n", out);
        }
        return;
    } else if (!strcmp(op, "neg")) fputs("\tfldt (%rax)\n\tfchs\n", out);
    else if (i->result_slot) {
        fputs("\tfldt (%rax)\n\tfldt (%rcx)\n", out);
        fprintf(out, "\tf%sp %%st, %%st(1)\n", *op == '+' ? "add" : *op == '-' ? "subr" :
                *op == '*' ? "mul" : "divr");
    } else {
        fputs(*op == '<' ? "\tfldt (%rax)\n\tfldt (%rcx)\n" : "\tfldt (%rcx)\n\tfldt (%rax)\n", out);
        fputs("\tfucomip %st(1), %st\n\tfstp %st(0)\n", out);
        compare_result(out, op);
        return;
    }
    fprintf(out, "\tleaq -%d(%%rbp), %%rax\n\tfstpt (%%rax)\n", 8 * i->result_slot);
}
