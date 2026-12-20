#include "ir.h"
#include <assert.h>
#include <inttypes.h>

static Inst *emit(Function *f, const char *op, Type *t, int a, int b) {
    Inst *i = alloc_mem(&f->p->function, sizeof(Inst));
    i->op = op;
    i->type = t;
    i->a = a;
    i->b = b;
    if (t) i->dest = ++f->slots;
    if (f->last) f->last->next = i;
    else f->first = i;
    f->last = i;
    return i;
}

static int constant(Function *f, Type *t, int64_t k) {
    Inst *i = emit(f, "const", t, 0, 0);
    i->imm = k;
    return i->dest;
}

static void branch(Function *f, const char *op, int arg, int label) {
    emit(f, op, NULL, arg, 0)->imm = label;
}

static int local(Function *f, int slot) {
    Inst *i = emit(f, "alloca", &long_type, 0, 0);
    i->imm = slot;
    return i->dest;
}

static int variable(Function *f, int slot, Type *t) {
    int address = local(f, slot);
    f->last->from = t;
    return address;
}

static int temporary(Function *f, Type *t) {
    f->slots += indirect(t) ? (t->size + 7) / 8 : 1;
    if (t->align == 16) f->slots += f->slots % 2;
    return f->slots;
}

static int store(Function *f, Type *t, int addr, int value, Member *field) {
    Inst *i = emit(f, field ? "bitstore" : "store", t, addr, value);
    i->field = field;
    return i->dest;
}

static int load(Function *f, Type *t, int addr, Member *field) {
    Inst *i = emit(f, field ? "bitload" : "load", t, addr, 0);
    i->field = field;
    return i->dest;
}

static int expr(Function *, Node *);
static void stmt(Function *, Node *);
static void restore_stack(Function *, VMScope *);

static int wide(Function *f, int op, Type *t, Type *from, int a, int b) {
    Inst *i = emit(f, "wide", t, a, b);
    i->from = from;
    i->imm = op;
    if (op < W_EQ && op != W_BOOL) i->result_slot = temporary(f, t);
    return i->dest;
}

static int wide_literal(Function *f, Type *t, uint64_t *words) {
    int slot = temporary(f, t);
    for (int k = 0; k < t->size / 8; k++) {
        int v = constant(f, &long_type, (int64_t)words[k]);
        store(f, &long_type, local(f, slot - k), v, NULL);
    }
    return local(f, slot);
}

static int component(Function *f, Type *real, int addr, bool imag) {
    if (imag) addr = emit(f, "+", &long_type, addr, constant(f, &long_type, real->size))->dest;
    return indirect(real) ? addr : load(f, real, addr, NULL);
}

static int make_complex(Function *f, Type *t, int re, int im) {
    int addr = local(f, temporary(f, t));
    int offset = constant(f, &long_type, t->base->size);
    store(f, t->base, addr, re, NULL);
    store(f, t->base, emit(f, "+", &long_type, addr, offset)->dest, im, NULL);
    return addr;
}

static int convert(Function *f, int v, Type *from, Type *to) {
    if (to == from || to->kind == VOID_T || to->kind == RECORD_T) return v;
    if (to->kind == COMPLEX_T || from->kind == COMPLEX_T) {
        Type *real = real_type(from), *dest = real_type(to);
        int re = from->kind == COMPLEX_T ? component(f, real, v, false) : v;
        re = convert(f, re, real, dest);
        if (to->kind != COMPLEX_T && to->kind != BOOL_T) return re;
        int im = from->kind == COMPLEX_T ? convert(f, component(f, real, v, true), real, dest) :
                                         convert(f, constant(f, &int_type, 0), &int_type, dest);
        if (to->kind == BOOL_T) return emit(f, "|", &int_type, re, im)->dest;
        return make_complex(f, to, re, im);
    }
    if (to->bits > 64) {
        if (from->bits == to->bits) return v;
        int op = from->kind != FLOAT_T ? W_CAST : extended(from) ? W_FROM_EXTENDED :
                 from->size == 4 ? W_FROM_FLOAT : W_FROM_DOUBLE;
        return wide(f, op, to, from, v, 0);
    }
    if (from->bits > 64) {
        if (to->kind == BOOL_T) return wide(f, W_BOOL, to, from, v, 0);
        if (to->kind == FLOAT_T)
            return wide(f, extended(to) ? W_TO_EXTENDED : to->size == 4 ? W_TO_FLOAT : W_TO_DOUBLE, to, from, v, 0);
        return emit(f, "load", to, v, 0)->dest;
    }
    Inst *i = emit(f, "cast", to, v, 0);
    if (extended(to)) i->result_slot = temporary(f, to);
    i->from = from;
    return i->dest;
}

