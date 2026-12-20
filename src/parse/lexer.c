#include "parse.h"
#include "parser.h"
#include <ctype.h>

static const struct {
    const char *text;
    int kind;
} spellings[] = {
    {"__builtin_va_arg",VA_ARG}, {"__builtin_offsetof",OFFSETOF},
    {"void",VOID}, {"char",CHAR}, {"short",SHORT}, {"int",INT}, {"long",LONG},
    {"float",FLOAT}, {"double",DOUBLE}, {"signed",SIGNED}, {"unsigned",UNSIGNED},
    {"bool",BOOL}, {"_Bool",BOOL}, {"_Complex",COMPLEX}, {"_Decimal32",DECIMAL32},
    {"_Decimal64",DECIMAL64}, {"_Decimal128",DECIMAL128}, {"_BitInt",BITINT},
    {"struct",STRUCT}, {"union",UNION}, {"enum",ENUM}, {"typeof",TYPEOF},
    {"typeof_unqual",TYPEOF_UNQUAL}, {"typedef",TYPEDEF}, {"extern",EXTERN},
    {"static",STATIC}, {"thread_local",THREAD_LOCAL}, {"_Thread_local",THREAD_LOCAL},
    {"auto",AUTO}, {"register",REGISTER}, {"constexpr",CONSTEXPR}, {"const",CONST},
    {"volatile",VOLATILE}, {"restrict",RESTRICT}, {"inline",INLINE}, {"_Noreturn",NORETURN},
    {"alignas",ALIGNAS}, {"_Alignas",ALIGNAS}, {"_Atomic",ATOMIC}, {"static_assert",STATIC_ASSERT},
    {"_Static_assert",STATIC_ASSERT}, {"alignof",ALIGNOF}, {"_Alignof",ALIGNOF},
    {"sizeof",SIZEOF}, {"_Generic",GENERIC}, {"true",TRUE}, {"false",FALSE}, {"nullptr",NULLPTR},
    {"if",IF}, {"else",ELSE}, {"switch",SWITCH}, {"case",CASE}, {"default",DEFAULT},
    {"do",DO}, {"while",WHILE}, {"for",FOR}, {"break",BREAK}, {"continue",CONTINUE},
    {"goto",GOTO}, {"return",RETURN}, {"->",PTR}, {"...",ELLIPSIS}, {"::",COLONCOLON},
    {"++",INC}, {"--",DEC}, {"<<",SHL}, {">>",SHR}, {"<=",LE}, {">=",GE},
    {"==",EQ}, {"!=",NE}, {"&&",AND}, {"||",OR}, {"*=",ASSIGN_OP}, {"/=",ASSIGN_OP},
    {"%=",ASSIGN_OP}, {"+=",ASSIGN_OP}, {"-=",ASSIGN_OP}, {"<<=",ASSIGN_OP},
    {">>=",ASSIGN_OP}, {"&=",ASSIGN_OP}, {"^=",ASSIGN_OP}, {"|=",ASSIGN_OP},
    {"<:",'['}, {":>",']'}, {"<%",'{'}, {"%>",'}'}
};

static int kind(Parser *p, Token *t) {
    if (!t) return 0;
    const char *s = t->text;
    unsigned char c = *s;
    if (isdigit(c) || (c == '.' && isdigit((unsigned char)s[1]))) return NUMBER;
    if (!s[1] && ispunct(c) && c != '_') return c;
    const char *quote = strpbrk(s, "\"'");
    if (quote) return *quote == '"' ? STRING_LITERAL : CHARACTER;
    for (size_t i = 0; i < sizeof spellings / sizeof *spellings; ++i)
        if (!strcmp(s, spellings[i].text)) {
            int k = spellings[i].kind;
            if (p->standard < 23 &&
                ((k >= DECIMAL32 && k <= BITINT) || k == TYPEOF || k == TYPEOF_UNQUAL ||
                 k == CONSTEXPR || k == TRUE || k == FALSE || k == NULLPTR ||
                 (*s != '_' && (k == BOOL || k == THREAD_LOCAL || k == ALIGNAS ||
                                k == STATIC_ASSERT || k == ALIGNOF)))) return NAME;
            return k;
        }
    return isalpha(c) || c == '_' || c >= 128 || c == '\\' ? NAME : YYUNDEF;
}

static bool type_start(Parser *p, Token *t) {
    int k = kind(p,t);
    return (k >= VOID && k <= TYPEOF_UNQUAL) || k == CONST || k == VOLATILE ||
           k == RESTRICT || k == ATOMIC || (k == NAME && is_type(p,t->text));
}

static Token *arguments(Parser *p, Token *first) {
    size_t count = 0, len = 0;
    Token *t = first;
    size_t parens = 0;
    do {
        if (t->embed) spell_embed(p, t);
        int k = kind(p,t);
        if (k == '(') ++parens;
        if (k == ')') --parens;
        ++count;
        len += strlen(t->text) + 1;
        t = t->next;
    } while (t && parens);
    char *stack = alloc_mem(&p->unit,count + 1);
    char *buf = alloc_mem(&p->unit,len + 1);
    size_t depth = 0, used = 0;
    for (t = first; t && count--; t = t->next) {
        int k = kind(p,t);
        if (k == '(' || k == '[' || k == '{') stack[depth++] = k == '(' ? ')' : k == '[' ? ']' : '}';
        if (k == ')' || k == ']' || k == '}') {
            if (!depth || stack[--depth] != k) break;
        }
        if (t->space && used) buf[used++] = ' ';
        size_t n = strlen(t->text);
        memcpy(buf + used,t->text,n);
        used += n;
        if (!depth) {
            Token *arg = alloc_mem(&p->unit,sizeof *arg);
            *arg = *first;
            arg->text = intern(p,buf,used);
            p->cur = t->next;
            return arg;
        }
    }
    error_at(p,first,"unbalanced attribute arguments");
    return first;
}

