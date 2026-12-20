#include "ir.h"
#include <assert.h>

static int emit(Function *f, const char *op, int a, int b) {
    Inst *i = alloc_mem(&f->p->function, sizeof(Inst));
    i->op = op;
    i->a = a;
    i->b = b;
    if (strcmp(op, "ret")) i->dest = ++f->slots;
    if (f->last) f->last->next = i;
    else f->first = i;
    f->last = i;
    return i->dest;
}

static int expr(Function *f, Node *n) {
    Node *a = n->child;
    if (is(n, "number")) return emit(f, "const", ((Sem *)n->sem)->value, 0);
    int x = expr(f, a);
    if (is(n, "pos")) return x;
    if (is(n, "neg")) return emit(f, "-", emit(f, "const", 0, 0), x);
    return emit(f, n->kind, x, expr(f, a->next));
}

static void stmt(Function *f, Node *n) {
    if (is(n, "block")) {
        for (Node *s = n->child; s; s = s->next) stmt(f, s);
    } else {
        assert(is(n, "return"));
        emit(f, "ret", n->child ? expr(f, n->child) : 0, 0);
    }
}

void lower(Function *f, Node *body) {
    stmt(f, body);
    if (!f->last || strcmp(f->last->op, "ret")) emit(f, "ret", 0, 0);
    if (f->p->dump_ir) {
        printf("function %s\n", f->name);
        for (Inst *i = f->first; i; i = i->next) {
            if (!strcmp(i->op, "ret")) printf("  ret %%%d\n", i->a);
            else if (!strcmp(i->op, "const")) printf("  %%%d = const %d\n", i->dest, i->a);
            else printf("  %%%d = %s %%%d, %%%d\n", i->dest, i->op, i->a, i->b);
        }
    }
}
