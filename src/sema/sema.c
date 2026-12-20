#include "src/ir/ir.h"
#include <errno.h>
#include <float.h>
#include <limits.h>
#include <stdlib.h>

_Static_assert(sizeof(long double) == 16 && LDBL_MANT_DIG == 64, "x87 long double required");

Type int_type = {.kind = INT_T, .size = 4, .align = 4};
Type long_type = {.kind = INT_T, .size = 8, .align = 8};
static Type uint_type = {.kind = INT_T, .size = 4, .align = 4, .unsig = true};
static Type ulong_type = {.kind = INT_T, .size = 8, .align = 8, .unsig = true};
Type double_type = {.kind = FLOAT_T, .size = 8, .align = 8};
static Type float_type = {.kind = FLOAT_T, .size = 4, .align = 4};
Type bool_type = {.kind = BOOL_T, .size = 1, .align = 1, .unsig = true};
static Type void_type = {.kind = VOID_T};
static Type long_double_type = {.kind = FLOAT_T, .size = 16, .align = 16};
static Type complex_float = {.kind = COMPLEX_T, .size = 8, .align = 4, .base = &float_type};
static Type complex_double = {.kind = COMPLEX_T, .size = 16, .align = 8, .base = &double_type};
static Type complex_extended = {.kind = COMPLEX_T, .size = 32, .align = 16, .base = &long_double_type};
static Type va_record = {.kind = RECORD_T, .size = 24, .align = 8};
static Type va_list_type = {.kind = ARRAY_T, .size = 24, .align = 8, .base = &va_record};
static Type uchar_type = {.kind = INT_T, .size = 1, .align = 1, .unsig = true};
static Type char_type = {.kind = INT_T, .size = 1, .align = 1};
static Type *expr(Function *, Node *);
static void check(Function *, Node *, bool);
static void initialize(Function *, Type *, Node *, int, Init ***);
static void reserve(Function *, Object *, Node *);
static void static_initializer(Function *, Object *, Node *, bool);
static Type *enumeration(Function *, Node *);
static Type *record(Function *, Node *);
static int64_t required_constant(Function *, Node *);

static void unsupported(Parser *p, Node *n) {
    error_at(p, n->tok, "unsupported construct: %s", n->kind);
}

static Sem *annotate(Function *f, Node *n) {
    Sem *s = n->sem = alloc_mem(&f->p->function, sizeof(Sem));
    s->type = &int_type;
    return s;
}

static Type *derived(Function *f, Type *base, int kind, int size) {
    Type *t = alloc_mem(&f->p->unit, sizeof(Type));
    t->kind = kind;
    t->base = base;
    t->size = size;
    t->align = kind == ARRAY_T ? base->align : size;
    t->unsig = kind == PTR_T;
    return t;
}

static Type *pointer(Function *f, Type *base) {
    return derived(f, base, PTR_T, 8);
}

static Object *find_name(Function *f, const char *name, bool tag) {
    Unit *unit = f->p->sema;
    for (Object *o = f->objects; o != unit->globals; o = o->next)
        if (o->tag == tag && !strcmp(name, o->name)) return o;
    for (Object *o = unit->names[name_bucket(name)]; o; o = o->bucket_next)
        if (o->tag == tag && !strcmp(name, o->name)) return o;
    return NULL;
}

static Object *lookup(Function *f, Node *id) {
    return find_name(f, id->tok->text, false);
}

// Only index complete file-scope declarations. Prototype and block scopes are transient.
static void publish_globals(Unit *unit, Object *head) {
    for (Object *o = head; o != unit->globals; o = o->next) {
        Object **bucket = &unit->names[name_bucket(o->name)];
        o->bucket_next = *bucket;
        *bucket = o;
    }
    unit->globals = head;
}

static bool has(Node *specs, const char *kind) {
    for (Node *s = specs->child; s; s = s->next)
        if (is(s, kind)) return true;
    return false;
}

static Type *bitint(Function *f, Node *n, int64_t bits, bool unsig) {
    if (bits < (unsig ? 1 : 2) || bits > LRCC_BITINT_MAXWIDTH) {
        error_at(f->p, n->tok, "invalid _BitInt width");
        return &int_type;
    }
    int bytes = bits > 64 ? (int)((bits + 63) / 64) * 8 : 1;
    while (bytes * 8 < bits) bytes *= 2;
    Type *t = derived(f, NULL, INT_T, bytes);
    t->bits = (int)bits;
    if (bits > 64) t->align = 8;
    t->unsig = unsig;
    return t;
}

static Type *atomic_type(Function *f, Node *n, Type *base) {
    if (f->p->no_atomics) {
        error_at(f->p, n->tok, n->child ? "atomic type specifier requires atomic support" :
                                          "atomic qualifier requires atomic support");
        return base;
    }
    if (!base->size || base->kind == ARRAY_T || base->kind == OPAQUE_T ||
        (n->child && is(n, "_Atomic") && base->nonatomic)) {
        error_at(f->p, n->tok, "invalid atomic type");
        return &int_type;
    }
    if (base->nonatomic) return base;
    Type *t = alloc_mem(&f->p->unit, sizeof *t);
    *t = *base;
    t->nonatomic = base;
    if (t->size <= 16 && !(t->size & (t->size - 1))) t->align = t->size;
    return t;
}

static bool thread_storage(Node *spec) {
    return has(spec, "thread_local") || has(spec, "_Thread_local");
}

static bool inferred(Node *spec) {
    for (Node *s = spec->child; s; s = s->next)
        if (!is(s, "auto") && !is(s, "static") && !is(s, "extern") && !is(s, "register") &&
            !is(s, "thread_local") && !is(s, "_Thread_local") && !is(s, "constexpr") &&
            !is(s, "const") && !is(s, "volatile") && !is(s, "restrict") && !is(s, "alignas") &&
            !(is(s, "_Atomic") && !s->child)) return false;
    return true;
}

static void check_specifiers(Function *f, Node *spec) {
    int signs = 0, lengths = 0, ints = 0, chars = 0, floats = 0, doubles = 0, complexes = 0;
    int ordinary = 0, tls = 0, automatic = 0, constant = 0;
    for (Node *s = spec->child; s; s = s->next) {
        if (is(s, "unsigned") || is(s, "signed")) signs++;
        if (is(s, "char") || is(s, "_BitInt") || is(s, "__int128")) chars++;
        if (is(s, "short") || is(s, "long")) lengths++;
        if (is(s, "int")) ints++;
        if (is(s, "float")) floats++;
        if (is(s, "double")) doubles++;
        if (is(s, "_Complex")) complexes++;
        if (is(s, "typedef") || is(s, "static") || is(s, "extern") || is(s, "register")) ordinary++;
        if (is(s, "thread_local") || is(s, "_Thread_local")) tls++;
        if (is(s, "auto")) automatic++;
        if (is(s, "constexpr")) constant++;
    }
    bool short_type = has(spec, "short");
    if (signs > 1 || ints > 1 || lengths > (short_type ? 1 : 2) ||
        complexes > 1 || (complexes && !floats && !doubles) ||
        chars + floats + doubles > 1 || (chars && (ints || lengths)) ||
        ((floats || doubles) && (signs || ints || short_type || lengths > doubles)))
        error_at(f->p, spec->tok, "invalid type specifiers");
    if (ordinary > 1 || automatic > 1 || tls + constant > 1 ||
        (has(spec, "typedef") && (automatic || tls || constant)) ||
        (tls && has(spec, "register")) || (constant && has(spec, "extern")))
        error_at(f->p, spec->tok, "invalid storage class");
    if (f->prototype && (automatic || tls || constant || (ordinary && !has(spec, "register"))))
        error_at(f->p, spec->tok, "invalid parameter storage class");
    if (!automatic && inferred(spec)) error_at(f->p, spec->tok, "type inference requires auto");
    if (automatic && (!f->depth || ordinary || tls || constant) && !inferred(spec))
        error_at(f->p, spec->tok, "auto requires type inference");
}

static Type *complex_type(Type *t) {
    return extended(t) ? &complex_extended : t->size == 8 ? &complex_double : &complex_float;
}

static Type *specifier_type(Function *f, Node *specs) {
    int size = 4;
    bool unsig = has(specs, "unsigned");
    for (Node *s = specs->child; s; s = s->next) {
        if (is(s, "_Atomic")) {
            if (!s->child) continue;
            Node *spec = s->child->child;
            if (!spec->next && (has(spec, "const") || has(spec, "volatile") || has(spec, "restrict")))
                error_at(f->p, s->tok, "invalid atomic type");
            return expr(f, s->child);
        }
        if (is(s, "struct") || is(s, "union")) return record(f, s);
        if (is(s, "enum")) return enumeration(f, s);
        if (is(s, "__int128")) {
            Type *t = bitint(f,s,128,unsig);
            t->align = 16;
            return t;
        }
        if (is(s, "_BitInt")) return bitint(f, s, required_constant(f, s->child), unsig);
        if (is(s, "typeof") || is(s, "typeof_unqual")) {
            Type *t = expr(f, s->child);
            if (sem(s->child)->field)
                error_at(f->p, s->tok, "typeof applied to a bit-field");
            return is(s, "typeof") ? t : unqualified(t);
        }
        if (is(s, "_Decimal32") || is(s, "_Decimal64") || is(s, "_Decimal128")) {
            // Preserve the operand category after the unsupported-type diagnostic.
            unsupported(f->p, s);
            return derived(f, NULL, DECIMAL_T, is(s, "_Decimal32") ? 4 : is(s, "_Decimal64") ? 8 : 16);
        }
        if (is(s, "void")) return &void_type;
        if (is(s, "float") || is(s, "double")) {
            Type *t = is(s, "float") ? &float_type : has(specs, "long") ? &long_double_type : &double_type;
            return has(specs, "_Complex") ? complex_type(t) : t;
        }
        if (is(s, "bool") || is(s, "_Bool")) return &bool_type;
        if (is(s, "char")) size = 1;
        else if (is(s, "short")) size = 2;
        else if (is(s, "long")) size = 8;
        else if (is(s, "typename")) {
            Object *o = lookup(f, s);
            if (o && o->alias) return o->type;
            if (!strcmp(s->tok->text, "__builtin_va_list")) return &va_list_type;
            unsupported(f->p, s);
        } else if (!is(s, "int") && !is(s, "signed") && !is(s, "unsigned") &&
                   !is(s, "const") && !is(s, "volatile") && !is(s, "restrict") &&
                   !is(s, "typedef") && !is(s, "extern") && !is(s, "inline") &&
                   !is(s, "static") && !is(s, "auto") && !is(s, "register") &&
                   !is(s, "constexpr") && !is(s, "noreturn") && !is(s, "alignas") &&
                   !is(s, "thread_local") && !is(s, "_Thread_local") && !is(s, "_Complex"))
            unsupported(f->p, s);
    }
    if (size == 8) return unsig ? &ulong_type : &long_type;
    if (size == 4) return unsig ? &uint_type : &int_type;
    Type *t = derived(f, NULL, INT_T, size);
    t->unsig = unsig;
    return t;
}

