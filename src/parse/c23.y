%code top {
#include "src/parse/location.h"
#define YYDEBUG 1
#define yydebug (p->trace_parser)
#define YYMAXDEPTH 100000

static void mark_recovery(Parser *p) {
    p->parse_error = true;
}
}
%code requires {
#include "src/parse/parse.h"
}
%code provides {
int yylex(YYSTYPE *, YYLTYPE *, Parser *);
void yyerror(YYLTYPE *, Parser *, const char *);
}
%start unit
%expect 0
%initial-action { @$ = p->cur; }
%after-shift-error-token mark_recovery
%locations
%parse-param {Parser *p}
%lex-param {Parser *p}
%token NAME "identifier" TYPE "typedef name" VARIABLE "ordinary identifier"
%token NUMBER "number" STRING_LITERAL "string literal"
%token CHARACTER "character constant"
%token VA_ARG "__builtin_va_arg" OFFSETOF "__builtin_offsetof" GNU_ASM "asm"
%token GNU_ALIGNOF "__alignof__" GNU_ATTR "__attribute__" INT128 "__int128"
%token ATTR_OPEN "[[" ATTR_NAME "attribute name" ATTR_ARGS "attribute arguments"
%token ENUM_COLON "enum base separator" ATOMIC_TS "_Atomic"
%token PTR "->" ELLIPSIS "..." COLONCOLON "::" INC "++" DEC "--" SHL "<<" SHR ">>" LE "<="
%token GE ">=" EQ "==" NE "!=" AND "&&" OR "||" ASSIGN_OP "compound assignment"
%token VOID "void" CHAR "char" SHORT "short" INT "int" LONG "long" FLOAT "float" DOUBLE "double"
%token SIGNED "signed" UNSIGNED "unsigned" BOOL "bool" COMPLEX "_Complex"
%token DECIMAL32 "_Decimal32" DECIMAL64 "_Decimal64" DECIMAL128 "_Decimal128" BITINT "_BitInt"
%token STRUCT "struct" UNION "union" ENUM "enum" TYPEOF "typeof" TYPEOF_UNQUAL "typeof_unqual"
%token TYPEDEF "typedef" EXTERN "extern" STATIC "static" THREAD_LOCAL "thread_local" AUTO "auto"
%token REGISTER "register" CONSTEXPR "constexpr" CONST "const" VOLATILE "volatile"
%token RESTRICT "restrict"
%token INLINE "inline" NORETURN "_Noreturn" ALIGNAS "alignas" ATOMIC "atomic qualifier"
%token STATIC_ASSERT "static_assert" ALIGNOF "alignof" SIZEOF "sizeof" GENERIC "_Generic"
%token TRUE "true" FALSE "false" NULLPTR "nullptr"
%token IF "if" ELSE "else" SWITCH "switch" CASE "case" DEFAULT "default" DO "do" WHILE "while"
%token FOR "for" BREAK "break" CONTINUE "continue" GOTO "goto" RETURN "return"
%precedence below_ELSE
%precedence ELSE
%printer { if (@$) fputs(@$->text, yyo); } NAME NUMBER STRING_LITERAL CHARACTER ATTR_NAME ASSIGN_OP
%destructor { pop(p); } save_context function_head
%rule scoped(X): save_context X { pop(p); $$ = $2; } ;
%rule opt(X): %empty { $$ = NULL; } | X ;
%rule many(X): X | many(X) X { $$ = SEQ($1,$2); } ;
%rule csv(X): X | csv(X) ',' X { $$ = SEQ($1,$3); } ;

/* Count unique and combinable type specifiers separately, with an optional typedef. */
%rule rest(X): %empty { $$ = NULL; } | X rest(X) { $$ = SEQ($1,$2); } ;
%rule one(A,B): A rest(B) { $$ = SEQ($1,$2); }
              | B one(A,B) { $$ = SEQ($1,$2); } ;
%rule some(A,B): A rest(B) { $$ = SEQ($1,$2); }
               | A some(A,B) { $$ = SEQ($1,$2); }
               | B some(A,B) { $$ = SEQ($1,$2); } ;
%rule one_one(A,B,C): A one(B,C) { $$ = SEQ($1,$2); }
                    | B one(A,C) { $$ = SEQ($1,$2); }
                    | C one_one(A,B,C) { $$ = SEQ($1,$2); } ;
