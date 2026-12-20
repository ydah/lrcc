#include "src/ir/ir.h"
#include <stdlib.h>

enum {
    ENTITY = 1, FUNCTION = 2, TAG = 4, LABEL = 8, FUNCTION_TYPE = 16, FALLTHROUGH = 32,
    MESSAGE = 64
};

static int allowed(const char *name) {
    static const struct {
        const char *name;
        int targets;
    } attrs[] = {
        {"deprecated", ENTITY | MESSAGE},
        {"maybe_unused", ENTITY | LABEL},
        {"nodiscard", FUNCTION | TAG | MESSAGE},
        {"noreturn", FUNCTION},
        {"_Noreturn", FUNCTION},
        {"reproducible", FUNCTION_TYPE},
        {"unsequenced", FUNCTION_TYPE},
        {"fallthrough", FALLTHROUGH}
    };
    size_t n = strlen(name);
    if (n > 4 && !strncmp(name, "__", 2) && !strcmp(name + n - 2, "__")) {
        name += 2;
        n -= 4;
    }
    for (size_t i = 0; i < sizeof attrs / sizeof *attrs; i++)
        if (strlen(attrs[i].name) == n && !memcmp(name, attrs[i].name, n)) return attrs[i].targets;
    return 0;
}

bool standard_attribute(const char *name) {
    return allowed(name) != 0;
}

static bool message(Token *open) {
    Token *t = open->next;
    while (t) {
        const char *quote = strpbrk(t->text, "\"'");
        if (!quote || *quote != '"') break;
        t = t->next;
    }
    return t && t != open->next && !strcmp(t->text, ")");
}

static int target(Node *n, Node *parent) {
    if (is(n, "func")) return FUNCTION_TYPE;
    if (is(n, "label")) return LABEL;
    if (is(n, "enum") || is(n, "struct") || is(n, "union"))
        return ENTITY | (n->child->next ? TAG : 0);
    if (is(n, "id")) return ENTITY | (is(parent, "func") ? FUNCTION : 0);
    if (is(n, "specs") && is(parent, "function")) return ENTITY | FUNCTION;
    if (is(n, "param") || is(n, "field") || is(n, "enumerator") || is(n, "enum_forward"))
        return ENTITY;
    return 0;
}

static bool matches(const char *s, const char *name) {
    size_t n = strlen(name);
    return !strcmp(s,name) || (!strncmp(s,"__",2) && !strncmp(s+2,name,n) && !strcmp(s+2+n,"__"));
}

static Node *gnu_name(Node *g, Node *a) {
    if (is(g,"gnu_attr")) return a->child;
    if (is(g,"attr") && is(a->child->next,"id") && matches(a->child->tok->text,"gnu"))
        return a->child->next;
    return NULL;
}

Node *gnu_attribute(Node *n, const char *name) {
    for (Node *g = n->attrs; g; g = g->next) {
        if (!is(g,"attr") && !is(g,"gnu_attr")) continue;
        for (Node *a = g->child; a; a = a->next) {
            Node *id = gnu_name(g,a);
            if (id && matches(id->tok->text,name)) return id;
        }
    }
    return NULL;
}

int gnu_alignment(Parser *p, Node *n) {
    if (!p->gnu) return 0;
    Node *id = gnu_attribute(n,"aligned");
    if (!id) return 0;
    if (!id->next) return 16;
    Token *arg = id->next->tok->next;
    char *end;
    long value = strtol(arg->text,&end,0);
    if (*end || !arg->next || strcmp(arg->next->text,")") || value < 1 || value > 16 || (value & (value-1))) {
        error_at(p,id->tok,"expected power-of-two alignment up to 16");
        return 0;
    }
    return (int)value;
}

static void validate(Parser *p, Node *groups, int context) {
    for (Node *g = groups; g; g = g->next) {
        if (!is(g, "attr") && !is(g,"gnu_attr")) continue;
        for (Node *a = g->child; a; a = a->next) {
            Node *gnu = p->gnu ? gnu_name(g,a) : NULL;
            if (gnu) {
                const char *name = gnu->tok->text;
                static const char *const known[] = {
                    "aligned", "packed", "mode", "unused", "noreturn", "fallthrough", "noinline",
                    "always_inline", "const", "deprecated", "format", "malloc", "nonnull",
                    "nothrow", "pure", "warn_unused_result", "leaf", "artificial", NULL
                };
                int i = 0;
                while (known[i] && !matches(name,known[i])) i++;
                if (!known[i]) warning_at(p,gnu->tok,"ignored GNU attribute '%s'", name);
                continue;
            }
            Node *id = a->child, *args = id->next;
            if (is(args, "id")) continue;
            const char *name = id->tok->text;
            int rule = allowed(name);
            if (!rule) error_at(p, id->tok, "unknown standard attribute %s", name);
            else if (args && !(rule & MESSAGE)) error_at(p, id->tok, "%s takes no arguments", name);
            else if (args && !message(args->tok)) error_at(p, id->tok, "%s requires a string literal", name);
            else if (!(rule & context)) {
                if (rule == FALLTHROUGH)
                    error_at(p, id->tok, "fallthrough must precede a case or default label in the same switch");
                else error_at(p, id->tok, "invalid target for %s", name);
            }
        }
    }
}

void check_declaration_attributes(Parser *p, Node *decl, Type *base) {
    Node *specs = decl->child;
    validate(p, specs->attrs, base->kind == FUNC_T ? FUNCTION_TYPE : 0);
    int common = ENTITY | FUNCTION;
    for (Node *init = specs->next; init; init = init->next) {
        Node *d = init->child;
        if (!d || !sem(d) || !sem(d)->obj) continue;
        Object *o = sem(d)->obj;
        int context = !o->alias && o->type->kind == FUNC_T ? ENTITY | FUNCTION : ENTITY;
        if (is(d, "id")) validate(p, d->attrs, context);
        common &= context;
    }
    validate(p, decl->attrs, common);
}

static void visit(Parser *p, Node *n, Node *parent, bool in_switch, Node *after) {
    if (is(n, "attributes")) {
        bool label = is(after, "case") || is(after, "default");
        validate(p, n->child, in_switch && label ? FALLTHROUGH : 0);
        n->kind = "empty";
        return;
    }
    // A typedef can hide a function type until the declaration is bound.
    if (n->attrs && !is(n, "decl") && !is(parent, "decl") && !(is(parent, "init") && is(n, "id")))
        validate(p, n->attrs, target(n, parent));
    if (is(n, "switch")) in_switch = true;
    if (is(n, "switch") || is(n, "for") || is(n, "while") || is(n, "do")) after = NULL;
    for (Node *c = n->child; c; c = c->next) {
        Node *next = is(n, "block") && c->next ? c->next : after;
        visit(p, c, n, in_switch, next);
    }
}

void check_attributes(Parser *p, Node *n) {
    visit(p, n, NULL, false, NULL);
}
