#include "abi.h"
#include <assert.h>
#include <inttypes.h>

static void normalize(FILE *out, Type *t) {
    if (indirect(t)) return;
    if (t->bits && t->bits < 64) {
        int shift = 64 - t->bits;
        fprintf(out, "\tshlq $%d, %%rax\n\t%sq $%d, %%rax\n", shift, t->unsig ? "shr" : "sar", shift);
        return;
    }
    if (t->kind == FLOAT_T && t->size == 4) fputs("\tmovl %eax, %eax\n", out);
    else if (t->kind == BOOL_T) fputs("\ttestq %rax, %rax\n\tsetne %al\n\tmovzbl %al, %eax\n", out);
    else if (t->size == 1) fputs(t->unsig ? "\tmovzbq %al, %rax\n" : "\tmovsbq %al, %rax\n", out);
    else if (t->size == 2) fputs(t->unsig ? "\tmovzwq %ax, %rax\n" : "\tmovswq %ax, %rax\n", out);
    else if (t->size == 4) fputs(t->unsig ? "\tmovl %eax, %eax\n" : "\tcltq\n", out);
}

static const char *condition_code(Inst *i, bool invert) {
    const char *op = i->op;
    bool u = i->type->unsig;
    if (!strcmp(op, "==")) return invert ? "ne" : "e";
    if (!strcmp(op, "!=")) return invert ? "e" : "ne";
    if (!strcmp(op, ">")) return invert ? (u ? "be" : "le") : (u ? "a" : "g");
    if (!strcmp(op, ">=")) return invert ? (u ? "b" : "l") : (u ? "ae" : "ge");
    if (!strcmp(op, "<")) return invert ? (u ? "ae" : "ge") : (u ? "b" : "l");
    if (!strcmp(op, "<=")) return invert ? (u ? "a" : "g") : (u ? "be" : "le");
    return NULL;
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
        const char *cc = condition_code(i, false);
        assert(cc);
        fputs(t->size == 4 ? "\tcmpl %ecx, %eax\n" : "\tcmpq %rcx, %rax\n", out);
        fprintf(out, "\tset%s %%al\n\tmovzbl %%al, %%eax\n", cc);
    }
}

enum { GP_BYTES = 6 * 8, SAVE_BYTES = GP_BYTES + 8 * 16 };

static int frame_size(Function *f) {
    return ((f->slots * 8 + 15) & ~15) + (f->variadic ? SAVE_BYTES : 0);
}

static void va_fetch(FILE *out, Inst *i) {
    Type *type = i->type;
    if (extended(real_type(type))) {
        fputs("\tmovq 8(%rax), %rcx\n\taddq $15, %rcx\n\tandq $-16, %rcx\n", out);
        fprintf(out, "\tleaq %d(%%rcx), %%rdx\n\tmovq %%rdx, 8(%%rax)\n\tmovq %%rcx, %%rax\n", type->size);
        return;
    }
    if (type->kind == COMPLEX_T) {
        // Each saved XMM register is 16 bytes, but complex doubles are packed.
        int bytes = 2 * type->size;
        fprintf(out, "\tmovl 4(%%rax), %%ecx\n\tcmpl $%d, %%ecx\n\tja 1f\n", SAVE_BYTES - bytes);
        fprintf(out, "\taddl $%d, 4(%%rax)\n\taddq 16(%%rax), %%rcx\n", bytes);
        fprintf(out, "\tleaq -%d(%%rbp), %%rax\n", 8 * i->result_slot);
        fputs("\tmovq (%rcx), %rdx\n\tmovq %rdx, (%rax)\n", out);
        if (bytes == 32) fputs("\tmovq 16(%rcx), %rdx\n\tmovq %rdx, 8(%rax)\n", out);
        fprintf(out, "\tjmp 2f\n1:\n\tmovq 8(%%rax), %%rcx\n\taddq $%d, 8(%%rax)\n", type->size);
        fputs("\tmovq %rcx, %rax\n2:\n", out);
        return;
    }
    if (type->bits > 64) {
        if (type->size == 16)
            fputs("\tmovl (%rax), %ecx\n\tcmpl $32, %ecx\n\tja 1f\n"
                  "\taddl $16, (%rax)\n\taddq 16(%rax), %rcx\n\tjmp 2f\n1:\n", out);
        fprintf(out, "\tmovq 8(%%rax), %%rcx\n\taddq $%d, 8(%%rax)\n2:\n\tmovq %%rcx, %%rax\n",
                type->size);
        return;
    }
    bool vector = type->kind == FLOAT_T;
    int field = vector ? 4 : 0;
    fprintf(out, "\tmovl %d(%%rax), %%ecx\n\tcmpl $%d, %%ecx\n\tjae 1f\n",
            field, vector ? SAVE_BYTES : GP_BYTES);
    fprintf(out, "\taddl $%d, %d(%%rax)\n\taddq 16(%%rax), %%rcx\n", vector ? 16 : 8, field);
    fputs("\tjmp 2f\n1:\n\tmovq 8(%rax), %rcx\n\taddq $8, 8(%rax)\n"
          "2:\n\tmovq (%rcx), %rax\n", out);
}

