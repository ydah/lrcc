#ifndef LRCC_H
#define LRCC_H

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

typedef struct Block *Arena;
typedef struct Token Token;
struct Token {
    const char *text, *file;
    int line, column;
    bool bol, space;
    Token *next;
    struct Hide *hide;
    struct Embed *embed;
};

typedef struct Embed {
    size_t length, index;
    bool comma;
    Token **cache;
    unsigned char data[];
} Embed;

typedef struct Node Node;
struct Node {
    const char *kind;
    Token *tok;
    Node *child, *next;
    void *sem;
    Node *tail, *attrs;
    struct Binding *params;
};

enum { NAME_BUCKETS = 2048 };

static inline unsigned name_bucket(const char *name) {
    unsigned h = 0;
    while (*name) h = h * 31 + (unsigned char)*name++;
    return h % NAME_BUCKETS;
}

typedef struct Parser {
    FILE *out;
    bool darwin, gnu, dump_ir, dump_ast, trace_ctx, trace_parser, optimize, syntax_only, verify, debug;
    bool cpp_output, freestanding, no_atomics, nostdinc, preprocess_only, no_markers, werror;
    int standard, nopts;
    char **opts;
    const char *include_dir;
    int errors;
    Arena unit, function;
    void *sema;
    struct Symbol *symbols[4096];
    struct Scope *scope;
    struct Binding *file_names[NAME_BUCKETS];
    struct Diagnostic *diagnostics;
    struct VerifyComment *verify_comments;
    bool collect_comments;
    Token *cur, *last, *pending;
    const char *path;
    int enum_state, attr_depth;
    bool parse_error;
} Parser;

void *alloc_mem(Arena *, size_t);
void release(Arena *);
const char *intern(Parser *, const char *, size_t);
void error_at(Parser *, Token *, const char *, ...);
void warning_at(Parser *, Token *, const char *, ...);
Token *preprocess(Parser *, const char *);
Token *take_embed(Parser *);
void spell_embed(Parser *, Token *);
void print_tokens(FILE *, Token *, bool);
bool standard_attribute(const char *);
void check_attributes(Parser *, Node *);
void compile_unit_end(Parser *);
void compile_external(Parser *, Node *);
void record_comment(Parser *, int, const char *, size_t);
bool verify_diagnostics(Parser *);
int translate(Parser *, const char *);
#endif
