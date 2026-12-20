static int read_at(int, int, int [*][*]);
static int read_at(int n, int m, int a[static n][m]) {
    int (*row)[m] = a;
    row++;
    if (sizeof *row != m * sizeof(int) || row - a != 1) return 0;
    return row[0][m-1];
}

static int calls;
static int bound(int n) { ++calls; return n; }
static int check_parameter(int n, int [bound(n)]) { return calls; }

static int matrix(int n, int m) {
    int a[n++][m] = {};
    if (n != 4 || sizeof a != 3 * m * sizeof(int) || a[2][0]) return 1;
    typedef int Row[m++];
    Row b[2];
    if (m != 6 || sizeof b != 40 || sizeof(int [m++]) != 24 || m != 7) return 2;
    Row *p = b;
    if (sizeof *p++ != 20 || p != b + 1) return 3;
    if (check_parameter(5, b[0]) != 1) return 4;
    b[1][4] = 42;
    a[1][4] = b[1][4];
    return read_at(3, 5, a);
}

int main(void) {
    int n = 4096;
    int outer[n];
    outer[0] = 7;
    for (int i = 0; i < 3000; i++) {
        int a[n];
        a[n-1] = i;
        if (i % 2) continue;
        if (a[n-1] != i) return 5;
        for (int j = 0; j < 1; j++) {
            int b[n];
            b[0] = i;
            if (b[0] == i) break;
        }
    }
    int k = 0;
again:
    if (k++ < 3000) {
        int b[n];
        b[0] = k;
        if (b[0] == k) goto again;
    }
    if (outer[0] != 7) return 6;
    return matrix(3, 5);
}