%rule one_some(A,B,C): A some(B,C) { $$ = SEQ($1,$2); }
                     | B one(A,C) { $$ = SEQ($1,$2); }
                     | B one_some(A,B,C) { $$ = SEQ($1,$2); }
                     | C one_some(A,B,C) { $$ = SEQ($1,$2); } ;
%%
unit: external_declaration | unit external_declaration ;
external_declaration
    : function_head compound { pop(p); external(p,N("function",@1,$1,$2)); $$ = NULL; }
    | function_head many(old_decl) compound {
        pop(p);
        old_parameters(p,$1,$2);
        external(p,N("function",@1,$1,$3)); $$ = NULL;
    }
    | assembly { external(p,$1); $$ = NULL; }
    | declaration { external(p,$1); $$ = NULL; }
    | ';' {
        if (!p->gnu) error_at(p,@1,"extra semicolon outside of a function");
        external(p,NULL); $$ = NULL;
    }
    | error ';' { yyerrok; external(p,NULL); $$ = NULL; }
    | error '}' { yyerrok; external(p,NULL); $$ = NULL; }
    ;
function_head
    : specs var_decl { $$ = function_scope(p,$1,$2); }
    | attrs specs var_decl { $$ = function_scope(p,attribute($2,$1),$3); }
    ;
old_decl: specs csv(var_decl) ';' { $$ = N("decl",@1,$1,$2); } ;
save_context: %empty { push(p); $$ = NULL; } ;
var: NAME VARIABLE { $$ = LEAF("id",@1); } ;
type_id: NAME TYPE { $$ = LEAF("id",@1); } ;
id: var | type_id ;
var_decl: declarator { $$ = declare(p,$1,false); } ;
typedef_decl: declarator { $$ = declare(p,$1,true); } ;
declaration
    : specs opt(csv(init)) ';' { $$ = N("decl",@1,$1,$2); }
    | attrs specs csv(init) ';' { $$ = attribute(N("decl",@1,$2,$3),$1); }
    | td_specs opt(csv(td_init)) ';' { $$ = N("decl",@1,$1,$2); }
    | attrs td_specs csv(td_init) ';' { $$ = attribute(N("decl",@1,$2,$3),$1); }
    | inferred
    | attrs inferred { $$ = attribute($2,$1); }
    | assertion
    | ENUM opt(attrs) id ENUM_COLON enum_base ';' { $$ = attribute(N("enum_forward",@1,$3,$5),$2); }
    | attrs ';' { $$ = N("attributes",@1,$1); }
    ;
init: var_decl opt(value) { $$ = N("init",@1,$1,$2); }
    | var_decl GNU_ASM '(' strings ')' opt(attrs) opt(value) {
        $$ = N("init",@1,attribute($1,SEQ(N("asm_name",@2,$4),$6)),$7);
    } ;
td_init: typedef_decl opt(value) { $$ = N("init",@1,$1,$2); } ;
value: '=' initializer { $$ = $2; } ;
inferred
    : modifier inferred { $2->child->child = SEQ($1,$2->child->child); $$ = $2; }
    | modifier csv(inferred_init) ';' { $$ = N("decl",@1,N("specs",@1,$1),$2); }
    | modifier attrs csv(inferred_init) ';' { $$ = N("decl",@1,attribute(N("specs",@1,$1),$2),$3); }
    ;
inferred_init: inferred_id value { $$ = N("init",@1,$1,$2); } ;
inferred_id: var opt(attrs) {
        if (p->standard < 23) error_at(p,@1,"type inference requires C23");
        $$ = declare(p,attribute($1,$2),false);
    } ;
assertion
    : STATIC_ASSERT '(' conditional ')' ';' {
        if (p->standard < 23) error_at(p,@1,"single-argument static assertion requires C23");
        $$ = N("static_assert",@1,$3);
    }
    | STATIC_ASSERT '(' conditional ',' strings ')' ';' { $$ = N("static_assert",@1,$3,$5); }
    ;
specs
    : one(unique,modifier) opt(attrs) { $$ = attribute(N("specs",@1,$1),$2); }
    | some(simple,modifier) opt(attrs) { $$ = attribute(N("specs",@1,$1),$2); }
    ;