typedef struct SourceFile {
    const char *name;
    int number;
    struct SourceFile *next;
} SourceFile;

static void location(Parser *p, Token *tok) {
    Unit *unit = p->sema;
    const char *path = tok->file ? tok->file : p->path;
    SourceFile *file = unit->files;
    while (file && strcmp(file->name, path)) file = file->next;
    if (!file) {
        file = alloc_mem(&p->unit, sizeof *file);
        file->name = path;
        file->next = unit->files;
        file->number = file->next ? file->next->number + 1 : 1;
        unit->files = file;
        fprintf(p->out, "\t.file %d \"", file->number);
        for (const unsigned char *c = (const unsigned char *)path; *c; c++) {
            if (*c == '"' || *c == '\\' || *c < 32) fprintf(p->out, "\\%03o", (unsigned)*c);
            else fputc(*c, p->out);
        }
        fputs("\"\n", p->out);
    }
    fprintf(p->out, "\t.loc %d %d %d\n", file->number, tok->line, tok->column);
}

static void emit_wide(Function *f, Inst *i) {
    FILE *out = f->p->out;
    int op = (int)i->imm;
    Type *t = i->type->bits > 64 ? i->type : i->from;
    fprintf(out, "\tleaq -%d(%%rbp), %%rdi\n\tmovl $%d, %%esi\n", i->result_slot * 8, width(t));
    if (indirect(i->from)) fputs("\tmovq %rax, %rdx\n", out);
    else fprintf(out, "\tleaq -%d(%%rbp), %%rdx\n", i->a * 8);
    if (!i->b) fputs("\txorl %r8d, %r8d\n", out);
    else if (op == W_SHL || op == W_SHR) fprintf(out, "\tleaq -%d(%%rbp), %%r8\n", i->b * 8);
    else fputs("\tmovq %rcx, %r8\n", out);
    fprintf(out, "\tmovl $%d, %%ecx\n\tmovl $%d, %%r9d\n", width(i->from), op);
    fprintf(out, "\tcall %s__lrcc_wide\n", f->p->darwin ? "_" : "");
    if (i->result_slot)
        fprintf(out, "\t%s -%d(%%rbp), %%rax\n", indirect(i->type) ? "leaq" : "movq",
                i->result_slot * 8);
    else fputs("\tmovl %eax, %eax\n", out);
}

static void emit_atomic(FILE *out, Inst *i) {
    Type *t = i->from;
    int size = t->size;
    const char *ax = size == 1 ? "%al" : size == 2 ? "%ax" : size == 4 ? "%eax" : "%rax";
    const char *cx = size == 1 ? "%cl" : size == 2 ? "%cx" : size == 4 ? "%ecx" : "%rcx";
    if (indirect(t) && i->b) fprintf(out, "\tmov (%%rcx), %s\n", cx);
    if (i->args) {
        fputs("\tmovq %rax, %rdi\n", out);
        fprintf(out, "\tmovq -%d(%%rbp), %%rdx\n\tmov (%%rdx), %s\n", i->args[0] * 8, ax);
        fprintf(out, "\tlock cmpxchg %s, (%%rdi)\n\tje 1f\n\tmov %s, (%%rdx)\n1:\n", cx, ax);
        fputs("\tsete %al\n\tmovzbl %al, %eax\n", out);
        return;
    }
    if (!strcmp(i->op, "atomic_load")) fprintf(out, "\tmov (%%rax), %s\n", cx);
    else if (!strcmp(i->op, "atomic_add")) fprintf(out, "\tlock xadd %s, (%%rax)\n", cx);
    else fprintf(out, "\txchg %s, (%%rax)\n", cx);
    if (i->result_slot) {
        fprintf(out, "\tleaq -%d(%%rbp), %%rax\n\tmov %s, (%%rax)\n", i->result_slot * 8, cx);
    } else if (size == 1) fputs("\tmovzbl %cl, %eax\n", out);
    else if (size == 2) fputs("\tmovzwl %cx, %eax\n", out);
    else fputs("\tmovq %rcx, %rax\n", out);
}