static Type *wide_number(Function *f, Node *n, Sem *s, const char *digits, const char *end,
                         unsigned base, bool unsig) {
    uint64_t words[BITINT_WORDS] = {0};
    int used = 1;
    for (; digits < end; digits++) {
        unsigned c = *digits;
        uint64_t carry = c <= '9' ? c - '0' : (c | 32) - 'a' + 10;
        for (int i = 0; i < used; i++) {
            uint64_t lo = (uint32_t)words[i] * (uint64_t)base + carry;
            uint64_t hi = (words[i] >> 32) * base + (lo >> 32);
            words[i] = (hi << 32) | (uint32_t)lo;
            carry = hi >> 32;
        }
        if (carry) {
            if (used == BITINT_WORDS) {
                error_at(f->p, n->tok, "integer constant too large");
                return &int_type;
            }
            words[used++] = carry;
        }
    }
    int bits = 64 * (used - 1) + !unsig;
    for (uint64_t high = words[used - 1]; high; high >>= 1) bits++;
    Type *t = bitint(f, n, bits, unsig);
    if (t->bits > 64) {
        s->limbs = alloc_mem(&f->p->function, t->size);
        memcpy(s->limbs, words, t->size);
    }
    return t;
}

static Type *base_type(Function *f, Node *specs) {
    check_specifiers(f, specs);
    Type *t = specifier_type(f, specs);
    if (has(specs, "restrict")) {
        Type *u = t;
        while (u->kind == ARRAY_T) u = u->base;
        if (u->kind != PTR_T || u->base->kind == FUNC_T)
            error_at(f->p, specs->tok, "invalid restrict qualification");
    }
    for (Node *s = specs->child; s; s = s->next)
        if (is(s, "_Atomic")) return atomic_type(f, s, t);
    return t;
}

static Type *number(Function *f, Node *n, Sem *s) {
    Parser *p = f->p;
    const char *str = n->tok->text;
    char *buf = alloc_mem(&p->function, strlen(str) + 1);
    size_t len = 0;
    for (; *str; str++) if (*str != '\'') buf[len++] = *str;
    bool binary = buf[0] == '0' && (buf[1] == 'b' || buf[1] == 'B');
    char *end;
    bool hex = buf[0] == '0' && (buf[1] == 'x' || buf[1] == 'X');
    if (strpbrk(buf, hex ? ".pP" : ".eE")) {
        bool single = buf[len-1] == 'f' || buf[len-1] == 'F';
        if (buf[len-1] == 'L' || buf[len-1] == 'l') {
            long double v = strtold(buf, &end);
            if (end != buf + len - 1 || (hex && !strpbrk(buf, "pP")))
                error_at(p, n->tok, "invalid or unsupported floating constant");
            s->limbs = alloc_mem(&p->function, 16);
            memcpy(s->limbs, &v, 10);
            return &long_double_type;
        }
        if (single) {
            float v = strtof(buf, &end);
            memcpy(&s->value, &v, sizeof v);
            if (*end == 'f' || *end == 'F') end++;
        } else {
            double v = strtod(buf, &end);
            memcpy(&s->value, &v, sizeof v);
        }
        if (*end || end == buf || (hex && !strpbrk(buf, "pP")))
            error_at(p, n->tok, "invalid or unsupported floating constant");
        return single ? &float_type : &double_type;
    }
    errno = 0;
    uint64_t v = strtoull(buf + (binary ? 2 : 0), &end, binary ? 2 : 0);
    bool overflow = errno == ERANGE;
    const char *suffix = end;
    if ((errno && !overflow) || end == buf + (binary ? 2 : 0))
        error_at(p, n->tok, "invalid integer constant");
    bool u = *end == 'u' || *end == 'U';
    if (u) end++;
    if (!strncmp(end, "wb", 2) || !strncmp(end, "WB", 2)) {
        end += 2;
        if (!u && (*end == 'u' || *end == 'U')) u = true, end++;
        if (*end) error_at(p, n->tok, "invalid integer suffix");
        if (overflow || (!u && v > INT64_MAX)) {
            unsigned base = hex ? 16 : binary ? 2 : buf[0] == '0' ? 8 : 10;
            return wide_number(f, n, s, buf + (hex || binary ? 2 : 0), suffix, base, u);
        }
        int bits = 1;
        for (uint64_t high = v >> 1; high; high >>= 1) bits++;
        s->value = (int64_t)v;
        return bitint(f, n, bits + !u, u);
    }
    if (overflow) error_at(p, n->tok, "invalid integer constant");
    bool wide = *end == 'l' || *end == 'L';
    if (wide) {
        if (end[0] == end[1]) end++;
        end++;
    }
    if (!u && (*end == 'u' || *end == 'U')) u = true, end++;
    if (*end) unsupported(p, n);
    s->value = (int64_t)v;
    if (!wide && v <= INT_MAX) return u ? &uint_type : &int_type;
    if (!wide && v <= UINT_MAX && (u || buf[0] == '0')) return &uint_type;
    return u || v > INT64_MAX ? &ulong_type : &long_type;
}

static bool variably_modified(Type *t) {
    for (; t->kind == ARRAY_T || t->kind == PTR_T; t = t->base)
        if (t->bound) return true;
    return false;
}

static Type *array_type(Function *f, Node *d, Type *base) {
    // Prototype bounds are treated as [*] and must outlive the parameter AST.
    static Node star = {.kind = "vla"};
    Node *len = d->child->next;
    if (is(len, "const") || is(len, "volatile") || is(len, "restrict")) len = NULL;
    int64_t count = 0;
    bool dynamic = false;
    if (is(len, "vla")) {
        if (!f->prototype) {
            error_at(f->p, len->tok, "[*] outside function prototype");
            return &int_type;
        }
        dynamic = true;
    } else if (len) {
        Type *t = expr(f, len);
        if (t->kind != INT_T && t->kind != BOOL_T) {
            error_at(f->p, len->tok, "array size must have integer type");
            return &int_type;
        }
        dynamic = !eval_integer(len, &count);
    }
    if ((!base->size && !base->bound) ||
        (!dynamic && len && (count < 0 || (!count && !f->p->gnu) || (base->size && count > INT_MAX / base->size)))) {
        error_at(f->p, d->tok, "invalid array size");
        return &int_type;
    }
    if (dynamic || (len && base->bound)) {
        if (!f->depth && !f->prototype) {
            error_at(f->p, d->tok, "variably modified type at file scope");
            return &int_type;
        }
        Type *array = derived(f, base, ARRAY_T, 0);
        array->bound = f->prototype ? &star : len;
        return array;
    }
    return derived(f, base, ARRAY_T, (int)count * base->size);
}

static Type *default_promotion(Type *t) {
    if (t->kind == FLOAT_T && t->size == 4) return &double_type;
    if ((t->kind == BOOL_T || t->kind == INT_T) && t->size < 4) return &int_type;
    return t;
}

static Type *declarator(Function *f, Node *d, Type *t, Node **id) {
    for (; d; d = d->child) {
        if (is(d, "id")) { *id = d; break; }
        if (is(d, "ptr")) {
            t = pointer(f, t);
            for (Node *q = d->attrs; q; q = q->next)
                if (is(q, "_Atomic")) t = atomic_type(f, q, t);
                else if (is(q, "restrict") && t->base->kind == FUNC_T)
                    error_at(f->p, q->tok, "invalid restrict qualification");
        } else if (is(d, "func")) {
            if (t->kind == ARRAY_T || t->kind == FUNC_T)
                error_at(f->p, d->tok, "invalid function return type");
            t = derived(f, t, FUNC_T, 0);
            Node *list = d->child->next;
            if (is(list, "names")) {
                error_at(f->p, list->tok, "missing parameter declarations");
                continue;
            }
            Node *params = list->child;
            t->unspecified = !params && f->p->standard < 23;
            int count = 0;
            for (Node *param = params; param; param = param->next) count++;
            t->params = alloc_mem(&f->p->unit, (count + 1) * sizeof(Type *));
            Object *saved = f->objects;
            bool outer = f->prototype;
            f->prototype = true;
            for (Node *param = params; param; param = param->next) {
                Node *spec = param->child;
                if (is(param, "...")) t->variadic = true;
                else {
                    Node *name = NULL;
                    if (has(spec, "alignas")) error_at(f->p, spec->tok, "invalid alignment context");
                    Type *pt = declarator(f, spec->next, base_type(f, spec), &name);
                    if (pt->kind == VOID_T) {
                        if (name || t->arity || param->next)
                            error_at(f->p, param->tok, "void must be the only unnamed parameter");
                        else if (spec->child->next)
                            error_at(f->p, param->tok, "void parameter may not be qualified");
                        continue;
                    }
                    if (pt->kind == ARRAY_T) pt = pointer(f, pt->base);
                    else if (pt->kind == FUNC_T) pt = pointer(f, pt);
                    else if (pt->kind == OPAQUE_T) t->opaque_params = true;
                    if (is(list, "old_params")) pt = default_promotion(pt);
                    t->params[t->arity++] = pt;
                    if (name) {
                        Object *o = alloc_mem(&f->p->function, sizeof(Object));
                        o->name = name->tok->text;
                        o->type = pt;
                        o->next = f->objects;
                        f->objects = o;
                    }
                }
            }
            f->objects = saved;
            f->prototype = outer;
        } else if (is(d, "array")) {
            t = array_type(f, d, t);
        } else if (!is(d, "empty")) unsupported(f->p, d);
    }
    return t;
}

static bool compatible(Type *a, Type *b) {
    if (a == b) return true;
    if (a->nonatomic || b->nonatomic)
        return a->nonatomic && b->nonatomic && compatible(a->nonatomic, b->nonatomic);
    if (a->kind != b->kind || a->unsig != b->unsig || a->bits != b->bits) return false;
    if (a->kind == RECORD_T) return false;
    if (a->size != b->size && !(a->kind == ARRAY_T && (!a->size || !b->size))) return false;
    if (a->kind == FUNC_T) {
        if (a->unspecified || b->unspecified) {
            Type *proto = a->unspecified ? b : a;
            for (int i = 0; i < proto->arity; i++)
                if (default_promotion(proto->params[i]) != proto->params[i]) return false;
            return !proto->variadic && compatible(a->base, b->base);
        }
        if (a->arity != b->arity || a->variadic != b->variadic) return false;
        for (int i = 0; i < a->arity; ++i)
            if (!compatible(a->params[i], b->params[i])) return false;
    }
    return !a->base || compatible(a->base, b->base);
}

