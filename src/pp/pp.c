#include "pp.h"
#include <errno.h>

Token *preprocess(Parser *p, const char *path) {
    Token at = { .file = path, .line = 1, .column = 1 };
    FILE *fp = !strcmp(path, "-") ? stdin : fopen(path, "rb");
    if (!fp) {
        error_at(p, &at, "%s", strerror(errno));
        return NULL;
    }
    size_t n;
    char *buf = read_input(p, fp, &at, &n);
    if (fp != stdin) fclose(fp);
    if (!buf) return NULL;
    Token *t = tokenize(p, path, buf);
    free(buf);

    Token head = {0}, *tail = &head;
    int delta = 0;
    const char *file = path;
    while (t) {
        if (t->bol && is(t, "#")) {
            Token *arg = t->next;
            if (p->cpp_output && arg && !arg->bol && isdigit((unsigned char)*arg->text)) {
                delta = atoi(arg->text) - t->line - 1;
                Token *name = arg->next;
                if (name && !name->bol && *name->text == '"' && strlen(name->text) >= 2)
                    file = intern(p, name->text + 1, strlen(name->text) - 2);
            } else error_at(p, t, "unsupported preprocessing directive");
            t = arg;
            while (t && !t->bol) t = t->next;
            continue;
        }
        t->file = file;
        t->line += delta;
        tail = tail->next = t;
        t = t->next;
    }
    tail->next = NULL;
    return head.next;
}
