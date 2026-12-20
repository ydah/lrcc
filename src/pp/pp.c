#include "pp.h"
#include <errno.h>
#include <limits.h>

static Token *cut(Token *first, bool directive) {
    Token *t = first;
    while (t->next && !(t->next->bol && (directive || is(t->next, "#")))) t = t->next;
    Token *next = t->next;
    t->next = NULL;
    return next;
}

typedef struct Group {
    struct Group *outer;
    Token *start;
    bool active, taken, seen_else;
} Group;

static bool select_branch(PP *pp, Token *cmd, Token *arg) {
    if (is(cmd, "if") || is(cmd, "elif")) return pp_evaluate(pp, cmd, arg);
    if (!ident(arg) || arg->next) {
        error_at(pp->p, cmd, "expected one macro name");
        return false;
    }
    return defined(pp, arg) != (is(cmd, "ifndef") || is(cmd, "elifndef"));
}

static bool conditional(PP *pp, Group **current, Token *cmd, Token *arg) {
    Group *g = *current;
    if (is(cmd, "if") || is(cmd, "ifdef") || is(cmd, "ifndef")) {
        Group *child = reserve(pp, sizeof *child);
        child->outer = g;
        child->start = cmd;
        child->active = child->taken = (!g || g->active) && select_branch(pp, cmd, arg);
        *current = child;
        return true;
    }
    if (!is(cmd, "else") && !is(cmd, "endif") && !is(cmd, "elif") &&
        !is(cmd, "elifdef") && !is(cmd, "elifndef")) return false;
    if (!g) error_at(pp->p, cmd, "#%s without #if", cmd->text);
    else if (is(cmd, "endif")) *current = g->outer;
    else if (g->seen_else) error_at(pp->p, cmd, "#%s after #else", cmd->text);
    else {
        g->seen_else = is(cmd, "else");
        g->active = !g->taken && (!g->outer || g->outer->active)
                     && (g->seen_else || select_branch(pp, cmd, arg));
        g->taken |= g->active;
    }
    return true;
}

static const char *message(PP *pp, Token *arg) {
    size_t size = 1;
    for (Token *t = arg; t; t = t->next) size += strlen(t->text) + 1;
    char *buf = reserve(pp, size), *s = buf;
    for (Token *t = arg; t; t = t->next) {
        if (t != arg && t->space) *s++ = ' ';
        size_t n = strlen(t->text);
        memcpy(s, t->text, n);
        s += n;
    }
    return buf;
}

static Token *process(PP *pp, const char *path, FILE *fp);

static void add_dirs(PP *pp, const char *option) {
    size_t n = strlen(option);
    for (int i = 0; i < pp->p->nopts; ++i) {
        const char *arg = pp->p->opts[i];
        if (!strncmp(arg, option, n)) pp->dirs[pp->count++] = arg + n;
    }
}

static void search_path(PP *pp) {
    pp->dirs = reserve(pp, (pp->p->nopts + 4) * sizeof *pp->dirs);
    add_dirs(pp, "-iquote");
    pp->angle = pp->count;
    add_dirs(pp, "-I");
    add_dirs(pp, "-isystem");
    if (!pp->p->nostdinc) {
        if (pp->p->include_dir) pp->dirs[pp->count++] = pp->p->include_dir;
        pp->dirs[pp->count++] = "/usr/local/include";
        pp->dirs[pp->count++] = "/usr/include/x86_64-linux-gnu";
        pp->dirs[pp->count++] = "/usr/include";
    }
    add_dirs(pp, "-idirafter");
}

typedef struct {
    const char *path;
    int found;
    size_t limit;
    bool words;
    Token *prefix, *suffix, *empty;
} Resource;

static bool parameter(Token *t, const char *name) {
    if (!t) return false;
    if (is(t, name)) return true;
    size_t n = strlen(name);
    return strlen(t->text) == n + 4 && !strncmp(t->text, "__", 2)
        && !strncmp(t->text + 2, name, n) && !strcmp(t->text + 2 + n, "__");
}