static Object *bind(Function *f, Node *d, Type *t, Node *specs, bool definition) {
    Node *id = NULL;
    t = declarator(f, d, t, &id);
    if (!id) {
        unsupported(f->p, d);
        return NULL;
    }
    if (definition && t->kind == FUNC_T) t->unspecified = false;
    bool tls = thread_storage(specs);
    if (has(specs, "inline") || has(specs, "noreturn")) {
        if (t->kind != FUNC_T || has(specs, "typedef"))
            error_at(f->p, id->tok, "function specifier on a non-function");
        else if (!f->p->freestanding && !strcmp(id->tok->text, "main"))
            error_at(f->p, id->tok, "function specifier on main");
    }
    if (t->kind == FUNC_T && (tls || has(specs, "register") || has(specs, "auto") ||
                             has(specs, "constexpr")))
        error_at(f->p, id->tok, "invalid function storage class");
    else if (!f->depth && has(specs, "register"))
        error_at(f->p, id->tok, "register at file scope");
    else if (tls && f->depth && !has(specs, "static") && !has(specs, "extern"))
        error_at(f->p, id->tok, "thread_local requires static or extern");
    Object *o = lookup(f, id);
    bool block_extern = f->depth && has(specs, "extern");
    Object *linked = block_extern && o && (!o->depth || o->block_extern) ? o : NULL;
    if (linked && o->depth != f->depth) {
        if (o->tls != tls) error_at(f->p, id->tok, "inconsistent thread_local");
        if (!compatible(o->type, t)) error_at(f->p, id->tok, "conflicting types for '%s'", o->name);
    }
    if (o && o->depth == f->depth) {
        if (o->tls != tls) error_at(f->p, id->tok, "inconsistent thread_local");
        if ((f->depth && !linked) || (o->defined && definition))
            error_at(f->p, id->tok, "redefinition of '%s'", o->name);
        else if (!compatible(o->type, t))
            error_at(f->p, id->tok, "conflicting types for '%s'", o->name);
        else if ((t->kind == ARRAY_T && !t->size) || t->unspecified) t = o->type;
    } else {
        o = alloc_mem(f->depth ? &f->p->function : &f->p->unit, sizeof(Object));
        o->name = id->tok->text;
        o->block_extern = block_extern;
        if (linked) o->symbol = linked->symbol;
        o->depth = f->depth;
        o->next = f->objects;
        f->objects = o;
    }
    o->type = t;
    o->tls = tls;
    for (Node *s = specs->child; s; s = s->next) {
        Object *alias = is(s, "typename") ? lookup(f, s) : NULL;
        if (is(s, "volatile") || is(s, "typeof") || (alias && alias->volatile_access))
            o->volatile_access = true;
    }
    for (Node *part = d; part; part = part->child)
        if (is(part, "ptr"))
            for (Node *q = part->attrs; q; q = q->next)
                if (is(q, "volatile")) o->volatile_access = true;
    if (t->kind == FUNC_T && (!has(specs, "inline") || has(specs, "extern")))
        o->external_definition = true;
    o->defined |= definition;
    o->local |= has(specs, "static");
    o->alias = has(specs, "typedef");
    Type *element = t;
    while (element->kind == ARRAY_T) element = element->base;
    o->readonly = has(specs, "constexpr") || (has(specs, "const") && element->kind != PTR_T);
    if (f->inline_fn && f->depth && o->local && !o->readonly && t->kind != FUNC_T)
        f->inline_fn->inline_violation = id->tok;
    annotate(f, d)->obj = o;
    return o;
}

static Type *promote(Type *t, Node *operand) {
    Member *field = sem(operand)->field;
    if (t->bits) return t;
    if (field && field->width <= 32)
        return field->width == 32 && t->unsig ? &uint_type : &int_type;
    return t->size < 4 ? &int_type : t;
}

static bool one_of(const char *op, const char *list);

static Type *common(Parser *p, Node *n, Type *x, Type *y) {
    if (x->kind == DECIMAL_T || y->kind == DECIMAL_T) {
        Type *other = x->kind == DECIMAL_T ? y : x;
        if (floating(other) && one_of(n->kind, "* / + - < > <= >= == != ?: *= /= += -="))
            error_at(p, n->tok, "mixed decimal and binary floating operands for %s", n->kind);
        return x->kind == DECIMAL_T ? x : y;
    }
    if (x->kind == PTR_T || y->kind == PTR_T) return x->kind == PTR_T ? x : y;
    if (x->kind == COMPLEX_T || y->kind == COMPLEX_T)
        return complex_type(common(p, n, real_type(x), real_type(y)));
    if (extended(x) || extended(y)) return &long_double_type;
    if (x->kind == FLOAT_T || y->kind == FLOAT_T)
        return x == &double_type || y == &double_type ? &double_type : &float_type;
    if (x->bits || y->bits) {
        int a = x->bits ? x->bits : x->size * 8;
        int b = y->bits ? y->bits : y->size * 8;
        if (a != b) return a > b ? x : y;
        if (x->unsig != y->unsig && x->bits != y->bits)
            return a == 32 ? &uint_type : &ulong_type;
        if (x->bits != y->bits) return x->bits ? y : x;
    }
    if (x->size != y->size) return x->size > y->size ? x : y;
    return x->unsig ? x : y;
}

static int64_t required_constant(Function *f, Node *n) {
    int64_t value = 0;
    Type *t = expr(f, n);
    if ((t->kind != INT_T && t->kind != BOOL_T) || !eval_integer(n, &value))
        error_at(f->p, n->tok, "expected an integer constant expression");
    return value;
}

static void assertion(Function *f, Node *n) {
    int64_t value = 0;
    Type *t = expr(f, n->child);
    if ((t->kind != INT_T && t->kind != BOOL_T) ||
        !(t->bits > 64 ? narrow_constant(n->child, &bool_type, &value) : eval_integer(n->child, &value)))
        error_at(f->p, n->tok, "expected an integer constant expression");
    else if (!value)
        error_at(f->p, n->tok, "static assertion failed%s%s", n->child->next ? ": " : "",
                 n->child->next ? n->child->next->tok->text : "");
}

static Member *member(Function *f, Type *t, const char *name) {
    for (Member *m = t->members; m; m = m->next) {
        if (m->name) {
            if (!strcmp(m->name, name)) return m;
        } else {
            Member *inner = member(f, m->type, name);
            if (!inner) continue;
            Member *promoted = alloc_mem(&f->p->function, sizeof(Member));
            *promoted = *inner;
            promoted->offset += m->offset;
            promoted->next = m->next;
            return promoted;
        }
    }
    return NULL;
}

static void check_promoted_names(Function *f, Type *record, Type *nested, Token *tok) {
    for (Member *m = nested->members; m; m = m->next) {
        if (!m->name) check_promoted_names(f, record, m->type, tok);
        else if (member(f, record, m->name)) error_at(f->p, tok, "duplicate member");
    }
}

static Object *find_tag(Function *f, Node *tag) {
    return is(tag, "id") ? find_name(f, tag->tok->text, true) : NULL;
}

static Object *bind_tag(Function *f, Node *tag, Type *t) {
    Object *binding = alloc_mem(&f->p->unit, sizeof(Object));
    binding->tag = true;
    binding->name = tag->tok->text;
    binding->type = t;
    binding->depth = f->depth;
    binding->next = f->objects;
    f->objects = binding;
    return binding;
}

static int alignment(Function *f, Node *spec, Type *t, bool allowed) {
    int align = 0;
    for (Node *s = spec->child; s; s = s->next) {
        if (!is(s, "alignas")) continue;
        if (!allowed || has(spec, "register") || has(spec, "typedef")) {
            error_at(f->p, s->tok, "invalid alignment context");
            return 0;
        }
        Node *arg = s->child;
        int64_t a = is(arg, "type") ? expr(f, arg)->align : required_constant(f, arg);
        if (a < 0 || (a & (a - 1)) || (is(arg, "type") && !a))
            error_at(f->p, s->tok, "invalid alignment value");
        else if (a > 16) error_at(f->p, s->tok, "extended alignment is not supported");
        else if (a > align) align = (int)a;
    }
    if (align && align < t->align) error_at(f->p, spec->tok, "alignment would weaken natural alignment");
    return align ? align : t->align;
}

