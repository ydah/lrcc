#include "abi.h"

const char *arg_regs[] = {"%rdi", "%rsi", "%rdx", "%rcx", "%r8", "%r9"};
static const char *return_regs[] = {"%rax", "%rdx"};
static const char *vec_regs[] = {"%xmm0", "%xmm1", "%xmm2", "%xmm3",
                                 "%xmm4", "%xmm5", "%xmm6", "%xmm7"};

typedef struct {
    const char *reg[2];
    int words, stack;
} Placement;

// Each eightbyte containing an integer or pointer uses the INTEGER class.
static void classify(Type *t, int offset, bool integer[2]) {
    if (t->kind == RECORD_T) {
        for (Member *m = t->members; m; m = m->next)
            classify(m->type, offset + m->offset, integer);
    } else if (t->bits > 64) {
        integer[0] = integer[1] = true;
    } else if (t->kind == ARRAY_T) {
        for (int i = 0; i < t->size; i += t->base->size)
            classify(t->base, offset + i, integer);
    } else if (!floating(t)) integer[offset / 8] = true;
}

static bool unaligned(Type *t, int offset) {
    if (t->align && offset % t->align) return true;
    if (t->kind == ARRAY_T) return unaligned(t->base, offset);
    if (t->kind == RECORD_T)
        for (Member *m = t->members; m; m = m->next)
            if (!m->width && unaligned(m->type, offset + m->offset)) return true;
    return false;
}

bool memory_abi(Type *t) {
    if (t->kind == RECORD_T) return t->size > 16 || unaligned(t, 0);
    return t->bits > 128;
}

// A single long double wrapped in a struct retains its x87 return class.
static bool x87(Type *t) {
    if (t->size != 16 || (t->kind != RECORD_T && t->kind != ARRAY_T))
        return extended(real_type(t));
    if (t->kind == ARRAY_T) return x87(t->base);
    return t->members && !t->members->next && x87(t->members->type);
}

static Placement place(Arguments *args, Type *t, const char **gp_regs) {
    Placement loc = {.words = indirect(t) ? (t->size + 7) / 8 : 1};
    if (memory_abi(t) || x87(t)) goto spill;
    if (loc.words <= 2) {
        bool integer[2] = {false, false};
        classify(t, 0, integer);
        int gp = args->gp, vec = args->vec;
        for (int k = 0; k < loc.words; k++) {
            if (integer[k]) {
                if (gp == 6) goto spill;
                loc.reg[k] = gp_regs[gp++];
            } else {
                if (vec == 8) goto spill;
                loc.reg[k] = vec_regs[vec++];
            }
        }
        args->gp = gp;
        args->vec = vec;
        return loc;
    }
spill:
    // An aggregate goes entirely on the stack if either register class runs out.
    if (t->align == 16) args->stack += args->stack % 2;
    loc.stack = args->stack + 1;
    args->stack += loc.words;
    return loc;
}

void emit_param(Function *f, Inst *i, Arguments *params) {
    FILE *out = f->p->out;
    Placement loc = place(params, i->type, arg_regs);
    for (int k = 0; k < loc.words; k++) {
        const char *reg;
        if (loc.stack) {
            fprintf(out, "\tmovq %d(%%rbp), %%rax\n", 8 * (loc.stack + k + 1));
            reg = "%rax";
        } else reg = loc.reg[k];
        fprintf(out, "\tmovq %s, %d(%%rbp)\n", reg, 8 * (k - i->dest));
    }
}

static void load_record(FILE *out, Placement loc, int size) {
    for (int k = 0; k < loc.words; k++) {
        int off = k * 8, bytes = size - off;
        if (bytes >= 8) {
            fprintf(out, "\tmovq %d(%%r10), %s\n", off, loc.reg[k]);
            continue;
        }
        // The final partial eightbyte can end at a page boundary.
        fputs("\txorl %r11d, %r11d\n", out);
        for (int j = bytes - 1; j >= 0; j--) {
            if (j != bytes - 1) fputs("\tshlq $8, %r11\n", out);
            fprintf(out, "\tmovb %d(%%r10), %%r11b\n", off + j);
        }
        fprintf(out, "\tmovq %%r11, %s\n", loc.reg[k]);
    }
}

