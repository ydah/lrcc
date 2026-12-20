#ifndef LRCC_PARSE_H
#define LRCC_PARSE_H
#include "src/lrcc.h"
#include <string.h>

typedef Token *YYLTYPE;
#define YYLTYPE_IS_DECLARED 1
#define YYLLOC_DEFAULT(cur, rhs, n) ((cur) = YYRHSLOC(rhs, (n) ? 1 : 0))
typedef Node *YYSTYPE;
#define YYSTYPE_IS_DECLARED 1

#define SEQ(...) sequence((Node *[]){__VA_ARGS__}, sizeof((Node *[]){__VA_ARGS__}) / sizeof(Node *))
#define N(k,t,...) node(p, (k), (t), SEQ(__VA_ARGS__))
#define LEAF(k,t) node(p, (k), (t), NULL)

Node *node(Parser *, const char *, Token *, Node *);
Node *sequence(Node **, size_t);
Node *attribute(Node *, Node *);
Node *indirect(Node *, Node *);
void external(Parser *, Node *);
void old_parameters(Parser *, Node *, Node *);
void push(Parser *);
void pop(Parser *);
Node *declare(Parser *, Node *, bool);
bool is_type(Parser *, const char *);
Node *capture(Parser *, Node *);
Node *function_scope(Parser *, Node *, Node *);
#endif