static Type *record(Function *f, Node *n) {
    Node *tag = n->child, *fields = tag->next;
    Object *o = find_tag(f, tag);
    if (n->attrs && !fields)
        error_at(f->p, tag->tok, "attribute requires a record definition");
    if (o && (o->depth == f->depth || !fields) &&
        (o->type->kind != RECORD_T || o->type->is_union != is(n, "union"))) {
        error_at(f->p, tag->tok, "different kind of tag");
        return o->type;
    }
    if (o && !fields) return o->type;
    if (f->p->standard < 23 && o && o->depth == f->depth && o->type->size)
        error_at(f->p, tag->tok, "redefinition of tag");
    Type *r = o && o->depth == f->depth && !o->type->size ? o->type :
              derived(f, NULL, RECORD_T, 0);
    r->is_union = is(n, "union");
    bool packed = f->p->gnu && gnu_attribute(n,"packed");
    r->align = gnu_alignment(f->p,n);
    if (!r->align) r->align = 1;
    if (is(tag, "id") && (!o || o->type != r)) bind_tag(f, tag, r);
    Node *last_member = NULL;
    for (Node *field = fields ? fields->child : NULL; field; field = field->next)
        if (is(field, "field")) last_member = field;
    int size = 0;
    int64_t bits = 0;
    Member **tail = &r->members;
    for (Node *field = fields ? fields->child : NULL; field; field = field->next) {
        if (is(field, "static_assert")) { assertion(f, field); continue; }
        Node *spec = field->child;
        Type *base = base_type(f, spec);
        bool anonymous = !spec->next;
        if (anonymous && (base->kind != RECORD_T || !is(spec->child->child, "empty"))) {
            error_at(f->p, field->tok, "member declaration requires a declarator");
            continue;
        }
        for (Node *d = anonymous ? spec : spec->next; d; d = d->next) {
            Node *id = NULL;
            Node *width = is(d, "bits") ? (d->child->next ? d->child->next : d->child) : NULL;
            Node *decl = width ? (d->child == width ? NULL : d->child) : d;
            Type *t = anonymous ? base : declarator(f, decl, base, &id);
            int align = alignment(f, spec, t, !width);
            if (packed || (f->p->gnu && gnu_attribute(d,"packed"))) align = 1;
            int requested = gnu_alignment(f->p,d);
            if (requested > align) align = requested;
            if (width) {
                if ((t->kind != INT_T && t->kind != BOOL_T) || t->nonatomic || t->size > 8) {
                    error_at(f->p, d->tok, "invalid bit-field type");
                    continue;
                }
                int64_t w = required_constant(f, width);
                int unit = t->size * 8;
                int limit = t->kind == BOOL_T ? 1 : t->bits ? t->bits : unit;
                if (w < 0 || w > limit || (id && !w) || size > INT_MAX - 16) {
                    error_at(f->p, d->tok, "invalid bit-field width");
                    continue;
                }
                // SysV permits sharing a storage unit but not crossing its boundary.
                int64_t pos = r->is_union ? 0 : bits;
                if (!w || pos % unit + w > unit) pos = (pos + unit - 1) & -unit;
                if (id) {
                    if (member(f, r, id->tok->text)) error_at(f->p, id->tok, "duplicate member");
                    Member *m = alloc_mem(&f->p->unit, sizeof(Member));
                    m->name = id->tok->text;
                    m->type = t;
                    m->offset = pos / 8;
                    m->shift = pos % 8;
                    m->width = (int)w;
                    *tail = m;
                    tail = &m->next;
                    if (align > r->align) r->align = align;
                }
                if (pos + w > bits) bits = pos + w;
                size = (int)((bits + 7) / 8);
                continue;
            }
            if (t->kind == OPAQUE_T && !t->size) {
                r->kind = OPAQUE_T;
                return r;
            }
            bool flexible = t->kind == ARRAY_T && !r->is_union && r->members &&
                            !d->next && field == last_member;
            if ((!id && !anonymous) || variably_modified(t) || (!t->size && !flexible) || t->size > INT_MAX - size - 16) {
                error_at(f->p, d->tok, "invalid member declaration");
                continue;
            }
            if (anonymous) check_promoted_names(f, r, t, d->tok);
            else if (member(f, r, id->tok->text)) error_at(f->p, id->tok, "duplicate member");
            Member *m = alloc_mem(&f->p->unit, sizeof(Member));
            m->type = t;
            m->name = id ? id->tok->text : NULL;
            if (!r->is_union) m->offset = (size + align - 1) & -align;
            if (m->offset + t->size > size) size = m->offset + t->size;
            bits = (int64_t)size * 8;
            if (align > r->align) r->align = align;
            *tail = m;
            tail = &m->next;
        }
    }
    r->size = (size + r->align - 1) & -r->align;
    return r;
}

static Type *enumeration(Function *f, Node *n) {
    Node *tag = n->child, *values = tag->next;
    Object *prior = find_tag(f, tag);
    if (prior && (prior->depth == f->depth || !values) && prior->type->kind == RECORD_T) {
        error_at(f->p, tag->tok, "different kind of tag");
        return &int_type;
    }
    if (!values) {
        if (!prior) error_at(f->p, tag->tok, "incomplete enum");
        return prior ? prior->type : &int_type;
    }
    bool fixed = is(values, "specs");
    Type *t = fixed ? base_type(f, values) : &int_type;
    if (fixed) {
        if ((t->kind != INT_T && t->kind != BOOL_T) || t->bits)
            error_at(f->p, tag->tok, "invalid enum base");
        values = values->next;
    }
    bool negative = false, unsigned_value = false;
    uint64_t largest = 0;
    int64_t v = 0;
    for (Node *e = values ? values->child : NULL; e; e = e->next) {
        Node *id = e->child;
        if (id->next) {
            v = required_constant(f, id->next);
            unsigned_value = type(id->next)->unsig;
        }
        bool below_zero = !unsigned_value && v < 0;
        if (f->p->standard < 23 && (v < INT_MIN || v > INT_MAX || (unsigned_value && v < 0)))
            error_at(f->p, id->tok, "enumerator outside int range");
        negative |= below_zero;
        if (!below_zero && (uint64_t)v > largest) largest = (uint64_t)v;
        if (fixed) {
            if (convert_integer(t, v) != v || (below_zero && t->unsig) ||
                (unsigned_value && v < 0 && !t->unsig))
                error_at(f->p, id->tok, "enumerator out of range");
        } else {
            if (largest > INT64_MAX) t = &ulong_type;
            else if (largest > UINT_MAX || (negative && largest > INT_MAX) ||
                     (below_zero && v < INT_MIN) || t == &long_type) t = &long_type;
            else if (largest > INT_MAX) t = &uint_type;
            if (negative && largest > INT64_MAX)
                error_at(f->p, id->tok, "enumerator out of range");
        }
        Object *o = bind(f, id, t, n, true);
        o->constant = o->enumerator = true;
        o->value = v;
        if (v == INT64_MAX) unsigned_value = true;
        if (unsigned_value && v == -1 && e->next && !e->next->child->next)
            error_at(f->p, id->tok, "enumerator out of range");
        v = (int64_t)((uint64_t)v + 1);
    }
    if (prior && prior->depth == f->depth) {
        if (prior->fixed_base != fixed)
            error_at(f->p, tag->tok, fixed ? "enum was declared without a fixed base" :
                                             "enum definition requires a fixed base");
        else if (!compatible(t, prior->type)) error_at(f->p, tag->tok, "conflicting enum base");
    } else if (is(tag, "id")) bind_tag(f, tag, t)->fixed_base = fixed;
    return t;
}

Object *byte_object(Parser *p, unsigned char *bytes, int size, bool utf8) {
    Unit *unit = p->sema;
    Object *o = alloc_mem(&p->unit, sizeof(Object));
    o->bytes = bytes;
    char name[40];
    int len = snprintf(name, sizeof name, "L.lrcc.str.%d", ++unit->literal_count);
    o->name = intern(p, name, len);
    o->type = alloc_mem(&p->unit, sizeof(Type));
    *o->type = (Type){.kind = ARRAY_T, .size = size, .align = 1, .base = utf8 ? &uchar_type : &char_type};
    o->local = o->defined = o->readonly = true;
    o->next = unit->private_data;
    unit->private_data = o;
    return o;
}

static Object *string_object(Parser *p, Node *n) {
    unsigned char *bytes;
    bool utf8 = false;
    int size = literal_bytes(p, n, &bytes, &utf8) + 1;
    return byte_object(p, bytes, size, utf8);
}

static Type *value(Function *f, Node *n) {
    Type *t = expr(f, n);
    if (t->kind == ARRAY_T) return pointer(f, t->base);
    if (t->kind == FUNC_T) return pointer(f, t);
    if (t->kind == OPAQUE_T)
        error_at(f->p, n->tok, "unsupported non-scalar value");
    return unqualified(t);
}

static void scalar_condition(Function *f, Node *n) {
    Type *t = value(f, n);
    if (t->kind == RECORD_T || t->kind == VOID_T)
        error_at(f->p, n->tok, "expected a scalar condition");
}

static void check_va_list(Function *f, Node *n) {
    Type *t = value(f, n);
    if (t->kind != PTR_T || t->base != &va_record)
        error_at(f->p, n->tok, "expected va_list");
}

static bool va_builtin(Function *f, Node *n) {
    Node *callee = n->child;
    if (!is(callee, "id")) return false;
    const char *name = callee->tok->text;
    if (strcmp(name, "__builtin_va_start") && strcmp(name, "__builtin_va_end") &&
        strcmp(name, "__builtin_va_copy")) return false;
    n->kind = name + strlen("__builtin_");
    Node *args = n->child = callee->next->child;
    if (!args || (is(n, "va_copy") ? !args->next || args->next->next : args->next != NULL)) {
        error_at(f->p, n->tok, "wrong number of arguments to %s", name);
        return true;
    }
    check_va_list(f, args);
    if (is(n, "va_copy")) check_va_list(f, args->next);
    if (is(n, "va_start") && !f->variadic)
        error_at(f->p, n->tok, "va_start requires a variadic function");
    return true;
}

static void modifiable(Parser *p, Node *n) {
    if (!sem(n)->lvalue || type(n)->kind == ARRAY_T || (sem(n)->obj && sem(n)->obj->readonly))
        error_at(p, n->tok, "expected a modifiable lvalue");
}

static bool one_of(const char *op, const char *list) {
    size_t n = strlen(op);
    for (const char *s = list; *s;) {
        size_t len = strcspn(s, " ");
        if (len == n && !memcmp(op, s, n)) return true;
        s += len;
        if (*s) s++;
    }
    return false;
}

static Type *generic_selection(Function *f, Node *n) {
    Type *control = unqualified(expr(f, n->child));
    if (control->kind == ARRAY_T) control = pointer(f, control->base);
    if (control->kind == FUNC_T) control = pointer(f, control);
    Node *match = NULL, *fallback = NULL;
    for (Node *a = n->child->next; a; a = a->next) {
        Node *item = a->child;
        if (is(a, "default")) {
            if (fallback) error_at(f->p, a->tok, "duplicate default association");
            fallback = item;
        } else {
            Type *candidate = expr(f, item);
            if (!candidate->size || variably_modified(candidate))
                error_at(f->p, a->tok, "expected complete object type");
            for (Node *prev = n->child->next; prev != a; prev = prev->next)
                if (!is(prev, "default") && compatible(candidate, type(prev->child)))
                    error_at(f->p, a->tok, "duplicate type in generic selection");
            item = item->next;
            if (compatible(candidate, control)) match = item;
        }
        expr(f, item);
    }
    if (!match) match = fallback;
    if (!match) {
        error_at(f->p, n->tok, "no matching association in generic selection");
        return annotate(f, n)->type;
    }
    // Only the selected expression is evaluated. It retains its value category.
    Node *next = n->next;
    *n = *match;
    n->next = next;
    return type(n);
}

static int64_t member_offset(Function *f, Node *n) {
    Type *t = expr(f, n->child);
    int64_t offset = 0;
    for (Node *d = n->child->next; d; d = d->next) {
        if (is(d, "subscript")) {
            int64_t index = required_constant(f, d->child);
            if (t->kind != ARRAY_T || index < 0 || !t->base->size ||
                index > (INT64_MAX - offset) / t->base->size) {
                error_at(f->p, d->tok, "invalid array designator in offsetof");
                return 0;
            }
            t = t->base;
            offset += index * t->size;
        } else {
            Node *id = is(d, "member") ? d->child : d;
            Member *m = member(f, t, id->tok->text);
            if (!m || m->width || m->offset > INT64_MAX - offset) {
                error_at(f->p, id->tok, "unknown member '%s' in offsetof", id->tok->text);
                return 0;
            }
            t = m->type;
            offset += m->offset;
        }
    }
    return offset;
}

