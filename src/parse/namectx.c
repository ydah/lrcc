#include "parse.h"

typedef struct Binding {
    const char *name;
    bool type;
    struct Binding *next;
} Binding;

typedef struct Scope {
    struct Scope *parent;
    Binding *names;
} Scope;

void push(Parser *p) {
    Scope *s = alloc_mem(&p->unit, sizeof *s);
    s->parent = p->scope;
    p->scope = s;
    if (p->trace_ctx) fputs("push\n", stderr);
}

void pop(Parser *p) {
    if (p->trace_ctx) fputs("pop\n", stderr);
    p->scope = p->scope->parent;
}

bool is_type(Parser *p, const char *name) {
    for (Scope *s = p->scope; s && s->parent; s = s->parent)
        for (Binding *b = s->names; b; b = b->next)
            if (name == b->name) return b->type;
    for (Binding *b = p->file_names[name_bucket(name)]; b; b = b->next)
        if (name == b->name) return b->type;
    return !strcmp(name, "__builtin_va_list");
}

Node *declare(Parser *p, Node *d, bool type) {
    Node *id = d;
    while (id->child) id = id->child;
    Binding *b = alloc_mem(&p->unit, sizeof *b);
    b->name = id->tok->text;
    b->type = type;
    Binding **head = p->scope->parent ? &p->scope->names : &p->file_names[name_bucket(b->name)];
    b->next = *head;
    *head = b;
    if (p->trace_ctx) fprintf(stderr, "declare %s %s\n", type ? "typedef" : "variable", b->name);
    return d;
}

Node *capture(Parser *p, Node *params) {
    params->params = p->scope->names;
    if (p->trace_ctx) fputs("capture\n", stderr);
    pop(p);
    return params;
}

Node *function_scope(Parser *p, Node *specs, Node *d) {
    push(p);
    Node *n = d;
    while (n->child && strcmp(n->child->kind, "id")) n = n->child;
    if (!strcmp(n->kind, "func")) {
        p->scope->names = n->child->next->params;
        if (p->trace_ctx) fputs("replay\n", stderr);
    }
    declare(p, d, false);
    return SEQ(specs, d);
}

void old_parameters(Parser *p, Node *head, Node *decls) {
    Node *fn = head->next;
    while (fn->child && strcmp(fn->child->kind, "id")) fn = fn->child;
    if (strcmp(fn->kind,"func") || strcmp(fn->child->next->kind,"names")) {
        error_at(p,decls->tok,"unexpected parameter declaration");
        return;
    }
    Node *list = fn->child->next;
    for (Node *decl = decls; decl; decl = decl->next) {
        Node *spec = decl->child;
        for (Node *d = spec->next, *next; d; d = next) {
            next = d->next;
            Node *id = d;
            while (id->child) id = id->child;
            Node *param = list->child;
            while (param && strcmp(param->tok->text,id->tok->text)) param = param->next;
            if (!param || param->child) {
                error_at(p,id->tok,"invalid parameter declaration");
                return;
            }
            d->tail = d;
            d->next = NULL;
            param->kind = "param";
            param->child = SEQ(node(p,"specs",spec->tok,spec->child),d);
        }
    }
    for (Node *param = list->child; param; param = param->next)
        if (!param->child) return;
    list->kind = "old_params";
}