static void bitfield(FILE *out, Inst *i) {
    Member *m = i->field;
    int bytes = (m->width + m->shift + 7) / 8;
    // Touch only bytes that contain this field, leaving adjacent objects alone.
    if (i->b) {
        uint64_t mask = (UINT64_MAX >> (64 - m->width)) << m->shift;
        fputs("\tmovq %rcx, %rdx\n", out);
        fprintf(out, "\tshlq $%d, %%rdx\n", m->shift);
        for (int j = 0; j < bytes; j++, mask >>= 8) {
            int part = mask & 255;
            if (j) fputs("\tshrq $8, %rdx\n", out);
            if (part == 255) fprintf(out, "\tmovb %%dl, %d(%%rax)\n", j);
            else {
                fprintf(out, "\tmovb %d(%%rax), %%r8b\n\tandb $%d, %%r8b\n", j, 255 - part);
                fprintf(out, "\tmovb %%dl, %%r9b\n\tandb $%d, %%r9b\n", part);
                fprintf(out, "\torb %%r9b, %%r8b\n\tmovb %%r8b, %d(%%rax)\n", j);
            }
        }
        fputs("\tmovq %rcx, %rax\n", out);
    } else {
        fputs("\tmovq %rax, %rdx\n", out);
        for (int j = bytes - 1; j >= 0; j--) {
            if (j != bytes - 1) fputs("\tshlq $8, %rax\n", out);
            fprintf(out, "\tmovb %d(%%rdx), %%al\n", j);
        }
    }
    int shift = 64 - m->width;
    fprintf(out, "\tshlq $%d, %%rax\n\t%sq $%d, %%rax\n",
            shift - (i->b ? 0 : m->shift), m->type->unsig ? "shr" : "sar", shift);
}

static void read_operand(Function *f, int slot, const char *dst) {
    const char *reg = f->reg ? f->reg[slot] : NULL;
    if (!reg) fprintf(f->p->out, "\tmovq -%d(%%rbp), %s\n", slot * 8, dst);
    else if (strcmp(reg, dst)) fprintf(f->p->out, "\tmovq %s, %s\n", reg, dst);
}