static bool record_abi(Type *t) {
    if (t->kind == ARRAY_T) return record_abi(t->base);
    if (t->kind != RECORD_T) return t->kind != OPAQUE_T;
    if (!t->size) return false;
    if (t->align > 8 && t->size == 16) {
        Type *member = t;
        while (member->kind == RECORD_T || member->kind == ARRAY_T) {
            if (member->kind == ARRAY_T) member = member->base;
            else {
                if (!member->members || member->members->next) return false;
                member = member->members->type;
            }
        }
        return extended(member);
    }
    for (Member *m = t->members; m; m = m->next)
        if (!record_abi(m->type)) return false;
    return true;
}

static void check_record(Parser *p, Node *n, Type *to, Type *from) {
    to = unqualified(to);
    from = unqualified(from);
    if ((to->kind == RECORD_T || from->kind == RECORD_T) && !compatible(to, from))
        error_at(p, n->tok, "incompatible record types");
}

static bool complex_builtin(Function *f, Node *n) {
    Node *callee = n->child;
    if (!is(callee, "id")) return false;
    const char *name = callee->tok->text;
    bool pair = !strcmp(name, "__builtin_complex");
    if (!pair && !one_of(name, "__builtin_crealf __builtin_creal __builtin_creall "
                               "__builtin_cimagf __builtin_cimag __builtin_cimagl")) return false;
    Node *arg = n->child = callee->next->child;
    if (!arg || (pair ? !arg->next || arg->next->next : arg->next != NULL)) {
        error_at(f->p, n->tok, "wrong number of arguments to %s", name);
        return true;
    }
    Type *t = value(f, arg);
    if (pair) {
        Type *u = value(f, arg->next);
        if (t->kind != FLOAT_T || t != u) error_at(f->p, n->tok, "expected matching real operands");
        n->kind = "complex";
        sem(n)->type = complex_type(t);
    } else {
        if (t->kind != INT_T && t->kind != BOOL_T && !floating(t))
            error_at(f->p, n->tok, "expected arithmetic operand");
        n->kind = strstr(name, "imag") ? "imag" : "real";
        char suffix = name[strlen("__builtin_creal")];
        sem(n)->type = suffix == 'f' ? &float_type : suffix == 'l' ? &long_double_type : &double_type;
    }
    return true;
}

static bool atomic_builtin(Function *f, Node *n) {
    Node *callee = n->child;
    if (!is(callee, "id")) return false;
    const char *name = callee->tok->text;
    if (!strcmp(name, "__lrcc_atomic_is_lock_free")) n->kind = "atomic_is_lock_free";
    else if (one_of(name, "__lrcc_atomic_fetch_add __lrcc_atomic_fetch_sub"))
        n->kind = name + strlen("__lrcc_");
    else if (one_of(name, "__atomic_load_n __atomic_store_n __atomic_exchange_n "
                    "__atomic_compare_exchange_n __atomic_thread_fence __atomic_signal_fence "
                    "__atomic_fetch_add __atomic_fetch_sub __atomic_fetch_or __atomic_fetch_xor "
                    "__atomic_fetch_and")) n->kind = name + 2;
    else return false;
    Node *a = n->child = callee->next->child;
    bool fence = is(n, "atomic_thread_fence") || is(n, "atomic_signal_fence");
    bool compare = is(n, "atomic_compare_exchange_n");
    bool query = is(n, "atomic_is_lock_free");
    int arity = fence || query ? 1 : is(n, "atomic_load_n") ? 2 : compare ? 6 : 3;
    int count = 0;
    for (Node *arg = a; arg; arg = arg->next) count++;
    if (count != arity) {
        error_at(f->p, n->tok, "wrong number of arguments to %s", name);
        return true;
    }
    Type *types[6];
    int index = 0;
    for (Node *arg = a; arg; arg = arg->next, index++) {
        Type *t = types[index] = value(f, arg);
        if (query || index < (compare ? 4 : arity - 1)) continue;
        int64_t order;
        if (t->kind != INT_T && t->kind != BOOL_T)
            error_at(f->p, arg->tok, "expected integer memory order");
        else if (eval_integer(arg, &order)) {
            bool load = is(n, "atomic_load_n") || (compare && index == 5);
            bool store = is(n, "atomic_store_n");
            if (order < 0 || order > 5 || (load && (order == 3 || order == 4)) ||
                (store && (order == 1 || order == 2 || order == 4)))
                error_at(f->p, arg->tok, "invalid memory order");
        }
    }
    if (fence) {
        sem(n)->type = &void_type;
        return true;
    }
    if (types[0]->kind != PTR_T || !types[0]->base->size || types[0]->base->kind == ARRAY_T ||
        types[0]->base->kind == OPAQUE_T) {
        error_at(f->p, n->tok, "expected pointer to atomic object");
        return true;
    }
    Type *t = sem(n)->op_type = unqualified(types[0]->base);
    if (compare && (types[1]->kind != PTR_T || !compatible(types[1]->base, t)))
        error_at(f->p, n->tok, "expected pointer to non-atomic value");
    if (!strncmp(n->kind, "atomic_fetch_", 13)) {
        bool pointer = t->kind == PTR_T && (t->base->size || t->base->bound) &&
                       (is(n, "atomic_fetch_add") || is(n, "atomic_fetch_sub"));
        // C fetch operations count elements. GCC's builtins count bytes.
        sem(n)->value = pointer && !strncmp(name, "__lrcc_", 7);
        if ((!pointer && t->kind != INT_T) || (types[1]->kind != INT_T && types[1]->kind != BOOL_T))
            error_at(f->p, n->tok, "invalid atomic fetch operands");
    } else if (arity >= 3) {
        Type *desired = types[compare ? 2 : 1];
        if (desired->kind == VOID_T) error_at(f->p, n->tok, "invalid atomic value");
        check_record(f->p, n, t, desired);
    }
    sem(n)->type = compare || query ? &bool_type : is(n, "atomic_store_n") ? &void_type : t;
    return true;
}

static const char *private_symbol(Function *f) {
    Unit *unit = f->p->sema;
    char name[40];
    int len = snprintf(name, sizeof name, "L.lrcc.static.%d", ++unit->literal_count);
    return intern(f->p, name, len);
}

static void private_object(Function *f, Object *o, Node *d) {
    Unit *unit = f->p->sema;
    if (!o->type->size) error_at(f->p, d->tok, "object has incomplete type");
    Object *data = alloc_mem(&f->p->unit, sizeof *data);
    *data = *o;
    data->name = o->symbol;
    data->next = unit->private_data;
    unit->private_data = data;
}

