#ifndef LRCC_IR_H
#define LRCC_IR_H

#include "src/lrcc.h"
#include "src/rt/bitint.h"
#include <stdint.h>
#include <string.h>

static inline bool is(Node *n, const char *kind) {
    return n && !strcmp(n->kind, kind);
}

typedef struct Type Type;
typedef struct Member {
    const char *name;
    Type *type;
    int offset, shift, width;
    struct Member *next;
} Member;

struct Type {
    enum { VOID_T, BOOL_T, INT_T, FLOAT_T, COMPLEX_T, PTR_T, ARRAY_T, FUNC_T, RECORD_T, OPAQUE_T, DECIMAL_T } kind;
    int size, align, bits;
    bool unsig, is_union, variadic, opaque_params, unspecified;
    int arity;
    Type **params;
    Member *members;
    Type *base, *nonatomic;
    Node *bound;
    int extent;
};

static inline bool floating(Type *t) { return t->kind == FLOAT_T || t->kind == COMPLEX_T; }
static inline Type *real_type(Type *t) { return t->kind == COMPLEX_T ? t->base : t; }
static inline bool extended(Type *t) { return t->kind == FLOAT_T && t->size == 16; }
static inline bool indirect(Type *t) {
    return t->kind == RECORD_T || t->bits > 64 || extended(t) || t->kind == COMPLEX_T;
}

static inline int width(Type *t) {
    if (t->kind != INT_T && t->kind != BOOL_T && t->kind != FLOAT_T) return 64;
    int bits = t->bits ? t->bits : t->size * 8;
    return t->unsig ? bits : -bits;
}

static inline Type *unqualified(Type *t) { return t->nonatomic ? t->nonatomic : t; }

typedef struct Reloc {
    int offset;
    const char *name;
    int64_t addend;
    struct Reloc *next;
} Reloc;

typedef struct Object {
    const char *name, *symbol;
    Type *type;
    int depth, slot, alignment;
    bool tag, fixed_base, alias, defined, local, readonly, tentative, constant, enumerator;
    bool tls, block_extern, external_definition, volatile_access;
    Token *inline_violation;
    int64_t value;
    unsigned char *bytes;
    Reloc *relocs;
    struct Object *next, *bucket_next;
} Object;

typedef struct {
    Object *globals, *private_data;
    Object *names[NAME_BUCKETS];
    int literal_count;
    struct SourceFile *files;
} Unit;

typedef struct Init {
    Type *type;
    int offset;
    Node *expr;
    Embed *payload;
    int64_t value;
    Member *field;
    struct Init *next;
} Init;

typedef struct VMScope {
    struct VMScope *parent;
    int saved_stack;
} VMScope;

typedef struct Jump {
    Token *tok;
    VMScope *scope;
    struct Jump *next;
} Jump;

typedef struct Label {
    Token *tok;
    int id;
    bool defined, is_default;
    uint64_t *limbs;
    int64_t value;
    VMScope *scope;
    Jump *jumps;
    struct Label *next;
} Label;

typedef struct {
    Type *type, *op_type;
    Label *cases;
    VMScope *scope;
    Init *init;
    Object *obj;
    int64_t value;
    uint64_t *limbs;
    Member *field;
    bool lvalue;
} Sem;

static inline Sem *sem(Node *n) { return n->sem; }
static inline Type *type(Node *n) { return sem(n)->type; }

typedef struct Inst {
    const char *op, *name;
    Token *location;
    Node *assembly;
    Type *type;
    int dest, a, b, result_slot;
    int64_t imm;
    int *args;
    Type *from, **arg_types;
    Member *field;
    struct Inst *next;
} Inst;

typedef struct {
    Parser *p;
    const char *name;
    bool local, variadic, prototype;
    VMScope *scope, *break_scope, *continue_scope;
    Type *result, **params;
    Object *objects, *inline_fn;
    Label *named_labels;
    Sem *current_switch;
    int slots, depth, labels, next_break, next_continue, sret;
    Inst *first, *last;
    const char **reg;
} Function;

extern Type int_type, long_type, bool_type, double_type;
Node *gnu_attribute(Node *, const char *);
int gnu_alignment(Parser *, Node *);
static inline const char *symbol(Object *o) { return o->symbol ? o->symbol : o->name; }
void check_declaration_attributes(Parser *, Node *, Type *);
void emit_extended(FILE *, Inst *);
void emit_float_op(FILE *, Inst *);
void emit_float_cast(FILE *, Inst *);
void optimize(Function *);
void lower(Function *, Node *params, Node *body);
void emit_x86(Function *);
bool memory_abi(Type *);
void emit_asm(Function *, Inst *);
void emit_object(Parser *, Object *);
Object *byte_object(Parser *, unsigned char *, int, bool);
int literal_bytes(Parser *, Node *, unsigned char **, bool *);
int64_t convert_integer(Type *, int64_t);
bool fold_binary(const char *, Type *, int64_t, int64_t, int64_t *);
bool float_to_integer(Node *, Type *, uint64_t *);
bool float_comparison(Node *, int64_t *);
void float_initializer(Parser *, Init *, bool, unsigned char *);
bool eval_integer(Node *, int64_t *);
bool eval_wide(Node *, Type *, uint64_t *);
bool narrow_constant(Node *, Type *, int64_t *);
int wide_op(const char *);

#endif
