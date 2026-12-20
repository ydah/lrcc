#include "src/lrcc.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

struct Block {
    Arena prev;
    size_t left;
    max_align_t data[];
};

void *alloc_mem(Arena *a, size_t bytes) {
    size_t n = bytes / sizeof(max_align_t) + 1;
    if (!*a || (*a)->left < n) {
        size_t capacity = n > 1024 ? n : 1024;
        Arena b = capacity > (SIZE_MAX - sizeof *b) / sizeof(max_align_t) ? NULL :
            calloc(1, sizeof *b + capacity * sizeof(max_align_t));
        if (!b) {
            fputs("lrcc: out of memory\n", stderr);
            exit(1);
        }
        b->prev = *a;
        b->left = capacity;
        *a = b;
    }
    (*a)->left -= n;
    return (*a)->data + (*a)->left;
}

void release(Arena *a) {
    while (*a) {
        Arena prev = (*a)->prev;
        free(*a);
        *a = prev;
    }
}

struct Symbol {
    struct Symbol *next;
    size_t len;
    char text[];
};

const char *intern(Parser *p, const char *s, size_t len) {
    unsigned h = 0;
    for (size_t i = 0; i < len; ++i) h = h * 31 + (unsigned char)s[i];
    struct Symbol **bucket = &p->symbols[h % (sizeof p->symbols / sizeof *p->symbols)];
    for (struct Symbol *it = *bucket; it; it = it->next)
        if (it->len == len && !memcmp(s, it->text, len)) return it->text;
    struct Symbol *sym = alloc_mem(&p->unit, sizeof *sym + len + 1);
    sym->len = len;
    memcpy(sym->text, s, len);
    sym->next = *bucket;
    *bucket = sym;
    return sym->text;
}
