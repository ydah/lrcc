#include "src/ir/ir.h"
#include <ctype.h>
#include <inttypes.h>

static const char *const registers[][4] = {
    {"al","ax","eax","rax"}, {"dl","dx","edx","rdx"}, {"cl","cx","ecx","rcx"},
    {"bl","bx","ebx","rbx"}, {"sil","si","esi","rsi"}, {"dil","di","edi","rdi"},
    {"r8b","r8w","r8d","r8"}, {"r9b","r9w","r9d","r9"}, {"r10b","r10w","r10d","r10"}
};

typedef struct {
    int reg, size;
    bool output, read, memory, immediate;
    int64_t value;
} Operand;

static bool assign(Parser *p, Node *groups, Operand *ops, bool *saved) {
    bool used[9] = {false};
    int count = 0;
    const char *fixed = "adcbSD";
    for (Node *g = groups; g; g = g->next) {
        for (Node *n = g->child; n; n = n->next) {
            if (is(g,"clobbers")) {
                unsigned char *bytes;
                literal_bytes(p,n,&bytes,NULL);
                const char *name = (const char *)bytes;
                if (!strcmp(name,"memory") || !strcmp(name,"cc") || !strcmp(name,"r11")) continue;
                bool found = false;
                for (int j = 0; j < 9; j++) {
                    for (int k = 0; k < 4; k++) {
                        if (strcmp(name,registers[j][k])) continue;
                        if (used[j]) return false;
                        found = used[j] = true;
                    }
                }
                if (!found) return false;
                continue;
            }
            Operand *op = &ops[count++];
            op->output = is(g,"outputs");
            op->read = !op->output || n->tok->text[1] == '+';
            op->size = type(n->child)->size / 2;
            if (op->size == 4) op->size = 3;
            char c = n->tok->text[strlen(n->tok->text)-2];
            op->reg = -1;
            op->memory = c == 'm';
            op->immediate = c == 'i';
            op->value = sem(n)->value;
            const char *at = strchr(fixed,c);
            if (at) {
                op->reg = at - fixed;
                if (used[op->reg]) return false;
                used[op->reg] = true;
            } else if (isdigit((unsigned char)c)) op->reg = -2 - (c - '0');
        }
    }
    for (int k = 0; k < count; ++k) {
        Operand *op = &ops[k];
        if (op->immediate || op->reg >= 0) continue;
        if (op->reg < -1) {
            int index = -2 - op->reg;
            if (index >= k || !ops[index].output || ops[index].memory || ops[index].read) return false;
            op->reg = ops[index].reg;
            continue;
        }
        int j = 0;
        while (j < 9 && used[j]) ++j;
        if (j == 9) return false;
        used[j] = true;
        op->reg = j;
    }
    *saved = used[3];
    return true;
}

void emit_asm(Function *f, Inst *i) {
    Node *n = i->assembly;
    FILE *out = f->p->out;
    unsigned char *text;
    literal_bytes(f->p,n->child,&text,NULL);
    if (!n->child->next) {
        fprintf(out,"\t%s\n",(char *)text);
        return;
    }
    Operand *ops = alloc_mem(&f->p->function,(i->imm+1) * sizeof *ops);
    bool saved = false;
    if (!assign(f->p,n->child->next,ops,&saved)) {
        error_at(f->p,n->tok,"unsupported asm constraints or clobbers");
        return;
    }
    if (saved) fputs("\tpushq %rbx\n",out);
    for (int k = 0; k < i->imm; k++) {
        Operand *op = &ops[k];
        if (op->immediate || (!op->read && !op->memory)) continue;
        const char *const *reg = registers[op->reg];
        fprintf(out,"\tmovq -%d(%%rbp), %%%s\n",8*i->args[k],reg[3]);
        if (op->output && !op->memory)
            fprintf(out,"\tmov%c (%%%s), %%%s\n","bwlq"[op->size],reg[3],reg[op->size]);
    }
    fputc('\t',out);
    for (const unsigned char *s = text; *s; s++) {
        if (*s != '%') { fputc(*s,out); continue; }
        if (*++s == '%') { fputc('%',out); continue; }
        const char *widths = "bwkq";
        const char *width = *s ? strchr(widths,*s) : NULL;
        if (width) s++;
        if (!isdigit(*s) || *s - '0' >= i->imm) {
            error_at(f->p,n->tok,"invalid asm operand reference");
            return;
        }
        Operand *op = &ops[*s-'0'];
        if (op->immediate) fprintf(out,"$%" PRId64,op->value);
        else if (op->memory) fprintf(out,"(%%%s)",registers[op->reg][3]);
        else fprintf(out,"%%%s",registers[op->reg][width ? width-widths : op->size]);
    }
    fputc('\n',out);
    for (int k = 0; k < i->imm; ++k) {
        Operand *op = &ops[k];
        if (op->output && !op->memory)
            fprintf(out,"\tmovq -%d(%%rbp), %%r11\n\tmov%c %%%s, (%%r11)\n",
                    8*i->args[k],"bwlq"[op->size],registers[op->reg][op->size]);
    }
    if (saved) fputs("\tpopq %rbx\n",out);
}