static bool gnu_attribute_word(Token *t) {
    return t && (!strcmp(t->text,"__attribute__") || !strcmp(t->text,"__attribute"));
}

// Move attributes ahead of storage specifiers to share C23 declaration parsing.
static void leading_attribute(Parser *p) {
    Token *before = NULL, *t = p->cur;
    for (; t; t = t->next) {
        int k = kind(p,t);
        if (k != STATIC && k != EXTERN && k != INLINE && k != TYPEDEF && k != CONST &&
            k != VOLATILE && k != REGISTER && k != NORETURN) break;
        before = t;
    }
    if (!before || !gnu_attribute_word(t) || kind(p,t->next) != '(') return;
    int depth = 0;
    for (Token *end = t->next; end; end = end->next) {
        if (!strcmp(end->text,"(")) depth++;
        if (!strcmp(end->text,")") && --depth == 0) {
            before->next = end->next;
            end->next = p->cur;
            p->cur = t;
            return;
        }
    }
}

int yylex(YYSTYPE *value, YYLTYPE *loc, Parser *p) {
    *value = NULL;
    if (p->pending) {
        *loc = p->pending;
        p->pending = NULL;
        return is_type(p,(*loc)->text) ? TYPE : VARIABLE;
    }
    while (p->gnu && p->cur && !strcmp(p->cur->text,"__extension__"))
        p->cur = p->cur->next;
    if (p->gnu && !p->attr_depth) leading_attribute(p);
    Token *t = p->cur;
    if (!t) {
        *loc = p->last;
        return 0;
    }
    // A complete braced payload can stay packed until the element type is known.
    Token *end = t->next;
    if (t->embed && end && !strcmp(end->text, ",")) end = end->next;
    bool packed = t->embed && !p->dump_ast && p->last && !strcmp(p->last->text, "{") &&
                  end && !strcmp(end->text, "}");
    if (t->embed && !packed) t = take_embed(p);
    else p->cur = t->next;
    p->last = *loc = t;
    int k = kind(p,t);
    if (p->standard < 23) {
        const char *s = t->text;
        if ((k == NUMBER && ((!strncmp(s,"0b",2) || !strncmp(s,"0B",2)) || strpbrk(s,"wW"))) ||
            (k == CHARACTER && !strncmp(s,"u8",2)) || (k == '[' && kind(p,p->cur) == '['))
            error_at(p,t,"token requires C23");
    }
    if (p->attr_depth) {
        if (k == ')' && p->attr_depth < 0) ++p->attr_depth;
        else if (k == ']' && p->attr_depth > 0) --p->attr_depth;
        else if (k == '(') {
            *loc = arguments(p,t);
            return ATTR_ARGS;
        } else if (k == NAME || (k >= VOID && k <= RETURN)) return ATTR_NAME;
        return k;
    }
    if (p->gnu && k == NAME) {
        const char *s = t->text;
        if (!strcmp(s,"__asm__") || !strcmp(s,"__asm") || !strcmp(s,"asm")) return GNU_ASM;
        if (!strcmp(s,"__alignof__") || !strcmp(s,"__alignof")) return GNU_ALIGNOF;
        if (!strcmp(s,"__int128")) return INT128;
        if (gnu_attribute_word(t) &&
            kind(p,p->cur) == '(' && kind(p,p->cur->next) == '(') {
            p->cur = p->cur->next->next;
            p->attr_depth = -2;
            return GNU_ATTR;
        }
        static const char *const words[] = {
            "typeof","inline","restrict","const","signed","volatile",NULL
        };
        for (int i = 0; words[i] && !strncmp(s,"__",2); ++i) {
            size_t len = strlen(words[i]);
            if (!strncmp(s+2,words[i],len) && (!s[len+2] || !strcmp(s+2+len,"__"))) {
                t->text = words[i];
                k = kind(p,t);
                break;
            }
        }
    }
    if (k == '[' && kind(p,p->cur) == '[') {
        p->cur = p->cur->next;
        p->attr_depth = 2;
        return ATTR_OPEN;
    }
    if (k == ATOMIC && kind(p,p->cur) == '(') k = ATOMIC_TS;
    if (k == ':' && p->enum_state && type_start(p,p->cur)) {
        if (p->standard < 23) error_at(p,t,"fixed enum base requires C23");
        k = ENUM_COLON;
    }
    p->enum_state = k == ENUM ? 1 : p->enum_state == 1 && k == NAME ? 2 : 0;
    if (k == NAME) p->pending = t;
    return k;
}

void yyerror(YYLTYPE *loc, Parser *p, const char *msg) {
    p->parse_error = true;
    if (strstr(msg,"unexpected VARIABLE") || strstr(msg,"unexpected TYPE,"))
        error_at(p,*loc,"unexpected identifier '%s'",(*loc)->text);
    else error_at(p,*loc,"%s",msg);
}