static bool parameters(PP *pp, Resource *r, Token *t, bool query) {
    unsigned seen = 0;
    while (t) {
        unsigned field;
        if (parameter(t, "limit")) field = 1;
        else if (parameter(t, "prefix")) field = 2;
        else if (parameter(t, "suffix")) field = 4;
        else if (parameter(t, "if_empty")) field = 8;
        else if (is(t, "lrcc") && is(t->next, "::") && parameter(t->next->next, "width")) {
            field = 16;
            t = t->next->next;
        }
        else {
            if (!query) error_at(pp->p, t, "unsupported embed parameter '%s'", t->text);
            return false;
        }
        if (seen & field || !is(t->next, "(")) {
            error_at(pp->p, t, "invalid embed parameter");
            return false;
        }
        seen |= field;
        Token **end = &t->next->next;
        int depth = 1;
        while (*end) {
            depth += is(*end, "(") - is(*end, ")");
            if (!depth) break;
            end = &(*end)->next;
        }
        if (!*end) {
            error_at(pp->p, t, "unterminated embed parameter");
            return false;
        }
        Token *next = (*end)->next;
        *end = NULL;
        Token *body = t->next->next;
        if (field == 1) {
            r->limit = pp_evaluate(pp, t, body);
            if (r->limit > INTMAX_MAX) error_at(pp->p, t, "negative embed limit");
        } else if (field == 2) r->prefix = body;
        else if (field == 4) r->suffix = body;
        else if (field == 8) r->empty = body;
        else {
            uintmax_t width = pp_evaluate(pp, t, body);
            if (width != 8 && width != 16) {
                if (!query) error_at(pp->p, t, "embed width must be 8 or 16");
                return false;
            }
            r->words = width == 16;
        }
        t = next;
    }
    return true;
}

static FILE *resource(PP *pp, Token *op, Token *arg, Resource *r, bool query) {
    const char *name = NULL;
    bool angle = arg && arg->text[0] == '<';
    if (angle && strlen(arg->text) > 1 && arg->text[strlen(arg->text) - 1] == '>') {
        name = intern(pp->p, arg->text + 1, strlen(arg->text) - 2);
        arg = arg->next;
    } else if (angle) {
        Token *end = arg;
        while (end->next && !is(end->next, ">")) end = end->next;
        if (end->next) {
            Token *next = end->next->next;
            end->next = NULL;
            name = message(pp, arg->next);
            arg = next;
        }
    } else if (arg && arg->text[0] == '"' && strlen(arg->text) >= 2) {
        name = intern(pp->p, arg->text + 1, strlen(arg->text) - 2);
        arg = arg->next;
    }
    if (!name || !*name) {
        error_at(pp->p, op, "expected header name");
        return NULL;
    }
    if (is(op, "embed") || is(op, "__has_embed")) {
        r->limit = SIZE_MAX;
        if (!parameters(pp, r, arg, query)) return NULL;
        if (r->words && r->limit != SIZE_MAX) r->limit *= 2;
    } else if (arg) {
        error_at(pp->p, arg, "unexpected token after header name");
        return NULL;
    }

    int first = (is(op, "include_next") || is(op, "__has_include_next")) ? pp->found + 1 : angle ? pp->angle : -1;
    const char *slash = strrchr(pp->path, '/');
    for (int i = first; i < pp->count; ++i) {
        r->path = name;
        r->found = i;
        if (*name != '/') {
            const char *dir = i < 0 ? pp->path : pp->dirs[i];
            size_t n = i < 0 ? (slash ? (size_t)(slash - pp->path + 1) : 0) : strlen(dir);
            char *path = reserve(pp, n + strlen(name) + 2);
            memcpy(path, dir, n);
            if (n && path[n - 1] != '/') path[n++] = '/';
            strcpy(path + n, name);
            r->path = path;
        }
        FILE *fp = fopen(r->path, "rb");
        if (fp) return fp;
        if (*name == '/') break;
    }
    if (!query) error_at(pp->p, op, "cannot open '%s': %s", name, strerror(errno));
    return NULL;
}