static Type *expr(Function *f, Node *n) {
    if (is(n, "generic")) return generic_selection(f, n);
    Parser *p = f->p;
    Node *a = n->child, *b = a ? a->next : NULL;
    Sem *s = annotate(f, n);
    if (is(n, "stmt_expr")) {
        if (!f->depth) error_at(p,n->tok,"statement expression outside function");
        check(f,a,false);
        Node *last = a->child ? a->child->tail : NULL;
        s->type = is(last,"expr") ? type(last->child) : &void_type;
    } else if (is(n, "literal")) {
        bool tls = thread_storage(n), local = has(n, "static"), exact = has(n, "constexpr");
        for (; a && !is(a, "type"); a = a->next) {
            if (is(a, "extern") || is(a, "auto") || (is(a, "register") && (!f->depth || local || tls)))
                error_at(p, a->tok, "invalid storage class for compound literal");
        }
        if (!a) return s->type;
        if (tls && f->depth && !local)
            error_at(p, n->tok, "thread_local requires static or extern");
        if (tls && exact) error_at(p, n->tok, "invalid storage class");
        Object *o = s->obj = alloc_mem(&p->function, sizeof(Object));
        o->readonly = exact || has(a->child, "const");
        o->tls = tls;
        Node *id = NULL;
        o->type = s->type = annotate(f, a)->type =
            declarator(f, a->child->next, base_type(f, a->child), &id);
        o->alignment = alignment(f, a->child, o->type, true);
        if (exact && o->type->nonatomic)
            error_at(p, n->tok, "invalid atomic type for constexpr");
        if (o->type->bound) {
            error_at(p, n->tok, "compound literal cannot have variable length");
            return s->type;
        }
        Init **tail = &s->init;
        initialize(f, o->type, a->next, 0, &tail);
        if (!f->depth || local || exact) static_initializer(f, o, n, exact);
        if (!f->depth || local) {
            o->local = o->defined = true;
            o->symbol = o->name = private_symbol(f);
            private_object(f, o, n);
            n->kind = "id";
        } else reserve(f, o, n);
        s->lvalue = true;
    } else if (is(n, "offsetof")) {
        s->value = member_offset(f, n);
        s->type = &ulong_type;
        n->kind = "number";
        n->child = NULL;
    } else if (is(n, "number")) {
        s->type = number(f, n, s);
    } else if (is(n, "char")) {
        unsigned char *data;
        int count = literal_bytes(p, n, &data, NULL);
        if (count != 1) error_at(p, n->tok, "expected a single character");
        s->value = data[0];
        if (n->tok->text[0] == 'u') s->type = &uchar_type;
        else s->value = (signed char)data[0];
    } else if (is(n, "string")) {
        s->obj = string_object(p, n);
        s->type = s->obj->type;
        s->lvalue = true;
    } else if (is(n, "true") || is(n, "false")) {
        s->type = &bool_type;
        s->value = is(n, "true");
    } else if (is(n, "nullptr")) {
        s->type = pointer(f, &void_type);
    } else if (is(n, "id")) {
        s->obj = lookup(f, n);
        if (!s->obj) error_at(p, n->tok, "undeclared identifier '%s'", n->tok->text);
        else {
            if (f->inline_fn && !s->obj->depth && s->obj->local)
                f->inline_fn->inline_violation = n->tok;
            s->type = s->obj->type;
            s->lvalue = s->type->kind != FUNC_T && !s->obj->enumerator;
            s->value = s->obj->value;
        }
    } else if (is(n, "va_arg")) {
        check_va_list(f, a);
        s->type = expr(f, b);
        if (!((s->type->kind == INT_T && s->type->size >= 4) ||
              (floating(s->type) && s->type->size >= 8) || s->type->kind == PTR_T))
            error_at(p, n->tok, "unsupported va_arg type");
    } else if (p->gnu && is(n,"call") && is(a,"id") &&
               (!strcmp(a->tok->text,"__builtin_nanf") || !strcmp(a->tok->text,"__builtin_inff"))) {
        bool nan = !strcmp(a->tok->text,"__builtin_nanf");
        Node *arg = b->child;
        if (nan ? !is(arg,"string") || arg->next || strcmp(arg->tok->text,"\"\"") : arg != NULL)
            error_at(p,n->tok,"invalid arguments to %s",a->tok->text);
        n->kind = "number";
        n->child = NULL;
        s->type = &float_type;
        s->value = nan ? 0x7fc00000 : 0x7f800000;
    } else if (is(n, "call") && (complex_builtin(f, n) || atomic_builtin(f, n))) {
        return s->type;
    } else if (is(n, "call") && va_builtin(f, n)) {
        s->type = &void_type;
    } else if (is(n, "call")) {
        Type *t = expr(f, a);
        if (t->kind == PTR_T) t = t->base;
        if (t->kind == FUNC_T) {
            if (t->opaque_params || !record_abi(t->base))
                unsupported(p, n);
            s->type = t->base;
        }
        else error_at(p, a->tok, "called object is not a function");
        int count = 0;
        for (Node *arg = b->child; arg; arg = arg->next) {
            Type *arg_type = value(f, arg);
            if (count < t->arity) check_record(p, arg, t->params[count], arg_type);
            if (!record_abi(arg_type)) unsupported(p, arg);
            count++;
        }
        if (t->kind == FUNC_T && !t->unspecified && (count < t->arity || (!t->variadic && count > t->arity)))
            error_at(p, n->tok, "wrong number of arguments");
    } else if (is(n, "type")) {
        Node *id;
        if (has(a, "alignas")) error_at(p, a->tok, "invalid alignment context");
        s->type = declarator(f, b, base_type(f, a), &id);
    } else if (is(n, "cast")) {
        s->type = expr(f, a);
        Type *src = value(f, b);
        if (s->type->kind == RECORD_T ||
            (src->kind == RECORD_T && s->type->kind != VOID_T))
            error_at(p, n->tok, "invalid cast involving a record");
        if ((s->type->kind == PTR_T && floating(src)) ||
            (floating(s->type) && src->kind == PTR_T))
            error_at(p, n->tok, "invalid cast between pointer and floating type");
    } else if (is(n, "sizeof") || is(n, "alignof")) {
        Type *t = expr(f, a);
        s->type = &ulong_type;
        if (sem(a)->field) error_at(p, n->tok, "sizeof applied to a bit-field");
        s->value = is(n, "sizeof") ? t->size : t->align;
        if (is(n,"alignof") && sem(a)->obj && sem(a)->obj->alignment)
            s->value = sem(a)->obj->alignment;
        if (!s->value && !t->bound) error_at(p, n->tok, "incomplete type");
    } else if (is(n, ".") || is(n, "->")) {
        Type *t = is(n, "->") ? value(f, a) : expr(f, a);
        if (is(n, "->") && t->kind == PTR_T) t = t->base;
        else if (is(n, "->")) error_at(p, n->tok, "expected a pointer");
        if (t->kind == OPAQUE_T) { unsupported(p, n); return s->type; }
        if (t->nonatomic) error_at(p, n->tok, "member access on an atomic record");
        Member *m = member(f, t, b->tok->text);
        if (!m) error_at(p, b->tok, "unknown member '%s'", b->tok->text);
        else {
            s->type = m->type;
            s->value = m->offset;
            if (m->width) s->field = m;
            s->lvalue = true;
        }
    } else if (is(n, "addr")) {
        s->type = pointer(f, expr(f, a));
        if (sem(a)->field) error_at(p, n->tok, "cannot take address of a bit-field");
        if (!sem(a)->lvalue && type(a)->kind != FUNC_T) error_at(p, n->tok, "expected an lvalue");
    } else if (is(n, "deref") || is(n, "index")) {
        Type *t = value(f, a);
        if (b) {
            Type *index = value(f, b);
            if (index->kind != INT_T && index->kind != BOOL_T)
                error_at(p, b->tok, "subscript must have integer type");
        }
        if (t->kind != PTR_T) error_at(p, n->tok, "expected a pointer");
        else if (!t->base->size && !t->base->bound && (b || t->base->kind != FUNC_T))
            error_at(p, n->tok, "dereference of incomplete type");
        else s->type = t->base;
        s->lvalue = s->type->kind != FUNC_T;
    } else if (one_of(n->kind, "pre++ pre-- post++ post--")) {
        s->type = value(f, a);
        if (s->type->kind == RECORD_T) error_at(p, n->tok, "invalid record operand");
        if (s->type->kind == COMPLEX_T)
            error_at(p, n->tok, "increment or decrement requires a real or pointer operand");
        modifiable(p, a);
    } else if (one_of(n->kind, "pos neg ~ !")) {
        Type *t = value(f, a);
        if (t->kind == RECORD_T) error_at(p, n->tok, "invalid record operand");
        if (floating(t) && is(n, "~")) error_at(p, n->tok, "invalid operand for ~");
        if (!is(n, "!")) s->type = promote(t, a);
    } else if (is(n, "?:")) {
        scalar_condition(f, a);
        Type *x = value(f, b);
        Type *y = value(f, b->next);
        check_record(p, n, x, y);
        s->type = x->kind == RECORD_T ? x : common(p, n, promote(x, b), promote(y, b->next));
    } else if (one_of(n->kind, "= += -= *= /= %= <<= >>= &= ^= |= , + - * / % & | ^ << >> == != < <= > >= && ||")) {
        Type *x = value(f, a);
        Type *y = value(f, b);
        if (x->kind == RECORD_T || y->kind == RECORD_T) {
            if (is(n, "=")) check_record(p, n, x, y);
            else if (!is(n, ",")) error_at(p, n->tok, "invalid record operands");
        }
        if (x->kind == PTR_T || y->kind == PTR_T) {
            if (is(n, "=") && x->kind != y->kind && x->kind != BOOL_T) {
                int64_t v;
                if (x->kind != PTR_T || !eval_integer(b, &v) || v)
                    error_at(p, n->tok, "implicit pointer conversion requires an explicit cast");
            } else if (one_of(n->kind, "+ - += -=")) {
                if (floating(x) || floating(y) ||
                    (y->kind == PTR_T && !((is(n, "-") && x->kind == PTR_T) ||
                                           (is(n, "+") && x->kind != PTR_T))) ||
                    (x->kind == PTR_T && !x->base->size && !x->base->bound) ||
                    (y->kind == PTR_T && !y->base->size && !y->base->bound))
                    error_at(p, n->tok, "invalid operands for pointer arithmetic");
            } else if (!one_of(n->kind, "= , == != < <= > >= && ||"))
                error_at(p, n->tok, "invalid operands for pointer operation");
        }
        if ((x->kind == COMPLEX_T || y->kind == COMPLEX_T) && one_of(n->kind, "< <= > >="))
            error_at(p, n->tok, "invalid operands for complex comparison");
        if ((floating(x) || floating(y)) &&
            one_of(n->kind, "% %= & &= | |= ^ ^= << <<= >> >>="))
            error_at(p, n->tok, "invalid operands for floating-point operation");
        s->op_type = one_of(n->kind, "<< >> <<= >>=") ? promote(x, a) :
                     common(p, n, promote(x, a), promote(y, b));
        if (one_of(n->kind, "= += -= *= /= %= <<= >>= &= ^= |=")) {
            modifiable(p, a);
            s->type = x;
        } else if (is(n, ",")) s->type = y;
        else if (is(n, "-") && x->kind == PTR_T && y->kind == PTR_T) s->type = &long_type;
        else if (!one_of(n->kind, "== != < <= > >= && ||")) s->type = s->op_type;
    } else unsupported(p, n);
    return s->type;
}

static void initialize(Function *f, Type *t, Node *n, int off, Init ***tail) {
    if (is(n, "list")) {
        if (is(n->child, "number") && n->child->tok->embed) {
            Token *source = n->child->tok;
            Embed *e = source->embed;
            if (t->kind == ARRAY_T && t->base->kind == INT_T && t->base->size == 1 &&
                !t->base->bits && !t->base->nonatomic) {
                if (e->length > (size_t)(t->size ? t->size : INT_MAX)) {
                    error_at(f->p, source, "excess initializer for array");
                    return;
                }
                if (!t->size) t->size = (int)e->length;
                Init *init = alloc_mem(&f->p->function, sizeof *init);
                init->type = t;
                init->offset = off;
                init->payload = e;
                **tail = init;
                *tail = &init->next;
                return;
            }
            // Other types still require conversion and validation of each element.
            Token *saved = f->p->cur;
            f->p->cur = source;
            Node **at = &n->child;
            while (f->p->cur == source) {
                Token *number = take_embed(f->p);
                Node *item = alloc_mem(&f->p->function, sizeof *item);
                item->tok = number;
                item->kind = "number";
                *at = item;
                at = &item->next;
                if (f->p->cur == source) take_embed(f->p);
            }
            f->p->cur = saved;
        }
        Member *m = t->members;
        int64_t index = 0;
        bool incomplete = !t->size;
        for (Node *it = n->child; it; it = it->next, index++) {
            Node *v = it;
            if (is(it, "designated")) {
                Node *designator = it->child;
                if (is(designator, "subscript") && t->kind == ARRAY_T)
                    index = required_constant(f, designator->child);
                else if (is(designator, "member") && t->kind == RECORD_T)
                    m = member(f, t, designator->child->tok->text);
                else { unsupported(f->p, it); return; }
                v = designator->next;
            }
            Member *field = NULL;
            Type *sub = t;
            int offset = 0;
            if (t->kind == ARRAY_T) {
                sub = t->base;
                if (index < 0 || index >= (incomplete ? INT_MAX : t->size) / sub->size) {
                    error_at(f->p, v->tok, "excess initializer for array");
                    return;
                }
                offset = (int)index * sub->size;
                if (incomplete && t->size < offset + sub->size) t->size = offset + sub->size;
            } else if (t->kind == RECORD_T) {
                if (!m) { error_at(f->p, v->tok, "excess initializer or unknown member"); return; }
                if (m->width) field = m;
                sub = m->type;
                offset = m->offset;
                m = t->is_union ? NULL : m->next;
            } else if (index) {
                error_at(f->p, v->tok, "excess initializer for scalar");
                return;
            }
            Init **first = *tail;
            initialize(f, sub, v, off + offset, tail);
            if (field && *first) (*first)->field = field;
        }
        return;
    }
    if (t->kind == ARRAY_T && t->base->size == 1 && is(n, "string")) {
        unsigned char *data;
        int len = literal_bytes(f->p, n, &data, NULL);
        if (!t->size) t->size = len + 1;
        if (t->size < len) error_at(f->p, n->tok, "initializer string is too long");
        for (int i = 0; i < t->size && i < len; i++) {
            Init *init = alloc_mem(&f->p->function, sizeof(Init));
            init->type = t->base;
            init->offset = off + i;
            init->value = data[i];
            **tail = init;
            *tail = &init->next;
        }
        return;
    }
    if (t->kind == ARRAY_T || t->kind == OPAQUE_T) { unsupported(f->p, n); return; }
    Type *rhs = value(f, n);
    check_record(f->p, n, t, rhs);
    if (rhs->kind == VOID_T) error_at(f->p, n->tok, "invalid void initializer");
    Init *init = alloc_mem(&f->p->function, sizeof(Init));
    init->type = t;
    init->offset = off;
    init->expr = n;
    **tail = init;
    *tail = &init->next;
}