static int arithmetic(Function *f, const char *op, Type *t, int x, int y) {
    if (t->kind == COMPLEX_T) {
        Type *r = t->base;
        int a = component(f, r, x, false), b = component(f, r, x, true);
        int c = y ? component(f, r, y, false) : 0, d = y ? component(f, r, y, true) : 0;
        if (*op == '*' || *op == '/') {
            Inst *i = emit(f, "call", t, 0, 0);
            i->result_slot = temporary(f, t);
            i->name = *op == '*' ? (extended(r) ? "__mulxc3" : r->size == 4 ? "__mulsc3" : "__muldc3")
                                 : (extended(r) ? "__divxc3" : r->size == 4 ? "__divsc3" : "__divdc3");
            i->imm = 4;
            i->arg_types = alloc_mem(&f->p->function, 4 * sizeof(Type *));
            i->args = alloc_mem(&f->p->function, 4 * sizeof(int));
            for (int k = 0; k < 4; k++) i->arg_types[k] = r;
            i->args[0] = a; i->args[1] = b; i->args[2] = c; i->args[3] = d;
            return i->dest;
        }
        int re = arithmetic(f, op, r, a, c);
        int im = arithmetic(f, op, r, b, d);
        if (*op == '=' || *op == '!') return emit(f, *op == '=' ? "&" : "|", &int_type, re, im)->dest;
        return make_complex(f, t, re, im);
    }
    if (t->bits > 64) return wide(f, wide_op(op), t, t, x, y);
    Inst *i = emit(f, op, t, x, y);
    if (extended(t) && !strpbrk(op, "=<>!")) i->result_slot = temporary(f, t);
    return i->dest;
}

static int converted(Function *f, Node *n, Type *to) {
    return convert(f, expr(f, n), type(n), to);
}

static int condition(Function *f, Node *n) {
    return floating(type(n)) || type(n)->bits > 64 ? converted(f, n, &bool_type) : expr(f, n);
}

static int byte_size(Function *f, Type *t) {
    return t->bound ? t->extent : constant(f, &long_type, t->size);
}

static int scale(Function *f, int v, Type *element) {
    return element->size == 1 ? v : emit(f, "*", &long_type, v, byte_size(f, element))->dest;
}

static void evaluate_bounds(Function *f, Type *t) {
    if (t->kind != ARRAY_T && t->kind != PTR_T) return;
    evaluate_bounds(f, t->base);
    if (t->bound && !t->extent)
        t->extent = scale(f, converted(f, t->bound, &long_type), t->base);
}

