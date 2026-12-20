static int escape(int *p) {
    *p += 5;
    return 1;
}

static int swap(int a, int b, int n) {
    for (int i = 0; i < n; i++) {
        int save = a;
        a = b;
        b = save;
    }
    return a * 10 + b;
}

static int select(int a, int b) {
    int result = b;
    if (a) result = a + b;
    else if (b < 0) goto other;
    if (a < 0) {
other:
        result = 2;
    }
    return result;
}

int main(void) {
    int x = 1;
    if (swap(2, 4, 3) != 42 || swap(2, 4, 2) != 24) return 1;
    if (select(4, 2) != 6 || select(0, -1) != 2 || select(-2, 3) != 2) return 2;
    if (escape(&x) && x == 6) return x * 7;
    return 3;
}
