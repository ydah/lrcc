int sum(int a, int b, int c, int d, int e, int f, int g, int h, int i);
int fact(int n) {
    if (n < 2) return 1;
    return n * fact(n - 1);
}
int main(void) {
    return sum(-2,2,3,4,5,6,7,8,9) + fact(3) - 6;
}
int sum(int a, int b, int c, int d, int e, int f, int g, int h, int i) {
    return a + b + c + d + e + f + g + h + i;
}
