typedef void Nothing;
int value(Nothing) { return 40; }
int add(void *, int x, double, int y) { return x+y; }
int main(void) { return add(nullptr, value(), 3.5, 2); }