// The generic libatomic ABI passes the size first and all values by address.
static int atomic_op(Function *f, const char *op, Type *t, int addr, int value, int expected) {
    bool write = !strcmp(op, "atomic_store");
    int result = !write && !expected && indirect(t) ? temporary(f, t) : 0;
    if (t->size > 8 || (t->size & (t->size - 1))) {
        int *args = alloc_mem(&f->p->function, 6 * sizeof *args);
        Type **types = alloc_mem(&f->p->function, 6 * sizeof *types);
        int count = 0;
        args[count++] = constant(f, &long_type, t->size);
        args[count++] = addr;
        if (expected) args[count++] = expected;
        if (value) args[count++] = value;
        int output = result ? local(f, result) : 0;
        if (result) args[count++] = output;
        args[count++] = constant(f, &int_type, 5);
        if (expected) args[count++] = constant(f, &int_type, 5);
        for (int k = 0; k < count; k++) types[k] = &long_type;
        Inst *i = emit(f, "call", expected ? &bool_type : &int_type, 0, 0);
        i->name = expected ? "__atomic_compare_exchange" : write ? "__atomic_store" :
                  value ? "__atomic_exchange" : "__atomic_load";
        i->imm = count;
        i->args = args;
        i->arg_types = types;
        return expected ? i->dest : write ? value : output;
    }
    Inst *i = emit(f, op, expected ? &bool_type : t, addr, value);
    i->from = t;
    i->result_slot = result;
    if (expected) {
        i->args = alloc_mem(&f->p->function, sizeof(int));
        i->args[0] = expected;
        i->imm = 1;
    }
    return write ? value : i->dest;
}

static int atomic_update(Function *f, const char *op, Type *t, Type *calc,
                         int addr, int rhs, bool post) {
    if (!floating(calc) && calc->bits <= 64 && t->kind != BOOL_T && !t->bits &&
        (!strcmp(op, "+") || !strcmp(op, "-"))) {
        int delta = *op == '+' ? rhs : emit(f, "neg", t, rhs, 0)->dest;
        int prev = atomic_op(f, "atomic_add", t, addr, delta, 0);
        return post ? prev : emit(f, "+", t, prev, delta)->dest;
    }
    // Evaluate both operands once. On failure cmpxchg refreshes expected for the retry.
    int expected = local(f, temporary(f, t));
    store(f, t, expected, atomic_op(f, "atomic_load", t, addr, 0, 0), NULL);
    int retry = ++f->labels;
    branch(f, "label", 0, retry);
    int prev = indirect(t) ? expected : emit(f, "load", t, expected, 0)->dest;
    int left = convert(f, prev, t, calc);
    int next = arithmetic(f, op, calc, left, rhs);
    int desired = convert(f, next, calc, t);
    int ok = atomic_op(f, "atomic_compare_exchange", t, addr, desired, expected);
    branch(f, "jz", ok, retry);
    return post ? prev : desired;
}

static int atomic_builtin(Function *f, Node *n) {
    Node *a = n->child;
    Type *t = sem(n)->op_type;
    int addr = expr(f, a);
    if (is(n, "atomic_thread_fence") || is(n, "atomic_signal_fence")) {
        if (is(n, "atomic_thread_fence")) emit(f, "fence", NULL, 0, 0);
        return 0;
    }
    if (is(n, "atomic_is_lock_free"))
        return constant(f, &bool_type, t->size <= 8 && !(t->size & (t->size - 1)));
    Node *arg = a->next;
    int expected = 0, value = 0;
    if (is(n, "atomic_compare_exchange_n")) {
        expected = expr(f, arg);
        arg = arg->next;
    }
    bool fetch = !strncmp(n->kind, "atomic_fetch_", 13);
    if (!is(n, "atomic_load_n")) {
        value = converted(f, arg, t);
        if (sem(n)->value) value = scale(f, value, t->base);
        arg = arg->next;
    }
    // Use seq_cst and strong CAS for every order, preserving argument side effects.
    for (; arg; arg = arg->next) expr(f, arg);
    if (fetch) {
        const char *op = is(n, "atomic_fetch_add") ? "+" : is(n, "atomic_fetch_sub") ? "-" :
                         is(n, "atomic_fetch_and") ? "&" : is(n, "atomic_fetch_or") ? "|" : "^";
        return atomic_update(f, op, t, t, addr, value, true);
    }
    const char *op = expected ? "atomic_compare_exchange" : is(n, "atomic_store_n") ?
                     "atomic_store" : is(n, "atomic_load_n") ? "atomic_load" : "atomic_exchange";
    return atomic_op(f, op, t, addr, value, expected);
}

