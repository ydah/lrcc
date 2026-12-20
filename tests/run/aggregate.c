typedef struct Pair {
    char tag;
    int x, y;
} Pair;
static_assert(sizeof(Pair) == 12);
int main(void) {
    Pair p = {.x = 19, .y = 23};
    Pair *ptr = &p;
    int values[5] = {[3] = 7, 9};
    int empty = {};
    int data[] = {1, 2, 3};
    char word[] = "ok";
    if (word[2] || empty || p.tag || values[2]) return 1;
    if (values[3] != 7 || values[4] != 9 || sizeof(data) != 12) return 2;
    return ptr->x + p.y;
}
