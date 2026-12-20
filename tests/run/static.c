struct Item { const char *name; int n; };
static const struct Item rows[] = {{"forty", 40}, {"two", 2}};
static const struct Item *second = rows + 1;
static const int *number = &rows[1].n;
static const char *suffix = "word" + 2;
static const char *names[] = {[2] = "two", [0] = "zero", [1] = "one"};
static const int *items[] = {&rows->n, &rows[1].n};
static int answer(void) { return 42; }
static int (*callback)(void) = answer;
static int (*same)(void) = &answer;
static int tick(void) {
    static int count = 10;
    static int *current = &count;
    static int calls;
    {
        static int count = 20;
        if (count++ != 20 + calls++) return -1;
    }
    return ++*current;
}
int main(void) {
    if (names[0][0] != 'z' || names[1][1] != 'n' || names[2][2] != 'o') return 1;
    names[0] = "new";
    if (*names[0] != 'n') return 5;
    if (second->name[0] != 't' || &second->n != number || suffix[1] != 'd') return 2;
    if (callback != same || !callback) return 3;
    if (tick() != 11 || tick() != 12) return 4;
    return *items[0] + *items[1];
}