static int initialize_local(Function *f, Node *d, Node *initializer) {
    Object *o = sem(d)->obj;
    int addr = variable(f, o->slot, o->volatile_access ? NULL : o->type);
    if (is(initializer, "list") || o->type->kind == ARRAY_T)
        emit(f, "zero", NULL, addr, 0)->imm = o->type->size;
    for (Init *i = sem(d)->init; i; i = i->next) {
        int ptr = addr;
        if (i->offset) {
            int offset = constant(f, &long_type, i->offset);
            ptr = emit(f, "+", &long_type, addr, offset)->dest;
        }
        if (i->payload) {
            int len = (int)i->payload->length;
            Inst *copy = emit(f, "copy_bytes", NULL, ptr, 0);
            copy->name = byte_object(f->p, i->payload->data, len, true)->name;
            copy->imm = len;
            continue;
        }
        int v = i->expr ? converted(f, i->expr, i->type) : constant(f, i->type, i->value);
        store(f, i->type, ptr, v, i->field);
    }
    return addr;
}

static int address(Function *f, Node *n) {
    if (is(n, "literal")) return initialize_local(f, n, n->child->next);
    if (is(n, "id") || is(n, "string")) {
        Object *obj = sem(n)->obj;
        if (obj->type->bound) return obj->slot;
        if (obj->slot) return variable(f, obj->slot, obj->volatile_access ? NULL : obj->type);
        Inst *i = emit(f, obj->tls ? "tls" : obj->local ? "symbol" : "global", &long_type, 0, 0);
        i->name = symbol(obj);
        return i->dest;
    }
    if (is(n, ".") || is(n, "->")) {
        int base = expr(f, n->child);
        int offset = constant(f, &long_type, sem(n)->value);
        return emit(f, "+", &long_type, base, offset)->dest;
    }
    int x = expr(f, n->child);
    if (is(n, "deref")) return x;
    assert(is(n, "index"));
    Node *index = n->child->next;
    int subscript = type(index)->bits > 64 ? converted(f, index, &long_type) : expr(f, index);
    int offset = scale(f, subscript, type(n));
    return emit(f, "+", &long_type, x, offset)->dest;
}

static int conditional(Function *f, Node *n) {
    Node *a = n->child, *b = a->next;
    Type *t = type(n);
    int no = ++f->labels, end = ++f->labels;
    int slot = variable(f, temporary(f, t), t);
    bool logical = !is(n, "?:");
    branch(f, is(n, "||") ? "jnz" : "jz", condition(f, a), no);
    int yes = converted(f, b, logical ? &bool_type : t);
    store(f, t, slot, yes, NULL);
    branch(f, "jmp", 0, end);
    branch(f, "label", 0, no);
    int other = logical ? constant(f, &int_type, is(n, "||")) : converted(f, b->next, t);
    store(f, t, slot, other, NULL);
    branch(f, "label", 0, end);
    return indirect(t) ? slot : emit(f, "load", t, slot, 0)->dest;
}

