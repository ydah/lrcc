#include "src/ir/ir.h"
#include <errno.h>
#include <limits.h>
#include <stdlib.h>

static void unsupported(Parser *p, Node *n) {
    if (!p->syntax_only)
        error_at(p, n->tok, "unsupported construct: %s", n->kind);
}

static void check(Function *f, Node *n) {
    Parser *p = f->p;
    Node *a = n->child;
    if (is(n, "block")) {
        for (; a; a = a->next) check(f, a);
    } else if (is(n, "return")) {
        if (f->returns_void && a)
            error_at(p, n->tok, "void function must not return a value");
        if (!f->returns_void && !a)
            error_at(p, n->tok, "non-void function must return a value");
        if (a) check(f, a);
    } else if (is(n, "number")) {
        Sem *s = n->sem = alloc_mem(&p->function, sizeof(Sem));
        char *end;
        errno = 0;
        long v = strtol(n->tok->text, &end, 0);
        if (*end || errno || v > INT_MAX)
            unsupported(p, n);
        else s->value = (int)v;
    } else if (is(n, "pos") || is(n, "neg")) {
        check(f, a);
    } else if (is(n, "+") || is(n, "-") || is(n, "*") || is(n, "/") || is(n, "%")) {
        check(f, a);
        check(f, a->next);
    } else {
        unsupported(p, n);
    }
}

void compile_external(Parser *p, Node *n) {
    if (!is(n, "function")) {
        unsupported(p, n);
        return;
    }
    Node *specs = n->child, *decl = specs->next;
    if (!is(decl, "func") || !is(decl->child, "id")) {
        unsupported(p, decl);
        return;
    }
    Function f = {.p = p, .name = decl->child->tok->text};
    for (Node *s = specs->child; s; s = s->next) {
        if (is(s, "static")) f.local = true;
        else if (is(s, "void")) f.returns_void = true;
        else if (!is(s, "int")) unsupported(p, s);
    }
    check(&f, decl->next);
    if (!p->errors && !p->syntax_only) {
        lower(&f, decl->next);
        emit_x86(&f);
    }
}