td_specs
    : one_one(td,unique,modifier) opt(attrs) { $$ = attribute(N("specs",@1,$1),$2); }
    | one_some(td,simple,modifier) opt(attrs) { $$ = attribute(N("specs",@1,$1),$2); }
    ;
type_specs
    : one(unique,qualifier_or_align) opt(attrs) { $$ = attribute(N("specs",@1,$1),$2); }
    | some(simple,qualifier_or_align) opt(attrs) { $$ = attribute(N("specs",@1,$1),$2); }
    ;
td: TYPEDEF { $$ = LEAF("typedef",@1); } ;
modifier: storage | qualifier_or_align | INLINE { $$ = LEAF("inline",@1); }
        | NORETURN { $$ = LEAF("noreturn",@1); } ;
qualifier_or_align: qualifier
    | ALIGNAS '(' type_name ')' { $$ = N("alignas",@1,$3); }
    | ALIGNAS '(' conditional ')' { $$ = N("alignas",@1,$3); } ;
storage: storage_kw { $$ = LEAF(@1->text,@1); } ;
storage_kw: EXTERN | STATIC | THREAD_LOCAL | AUTO | REGISTER | CONSTEXPR ;
qualifier: qualifier_kw { $$ = LEAF(@1->text,@1); } ;
qualifier_kw: CONST | VOLATILE | RESTRICT | ATOMIC ;
simple: simple_kw { $$ = LEAF(@1->text,@1); }
      | BITINT '(' conditional ')' { $$ = N("_BitInt",@1,$3); } ;
simple_kw: CHAR | SHORT | INT | LONG | FLOAT | DOUBLE | SIGNED | UNSIGNED | COMPLEX | INT128 ;
unique: enum_unique | record | enumeration
      | VOID { $$ = LEAF("void",@1); }
      | decimal { $$ = LEAF(@1->text,@1); }
      | ATOMIC_TS '(' type_name ')' { $$ = N("_Atomic",@1,$3); } ;
decimal: DECIMAL32 | DECIMAL64 | DECIMAL128 ;
enum_unique: type_id { $$ = LEAF("typename",@1); }
    | BOOL { $$ = LEAF("bool",@1); }
    | typeof_kw '(' type_name ')' { $$ = N(@1->text,@1,$3); }
    | typeof_kw '(' expression ')' { $$ = N(@1->text,@1,$3); } ;
typeof_kw: TYPEOF | TYPEOF_UNQUAL ;
type_name: type_specs opt(abstract) { $$ = N("type",@1,$1,$2); } ;
record
    : record_kw opt(attrs) id { $$ = attribute(N(@1->text,@1,$3),$2); }
    | record_kw opt(attrs) id fields { $$ = attribute(N(@1->text,@1,$3,$4),$2); }
    | record_kw opt(attrs) fields { $$ = attribute(N(@1->text,@1,LEAF("empty",@1),$3),$2); }
    ;
record_kw: STRUCT | UNION ;
fields: '{' many(field) '}' { $$ = N("fields",@1,$2); } ;
field
    : type_specs opt(csv(member)) ';' { $$ = N("field",@1,$1,$2); }
    | attrs type_specs opt(csv(member)) ';' { $$ = attribute(N("field",@1,$2,$3),$1); }
    | assertion ;
member: declarator
    | declarator ':' conditional { $$ = N("bits",@1,$1,$3); }
    | ':' conditional { $$ = N("bits",@1,$2); } ;
enumeration
    : ENUM opt(attrs) id { $$ = attribute(N("enum",@1,$3),$2); }
    | ENUM opt(attrs) id enum_body { $$ = attribute(N("enum",@1,$3,$4),$2); }
    | ENUM opt(attrs) enum_body { $$ = attribute(N("enum",@1,LEAF("empty",@1),$3),$2); }
    ;
enum_body
    : '{' csv(enumerator) opt_comma '}' { $$ = N("values",@1,$2); }
    | ENUM_COLON enum_base '{' csv(enumerator) opt_comma '}' { $$ = SEQ($2,N("values",@3,$4)); } ;
enum_base: one(enum_unique,qualifier) { $$ = N("specs",@1,$1); }
         | some(simple,qualifier) { $$ = N("specs",@1,$1); } ;