int probe(PP *pp, Token *op, Token *arg) {
    Resource r = {0};
    FILE *fp = resource(pp, op, arg, &r, true);
    if (!fp) return 0;
    int result = is(op, "__has_embed") && (!r.limit || fgetc(fp) == EOF) ? 2 : 1;
    if (r.words && result == 1) {
        if (fseek(fp, 0, SEEK_END)) result = 0;
        else {
            long n = ftell(fp);
            if (n < 0 || ((size_t)n <= r.limit && n % 2)) result = 0;
        }
    }
    fclose(fp);
    return result;
}

static Token *embed(PP *pp, Token *cmd, Resource *r, FILE *fp) {
    size_t n = 0;
    char *buf = read_input(pp->p, fp, cmd, r->limit, &n);
    fclose(fp);
    Token *out = r->empty;
    if (r->words && n % 2)
        error_at(pp->p, cmd, "resource width is not divisible by embed element width");
    else if (n && r->words) {
        out = r->prefix;
        Token **end = &out;
        while (*end) end = &(*end)->next;
        for (size_t i = 0; i < n; i += 2) {
            if (i) {
                *end = copy(pp, cmd);
                (*end)->text = ",";
                end = &(*end)->next;
            }
            *end = number(pp, cmd, (unsigned char)buf[i] | ((unsigned char)buf[i + 1] << 8));
            end = &(*end)->next;
        }
        *end = r->suffix;
    } else if (n) {
        Token *payload = number(pp, cmd, (unsigned char)buf[0]);
        payload->space = false;
        payload->embed = reserve(pp, sizeof(Embed) + n);
        payload->embed->length = n;
        memcpy(payload->embed->data, buf, n);
        payload->next = r->suffix;
        out = r->prefix;
        Token **end = &out;
        while (*end) end = &(*end)->next;
        *end = payload;
    }
    free(buf);
    if (out) out->bol = true;
    return out;
}

static Token *include_file(PP *pp, Token *cmd, Token *arg) {
    Resource r = {0};
    FILE *fp = resource(pp, cmd, expand(pp, arg), &r, false);
    if (!fp) return NULL;
    if (is(cmd, "embed")) return embed(pp, cmd, &r, fp);
    for (Token *seen = pp->once; seen; seen = seen->next) {
        if (is(seen, r.path)) {
            fclose(fp);
            return NULL;
        }
    }
    if (pp->include_depth >= 200) {
        error_at(pp->p, cmd, "include nesting too deep");
        fclose(fp);
        return NULL;
    }
    const char *saved = pp->path;
    int found = pp->found;
    pp->path = r.path;
    pp->found = r.found;
    ++pp->include_depth;
    Token *out = process(pp, r.path, fp);
    --pp->include_depth;
    pp->path = saved;
    pp->found = found;
    return out;
}

static void pragma(PP *pp, Token *arg) {
    if (is(arg, "once")) {
        Token *entry = copy(pp, arg);
        entry->text = pp->path;
        entry->next = pp->once;
        pp->once = entry;
    }
}

static Token *pragmas(PP *pp, Token *t) {
    Token **slot = &t;
    while (*slot) {
        Token *op = *slot;
        if (!is(op, "_Pragma")) {
            slot = &op->next;
            continue;
        }
        Token *arg = is(op->next, "(") ? op->next->next : NULL;
        const char *start = arg ? strchr(arg->text, '"') : NULL;
        if (!start || !is(arg->next, ")")) {
            error_at(pp->p, op, "expected _Pragma(\"...\")");
            return NULL;
        }
        char *buf = reserve(pp, strlen(start) + 1), *d = buf;
        for (const char *s = start + 1; *s && *s != '"'; ++s) {
            if (*s == '\\' && (s[1] == '"' || s[1] == '\\')) ++s;
            *d++ = *s;
        }
        pragma(pp, tokenize(pp->p, op->file, buf));
        *slot = arg->next->next;
        if (*slot) (*slot)->bol |= op->bol;
    }
    return t;
}