static void reserve(Function *f, Object *o, Node *d) {
    int size = o->type->size;
    if (!size) error_at(f->p, d->tok, "object has incomplete type");
    if (size / 8 + f->slots >= INT_MAX / 8 - 2)
        error_at(f->p, d->tok, "stack frame too large");
    else {
        f->slots += size / 8 + !!(size % 8);
        if (o->alignment == 16 || o->type->align == 16) f->slots += f->slots % 2;
    }
    o->slot = f->slots;
}

static const char *static_address(Node *n, bool address_of, uint64_t *addend) {
    if (!sem(n)) return NULL;
    Node *a = n->child, *b = a ? a->next : NULL;
    if (is(n, "addr")) return static_address(a, true, addend);
    if (is(n, "cast") && type(n)->kind == PTR_T) return static_address(b, false, addend);
    if (is(n, "+") || is(n, "-")) {
        if (is(n, "+") && type(b)->base) { a = b; b = n->child; }
        int64_t index;
        if (!type(a)->base || !eval_integer(b, &index)) return NULL;
        uint64_t bytes = (uint64_t)index * type(a)->base->size;
        *addend += is(n, "-") ? -bytes : bytes;
        return static_address(a, false, addend);
    }
    // A pointer variable's address is constant, but its stored value is not.
    if (!address_of && type(n)->kind != ARRAY_T && type(n)->kind != FUNC_T) return NULL;
    if (is(n, "id") || is(n, "string")) {
        Object *o = sem(n)->obj;
        if (!o || o->enumerator || o->tls) return NULL;
        return o->depth ? o->symbol : symbol(o);
    }
    if (is(n, ".") || is(n, "->")) {
        *addend += sem(n)->value;
        return static_address(a, is(n, "."), addend);
    }
    if (is(n, "index")) {
        int64_t index;
        if (!eval_integer(b, &index)) return NULL;
        *addend += (uint64_t)index * type(n)->size;
        return static_address(a, false, addend);
    }
    if (is(n, "deref")) return static_address(a, false, addend);
    return NULL;
}

static void static_initializer(Function *f, Object *o, Node *d, bool exact) {
    bool aggregate = indirect(o->type) || o->type->kind == ARRAY_T;
    if (aggregate && o->type->size) o->bytes = alloc_mem(&f->p->unit, o->type->size);
    Reloc **slot = &o->relocs;
    int end = 0;
    for (Init *i = sem(d)->init; i; i = i->next) {
        if (i->type->kind == RECORD_T) {
            unsupported(f->p, i->expr);
            continue;
        }
        // A later designator can replace a previous pointer initializer.
        if (i->offset < end) slot = &o->relocs;
        int bytes = i->field ? (i->field->shift + i->field->width + 7) / 8 : i->type->size;
        end = i->offset + bytes;
        while (*slot && (*slot)->offset + 8 <= i->offset) slot = &(*slot)->next;
        while (*slot && (*slot)->offset < end) *slot = (*slot)->next;
        if (i->payload) {
            memcpy(o->bytes + i->offset, i->payload->data, i->payload->length);
            continue;
        }
        if (i->expr && i->type->kind == PTR_T && !exact) {
            uint64_t addend = 0;
            const char *name = static_address(i->expr, false, &addend);
            if (name) {
                Reloc *r = alloc_mem(&f->p->unit, sizeof *r);
                *r = (Reloc){i->offset, name, (int64_t)addend, *slot};
                *slot = r;
                slot = &r->next;
                continue;
            }
        }
        if (i->type->bits > 64) {
            uint64_t words[BITINT_WORDS] = {0};
            if (i->expr && !eval_wide(i->expr, i->type, words))
                error_at(f->p, d->tok, "initializer is not a constant expression");
            memcpy(o->bytes + i->offset, words, i->type->size);
            continue;
        }
        int64_t v = i->value;
        if (i->expr && floating(i->type)) {
            float_initializer(f->p, i, exact,
                              aggregate ? o->bytes + i->offset : (unsigned char *)&o->value);
            continue;
        } else {
            if (i->expr) {
                Type *src = type(i->expr);
                bool ok = floating(src) || src->bits > 64
                    ? narrow_constant(i->expr, i->type, &v) : eval_integer(i->expr, &v);
                if (!ok) error_at(f->p, d->tok, "initializer is not a constant expression");
            }
            v = convert_integer(i->type, v);
        }
        if (i->field) {
            Member *m = i->field;
            uint64_t mask = (UINT64_MAX >> (64 - m->width)) << m->shift;
            uint64_t value = ((uint64_t)v << m->shift) & mask;
            for (int j = 0; j < bytes; j++) {
                unsigned char *byte = &o->bytes[i->offset + j];
                *byte = (*byte & ~(mask >> (j * 8))) | (value >> (j * 8));
            }
        } else if (aggregate) {
            for (int j = 0; j < i->type->size; j++)
                o->bytes[i->offset + j] = (uint64_t)v >> (8 * j);
        } else o->value = v;
    }
    o->constant = exact;
}

static void declaration(Function *f, Node *n) {
    Node *specs = n->child;
    Type *t = base_type(f, specs);
    if (!specs->next) {
        Node *s = specs->child;
        while (s && !is(s, "struct") && !is(s, "union") && !is(s, "enum")) s = s->next;
        if (!s || (!is(s, "enum") && is(s->child, "empty")))
            error_at(f->p, specs->tok, "declaration declares nothing");
    }
    for (Node *init = specs->next; init; init = init->next) {
        Node *d = init->child;
        if (!is(init, "init") || !d) { unsupported(f->p, init); continue; }
        Object *o = bind(f, d, t, specs, d->next != NULL);
        if (!o) continue;
        bool infer = has(specs, "auto") && inferred(specs);
        if (!infer && has(specs, "alignas"))
            o->alignment = alignment(f, specs, o->type, o->type->kind != FUNC_T);
        for (Node *a = d->attrs; a; a = a->next) {
            if (!is(a,"asm_name")) continue;
            unsigned char *bytes;
            int len = literal_bytes(f->p,a->child,&bytes,NULL);
            const char *name = (const char *)bytes;
            if (!len || (int)strspn(name,"_.$abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789") != len)
                error_at(f->p,a->tok,"invalid assembler name");
            else if (o->symbol && strcmp(o->symbol + f->p->darwin,name))
                error_at(f->p,a->tok,"conflicting assembler name");
            else if (f->depth && !has(specs,"extern") && o->type->kind != FUNC_T)
                error_at(f->p,a->tok,"assembler name requires linkage");
            else if (f->p->darwin) {
                char *raw = alloc_mem(&f->p->unit,len+2);
                raw[0] = '*';
                memcpy(raw+1,name,len);
                o->symbol = raw;
            } else o->symbol = intern(f->p,name,len);
        }
        Node *mode = f->p->gnu ? gnu_attribute(d,"mode") : NULL;
        if (mode) {
            Token *arg = mode->next ? mode->next->tok->next : NULL;
            if (o->type->kind == INT_T && arg && arg->next && !strcmp(arg->next->text,")") &&
                (!strcmp(arg->text,"__word__") || !strcmp(arg->text,"word")))
                o->type = o->type->unsig ? &ulong_type : &long_type;
            else error_at(f->p,mode->tok,"unsupported mode attribute");
        }
        int align = gnu_alignment(f->p,d);
        if (align > o->alignment) o->alignment = align;
        align = gnu_alignment(f->p,n);
        if (align > o->alignment) o->alignment = align;
        if (o->type->kind == FUNC_T) continue;
        if (f->depth && has(specs, "extern")) {
            if (d->next) error_at(f->p, d->tok, "block-scope extern cannot have an initializer");
            continue;
        }
        if (variably_modified(o->type)) {
            VMScope *scope = alloc_mem(&f->p->function, sizeof(VMScope));
            scope->parent = f->scope;
            f->scope = sem(d)->scope = scope;
        }
        if (o->alias) continue;
        if (o->type->kind == ARRAY_T && o->type->base->bound && !o->type->bound) {
            error_at(f->p, d->tok, "object has incomplete type");
            continue;
        }
        if (o->type->bound) {
            if (o->local || has(specs, "constexpr"))
                error_at(f->p, d->tok, "variable length array requires automatic storage");
            if (d->next && (!is(d->next, "list") || d->next->child))
                error_at(f->p, d->tok, "variable length array requires empty initializer");
            continue;
        }
        if (o->type->nonatomic && has(specs, "constexpr"))
            error_at(f->p, d->tok, "invalid atomic type for constexpr");
        if (f->depth && o->local) o->symbol = private_symbol(f);
        if (!f->depth && !has(specs, "extern")) o->tentative = true;
        if (o->type->kind == OPAQUE_T && (f->depth || o->tentative || d->next)) {
            unsupported(f->p, d);
            continue;
        }
        if (d->next) {
            Init **tail = &sem(d)->init;
            initialize(f, o->type, d->next, 0, &tail);
            if (infer && sem(d)->init && sem(d)->init->expr) {
                Type *rhs = unqualified(type(sem(d)->init->expr));
                o->type = sem(d)->init->type = rhs->kind == ARRAY_T ? pointer(f, rhs->base) : rhs;
                o->alignment = alignment(f, specs, o->type, true);
            }
            if (!f->depth || o->local || has(specs, "constexpr")) {
                static_initializer(f, o, d, has(specs, "constexpr"));
            }
        } else if (has(specs, "constexpr"))
            error_at(f->p, d->tok, "constexpr object requires an initializer");
        if (o->symbol && f->depth) private_object(f, o, d);
        else if (f->depth) reserve(f, o, d);
        else if (o->type->kind == VOID_T || (d->next && !o->type->size))
            error_at(f->p, d->tok, "object has incomplete type");
    }
    check_declaration_attributes(f->p, n, t);
}