static Placement result(Type *type) {
    Arguments args = {0};
    return place(&args, type, return_regs);
}

void return_record(Function *f) {
    FILE *out = f->p->out;
    if (x87(f->result)) {
        if (f->result->kind == COMPLEX_T) fputs("\tfldt 16(%rax)\n", out);
        fputs("\tfldt (%rax)\n", out);
    } else if (f->sret) {
        fprintf(out, "\tmovq %%rax, %%rsi\n\tmovq -%d(%%rbp), %%rdi\n", 8 * f->sret);
        fprintf(out, "\tmovq %%rdi, %%rax\n\tmovl $%d, %%ecx\n\trep movsb\n", f->result->size);
    } else {
        fputs("\tmovq %rax, %r10\n", out);
        load_record(out, result(f->result), f->result->size);
    }
}

void emit_call(Function *f, Inst *i) {
    FILE *out = f->p->out;
    int count = (int)i->imm;
    bool hidden = memory_abi(i->type);
    Arguments args = {.gp = hidden};
    Placement *loc = alloc_mem(&f->p->function, (count + 1) * sizeof(Placement));
    for (int k = 0; k < count; k++) loc[k] = place(&args, i->arg_types[k], arg_regs);
    int space = (args.stack + args.stack % 2) * 8;
    if (space) fprintf(out, "\tsubq $%d, %%rsp\n", space);
    for (int k = 0; k < count; k++) {
        if (!loc[k].stack) continue;
        int offset = (loc[k].stack - 1) * 8;
        if (indirect(i->arg_types[k])) {
            fprintf(out, "\tmovq -%d(%%rbp), %%rsi\n", i->args[k] * 8);
            fprintf(out, "\tleaq %d(%%rsp), %%rdi\n", offset);
            fprintf(out, "\tmovl $%d, %%ecx\n\trep movsb\n", i->arg_types[k]->size);
        } else {
            fprintf(out, "\tmovq -%d(%%rbp), %%rax\n", i->args[k] * 8);
            fprintf(out, "\tmovq %%rax, %d(%%rsp)\n", offset);
        }
    }
    if (hidden) fprintf(out, "\tleaq -%d(%%rbp), %%rdi\n", 8 * i->result_slot);
    for (int k = 0; k < count; k++) {
        if (loc[k].stack) continue;
        if (indirect(i->arg_types[k])) {
            fprintf(out, "\tmovq -%d(%%rbp), %%r10\n", 8 * i->args[k]);
            load_record(out, loc[k], i->arg_types[k]->size);
        } else fprintf(out, "\tmovq -%d(%%rbp), %s\n", i->args[k] * 8, loc[k].reg[0]);
    }
    fprintf(out, "\tmovl $%d, %%eax\n", args.vec);
    if (i->a) fprintf(out, "\tcall *-%d(%%rbp)\n", 8 * i->a);
    else fprintf(out, "\tcall %s%s\n", prefix(f->p,i->name), raw_name(i->name));
    if (space) fprintf(out, "\taddq $%d, %%rsp\n", space);
    if (i->type->kind == BOOL_T) fputs("\tmovzbl %al, %eax\n", out);
    if (i->type->kind == FLOAT_T && !extended(i->type)) fputs("\tmovq %xmm0, %rax\n", out);
    if (indirect(i->type)) {
        if (x87(i->type)) {
            for (int k = 0; k < i->type->size; k += 16)
                fprintf(out, "\tfstpt -%d(%%rbp)\n", 8 * i->result_slot - k);
        } else if (!hidden) {
            Placement r = result(i->type);
            for (int k = 0; k < r.words; k++)
                fprintf(out, "\tmovq %s, %d(%%rbp)\n", r.reg[k], 8 * (k - i->result_slot));
        }
        fprintf(out, "\tleaq -%d(%%rbp), %%rax\n", 8 * i->result_slot);
    }
}