enumerator
    : id opt(attrs) { $$ = attribute(N("enumerator",@1,declare(p,$1,false)),$2); }
    | id opt(attrs) '=' conditional { $$ = attribute(N("enumerator",@1,declare(p,$1,false),$4),$2); } ;
opt_comma: %empty { $$ = NULL; } | ',' ;

declarator: direct | pointer direct { $$ = indirect($1,$2); } ;
direct
    : id opt(attrs) { $$ = attribute($1,$2); }
    | '(' save_context declarator ')' { pop(p); $$ = $3; }
    | direct array opt(attrs) { $$ = attribute(N("array",@1,$1,$2),$3); }
    | direct '(' save_context csv(var) ')' {
        if (p->standard >= 23) error_at(p,@2,"identifier list removed in C23");
        $$ = N("func",@1,$1,capture(p,N("names",@2,$4)));
    }
    | direct params opt(attrs) { $$ = attribute(N("func",@1,$1,$2),$3); } ;
pointer: star | star pointer { $$ = indirect($1,$2); } ;
star: '*' opt(attrs) opt(many(qualifier)) { $$ = attribute(LEAF("ptr",@1),SEQ($2,$3)); } ;
array: '[' opt(assignment) ']' { $$ = $2; }
    | '[' '*' ']' { $$ = LEAF("vla",@2); }
    | '[' many(qualifier) '*' ']' { $$ = SEQ(LEAF("vla",@3),$2); }
    | '[' many(qualifier) opt(assignment) ']' { $$ = SEQ($3,$2); }
    | '[' STATIC opt(many(qualifier)) assignment ']' { $$ = SEQ($4,LEAF("static",@2),$3); }
    | '[' many(qualifier) STATIC assignment ']' { $$ = SEQ($4,LEAF("static",@3),$2); } ;
params: '(' ')' { $$ = LEAF("params",@1); }
      | '(' save_context param_list ')' { $$ = capture(p,N("params",@1,$3)); } ;
param_list: csv(param)
    | csv(param) ',' ELLIPSIS { $$ = SEQ($1,LEAF("...",@3)); }
    | ELLIPSIS {
        if (p->standard < 23) error_at(p,@1,"ellipsis without named argument requires C23");
        $$ = LEAF("...",@1);
    } ;
param
    : specs param_decl { $$ = N("param",@1,$1,$2); }
    | attrs specs param_decl { $$ = attribute(N("param",@1,$2,$3),$1); }
    | specs opt(abstract) { $$ = N("param",@1,$1,$2); }
    | attrs specs opt(abstract) { $$ = attribute(N("param",@1,$2,$3),$1); } ;
param_decl: param_direct { $$ = declare(p,$1,false); }
          | pointer param_direct { $$ = declare(p,indirect($1,$2),false); } ;
/* Within parentheses, a typedef name starts an abstract parameter type. */
inner_param: param_var | pointer param_direct { $$ = indirect($1,$2); } ;
param_direct
    : id opt(attrs) { $$ = attribute($1,$2); }
    | '(' save_context inner_param ')' { pop(p); $$ = $3; }
    | param_direct array opt(attrs) { $$ = attribute(N("array",@1,$1,$2),$3); }
    | param_direct params opt(attrs) { $$ = attribute(N("func",@1,$1,$2),$3); } ;
param_var
    : var opt(attrs) { $$ = attribute($1,$2); }
    | '(' save_context inner_param ')' { pop(p); $$ = $3; }
    | param_var array opt(attrs) { $$ = attribute(N("array",@1,$1,$2),$3); }
    | param_var params opt(attrs) { $$ = attribute(N("func",@1,$1,$2),$3); } ;
abstract: pointer | abs_direct | pointer abs_direct { $$ = indirect($1,$2); } ;
abs_direct
    : '(' save_context abstract ')' { pop(p); $$ = $3; }
    | array opt(attrs) { $$ = attribute(N("array",@1,LEAF("empty",@1),$1),$2); }
    | params opt(attrs) { $$ = attribute(N("func",@1,LEAF("empty",@1),$1),$2); }
    | abs_direct array opt(attrs) { $$ = attribute(N("array",@1,$1,$2),$3); }
    | abs_direct params opt(attrs) { $$ = attribute(N("func",@1,$1,$2),$3); } ;