static void instruction(Function *f, Inst *i, Arguments *params) {
    if (i->location) {
        location(f->p, i->location);
        return;
    }
    FILE *out = f->p->out;
    const char *op = i->op;
    if (i->a) read_operand(f, i->a, "%rax");
    if (i->b) read_operand(f, i->b, "%rcx");
    if (!strcmp(op, "asm")) { emit_asm(f, i); return; }
    if (!strcmp(op, "const")) {
        if (f->reg && !i->imm) fputs("\txorl %eax, %eax\n", out);
        else if (f->reg && (uint64_t)i->imm <= UINT32_MAX)
            fprintf(out, "\tmovl $%" PRId64 ", %%eax\n", i->imm);
        else fprintf(out, "\tmovabsq $%" PRId64 ", %%rax\n", i->imm);
    } else if (!strcmp(op, "incoming")) {
        fprintf(out, "\tmovq %%rax, -%d(%%rbp)\n", (int)i->imm * 8);
        return;
    } else if (!strcmp(op, "phi")) {
        fprintf(out, "\tmovq -%d(%%rbp), %%rax\n", i->result_slot * 8);
    } else if (!strcmp(op, "wide")) {
        emit_wide(f, i);
    } else if (!strcmp(op, "ret")) {
        if (!i->a) fputs("\txorl %eax, %eax\n", out);
        if (i->a && indirect(f->result)) return_record(f);
        normalize(out, f->result);
        if (f->result->kind == FLOAT_T && !extended(f->result)) fputs("\tmovq %rax, %xmm0\n", out);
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
        emit_param(f, i, params);
        return;
    } else if (!strcmp(op, "va_start")) {
        fprintf(out, "\tmovl $%d, (%%rax)\n\tmovl $%d, 4(%%rax)\n",
                params->gp * 8, GP_BYTES + params->vec * 16);
        fprintf(out, "\tleaq %d(%%rbp), %%rcx\n\tmovq %%rcx, 8(%%rax)\n", 16 + params->stack * 8);
        fprintf(out, "\tleaq -%d(%%rbp), %%rcx\n\tmovq %%rcx, 16(%%rax)\n", frame_size(f));
    } else if (!strcmp(op, "va_arg")) {
        va_fetch(out, i);
    } else if (!strcmp(op, "va_copy")) {
        for (int off = 0; off < 24; off += 8)
            fprintf(out, "\tmovq %d(%%rcx), %%rdx\n\tmovq %%rdx, %d(%%rax)\n", off, off);
    } else if (!strcmp(op, "call")) {
        emit_call(f, i);
    } else if (!strcmp(op, "stack_save")) {
        fputs("\tmovq %rsp, %rax\n", out);
    } else if (!strcmp(op, "stack_restore")) {
        fputs("\tmovq %rax, %rsp\n", out);
        return;
    } else if (!strcmp(op, "vla")) {
        fputs("\tsubq %rax, %rsp\n\tandq $-16, %rsp\n\tmovq %rsp, %rax\n", out);
    } else if (!strcmp(op, "alloca")) {
        fprintf(out, "\tleaq -%d(%%rbp), %%rax\n", (int)i->imm * 8);
    } else if (!strcmp(op, "tls")) {
        if (f->p->darwin)
            fprintf(out, "\tmovq %s%s@TLVP(%%rip), %%rdi\n\tcallq *(%%rdi)\n", prefix(f->p, i->name), raw_name(i->name));
        else
            // The linker can relax this 16-byte general dynamic sequence to local exec.
            fprintf(out, "\tdata16 leaq %s@TLSGD(%%rip), %%rdi\n"
                         "\t.value 0x6666\n\trex64\n\tcall __tls_get_addr@PLT\n", i->name);
    } else if (!strcmp(op, "global")) {
        fprintf(out, "\tmovq %s%s@GOTPCREL(%%rip), %%rax\n", prefix(f->p,i->name), raw_name(i->name));
    } else if (!strcmp(op, "symbol")) {
        fprintf(out, "\tleaq %s%s(%%rip), %%rax\n", prefix(f->p,i->name), raw_name(i->name));
    } else if (!strcmp(op, "copy_bytes")) {
        fprintf(out, "\tleaq %s%s(%%rip), %%rsi\n", f->p->darwin ? "_" : "", i->name);
        fprintf(out, "\tmovq %%rax, %%rdi\n\tmovl $%d, %%ecx\n\trep movsb\n", (int)i->imm);
        return;
    } else if (!strcmp(op, "zero")) {
        fputs("\tmovq %rax, %rdi\n", out);
        if (!i->b) fprintf(out, "\tmovl $%d, %%ecx\n", (int)i->imm);
        fputs("\txorl %eax, %eax\n\trep stosb\n", out);
        return;
    } else if (!strcmp(op, "fence")) {
        fputs("\tmfence\n", out);
        return;
    } else if (!strncmp(op, "atomic_", 7)) {
        emit_atomic(out, i);
    } else if (i->field) {
        bitfield(out, i);
    } else if (!strcmp(op, "load")) {
        switch (i->type->size) {
        case 1: fputs("\tmovzbq (%rax), %rax\n", out); break;
        case 2: fputs("\tmovzwq (%rax), %rax\n", out); break;
        case 4: fputs("\tmovl (%rax), %eax\n", out); break;
        case 8: fputs("\tmovq (%rax), %rax\n", out); break;
        default: assert(0);
        }
    } else if (!strcmp(op, "store") && indirect(i->type)) {
        fputs("\tmovq %rax, %rdi\n\tmovq %rcx, %rsi\n", out);
        fprintf(out, "\tmovl $%d, %%ecx\n\trep movsb\n", i->type->size);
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
    } else if (extended(i->type) || (!strcmp(op, "cast") && extended(i->from))) {
        emit_extended(out, i);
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
    const char *reg = f->reg ? f->reg[i->dest] : NULL;
    if (!reg) fprintf(out, "\tmovq %%rax, -%d(%%rbp)\n", i->dest * 8);
    else if (strcmp(reg, "%rax")) fprintf(out, "\tmovq %%rax, %s\n", reg);
}

void emit_object(Parser *p, Object *o) {
    FILE *out = p->out;
    const char *name = raw_name(symbol(o));
    const char *start = prefix(p, symbol(o));
    if (o->tls && p->darwin) {
        fputs("\t.section __DATA,__thread_vars,thread_local_variables\n\t.balign 8\n", out);
        if (!o->local) fprintf(out, "\t.globl %s%s\n", start, name);
        fprintf(out, "%s%s:\n\t.quad __tlv_bootstrap, 0, %s%s$tlv$init\n", start, name, start, name);
        fputs("\t.section __DATA,__thread_data,thread_local_regular\n", out);
    } else if (o->tls)
        fputs(o->defined ? "\t.section .tdata,\"awT\",@progbits\n" :
                           "\t.section .tbss,\"awT\",@nobits\n", out);
    else if (o->readonly && o->relocs)
        fputs(p->darwin ? "\t.section __DATA_CONST,__const\n" : "\t.section .data.rel.ro,\"aw\",@progbits\n", out);
    else if (o->readonly && o->defined)
        fputs(p->darwin ? "\t.const\n" : "\t.section .rodata\n", out);
    else fputs(o->defined || p->darwin ? "\t.data\n" : "\t.bss\n", out);
    bool tlv = o->tls && p->darwin;
    if (!o->local && !tlv) fprintf(out, "\t.globl %s%s\n", start, name);
    if (!p->darwin) fprintf(out, "\t.type %s, @object\n", name);
    fprintf(out, "\t.balign %d\n%s%s%s:\n",
            o->alignment ? o->alignment : o->type->align, start, name, tlv ? "$tlv$init" : "");
    if (!o->defined) fprintf(out, "\t.zero %d\n", o->type->size);
    else if (o->bytes || o->relocs) {
        Reloc *r = o->relocs;
        for (int k = 0; k < o->type->size;) {
            if (r && r->offset == k) {
                fprintf(out, "\t.quad %s%s%+" PRId64 "\n", prefix(p,r->name), raw_name(r->name), r->addend);
                r = r->next;
                k += 8;
            } else if ((r ? r->offset : o->type->size) - k >= 32) {
                char chunk[129];
                for (int j = 0; j < 128; j += 4) {
                    unsigned c = o->bytes[k++];
                    chunk[j] = '\\';
                    chunk[j + 1] = '0' + (c >> 6);
                    chunk[j + 2] = '0' + ((c >> 3) & 7);
                    chunk[j + 3] = '0' + (c & 7);
                }
                chunk[128] = 0;
                fprintf(out, "\t.ascii \"%s\"\n", chunk);
            } else fprintf(out, "\t.byte %u\n", o->bytes[k++]);
        }
    } else {
        const char *directive = o->type->size == 8 ? "quad" : o->type->size == 4 ? "long" :
                                o->type->size == 2 ? "short" : "byte";
        fprintf(out, "\t.%s %" PRId64 "\n", directive, o->value);
    }
    if (!p->darwin) fprintf(out, "\t.size %s, .-%s\n", symbol(o), symbol(o));
}

void emit_x86(Function *f) {
    FILE *out = f->p->out;
    const char *start = prefix(f->p,f->name);
    f->name = raw_name(f->name);
    fputs("\t.text\n", out);
    if (!f->local) fprintf(out, "\t.globl %s%s\n", start, f->name);
    if (!f->p->darwin) fprintf(out, "\t.type %s, @function\n", f->name);
    fprintf(out, "%s%s:\n", start, f->name);
    fputs("\tpushq %rbp\n\tmovq %rsp, %rbp\n", out);
    int frame = frame_size(f);
    fprintf(out, "\tsubq $%d, %%rsp\n", frame);
    if (f->variadic) {
        for (int k = 0; k < 6; k++)
            fprintf(out, "\tmovq %s, %d(%%rbp)\n", arg_regs[k], k * 8 - frame);
        for (int k = 0; k < 8; k++)
            fprintf(out, "\tmovaps %%xmm%d, %d(%%rbp)\n", k, GP_BYTES + k * 16 - frame);
    }
    if (f->sret) fprintf(out, "\tmovq %%rdi, -%d(%%rbp)\n", 8 * f->sret);
    Arguments params = {.gp = f->sret != 0};
    if (f->p->optimize) allocate_registers(f);
    for (Inst *i = f->first; i; i = i->next) {
        const char *reg = f->reg ? f->reg[i->dest] : NULL;
        if (reg && !strcmp(reg, "%rax") && *i->next->op == 'j' && condition_code(i, false)) {
            read_operand(f, i->a, "%rax");
            read_operand(f, i->b, "%rcx");
            fputs(i->type->size == 4 ? "\tcmpl %ecx, %eax\n" : "\tcmpq %rcx, %rax\n", out);
            fprintf(out, "\tj%s L.%s.%d\n", condition_code(i, !strcmp(i->next->op, "jz")), f->name, (int)i->next->imm);
            i = i->next;
        } else instruction(f, i, &params);
    }
    if (!f->p->darwin) fprintf(out, "\t.size %s, .-%s\n", f->name, f->name);
}