static Token *process(PP *pp, const char *path, FILE *fp) {
    Parser *p = pp->p;
    Token at = { .file = path, .line = 1, .column = 1 };
    size_t n;
    char *buf = read_input(p, fp, &at, SIZE_MAX, &n);
    if (fp != stdin) fclose(fp);
    if (!buf) return NULL;
    p->collect_comments = p->verify && !pp->include_depth;
    Token *t = tokenize(p, path, buf);
    p->collect_comments = false;
    free(buf);

    Token head = {0}, *tail = &head;
    Group *group = NULL;
    long delta = 0;
    const char *file = path;
    while (t && !p->errors) {
        bool directive = t->bol && is(t, "#");
        Token *next = cut(t, directive);
        for (Token *i = t; i; i = i->next) {
            i->file = file;
            if (i->line + delta > INT_MAX) {
                error_at(p, i, "line number out of range");
                return NULL;
            }
            i->line += delta;
        }
        Token *cmd = t->next, *arg = cmd ? cmd->next : NULL;
        if (directive && p->standard < 23 &&
            (is(cmd, "elifdef") || is(cmd, "elifndef") ||
             ((!group || group->active) && (is(cmd, "embed") || is(cmd, "warning")))))
            error_at(p, cmd, "directive requires C23");
        if ((directive && conditional(pp, &group, cmd, arg)) || (group && !group->active)) {
            t = next;
            continue;
        }
        if (!directive) {
            tail->next = p->cpp_output ? t : pragmas(pp, expand(pp, t));
            while (tail->next) tail = tail->next;
        } else if (cmd) {
            if (is(cmd, "line") || (p->cpp_output && isdigit((unsigned char)*cmd->text))) {
                Token *num = p->cpp_output && !is(cmd, "line") ? cmd : expand(pp, arg);
                char *end;
                long value = num ? strtol(num->text, &end, 10) : -1;
                if (value < 0 || value > INT_MAX || *end) {
                    error_at(p, cmd, "invalid line number");
                    break;
                }
                delta += value - t->line - 1;
                Token *name = num->next;
                if (is(cmd, "line") && name && (*name->text != '"' || name->next))
                    error_at(p, name, "expected ordinary string literal in #line");
                else if (name && *name->text == '"' && strlen(name->text) >= 2)
                    file = intern(p, name->text + 1, strlen(name->text) - 2);
            } else if (is(cmd, "define") && arg) define(pp, arg);
            else if (is(cmd, "undef") && arg) undefine(pp, arg);
            else if (is(cmd, "error")) error_at(p, cmd, "#error %s", message(pp, arg));
            else if (is(cmd, "warning")) warning_at(p, cmd, "#warning %s", message(pp, arg));
            else if (is(cmd, "include") || is(cmd, "include_next") || is(cmd, "embed")) {
                tail->next = include_file(pp, cmd, arg);
                while (tail->next) tail = tail->next;
            } else if (is(cmd, "pragma")) pragma(pp, arg);
            else error_at(p, cmd, "unsupported preprocessing directive");
        }
        t = next;
    }
    if (group && !p->errors) error_at(p, group->start, "unterminated #if");
    return head.next;
}

Token *preprocess(Parser *p, const char *path) {
    FILE *fp = !strcmp(path, "-") ? stdin : fopen(path, "rb");
    if (!fp) {
        Token at = { .file = path, .line = 1, .column = 1 };
        error_at(p, &at, "%s", strerror(errno));
        return NULL;
    }
    PP pp = { .p = p, .path = path, .found = -1 };
    search_path(&pp);
    if (!p->cpp_output) init_macros(&pp);
    return process(&pp, path, fp);
}
