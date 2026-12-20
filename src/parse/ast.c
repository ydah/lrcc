#include "parse.h"
#include "parser.h"

Node *node(Parser *p, const char *kind, Token *t, Node *children) {
    Node *n = alloc_mem(&p->function, sizeof *n);
    n->kind = kind;
    n->tok = t;
    n->child = children;
    n->tail = n;
    return n;
}

Node *sequence(Node **nodes, size_t count) {
    Node *head = NULL;
    for (size_t i = 0; i < count; i++) {
        Node *n = nodes[i];
        if (!n) continue;
        if (!head) head = n;
        else {
            head->tail->next = n;
            head->tail = n->tail;
        }
    }
    return head;
}

Node *attribute(Node *n, Node *attrs) {
    n->attrs = SEQ(n->attrs, attrs);
    return n;
}

Node *indirect(Node *ptr, Node *decl) {
    Node *n = ptr;
    while (n->child) n = n->child;
    n->child = decl;
    return ptr;
}

static void dump(FILE *out, Node *n) {
    bool value = !strcmp(n->kind, "id") || !strcmp(n->kind, "number") ||
        !strcmp(n->kind, "typename") || !strcmp(n->kind, "string") || !strcmp(n->kind, "char");
    bool group = value || n->child || n->attrs;
    if (group) fputc('(', out);
    fputs(n->kind, out);
    if (value) fprintf(out, " %s", n->tok->text);
    for (Node *a = n->attrs; a; a = a->next) {
        fputc(' ', out);
        dump(out, a);
    }
    for (Node *c = n->child; c; c = c->next) {
        fputc(' ', out);
        dump(out, c);
    }
    if (group) fputc(')', out);
}

void external(Parser *p, Node *n) {
    if (n && !p->parse_error) {
        if (p->dump_ast) {
            dump(p->out, n);
            fputc('\n', p->out);
        }
        if (!p->syntax_only || p->verify) compile_external(p, n);
    }
    p->parse_error = false;
    release(&p->function);
}

int translate(Parser *p, const char *path) {
    p->path = path;
    p->cur = preprocess(p, path);
    if (p->preprocess_only) {
        print_tokens(p->out, p->cur, p->no_markers);
    } else if (!p->errors) {
        push(p);
        if (yyparse(p) && !p->errors) error_at(p, p->last, "parse failed");
        pop(p);
        if (!p->syntax_only || p->verify) compile_unit_end(p);
        if (!p->darwin && !p->syntax_only && !p->dump_ir && !p->errors)
            fputs("\t.section .note.GNU-stack,\"\",@progbits\n", p->out);
    }
    bool ok = p->verify ? verify_diagnostics(p) : !p->errors;
    release(&p->function);
    release(&p->unit);
    return ok ? 0 : 1;
}