static int expr(Function *f, Node *n) {
    Node *a = n->child, *b = a ? a->next : NULL;
    Type *t = type(n);
    if (is(n, "stmt_expr")) {
        VMScope *outer = f->scope;
        int result = 0;
        for (Node *s = a->child; s; s = s->next) {
            if (!s->next && is(s, "expr")) result = expr(f,s->child);
            else stmt(f,s);
        }
        restore_stack(f,outer);
        f->scope = outer;
        return result;
    }
    if (t->kind == FUNC_T && (is(n, "id") || is(n, "deref"))) return address(f, n);
    if (sem(n)->lvalue) {
        int addr = address(f, n);
        if (t->nonatomic) return atomic_op(f, "atomic_load", t->nonatomic, addr, 0, 0);
        return t->kind == ARRAY_T || indirect(t) ? addr : load(f, t, addr, sem(n)->field);
    }
    if (sem(n)->limbs) return wide_literal(f, t, sem(n)->limbs);
    if (is(n, "sizeof") && type(a)->bound) {
        if (!is(a, "type")) expr(f, a);
        evaluate_bounds(f, type(a));
        return byte_size(f, type(a));
    }
    if (!a || is(n, "sizeof") || is(n, "alignof")) return constant(f, t, sem(n)->value);
    if (is(n, "addr")) return address(f, a);
    if (is(n, "cast")) {
        evaluate_bounds(f, t);
        return converted(f, b, t);
    }
    if (is(n, "complex")) {
        int re = expr(f, a);
        return make_complex(f, t, re, expr(f, b));
    }
    if (is(n, "real") || is(n, "imag")) {
        int x = expr(f, a);
        if (type(a)->kind == COMPLEX_T)
            return convert(f, component(f, type(a)->base, x, is(n, "imag")), type(a)->base, t);
        if (is(n, "imag")) return convert(f, constant(f, &int_type, 0), &int_type, t);
        return convert(f, x, type(a), t);
    }
    if (is(n, "!")) return emit(f, "!", t, condition(f, a), 0)->dest;
    if (!strncmp(n->kind, "atomic_", 7)) return atomic_builtin(f, n);
    if (is(n, "call")) {
        int count = 0;
        for (Node *arg = b->child; arg; arg = arg->next) count++;
        int *args = alloc_mem(&f->p->function, sizeof(int) * (count + 1));
        Type **types = alloc_mem(&f->p->function, sizeof(Type *) * (count + 1));
        Type *fn = type(a);
        int callee = fn->kind == FUNC_T && is(a, "id") ? 0 : expr(f, a);
        if (fn->kind == PTR_T) fn = fn->base;
        int k = 0;
        for (Node *arg = b->child; arg; arg = arg->next, k++) {
            Type *at = type(arg);
            if (k < fn->arity) at = fn->params[k];
            else if (at->kind == FLOAT_T && at->size == 4) at = &double_type;
            else if (at->kind == ARRAY_T || at->kind == FUNC_T) at = &long_type;
            else if (at->kind != RECORD_T && at->size < 4 && !at->bits) at = &int_type;
            types[k] = at;
            args[k] = converted(f, arg, at);
        }
        Inst *i = emit(f, "call", t, callee, 0);
        if (indirect(t)) i->result_slot = temporary(f, t);
        if (!callee) i->name = symbol(sem(a)->obj);
        i->imm = count;
        i->args = args;
        i->arg_types = types;
        return i->dest;
    }
    if (is(n, "va_arg") || is(n, "va_copy") || is(n, "va_start") || is(n, "va_end")) {
        int ap = expr(f, a);
        if (is(n, "va_end")) return ap;
        Inst *i = emit(f, n->kind, t, ap, is(n, "va_copy") ? expr(f, b) : 0);
        if (t->kind == COMPLEX_T) i->result_slot = temporary(f, t);
        return i->dest;
    }
    if (is(n, "?:") || is(n, "&&") || is(n, "||")) return conditional(f, n);
    if (!b && (!strncmp(n->kind, "post", 4) || !strncmp(n->kind, "pre", 3))) {
        int addr = address(f, a);
        int step = t->kind == PTR_T ? byte_size(f, t->base) : constant(f, &int_type, 1);
        if (floating(t) || t->bits > 64) step = convert(f, step, &int_type, t);
        const char *op = strchr(n->kind, '+') ? "+" : "-";
        if (type(a)->nonatomic)
            return atomic_update(f, op, t, t, addr, step, !strncmp(n->kind, "post", 4));
        int old = indirect(t) ? store(f, t, local(f, temporary(f, t)), addr, NULL)
                               : load(f, t, addr, sem(a)->field);
        int next = arithmetic(f, op, t, old, step);
        int result = store(f, t, addr, next, sem(a)->field);
        return !strncmp(n->kind, "post", 4) ? old : result;
    }
    const char *op = n->kind;
    size_t len = strlen(op);
    bool assign = op[len - 1] == '=' && !is(n, "==") && !is(n, "!=") &&
                  !is(n, "<=") && !is(n, ">=");
    int addr = assign ? address(f, a) : 0;
    if (is(n, "=")) {
        int v = converted(f, b, t);
        if (type(a)->nonatomic) return atomic_op(f, "atomic_store", t, addr, v, 0);
        return store(f, t, addr, v, sem(a)->field);
    }
    if (assign) op = intern(f->p, op, len - 1);
    if (assign && type(a)->nonatomic) {
        Type *calc = sem(n)->op_type;
        bool shift = !strcmp(op, "<<") || !strcmp(op, ">>");
        int rhs = converted(f, b, shift || t->kind == PTR_T ? &long_type : calc);
        if (t->kind == PTR_T) rhs = scale(f, rhs, t->base);
        return atomic_update(f, op, t, calc, addr, rhs, false);
    }
    int x = assign ? (indirect(t) ? addr : load(f, t, addr, sem(a)->field)) : expr(f, a);
    if (is(n, "pos")) return x;
    if (!b) return arithmetic(f, op, t, x, 0);
    int y = expr(f, b);
    if (is(n, ",")) return y;
    Type *tx = type(a), *ty = type(b);
    bool xp = tx->kind == PTR_T || tx->kind == ARRAY_T;
    bool yp = ty->kind == PTR_T || ty->kind == ARRAY_T;
    if (xp && ty->bits > 64) y = convert(f, y, ty, &long_type);
    if (yp && tx->bits > 64) x = convert(f, x, tx, &long_type);
    if (!strcmp(op, "+") || !strcmp(op, "-")) {
        if (xp && yp) {
            int diff = emit(f, "-", &long_type, x, y)->dest;
            return emit(f, "/", &long_type, diff, byte_size(f, tx->base))->dest;
        }
        if (xp) y = scale(f, y, tx->base);
        if (yp) x = scale(f, x, ty->base);
    }
    Type *calc = sem(n)->op_type;
    bool shift = !strcmp(op, "<<") || !strcmp(op, ">>");
    if (shift && ty->bits > 64) y = convert(f, y, ty, &long_type);
    if (calc->kind == COMPLEX_T && (tx->kind == COMPLEX_T) != (ty->kind == COMPLEX_T) &&
        (strchr("+-*", *op) || (*op == '/' && tx->kind == COMPLEX_T))) {
        // Do not invent an imaginary zero: 0 * infinity would contaminate the other component.
        Type *r = calc->base;
        bool left = tx->kind == COMPLEX_T;
        int pair = left ? x : y, scalar = left ? y : x;
        Type *base = left ? tx->base : ty->base;
        scalar = convert(f, scalar, left ? ty : tx, r);
        int re = convert(f, component(f, base, pair, false), base, r);
        int im = convert(f, component(f, base, pair, true), base, r);
        re = arithmetic(f, op, r, left ? re : scalar, left ? scalar : re);
        if (*op == '*' || *op == '/') im = arithmetic(f, op, r, im, scalar);
        else if (*op == '-' && !left) im = arithmetic(f, "neg", r, im, 0);
        int result = make_complex(f, calc, re, im);
        return assign ? store(f, t, addr, convert(f, result, calc, t), sem(a)->field) : result;
    }
    if (floating(calc) || calc->bits) {
        x = convert(f, x, tx, calc);
        if (!shift) y = convert(f, y, ty, calc);
    }
    int result = arithmetic(f, op, calc, x, y);
    return assign ? store(f, t, addr, convert(f, result, calc, t), sem(a)->field) : result;
}