attrs: many(attr_group) ;
attr_group: GNU_ATTR csv(maybe_attr) ')' ')' { $$ = N("gnu_attr",@1,$2); }
    | ATTR_OPEN csv(maybe_attr) ']' ']' { $$ = N("attr",@1,$2); } ;
maybe_attr: %empty { $$ = NULL; }
    | attr_name opt(attr_args) { $$ = N("attribute",@1,$1,$2); }
    | attr_name COLONCOLON attr_name opt(attr_args) { $$ = N("attribute",@1,$1,$3,$4); } ;
attr_name: ATTR_NAME { $$ = LEAF("id",@1); } ;
attr_args: ATTR_ARGS { $$ = LEAF(@1->text,@1); } ;

initializer: assignment | braced ;
braced: '{' '}' {
        if (p->standard < 23) error_at(p,@1,"empty initializer requires C23");
        $$ = LEAF("list",@1);
    }
      | '{' csv(element) opt_comma '}' { $$ = N("list",@1,$2); } ;
element: initializer
       | many(designator) '=' initializer { $$ = N("designated",@1,$1,$3); } ;
designator: '[' conditional ']' { $$ = N("subscript",@1,$2); }
          | '.' id { $$ = N("member",@1,$2); } ;

compound: '{' opt(many(item)) '}' { $$ = N("block",@1,$2); } ;
item: declaration | unlabeled | label | error ';' { yyerrok; $$ = NULL; } ;
statement: unlabeled | label statement { $$ = N("labeled",@1,$1,$2); } ;
label: plain_label | attrs plain_label { $$ = attribute($2,$1); } ;
plain_label: id ':' { $$ = N("label",@1,$1); }
           | CASE conditional ':' { $$ = N("case",@1,$2); }
           | DEFAULT ':' { $$ = LEAF("default",@1); } ;
unlabeled
    : ';' { $$ = LEAF("empty",@1); }
    | expression ';' { $$ = N("expr",@1,$1); }
    | attrs expression ';' { $$ = attribute(N("expr",@1,$2),$1); }
    | assembly
    | control | attrs control { $$ = attribute($2,$1); } ;
assembly: GNU_ASM opt(many(asm_qual)) '(' strings opt(asm_args) ')' ';' { $$ = N("asm",@1,$4,$5); } ;
asm_qual: VOLATILE | INLINE ;
asm_args: ':' opt(csv(asm_arg)) opt(asm_in) { $$ = SEQ(N("outputs",@1,$2),$3); }
        | COLONCOLON opt(csv(asm_arg)) opt(asm_clobber) { $$ = SEQ(N("inputs",@1,$2),$3); }
        ;
asm_in: ':' opt(csv(asm_arg)) opt(asm_clobber) { $$ = SEQ(N("inputs",@1,$2),$3); }
      | COLONCOLON csv(strings) { $$ = N("clobbers",@1,$2); } ;
asm_clobber: ':' csv(strings) { $$ = N("clobbers",@1,$2); } ;
asm_arg: STRING_LITERAL '(' expression ')' { $$ = N("operand",@1,$3); } ;
control: scoped(compound) | scoped(selection) | scoped(iteration)
    | GOTO id ';' { $$ = N("goto",@1,$2); }
    | CONTINUE ';' { $$ = LEAF("continue",@1); }
    | BREAK ';' { $$ = LEAF("break",@1); }
    | RETURN opt(expression) ';' { $$ = N("return",@1,$2); } ;
selection
    : IF '(' expression ')' scoped(statement) ELSE scoped(statement) { $$ = N("if",@1,$3,$5,$7); }
    | IF '(' expression ')' scoped(statement) %prec below_ELSE { $$ = N("if",@1,$3,$5); }
    | SWITCH '(' expression ')' scoped(statement) { $$ = N("switch",@1,$3,$5); } ;
iteration
    : WHILE '(' expression ')' scoped(statement) { $$ = N("while",@1,$3,$5); }
    | DO scoped(statement) WHILE '(' expression ')' ';' { $$ = N("do",@1,$2,$5); }
    | FOR '(' for_init for_expr ';' for_expr ')' scoped(statement) { $$ = N("for",@1,$3,$4,$6,$8); } ;
for_init: declaration | for_expr ';' ;
for_expr: %empty { $$ = LEAF("empty",@0); } | expression ;