static Label *label(Function *f, Label **list, Token *tok) {
    Label *l = alloc_mem(&f->p->function, sizeof(Label));
    l->tok = tok;
    l->id = ++f->labels;
    l->next = *list;
    *list = l;
    return l;
}

static void check_jump(Parser *p, Token *tok, VMScope *from, VMScope *to) {
    while (from && from != to) from = from->parent;
    if (from != to) error_at(p, tok, "jump into scope of variably modified type");
}

static void assembly(Function *f, Node *n) {
    for (Node *group = n->child->next; group; group = group->next) {
        if (is(group,"clobbers")) continue;
        bool output = is(group,"outputs");
        for (Node *op = group->child; op; op = op->next) {
            const char *c = op->tok->text + 1;
            if (output) {
                if (*c == '=' || *c == '+') ++c;
                else error_at(f->p,op->tok,"missing output constraint");
                if (*c == '&') ++c;
            }
            Type *t = expr(f,op->child);
            Sem *s = annotate(f,op);
            if (!*c || !strchr(output ? "rqmadcbSD" : "rqmadcbSDi0123456789", *c) ||
                strcmp(c+1,"\""))
                error_at(f->p,op->tok,"unsupported asm constraint");
            if ((t->kind != INT_T && t->kind != BOOL_T && t->kind != PTR_T) || t->size > 8)
                error_at(f->p,op->tok,"expected integer or pointer asm operand");
            s->lvalue = output || *c == 'm';
            if (s->lvalue && (!sem(op->child)->lvalue || sem(op->child)->field))
                error_at(f->p,op->tok,"expected addressable asm operand");
            if (*c == 'i') s->value = required_constant(f,op->child);
        }
    }
}

static void check(Function *f, Node *n, bool loop) {
    Parser *p = f->p;
    Node *a = n->child, *b = a ? a->next : NULL;
    if (p->standard < 23 && (is(n, "label") || is(n, "case") || is(n, "default")) &&
        (!n->next || is(n->next, "decl") || is(n->next, "static_assert")))
        error_at(p, n->tok, "label must precede a statement");
    if (is(n, "empty")) return;
    if (is(n, "asm")) { assembly(f,n); return; }
    if (is(n, "enum_forward")) { enumeration(f, n); n->kind = "empty"; return; }
    if (is(n, "static_assert")) { assertion(f, n); return; }
    if (is(n, "block") || is(n, "for")) {
        Object *saved = f->objects;
        VMScope *scope = f->scope;
        f->depth++;
        if (is(n, "block")) {
            for (; a; a = a->next) check(f, a, loop);
        } else {
            if (is(a, "decl") || is(a, "expr")) check(f, a, loop);
            else if (!is(a, "empty")) value(f, a);
            if (!is(b, "empty")) scalar_condition(f, b);
            if (!is(b->next, "empty")) value(f, b->next);
            check(f, b->next->next, true);
        }
        f->objects = saved;
        f->scope = scope;
        f->depth--;
    } else if (is(n, "return")) {
        if (f->result == &void_type && a)
            error_at(p, n->tok, "void function must not return a value");
        if (f->result != &void_type && !a)
            error_at(p, n->tok, "non-void function must return a value");
        if (a) check_record(p, a, f->result, value(f, a));
    } else if (is(n, "decl")) declaration(f, n);
    else if (is(n, "expr")) { if (a) value(f, a); }
    else if (is(n, "if") || is(n, "while")) {
        scalar_condition(f, a);
        check(f, b, loop || is(n, "while"));
        if (b->next) check(f, b->next, loop);
    } else if (is(n, "do")) {
        check(f, a, true);
        scalar_condition(f, b);
    } else if (is(n, "labeled")) {
        check(f, a, loop);
        check(f, b, loop);
    } else if (is(n, "goto") || is(n, "label")) {
        Label *l = f->named_labels;
        while (l && strcmp(l->tok->text, a->tok->text)) l = l->next;
        if (!l) l = label(f, &f->named_labels, a->tok);
        if (is(n, "label")) {
            if (l->defined) error_at(p, a->tok, "duplicate label");
            l->defined = true;
            l->scope = f->scope;
        } else {
            Jump *j = alloc_mem(&p->function, sizeof(Jump));
            *j = (Jump){n->tok, f->scope, l->jumps};
            l->jumps = j;
        }
        annotate(f, n)->value = l->id;
        sem(n)->cases = l;
    } else if (is(n, "switch")) {
        Sem *outer = f->current_switch;
        Sem *s = f->current_switch = annotate(f, n);
        s->scope = f->scope;
        s->type = promote(value(f, a), a);
        if (s->type->kind != INT_T) error_at(p, n->tok, "switch requires an integer");
        check(f, b, loop);
        f->current_switch = outer;
    } else if (is(n, "case") || is(n, "default")) {
        Sem *sw = f->current_switch;
        if (!sw) { error_at(p, n->tok, "%s outside switch", n->kind); return; }
        check_jump(p, n->tok, sw->scope, f->scope);
        Label *l = label(f, &sw->cases, n->tok);
        l->is_default = is(n, "default");
        if (a && sw->type->bits > 64) {
            l->limbs = alloc_mem(&p->function, sw->type->size);
            Type *t = expr(f, a);
            if ((t->kind != INT_T && t->kind != BOOL_T) || !eval_wide(a, sw->type, l->limbs))
                error_at(p, a->tok, "expected an integer constant expression");
        } else if (a) l->value = convert_integer(sw->type, required_constant(f, a));
        for (Label *k = l->next; k; k = k->next)
            if (k->is_default == l->is_default && (l->limbs ?
                !memcmp(k->limbs, l->limbs, sw->type->size) : k->value == l->value))
                error_at(p, n->tok, "duplicate %s", n->kind);
        annotate(f, n)->value = l->id;
    } else if (is(n, "break") || is(n, "continue")) {
        if (!loop && !(f->current_switch && is(n, "break")))
            error_at(p, n->tok, "%s outside loop", n->kind);
    } else unsupported(p, n);
}

void compile_external(Parser *p, Node *n) {
    if (p->syntax_only && !p->verify) return;
    check_attributes(p, n);
    if (is(n,"asm")) {
        if (n->child->next) error_at(p,n->tok,"extended asm outside function");
        unsigned char *bytes;
        literal_bytes(p,n->child,&bytes,NULL);
        if (!p->errors && !p->syntax_only) fprintf(p->out,"%s\n",(char *)bytes);
        return;
    }
    if (is(n, "empty")) return;
    if (!p->sema) p->sema = alloc_mem(&p->unit, sizeof(Unit));
    Unit *unit = p->sema;
    Function f = {.p = p, .objects = unit->globals};
    if (is(n, "enum_forward")) { enumeration(&f, n); publish_globals(unit, f.objects); return; }
    if (is(n, "static_assert")) { assertion(&f, n); return; }
    if (is(n, "decl")) {
        declaration(&f, n);
        publish_globals(unit, f.objects);
        return;
    }
    if (!is(n, "function")) {
        unsupported(p, n);
        return;
    }
    Node *specs = n->child, *decl = specs->next;
    if (has(specs, "alignas")) error_at(p, specs->tok, "invalid alignment context");
    Object *fn = bind(&f, decl, base_type(&f, specs), specs, true);
    if (!fn || fn->type->kind != FUNC_T) {
        error_at(p, decl->tok, "expected a function declarator");
        return;
    }
    publish_globals(unit, f.objects);
    f.result = fn->type->base;
    f.variadic = fn->type->variadic;
    f.params = fn->type->params;
    f.name = symbol(fn);
    f.local = fn->local;
    if (!fn->local && has(specs, "inline")) f.inline_fn = fn;
    Node *func = decl;
    while (func->child && !is(func->child, "id")) func = func->child;
    if (!is(func, "func") || !record_abi(f.result) ||
        fn->type->opaque_params) {
        unsupported(p, decl);
        return;
    }
    Node *params = func->child->next;
    if (is(params, "names")) return;
    f.depth = 1;
    for (Node *param = params->child; param; param = param->next) {
        Node *spec = param->child;
        if (p->standard < 23 && spec && fn->type->arity && (!spec->next || is(spec->next, "empty")))
            error_at(p, param->tok, "parameter name required in definition");
        if (!spec || !spec->next) continue;
        Node *name = spec->next;
        while (name && !is(name, "id")) name = name->child;
        if (!name) {
            Type *pt = declarator(&f, spec->next, base_type(&f, spec), &name);
            annotate(&f, spec->next)->type = pt;
            continue;
        }
        Object *o = bind(&f, spec->next, base_type(&f, spec), spec, true);
        if (!o) continue;
        sem(spec->next)->type = o->type;
        if (o->type->kind == ARRAY_T) o->type = pointer(&f, o->type->base);
        if (o->type->kind == FUNC_T) o->type = pointer(&f, o->type);
        if (!record_abi(o->type)) unsupported(p, param);
        reserve(&f, o, spec);
    }
    for (Node *s = decl->next->child; s; s = s->next) check(&f, s, false);
    for (Label *l = f.named_labels; l; l = l->next) {
        if (!l->defined) error_at(p, l->tok, "undefined label '%s'", l->tok->text);
        for (Jump *j = l->jumps; j; j = j->next) check_jump(p, j->tok, j->scope, l->scope);
    }
    f.scope = NULL;
    if (!p->errors && !p->syntax_only) lower(&f, params, decl->next);
}

void compile_unit_end(Parser *p) {
    Unit *unit = p->sema;
    if (!unit) return;
    // A later extern declaration can turn an inline definition into an external definition.
    for (Object *o = unit->globals; o; o = o->next)
        if (o->inline_violation && !o->external_definition)
            error_at(p, o->inline_violation, "static storage in external inline definition");
    if (p->syntax_only || p->dump_ir || p->errors) return;
    for (Object *o = unit->globals; o; o = o->next) {
        if (o->alias || o->enumerator || o->type->kind == FUNC_T ||
            !(o->defined || o->tentative)) continue;
        if (o->type->kind == ARRAY_T && !o->type->size) o->type->size = o->type->base->size;
        if (!o->type->size) error_at(p, NULL, "object '%s' has incomplete type", o->name);
        else emit_object(p, o);
    }
    for (Object *o = unit->private_data; o; o = o->next) emit_object(p, o);
}