static void restore_stack(Function *f, VMScope *target) {
    int saved = 0;
    for (VMScope *s = f->scope; s != target; s = s->parent)
        if (s->saved_stack) saved = s->saved_stack;
    if (saved) emit(f, "stack_restore", NULL, saved, 0);
}

static void stmt(Function *f, Node *n) {
    Node *a = n->child, *b = a ? a->next : NULL;
    if (f->p->debug && !f->p->dump_ir && n->tok && n->tok->line > 0 && !is(n, "block"))
        emit(f, "loc", NULL, 0, 0)->location = n->tok;
    if (is(n, "block")) {
        VMScope *outer = f->scope;
        for (; a; a = a->next) stmt(f, a);
        restore_stack(f, outer);
        f->scope = outer;
    } else if (is(n, "asm")) {
        int count = 0;
        for (Node *g = b; g && !is(g,"clobbers"); g = g->next)
            for (Node *o = g->child; o; o = o->next) count++;
        int *args = alloc_mem(&f->p->function,(count+1) * sizeof(int));
        int k = 0;
        for (Node *g = b; g && !is(g,"clobbers"); g = g->next)
            for (Node *o = g->child; o; o = o->next)
                args[k++] = sem(o)->lvalue ? address(f,o->child) : expr(f,o->child);
        Inst *i = emit(f,"asm",NULL,0,0);
        i->assembly = n;
        i->imm = count;
        i->args = args;
    } else if (is(n, "decl")) {
        for (Node *init = a->next; init; init = init->next) {
            Node *d = init->child;
            Object *o = sem(d)->obj;
            if (sem(d)->scope) {
                f->scope = sem(d)->scope;
                evaluate_bounds(f, o->type);
            }
            if (o->alias || o->local) continue;
            if (o->type->bound) {
                int bytes = o->type->extent;
                f->scope->saved_stack = emit(f, "stack_save", &long_type, 0, 0)->dest;
                o->slot = emit(f, "vla", &long_type, bytes, 0)->dest;
                if (d->next) emit(f, "zero", NULL, o->slot, bytes);
            } else if (d->next) initialize_local(f, d, d->next);
        }
    } else if (is(n, "return")) {
        emit(f, "ret", NULL, a ? converted(f, a, f->result) : 0, 0);
    } else if (is(n, "expr")) {
        if (a) expr(f, a);
    } else if (is(n, "if")) {
        int no = ++f->labels, end = ++f->labels;
        branch(f, "jz", condition(f, a), no);
        stmt(f, b);
        if (b->next) branch(f, "jmp", 0, end);
        branch(f, "label", 0, no);
        if (b->next) {
            stmt(f, b->next);
            branch(f, "label", 0, end);
        }
    } else if (is(n, "labeled")) {
        stmt(f, a);
        stmt(f, b);
    } else if (is(n, "goto") || is(n, "label") || is(n, "case") || is(n, "default")) {
        if (is(n, "goto")) restore_stack(f, sem(n)->cases->scope);
        branch(f, is(n, "goto") ? "jmp" : "label", 0, (int)sem(n)->value);
    } else if (is(n, "switch")) {
        VMScope *old_scope = f->break_scope;
        f->break_scope = f->scope;
        int old_break = f->next_break;
        int fallback = f->next_break = ++f->labels;
        int control = expr(f, a);
        for (Label *l = sem(n)->cases; l; l = l->next) {
            if (l->is_default) fallback = l->id;
            else {
                Type *t = type(n);
                int match = l->limbs ? wide_literal(f, t, l->limbs) : constant(f, t, l->value);
                int equal = l->limbs ? wide(f, W_EQ, t, t, control, match)
                                     : emit(f, "==", t, control, match)->dest;
                branch(f, "jnz", equal, l->id);
            }
        }
        branch(f, "jmp", 0, fallback);
        stmt(f, b);
        branch(f, "label", 0, f->next_break);
        f->next_break = old_break;
        f->break_scope = old_scope;
    } else if (is(n, "break") || is(n, "continue")) {
        restore_stack(f, is(n, "break") ? f->break_scope : f->continue_scope);
        branch(f, "jmp", 0, is(n, "break") ? f->next_break : f->next_continue);
    } else if (is(n, "while") || is(n, "for") || is(n, "do")) {
        VMScope *outer = f->scope, *saved_break = f->break_scope, *saved_continue = f->continue_scope;
        int old_break = f->next_break, old_continue = f->next_continue;
        int head = ++f->labels;
        f->next_break = ++f->labels;
        f->next_continue = ++f->labels;
        if (is(n, "for")) {
            if (is(a, "expr") || is(a, "decl")) stmt(f, a);
            else if (!is(a, "empty")) expr(f, a);
        }
        f->break_scope = f->continue_scope = f->scope;
        branch(f, "label", 0, head);
        if (is(n, "while")) branch(f, "jz", condition(f, a), f->next_break);
        if (is(n, "for") && !is(b, "empty")) branch(f, "jz", condition(f, b), f->next_break);
        stmt(f, is(n, "for") ? b->next->next : is(n, "do") ? a : b);
        branch(f, "label", 0, f->next_continue);
        if (is(n, "for") && !is(b->next, "empty")) expr(f, b->next);
        if (is(n, "do")) branch(f, "jnz", condition(f, b), head);
        else branch(f, "jmp", 0, head);
        branch(f, "label", 0, f->next_break);
        f->next_break = old_break;
        f->next_continue = old_continue;
        restore_stack(f, outer);
        f->scope = outer;
        f->break_scope = saved_break;
        f->continue_scope = saved_continue;
    } else assert(is(n, "empty") || is(n, "static_assert"));
}