primary
    : VA_ARG '(' assignment ',' type_name ')' { $$ = N("va_arg",@1,$3,$5); }
    | OFFSETOF '(' type_name ',' id opt(many(designator)) ')' { $$ = N("offsetof",@1,$3,$5,$6); }
    | var
    | NUMBER { $$ = LEAF("number",@1); }
    | CHARACTER { $$ = LEAF("char",@1); }
    | strings
    | TRUE { $$ = LEAF("true",@1); }
    | FALSE { $$ = LEAF("false",@1); }
    | NULLPTR { $$ = LEAF("nullptr",@1); }
    | '(' expression ')' { $$ = $2; }
    | '(' scoped(compound) ')' {
        if (!p->gnu) error_at(p,@1,"statement expression requires GNU mode");
        $$ = N("stmt_expr",@1,$2);
    }
    | GENERIC '(' assignment ',' csv(association) ')' { $$ = N("generic",@1,$3,$5); } ;
strings: STRING_LITERAL { $$ = LEAF("string",@1); }
    | strings STRING_LITERAL { $1->child = SEQ($1->child,LEAF("string",@2)); $$ = $1; } ;
association: type_name ':' assignment { $$ = N("association",@1,$1,$3); }
    | DEFAULT ':' assignment { $$ = N("default",@1,$3); } ;
postfix: primary
    | postfix '[' expression ']' { $$ = N("index",@1,$1,$3); }
    | postfix '(' opt(csv(assignment)) ')' { $$ = N("call",@1,$1,N("args",@2,$3)); }
    | postfix '.' id { $$ = N(".",@1,$1,$3); }
    | postfix PTR id { $$ = N("->",@1,$1,$3); }
    | postfix INC { $$ = N("post++",@1,$1); }
    | postfix DEC { $$ = N("post--",@1,$1); }
    | '(' type_name ')' braced { $$ = N("literal",@1,$2,$4); }
    | '(' many(storage) type_name ')' braced {
        if (p->standard < 23) error_at(p,@1,"compound literal storage class requires C23");
        $$ = N("literal",@1,$2,$3,$5);
    } ;
unary: postfix
    | INC unary { $$ = N("pre++",@1,$2); }
    | DEC unary { $$ = N("pre--",@1,$2); }
    | '&' cast { $$ = N("addr",@1,$2); }
    | '*' cast { $$ = N("deref",@1,$2); }
    | '+' cast { $$ = N("pos",@1,$2); }
    | '-' cast { $$ = N("neg",@1,$2); }
    | '~' cast { $$ = N("~",@1,$2); }
    | '!' cast { $$ = N("!",@1,$2); }
    | SIZEOF unary { $$ = N("sizeof",@1,$2); }
    | SIZEOF '(' type_name ')' { $$ = N("sizeof",@1,$3); }
    | GNU_ALIGNOF '(' expression ')' { $$ = N("alignof",@1,$3); }
    | GNU_ALIGNOF '(' type_name ')' { $$ = N("alignof",@1,$3); }
    | ALIGNOF '(' type_name ')' { $$ = N("alignof",@1,$3); } ;
cast: unary | '(' type_name ')' cast { $$ = N("cast",@1,$2,$4); } ;
%rule binary(X,OP): X | binary(X,OP) OP X { $$ = N(@2->text,@1,$1,$3); } ;
multiply: '*' | '/' | '%' ;
add: '+' | '-' ;
shift: SHL | SHR ;
rel: '<' | '>' | LE | GE ;
equality: EQ | NE ;
product: binary(cast,multiply) ;
sum: binary(product,add) ;
shift_expr: binary(sum,shift) ;
relation: binary(shift_expr,rel) ;
equal: binary(relation,equality) ;
bit_and: binary(equal,'&') ;
bit_xor: binary(bit_and,'^') ;
bit_or: binary(bit_xor,'|') ;
logical_and: binary(bit_or,AND) ;
logical_or: binary(logical_and,OR) ;
conditional: logical_or
    | logical_or '?' expression ':' conditional { $$ = N("?:",@1,$1,$3,$5); } ;
assignment: conditional | unary assign_op assignment { $$ = N(@2->text,@1,$1,$3); } ;
assign_op: '=' | ASSIGN_OP ;
expression: binary(assignment,',') ;
%%