static void dump(Function *f) {
    FILE *out = f->p->out;
    fprintf(out, "function %s\n", f->name);
    for (Inst *i = f->first; i; i = i->next) {
        if (i->dest) fprintf(out, "  %%%d = ", i->dest);
        else fputs("  ", out);
        fprintf(out, "%s", i->op);
        if (i->name) fprintf(out, " %s", i->name);
        if (i->a) fprintf(out, " %%%d", i->a);
        if (i->b) fprintf(out, ", %%%d", i->b);
        if (i->args) {
            for (int j = 0; j < i->imm; j++) fprintf(out, " %%%d", i->args[j]);
        } else if (i->imm || !strcmp(i->op, "const") || !strcmp(i->op, "param"))
            fprintf(out, " %" PRId64, i->imm);
        fputc('\n', out);
    }
}

void lower(Function *f, Node *params, Node *body) {
    if (indirect(f->result) && f->result->kind != COMPLEX_T && f->result->size > 16) f->sret = ++f->slots;
    int index = 0;
    for (Node *param = params->child; param && f->params[index]; param = param->next, index++) {
        Node *spec = param->child;
        Object *o = spec->next && sem(spec->next) ? sem(spec->next)->obj : NULL;
        Type *pt = o && !is(params, "old_params") ? o->type : f->params[index];
        Inst *i = emit(f, "param", pt, 0, 0);
        if (o) i->dest = o->slot;
        else if (indirect(pt)) i->dest = temporary(f, pt);
        i->imm = index;
    }
    for (Node *param = params->child; param; param = param->next) {
        Node *d = param->child ? param->child->next : NULL;
        if (d && sem(d)) evaluate_bounds(f, type(d));
    }
    if (is(params, "old_params")) {
        index = 0;
        for (Node *param = params->child; param; param = param->next, index++) {
            Object *o = sem(param->child->next)->obj;
            Type *incoming = f->params[index];
            if (incoming != o->type) {
                int addr = variable(f, o->slot, o->volatile_access ? NULL : o->type);
                int v = load(f, incoming, addr, NULL);
                store(f, o->type, addr, convert(f, v, incoming, o->type), NULL);
            }
        }
    }
    stmt(f, body);
    if (!f->last || strcmp(f->last->op, "ret")) emit(f, "ret", NULL, 0, 0);
    if (f->p->optimize) optimize(f);
    if (f->p->dump_ir) dump(f);
    else emit_x86(f);
}
